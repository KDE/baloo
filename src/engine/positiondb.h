/*
    This file is part of the KDE Baloo project.
    SPDX-FileCopyrightText: 2015 Vishesh Handa <vhanda@kde.org>

    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#ifndef BALOO_POSITIONDB_H
#define BALOO_POSITIONDB_H

#include "engine_export.h"

#include <QList>
#include <QMap>
#include <lmdb.h>

namespace Baloo {

class TermPositionInfo;

class BALOO_ENGINE_EXPORT PositionDB
{
public:
    using DocumentPositionInfo = QList<TermPositionInfo>;

    explicit PositionDB(MDB_dbi dbi, MDB_txn* txn);
    ~PositionDB();

    static MDB_dbi create(MDB_txn* txn);
    static MDB_dbi open(MDB_txn* txn);

    void put(quint64 docId, uint8_t part, const DocumentPositionInfo &list);
    DocumentPositionInfo get(quint64 docId) const;
    DocumentPositionInfo get(quint64 docId, uint8_t part) const;
    void del(quint64 docId);
    void del(quint64 docId, uint8_t part);

    QMap<quint64, DocumentPositionInfo> toTestMap() const;

private:
    MDB_txn* m_txn;
    MDB_dbi m_dbi;
};

}

#endif // BALOO_POSITIONDB_H
