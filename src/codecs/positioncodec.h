/*
    This file is part of the KDE Baloo Project
    SPDX-FileCopyrightText: 2015 Vishesh Handa <vhanda@kde.org>

    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#ifndef BALOO_POSITIONCODEC_H
#define BALOO_POSITIONCODEC_H

#include <QByteArray>

#include "positiondb.h"

namespace Baloo {

class PositionCodec
{
public:
    static QByteArray encode(const PositionDB::DocumentPositionInfo &list);
    static PositionDB::DocumentPositionInfo decode(QByteArrayView arr);
};
}

#endif // BALOO_POSITIONCODEC_H
