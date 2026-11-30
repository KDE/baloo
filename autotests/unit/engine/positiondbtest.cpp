/*
    This file is part of the KDE Baloo project.
    SPDX-FileCopyrightText: 2015 Vishesh Handa <vhanda@kde.org>

    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#include "positiondb.h"
#include "dbtest.h"
#include "termpositioninfo.h"

using namespace Baloo;

class PositionDBTest : public DBTest
{
    Q_OBJECT
private Q_SLOTS:
    void test() {
        PositionDB db(PositionDB::create(m_txn), m_txn);

        TermPositionInfo pos1{"fire", {1, 5, 6}};

        TermPositionInfo pos2{"water", {41, 96, 16}};

        PositionDB::DocumentPositionInfo list0 = {pos1, pos2};
        PositionDB::DocumentPositionInfo list1 = {{"Xa", {1, 2}}};

        db.put(1, 0, list0);
        QCOMPARE(db.get(1, 0), list0);

        QCOMPARE(db.get(1), list0);

        db.put(1, 1, list1);
        QCOMPARE(db.get(1, 1), list1);

        QCOMPARE(db.get(1), list0 + list1);
    }

    void testDelete()
    {
        PositionDB db(PositionDB::create(m_txn), m_txn);

        PositionDB::DocumentPositionInfo list0 = {{"a", {1, 2}}};
        PositionDB::DocumentPositionInfo list1 = {{"Xa", {1, 2}}};

        {
            db.put(1, 0, list0);
            db.put(1, 1, list1);

            QCOMPARE(db.get(1), list0 + list1);
        }

        {
            db.del(1);
            QVERIFY(db.get(1, 0).empty());
            QVERIFY(db.get(1, 1).empty());
            QVERIFY(db.get(1).empty());
        }

        {
            db.put(1, 0, list0);
            db.del(1, 1);
            QCOMPARE(db.get(1), list0);

            db.put(1, 1, list1);
            QCOMPARE(db.get(1), list0 + list1);

            db.del(1, 0);
            QCOMPARE(db.get(1, 1), list1);
            QCOMPARE(db.get(1), list1);

            db.del(1);
            QVERIFY(db.get(1).empty());
        }
    }
};

QTEST_MAIN(PositionDBTest)

#include "positiondbtest.moc"
