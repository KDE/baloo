/*
    This file is part of the KDE Baloo project.
    SPDX-FileCopyrightText: 2015 Vishesh Handa <vhanda@kde.org>

    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#include "positiondb.h"
#include "dbtest.h"
#include "positioncodec.h"
#include "positioninfo.h"
#include "vectorpositioninfoiterator.h"

using namespace Baloo;

class PositionDBTest : public DBTest
{
    Q_OBJECT
private Q_SLOTS:
    void test() {
        PositionDB db(PositionDB::create(m_txn), m_txn);

        QByteArray word("fire");
        PositionInfo pos1;
        pos1.docId = 1;
        pos1.positions = QVector<uint>() << 1 << 5 << 6;

        PositionInfo pos2;
        pos2.docId = 5;
        pos2.positions = QVector<uint>() << 41 << 96 << 116;

        QVector<PositionInfo> list = {pos1, pos2};

        db.put(word, list);
        QVector<PositionInfo> res = db.get(word);
        QCOMPARE(res, list);
    }

    void testIter() {
        PositionDB db(PositionDB::create(m_txn), m_txn);

        QByteArray word("fire");
        PositionInfo pos1;
        pos1.docId = 1;
        pos1.positions = QVector<uint>() << 1 << 5 << 6;

        PositionInfo pos2;
        pos2.docId = 5;
        pos2.positions = QVector<uint>() << 41 << 96 << 116;

        QVector<PositionInfo> list = {pos1, pos2};

        db.put(word, list);

        std::unique_ptr<VectorPositionInfoIterator> it{db.iter(word)};
        QCOMPARE(it->docId(), static_cast<quint64>(0));
        QVERIFY(it->positions().isEmpty());

        QCOMPARE(it->next(), static_cast<quint64>(1));
        QCOMPARE(it->docId(), static_cast<quint64>(1));
        QCOMPARE(it->positions(), pos1.positions);

        QCOMPARE(it->next(), static_cast<quint64>(5));
        QCOMPARE(it->docId(), static_cast<quint64>(5));
        QCOMPARE(it->positions(), pos2.positions);

        QCOMPARE(it->next(), static_cast<quint64>(0));
        QCOMPARE(it->docId(), static_cast<quint64>(0));
        QVERIFY(it->positions().isEmpty());
    }

    void testRemovingADocumentKeepsTheOthers()
    {
        PositionDB db(PositionDB::create(m_txn), m_txn);

        QByteArray word("fire");
        PositionInfo pos1(1, {1, 5, 6});
        PositionInfo pos2(5, {41, 96, 116});
        db.put(word, {pos1, pos2});

        db.del(word, 1);
        QCOMPARE(db.get(word), QVector<PositionInfo>{pos2});
        QCOMPARE(db.get(word, 5), pos2);
        QVERIFY(db.get(word, 1).positions.isEmpty());
    }

    void testUpgradeFromOneListPerTerm()
    {
        MDB_dbi oldDbi;
        QCOMPARE(mdb_dbi_open(m_txn, "positiondb", MDB_CREATE, &oldDbi), 0);

        PositionInfo fire1(1, {1, 5, 6});
        PositionInfo fire5(5, {41, 96, 116});
        PositionInfo firework5(5, {7});
        const QMap<QByteArray, QVector<PositionInfo>> lists = {
            {"fire", {fire1, fire5}},
            {"firework", {firework5}},
        };
        for (auto it = lists.cbegin(); it != lists.cend(); ++it) {
            QByteArray data = PositionCodec::encode(it.value());
            MDB_val key{static_cast<size_t>(it.key().size()), const_cast<char *>(it.key().constData())};
            MDB_val val{static_cast<size_t>(data.size()), data.data()};
            QCOMPARE(mdb_put(m_txn, oldDbi, &key, &val, 0), 0);
        }

        QVERIFY(PositionDB::upgrade(m_txn));

        PositionDB db(PositionDB::open(m_txn), m_txn);
        QCOMPARE(db.toTestMap(), lists);
        QCOMPARE(mdb_dbi_open(m_txn, "positiondb", 0, &oldDbi), MDB_NOTFOUND);
    }

    void testUpgradeWithoutOldTable()
    {
        QVERIFY(PositionDB::upgrade(m_txn));
        MDB_dbi dbi;
        QCOMPARE(mdb_dbi_open(m_txn, "positiondb2", 0, &dbi), MDB_NOTFOUND);
    }
};

QTEST_MAIN(PositionDBTest)

#include "positiondbtest.moc"
