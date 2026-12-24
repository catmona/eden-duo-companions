// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

#include "acnh_live_hold.h"

namespace acnh::home_island {

constexpr int Of(uint32_t mine, uint32_t land) {
    return mine && land ? mine == land : -1;
}

// WHY: a visited island's save keeps its own residents' houses, at the same player numbers
template <class Snap>
void House(Snap& s, bool own) {
    if (!own)
        s.house_level = -1, s.house_loan = s.house_paid = -1;
}

class Known {
public:
    static constexpr uint64_t GapMs = 500;

    int Step(uint64_t save, uint64_t person, bool read, uint32_t mine, uint32_t land, uint64_t now) {
        const int is = read ? Of(mine, land) : -1;
        // WHY: the game leaves the land id at 0 while it loads another island, so a 0 that was read ends what was known
        if (save != save_at || person != person_at || (read && is < 0))
            last.Reset();
        save_at = save, person_at = person;
        return last.Step(is >= 0, is, now, GapMs) ? last.value : -1;
    }
    void Reset() { *this = {}; }

private:
    hold::Last<int> last;
    uint64_t save_at = 0, person_at = 0;
};

}
