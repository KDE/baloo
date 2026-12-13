/*
    This file is part of the KDE Baloo project.
    SPDX-FileCopyrightText: 2015 Vishesh Handa <vhanda@kde.org>
    SPDX-FileCopyrightText: 2011 The LevelDB Authors. All rights reserved.

    SPDX-License-Identifier: LGPL-2.1-or-later AND BSD-3-Clause
*/

#include "coding.h"

namespace Baloo {

static inline qsizetype putVarint32Internal(char *dst, quint32 v, qsizetype pos)
{
    // Operate on characters as unsigneds
    unsigned char* ptr = reinterpret_cast<unsigned char*>(dst);
    ptr += pos;

    static const int B = 128;
    if (v < (1<<7)) {
        ptr[0] = v;
        return pos + 1;
    } else if (v < (1 << 14)) {
        ptr[0] = v | B;
        ptr[1] = v >> 7;
        return pos + 2;
    } else if (v < (1 << 21)) {
        ptr[0] = v | B;
        ptr[1] = (v >> 7) | B;
        ptr[2] = v >> 14;
        return pos + 3;
    } else if (v < (1 << 28)) {
        ptr[0] = v | B;
        ptr[1] = (v >> 7) | B;
        ptr[2] = (v >> 14) | B;
        ptr[3] = v >> 21;
        return pos + 4;
    } else {
        ptr[0] = v | B;
        ptr[1] = (v >> 7) | B;
        ptr[2] = (v >> 14) | B;
        ptr[3] = (v >> 21) | B;
        ptr[4] = v >> 28;
        return pos + 5;
    }
}

void putVarInt32(QByteArray &dst, quint32 value)
{
    std::array<char, 5> tmp;
    qsizetype pos = putVarint32Internal(tmp.data(), value, 0);
    dst.append(tmp.data(), pos);
}

void putDifferentialVarInt32(QByteArray &dst, const QVector<quint32> &values)
{
    auto oldSize = dst.size();
    dst.resize(oldSize + (values.size() + 1) * 5); // max size, correct size will be held in pos
    std::span<char> out(dst.data(), dst.size());
    auto pos = putVarint32Internal(out.data(), values.size(), oldSize);

    quint32 v = 0;
    for (const quint32 n : std::span<const quint32>(values)) {
        pos = putVarint32Internal(out.data(), n - v, pos);
        v = n;
    }
    dst.resize(pos);
}

static inline const char *getVarint32Ptr(const char *p, const char *limit, quint32 &value)
{
    if (p >= limit) {
        return nullptr;
    }

    quint32 result = *(reinterpret_cast<const unsigned char *>(p));
    p++;
    if ((result & 0x80) == 0) {
        value = result;
        return p;
    }
    result &= 0x7f;

    for (quint32 shift = 7; shift <= 28 && p < limit; shift += 7) {
        quint32 byte = *(reinterpret_cast<const unsigned char *>(p));
        p++;
        if (byte & 0x80) {
            // More bytes are present
            result |= ((byte & 0x7f) << shift);
        } else {
            result |= (byte << shift);
            value = result;
            return p;
        }
    }
    return nullptr;
}

const char *getVarInt32(const char *p, const char *limit, quint32 &value)
{
    return getVarint32Ptr(p, limit, value);
}

const char *getDifferentialVarInt32(const char *p, const char *limit, QVector<quint32> &values)
{
    quint32 size = 0;
    p = getVarint32Ptr(p, limit, size);
    values.resize(size);

    quint32 v = 0;

    for (auto &it : std::span<quint32>(values)) {
        quint32 n = 0;
        p = getVarint32Ptr(p, limit, n);

        if (!p) {
            values.resize(0);
            return nullptr;
        }

        it = (n + v);
        v += n;
    }

    return p;
}

}
