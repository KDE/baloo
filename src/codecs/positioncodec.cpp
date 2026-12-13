/*
    This file is part of the KDE Baloo Project
    SPDX-FileCopyrightText: 2015 Vishesh Handa <vhanda@kde.org>

    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#include "positioncodec.h"

#include "coding.h"
#include "termpositioninfo.h"

using namespace Baloo;

QByteArray PositionCodec::encode(const PositionDB::DocumentPositionInfo &list)
{
    QByteArray data;
    // Length, average term size, and 10 bytes for positions on average
    data.reserve((8 + 6 + 10) * list.size());

    for (const TermPositionInfo &pos : list) {
        const auto term = pos.term;
        putVarInt32(data, term.size());
        data.append(term);
        putDifferentialVarInt32(data, pos.positions);
    }

    return data;
}

PositionDB::DocumentPositionInfo PositionCodec::decode(QByteArrayView arr)
{
    const char *data = arr.data();
    const char *end = data + arr.size();

    PositionDB::DocumentPositionInfo vec;
    vec.reserve(arr.size() / (sizeof(quint64) + 8));
    while (data < end) {
        quint32 size = 0;
        data = getVarInt32(data, end, size);
        if (!data) {
            return {};
        }
        if (data + size >= end) {
            return {};
        }
        TermPositionInfo info(QByteArray{data, size}, {});
        data += size;

        data = getDifferentialVarInt32(data, end, info.positions);
        if (!data) {
            return {};
        }

        vec.append(info);
    }

    return vec;
}
