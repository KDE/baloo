/*
    This file is part of the KDE Baloo project.
    SPDX-FileCopyrightText: 2015 Vishesh Handa <vhanda@kde.org>

    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#include "positiondb.h"

#include "enginedebug.h"

#include "positioncodec.h"
#include "postingiterator.h"
#include "termpositioninfo.h"

using namespace Baloo;

PositionDB::PositionDB(MDB_dbi dbi, MDB_txn* txn)
    : m_txn(txn)
    , m_dbi(dbi)
{
    Q_ASSERT(txn != nullptr);
    Q_ASSERT(dbi != 0);
}

PositionDB::~PositionDB()
{
}

MDB_dbi PositionDB::create(MDB_txn* txn)
{
    MDB_dbi dbi = 0;
    int rc = mdb_dbi_open(txn, "positiondb", MDB_CREATE, &dbi);
    if (rc) {
        qCWarning(ENGINE) << "PositionDB::create" << mdb_strerror(rc);
        return 0;
    }

    return dbi;
}

MDB_dbi PositionDB::open(MDB_txn* txn)
{
    MDB_dbi dbi = 0;
    int rc = mdb_dbi_open(txn, "positiondb", 0, &dbi);
    if (rc) {
        qCWarning(ENGINE) << "PositionDB::open" << mdb_strerror(rc);
        return 0;
    }

    return dbi;
}

void PositionDB::put(quint64 docId, uint8_t part, const PositionDB::DocumentPositionInfo &list)
{
    Q_ASSERT(docId);
    Q_ASSERT(!list.isEmpty());

    std::array<uint8_t, sizeof(quint64) + 1> keyData;
    memcpy(keyData.data(), &docId, sizeof(quint64));
    keyData[8] = part;

    MDB_val key;
    key.mv_size = keyData.size();
    key.mv_data = keyData.data();

    // qCDebug(ENGINE) << "PositionDB::put" << docId << part << list.size();
    QByteArray data = PositionCodec::encode(list);

    MDB_val val;
    val.mv_size = data.size();
    val.mv_data = static_cast<void*>(data.data());

    int rc = mdb_put(m_txn, m_dbi, &key, &val, 0);
    if (rc) {
        qCWarning(ENGINE) << "PositionDB::put" << docId << mdb_strerror(rc);
    }
}

PositionDB::DocumentPositionInfo PositionDB::get(quint64 docId, uint8_t part) const
{
    Q_ASSERT(docId);

    std::array<uint8_t, sizeof(quint64) + 1> keyData;
    memcpy(keyData.data(), &docId, sizeof(quint64));
    keyData[8] = part;

    MDB_val key;
    key.mv_size = keyData.size();
    key.mv_data = keyData.data();

    MDB_val val{0, nullptr};
    int rc = mdb_get(m_txn, m_dbi, &key, &val);
    if (rc) {
        if (rc != MDB_NOTFOUND) {
            qCDebug(ENGINE) << "PositionDB::get" << docId << mdb_strerror(rc);
        }
        return {};
    }

    QByteArrayView data(static_cast<const char *>(val.mv_data), val.mv_size);
    // qCDebug(ENGINE) << "PositionDB::get" << docId << part << data << PositionCodec::decode(data);

    return PositionCodec::decode(data);
}

PositionDB::DocumentPositionInfo PositionDB::get(quint64 docId) const
{
    Q_ASSERT(docId);

    MDB_cursor *cursor;
    if (int rc = mdb_cursor_open(m_txn, m_dbi, &cursor); rc != 0) {
        qCWarning(ENGINE) << "PositionDB::get" << mdb_strerror(rc);
        return {};
    }

    std::array<uint8_t, sizeof(quint64)> keyData;
    memcpy(keyData.data(), &docId, sizeof(quint64));

    MDB_val key;
    key.mv_size = keyData.size();
    key.mv_data = keyData.data();

    PositionDB::DocumentPositionInfo allInfo;

    MDB_val val{0, nullptr};
    int rc = mdb_cursor_get(cursor, &key, &val, MDB_SET_RANGE);
    while (rc == 0) {
        const QByteArrayView foundKey(static_cast<char *>(key.mv_data), key.mv_size);
        if (!foundKey.startsWith(keyData)) {
            break;
        }
        QByteArrayView data(static_cast<const char *>(val.mv_data), val.mv_size);

        // qCDebug(ENGINE) << "PositionDB::get" << docId << data << PositionCodec::decode(data);
        allInfo.append(PositionCodec::decode(data));

        rc = mdb_cursor_get(cursor, &key, &val, MDB_NEXT);
    }

    if (rc != 0 && rc != MDB_NOTFOUND) {
        qCDebug(ENGINE) << "PositionDB::get all" << docId << mdb_strerror(rc);
    }
    mdb_cursor_close(cursor);

    return allInfo;
}

void PositionDB::del(quint64 docId, uint8_t part)
{
    Q_ASSERT(docId);

    std::array<uint8_t, sizeof(quint64) + 1> keyData;
    memcpy(keyData.data(), &docId, sizeof(quint64));
    keyData[8] = part;

    MDB_val key;
    key.mv_size = keyData.size();
    key.mv_data = keyData.data();

    int rc = mdb_del(m_txn, m_dbi, &key, nullptr);
    if (rc != 0 && rc != MDB_NOTFOUND) {
        qCDebug(ENGINE) << "PositionDB::del" << docId << mdb_strerror(rc);
    }
}

void PositionDB::del(quint64 docId)
{
    Q_ASSERT(docId);

    MDB_cursor *cursor;
    if (int rc = mdb_cursor_open(m_txn, m_dbi, &cursor); rc != 0) {
        qCWarning(ENGINE) << "PositionDB::del" << docId << mdb_strerror(rc);
        return;
    }

    std::array<uint8_t, sizeof(quint64)> keyData;
    memcpy(keyData.data(), &docId, sizeof(quint64));

    MDB_val key;
    key.mv_size = keyData.size();
    key.mv_data = keyData.data();

    int rc = mdb_cursor_get(cursor, &key, nullptr, MDB_SET_RANGE);
    while (rc == 0) {
        const QByteArrayView foundKey(static_cast<char *>(key.mv_data), key.mv_size);
        if (!foundKey.startsWith(keyData)) {
            break;
        }

        rc = mdb_cursor_del(cursor, 0);
        if (rc != 0) {
            qCDebug(ENGINE) << "PositionDB::del" << docId << mdb_strerror(rc);
        }
        rc = mdb_cursor_get(cursor, &key, nullptr, MDB_NEXT);
    }

    if (rc != 0 && rc != MDB_NOTFOUND) {
        qCDebug(ENGINE) << "PositionDB::del" << docId << mdb_strerror(rc);
    }

    mdb_cursor_close(cursor);
}

QMap<quint64, PositionDB::DocumentPositionInfo> PositionDB::toTestMap() const
{
    MDB_cursor* cursor;
    mdb_cursor_open(m_txn, m_dbi, &cursor);

    MDB_val key = {0, nullptr};
    MDB_val val;

    QMap<quint64, DocumentPositionInfo> map;
    while (1) {
        int rc = mdb_cursor_get(cursor, &key, &val, MDB_NEXT);
        if (rc == MDB_NOTFOUND) {
            break;
        }
        if (rc) {
            qCDebug(ENGINE) << "PositionDB::toTestMap" << mdb_strerror(rc);
            break;
        }

        quint64 id = 0;
        memcpy(&id, key.mv_data, sizeof(quint64));
        const QByteArrayView data(static_cast<char *>(val.mv_data), val.mv_size);
        qCDebug(ENGINE) << "PositionDB::toTestMap" << data << PositionCodec::decode(data);
        const DocumentPositionInfo vinfo = PositionCodec::decode(data);
        map.insert(id, vinfo);
    }

    mdb_cursor_close(cursor);
    return map;
}
