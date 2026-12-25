// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstdint>

namespace acnh {

class Catalog;

/// What a Critterpedia entry needs before it can be caught. From the game's status tables; a table
/// or a column that is not there leaves its field empty.
struct CritterInfo {
    const char* place[2] = {"", ""};   ///< English, German
    const char* near[2] = {"", ""};    ///< the same in a word or two
    int shadow = -1;                   ///< 0 - 5 tiny to huge, 6 long, 7 with a fin; -1 none
    int weather = -1;
    std::array<uint16_t, 3> flowers{}; ///< items of the flower colours it needs, 0 = none
    int speed = -1;                    ///< sea creatures: CaptureLevel 1 (fastest) .. 5 (slowest), 0 never moves (ActionType Stop); -1 not known
};

/// kind: 0 insects, 1 fish, 2 sea creatures.
CritterInfo FindCritterInfo(Catalog& cat, int kind, uint16_t item);

int CritterWeather(Catalog& cat, int kind, uint16_t item);

}
