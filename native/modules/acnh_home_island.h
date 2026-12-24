// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

namespace acnh::home_island {

constexpr int Of(uint32_t mine, uint32_t land) {
    return mine && land ? mine == land : -1;
}

// WHY: a visited island's save keeps its own residents' houses, at the same player numbers
template <class Snap>
void House(Snap& s, int home) {
    if (home == 0)
        s.house_level = -1, s.house_loan = s.house_paid = -1;
}

}
