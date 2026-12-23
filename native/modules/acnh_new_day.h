// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace acnh::new_day {

/// "Good morning!": it opens when the island's day goes forward (5 AM) and is over at noon.
struct Morning {
    int64_t day = -1;
    int visit = 0;
    bool on = false;

    void Step(int64_t today, int hour) {
        if (day >= 0 && today != day) {
            on = today > day;
            visit += on;
        }
        day = today;
        if (hour < 5 || hour >= 12)
            on = false;
    }
};

} // namespace acnh::new_day
