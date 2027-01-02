/*
    SPDX-FileCopyrightText: 2015 Vishesh Handa <vhanda@kde.org>

    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#include "doctermscodec.h"

using namespace Baloo;

QByteArray DocTermsCodec::encode(const QVector<QByteArray>& terms)
{
    Q_ASSERT(!terms.isEmpty());

    QByteArray full;
    // Assume average term size of 7 after compression, plus marker byte
    full.reserve(10 + (7 + 1) * terms.size());
    full.append(terms.first());
    full.append('\0');

    for (int i = 1; i < terms.size(); i++) {
        QByteArrayView term = terms[i];
        const QByteArray prevTerm = terms[i-1];

        if (term.startsWith(prevTerm)) {
            full.append(term.mid(prevTerm.size()));
            full.append(static_cast<char>(1));
        } else {
            full.append(term);
            full.append('\0');
        }
    }

    return full;
}

QVector<QByteArray> DocTermsCodec::decode(const QByteArray& full)
{
    Q_ASSERT(full.size());

    QVector<QByteArray> list;
    list.reserve(full.size() / 4);

    int prevWordBoundary = 0;
    for (int i = 0; i < full.size(); i++) {
        if (full[i] == 1) {
            if (list.isEmpty()) {
                // corrupted entry - no way to recover
                return list;
            }

            QByteArrayView arr(full.constData() + prevWordBoundary, i - prevWordBoundary);

            list.emplace_back(list.last() + arr);
            prevWordBoundary = i + 1;
            continue;
        }

        if (full[i] == '\0') {
            QByteArrayView arr(full.constData() + prevWordBoundary, i - prevWordBoundary);

            list.emplace_back(arr);
            prevWordBoundary = i + 1;
            continue;
        }
    }

    return list;
}
