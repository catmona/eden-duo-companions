// SPDX-License-Identifier: GPL-3.0-or-later
// WHY: the save keeps no best-sale record, so the companion keeps its own in kept flag slot 364 (keptflags.py, Publisher::KeptIn)
#pragma once

#include <algorithm>
#include <cstdint>

namespace acnh::sold_best {

constexpr int Slot = 364; ///< kept-flag slot (the last one)

struct Best {
    bool loaded = false; ///< the kept value came in
    int64_t stored = 0;  ///< the kept value
    int64_t now = 0;     ///< the best sale seen in this run

    /// The kept flag came in; returns the next slot, 0 = it was the last.
    int Load(int64_t v) {
        stored = std::max<int64_t>(v, 0);
        loaded = true;
        return 0;
    }
    void Sale(int64_t total) { now = std::max(now, total); }
    /// The best sale ever, kept and now; 0 while the kept value is not in (nothing is said then)
    int64_t Ever() const { return loaded ? std::max(stored, now) : 0; }
};

}
