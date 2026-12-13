/*
    This file is part of the KDE Baloo project.
    SPDX-FileCopyrightText: 2015 Vishesh Handa <vhanda@kde.org>
    SPDX-FileCopyrightText: 2011 The LevelDB Authors. All rights reserved.

    SPDX-License-Identifier: LGPL-2.1-or-later AND BSD-3-Clause
*/

#ifndef BALOO_STORAGE_LEVELDB_UTIL_CODING_H
#define BALOO_STORAGE_LEVELDB_UTIL_CODING_H

#include <QByteArray>
#include <QVector>

namespace Baloo {

/*
 * This is a stripped down version of various encode/decode functions for
 * 32/64 bit fixed/variable data types. If you need other functions than the
 * ones available here you can take a look in the git baloo history
 */

inline void putFixed64(QByteArray &dst, quint64 value)
{
    dst.append(reinterpret_cast<const char *>(&value), sizeof(value));
}

/*
 * Since this function is normally called inside a loop, the destination buffer
 * should have a sufficient reserved capacity to avoid frequent reallocation.
 */
void putDifferentialVarInt32(QByteArray &dst, const QVector<quint32> &values);
const char *getDifferentialVarInt32(const char *input, const char *limit, QVector<quint32> &values);

void putVarInt32(QByteArray &dst, quint32 value);
const char *getVarInt32(const char *input, const char *limit, quint32 &value);

inline quint64 decodeFixed64(const char* ptr)
{
    // Load the raw bytes
    quint64 result;
    memcpy(&result, ptr, sizeof(result));  // gcc optimizes this to a plain load
    return result;
}

}

#endif
