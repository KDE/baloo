/*
    This file is part of the KDE Baloo project.
    SPDX-FileCopyrightText: 2026 Stefan Brüns <stefan.bruens@rwth-aachen.de>

    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#ifndef BALOO_TERMPOSITIONINFO_H
#define BALOO_TERMPOSITIONINFO_H

#include <QDebug>
#include <QList>

namespace Baloo
{

class TermPositionInfo
{
public:
    using PositionList = QList<uint>;

    QByteArray term;
    PositionList positions;

    TermPositionInfo(const QByteArray &_term, const PositionList &positionList)
        : term(_term)
        , positions(positionList)
    {
    }

    bool operator==(const TermPositionInfo &rhs) const
    {
        return term == rhs.term;
    }
};

inline QDebug operator<<(QDebug dbg, const TermPositionInfo &pos)
{
    QDebugStateSaver saver(dbg);
    dbg.nospace() << Qt::hex << "(" << pos.term << ": " //
                  << Qt::dec << pos.positions << ")";
    return dbg;
}

}

Q_DECLARE_TYPEINFO(Baloo::TermPositionInfo, Q_RELOCATABLE_TYPE);

#endif // BALOO_TERMPOSITIONINFO_H
