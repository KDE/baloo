/*
    This file is part of the KDE Baloo Project
    SPDX-FileCopyrightText: 2015 Vishesh Handa <vhanda@kde.org>

    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#include "positioncodec.h"

#include "coding.h"
#include "positioninfo.h"
#include "termpositioninfo.h"

using namespace Baloo;

QByteArray PositionCodec::encode(const PositionDB::DocumentPositionInfo &list)
{
    QByteArray data;
    // Length, average term size, and 10 bytes for positions on average
    data.reserve((8 + 6 + 10) * list.size());

    for (const TermPositionInfo &pos : list) {
        const auto term = pos.term;
        putFixed64(data, term.size());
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
        qsizetype size = decodeFixed64(data);
        if (data + sizeof(quint64) + size >= end) {
            return {};
        }
        data += sizeof(quint64);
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

QByteArray PositionCodec::encode(const QVector<PositionInfo>& list)
{
    QByteArray data;
    // DocID and 16 bytes for positions on average
    data.reserve((8 + 16) * list.size());

    for (const PositionInfo& pos : list) {
        putFixed64(data, pos.docId);
        putDifferentialVarInt32(data, pos.positions);
    }

    return data;
}

QVector<PositionInfo> PositionCodec::decode(const QByteArray& arr)
{
    const char *data = arr.data();
    const char *end = data + arr.size();

    QVector<PositionInfo> vec;
    while (data < end) {
        PositionInfo info;

        info.docId = decodeFixed64(data);
        data += sizeof(quint64);
        data = getDifferentialVarInt32(data, end, info.positions);
        if (!data) {
            return QVector<PositionInfo>();
        }

        vec << info;
    }

    return vec;
}
