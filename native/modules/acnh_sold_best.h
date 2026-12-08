// SPDX-License-Identifier: GPL-3.0-or-later
// The best sale ever at Nook's Cranny (pop12; mocks/p3 pmo-sold: "New record!" and "Best sale ever"): the save keeps no
// such record, so the companion keeps its own in a kept flag (slot 364, after "a save was ever read" 363; keptflags.py
// and Publisher::KeptIn). It only grows; a sale the companion did not see is not in it.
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

} // namespace acnh::sold_best
