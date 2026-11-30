/*
    This file is part of the KDE Baloo Project
    SPDX-FileCopyrightText: 2026 Stefan Brüns <stefan.bruens@rwth-aachen.de>

    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#ifndef BALOO_TERMPOSITONMATCHER_H
#define BALOO_TERMPOSITONMATCHER_H

#include "termpositioninfo.h"

#include <span>
#include <vector>

namespace Baloo
{

inline bool checkPositionMatch(std::span<const TermPositionInfo::PositionList> termPositions)
{
    using ListOffset = decltype(termPositions[0].size());
    if (termPositions.empty()) {
        return false;
    }
    std::vector<ListOffset> offsets(termPositions.size(), 0);

    auto matchStart = termPositions[0].at(offsets[0]);
    while (offsets[0] < termPositions[0].size()) {
        for (size_t i = 0; i < offsets.size(); i++) {
            // Adjust the position. We have a match iff
            // term0 is at pos N, term1 at N+1, term2 at N+2 ...
            auto targetPos = matchStart + i;
            auto currentOff = offsets[i];
            const auto &tp = termPositions[i];
            auto next = std::find_if(tp.begin() + currentOff, tp.end(), [targetPos](auto pos) {
                return pos >= targetPos;
            });
            if (next == tp.end()) {
                return false;
            }
            offsets[i] = std::distance(tp.begin(), next);
            matchStart = (*next) - i;
        }

        if (matchStart == termPositions[0].at(offsets[0])) {
            return true;
        }
        offsets[0]++;
    }

    return false;
}

} // namespace Baloo
#endif // BALOO_TERMPOSITONMATCHER_H
