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
    int shadow = -1;                   ///< 0 - 5 tiny to huge, 6 long, 7 with a fin; -1 none
    int weather = -1;                  ///< bit 0 sun, 1 clouds, 2 rain; -1 not known
    std::array<uint16_t, 3> flowers{}; ///< items of the flower colours it needs, 0 = none
    int speed = -1;                    ///< sea creatures: CaptureLevel 1 (fastest) .. 5 (slowest), 0 never moves (ActionType Stop); -1 not known
};

/// kind: 0 insects, 1 fish, 2 sea creatures.
CritterInfo FindCritterInfo(Catalog& cat, int kind, uint16_t item);

/// The weather it comes out in: 7 any, 3 not in rain, 4 only in rain, -1 not known.
int CritterWeather(Catalog& cat, int kind, uint16_t item);

}
