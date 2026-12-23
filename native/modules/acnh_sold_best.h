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

/// The player's money in the shop, wallet and Bell bags together: a full wallet pays the rest out in bags, and a
/// bag put in the wallet is no sale. A change counts once it has stood still, so a bag on its way is not read twice.
struct Till {
    static constexpr uint64_t SettleMs = 500;
    int64_t base = -1, last = -1;
    uint64_t since = 0;

    void Open(int64_t money, uint64_t now) {
        base = last = money;
        since = now;
    }
    /// What came in since the last settled amount, 0 = nothing, or not settled yet.
    int64_t Step(int64_t money, uint64_t now) {
        if (money != last) {
            last = money;
            since = now;
        }
        if (money == base || now - since < SettleMs)
            return 0;
        const int64_t in = money - base;
        base = money;
        return std::max<int64_t>(in, 0);
    }
    bool Moving() const { return last != base; }
};

}
