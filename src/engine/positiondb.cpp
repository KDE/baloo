/*
    This file is part of the KDE Baloo project.
    SPDX-FileCopyrightText: 2015 Vishesh Handa <vhanda@kde.org>

    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#include "positiondb.h"
#include "coding.h"
#include "enginedebug.h"
#include "positioncodec.h"
#include "positioninfo.h"
#include "postingiterator.h"
#include "vectorpositioninfoiterator.h"

#include <QtEndian>

using namespace Baloo;

// One entry per term and document: term, a 0 byte, the document id in big-endian.
static QByteArray positionKey(const QByteArray &term, quint64 docId)
{
    QByteArray key;
    key.reserve(term.size() + 1 + sizeof(quint64));
    key.append(term);
    key.append('\0');
    const quint64 be = qToBigEndian(docId);
    key.append(reinterpret_cast<const char *>(&be), sizeof(be));
    return key;
}

static MDB_val toVal(const QByteArray &ba)
{
    return MDB_val{static_cast<size_t>(ba.size()), const_cast<char *>(ba.constData())};
}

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
    int rc = mdb_dbi_open(txn, "positiondb2", MDB_CREATE, &dbi);
    if (rc) {
        qCWarning(ENGINE) << "PositionDB::create" << mdb_strerror(rc);
        return 0;
    }

    return dbi;
}

MDB_dbi PositionDB::open(MDB_txn* txn)
{
    MDB_dbi dbi = 0;
    int rc = mdb_dbi_open(txn, "positiondb2", 0, &dbi);
    if (rc) {
        qCWarning(ENGINE) << "PositionDB::open" << mdb_strerror(rc);
        return 0;
    }

    return dbi;
}

bool PositionDB::upgrade(MDB_txn *txn)
{
    MDB_dbi oldDbi = 0;
    int rc = mdb_dbi_open(txn, "positiondb", 0, &oldDbi);
    if (rc == MDB_NOTFOUND) {
        return true;
    }
    if (rc) {
        qCWarning(ENGINE) << "PositionDB::upgrade" << mdb_strerror(rc);
        return false;
    }

    const MDB_dbi newDbi = create(txn);
    if (!newDbi) {
        return false;
    }

    MDB_cursor *oldCursor = nullptr;
    MDB_cursor *newCursor = nullptr;
    rc = mdb_cursor_open(txn, oldDbi, &oldCursor);
    if (!rc) {
        rc = mdb_cursor_open(txn, newDbi, &newCursor);
    }

    MDB_val key;
    MDB_val val;
    QByteArray temporaryStorage;
    QByteArray data;
    while (!rc && (rc = mdb_cursor_get(oldCursor, &key, &val, MDB_NEXT)) == 0) {
        const QByteArray term = QByteArray::fromRawData(static_cast<const char *>(key.mv_data), key.mv_size);
        const QByteArray list = QByteArray::fromRawData(static_cast<const char *>(val.mv_data), val.mv_size);
        const QVector<PositionInfo> infos = PositionCodec::decode(list);
        for (const PositionInfo &info : infos) {
            if (info.positions.isEmpty()) {
                continue;
            }
            const QByteArray keyData = positionKey(term, info.docId);
            data.clear();
            putDifferentialVarInt32(temporaryStorage, data, info.positions);
            MDB_val newKey = toVal(keyData);
            MDB_val newVal = toVal(data);
            // The old table is sorted by term and each list by document id, so the new keys
            // arrive in order and are appended. A key out of order is inserted the usual way.
            rc = mdb_cursor_put(newCursor, &newKey, &newVal, MDB_APPEND);
            if (rc == MDB_KEYEXIST) {
                rc = mdb_put(txn, newDbi, &newKey, &newVal, 0);
            }
            if (rc) {
                break;
            }
        }
    }

    if (newCursor) {
        mdb_cursor_close(newCursor);
    }
    if (oldCursor) {
        mdb_cursor_close(oldCursor);
    }
    if (rc != MDB_NOTFOUND) {
        qCWarning(ENGINE) << "PositionDB::upgrade" << mdb_strerror(rc);
        return false;
    }

    rc = mdb_drop(txn, oldDbi, 1);
    if (rc) {
        qCWarning(ENGINE) << "PositionDB::upgrade drop" << mdb_strerror(rc);
        return false;
    }
    return true;
}

void PositionDB::put(const QByteArray &term, quint64 docId, const QVector<uint> &positions)
{
    Q_ASSERT(!term.isEmpty());
    Q_ASSERT(!positions.isEmpty());

    const QByteArray keyData = positionKey(term, docId);
    MDB_val key = toVal(keyData);

    QByteArray data;
    QByteArray temporaryStorage;
    putDifferentialVarInt32(temporaryStorage, data, positions);
    MDB_val val = toVal(data);

    int rc = mdb_put(m_txn, m_dbi, &key, &val, 0);
    if (rc) {
        qCWarning(ENGINE) << "PositionDB::put" << mdb_strerror(rc);
    }
}

void PositionDB::put(const QByteArray &term, const QVector<PositionInfo> &list)
{
    for (const PositionInfo &info : list) {
        put(term, info.docId, info.positions);
    }
}

PositionInfo PositionDB::get(const QByteArray &term, quint64 docId)
{
    Q_ASSERT(!term.isEmpty());

    const QByteArray keyData = positionKey(term, docId);
    MDB_val key = toVal(keyData);
    MDB_val val{0, nullptr};
    int rc = mdb_get(m_txn, m_dbi, &key, &val);
    if (rc) {
        if (rc != MDB_NOTFOUND) {
            qCDebug(ENGINE) << "PositionDB::get" << term << docId << mdb_strerror(rc);
        }
        return PositionInfo();
    }

    PositionInfo info(docId);
    const char *data = static_cast<const char *>(val.mv_data);
    if (!getDifferentialVarInt32(data, data + val.mv_size, info.positions)) {
        return PositionInfo();
    }
    return info;
}

QVector<PositionInfo> PositionDB::get(const QByteArray &term)
{
    Q_ASSERT(!term.isEmpty());

    QVector<PositionInfo> vec;

    MDB_cursor *cursor;
    mdb_cursor_open(m_txn, m_dbi, &cursor);

    const QByteArray prefix = term + '\0';
    MDB_val key = toVal(prefix);
    MDB_val val;
    int rc = mdb_cursor_get(cursor, &key, &val, MDB_SET_RANGE);
    while (rc == 0) {
        if (key.mv_size != prefix.size() + sizeof(quint64) || memcmp(key.mv_data, prefix.constData(), prefix.size()) != 0) {
            break;
        }
        quint64 be;
        memcpy(&be, static_cast<const char *>(key.mv_data) + prefix.size(), sizeof(be));
        PositionInfo info(qFromBigEndian(be));
        const char *data = static_cast<const char *>(val.mv_data);
        if (!getDifferentialVarInt32(data, data + val.mv_size, info.positions)) {
            vec.clear();
            break;
        }
        vec << info;
        rc = mdb_cursor_get(cursor, &key, &val, MDB_NEXT);
    }
    if (rc && rc != MDB_NOTFOUND) {
        qCDebug(ENGINE) << "PositionDB::get" << term << mdb_strerror(rc);
    }

    mdb_cursor_close(cursor);
    return vec;
}

void PositionDB::del(const QByteArray &term, quint64 docId)
{
    Q_ASSERT(!term.isEmpty());

    const QByteArray keyData = positionKey(term, docId);
    MDB_val key = toVal(keyData);
    int rc = mdb_del(m_txn, m_dbi, &key, nullptr);
    if (rc != 0 && rc != MDB_NOTFOUND) {
        qCDebug(ENGINE) << "PositionDB::del" << term << docId << mdb_strerror(rc);
    }
}

//
// Query
//

VectorPositionInfoIterator* PositionDB::iter(const QByteArray& term)
{
    QVector<PositionInfo> list = get(term);
    if (list.isEmpty()) {
        return nullptr;
    }
    return new VectorPositionInfoIterator(list);
}

QMap<QByteArray, QVector<PositionInfo>> PositionDB::toTestMap() const
{
    MDB_cursor* cursor;
    mdb_cursor_open(m_txn, m_dbi, &cursor);

    MDB_val key = {0, nullptr};
    MDB_val val;

    QMap<QByteArray, QVector<PositionInfo>> map;
    while (mdb_cursor_get(cursor, &key, &val, MDB_NEXT) == 0) {
        const char *k = static_cast<const char *>(key.mv_data);
        const size_t termSize = key.mv_size - 1 - sizeof(quint64);
        quint64 be;
        memcpy(&be, k + termSize + 1, sizeof(be));
        PositionInfo info(qFromBigEndian(be));
        const char *data = static_cast<const char *>(val.mv_data);
        getDifferentialVarInt32(data, data + val.mv_size, info.positions);
        map[QByteArray(k, termSize)] << info;
    }

    mdb_cursor_close(cursor);
    return map;
}
