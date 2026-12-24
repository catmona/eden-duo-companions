// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace acnh::chk_pop {

inline constexpr int64_t None = -1000000000;
inline constexpr uint64_t OpenMs = 3000;
inline constexpr uint64_t Wrap = 100000000;

// WHY: the manifest's longest curve on a check stamp is n.o<i> = n.a<i> < 700 (patch_v5restore11.py)
inline constexpr uint64_t PopMs = 700;

// WHY: chk.ms wraps at 1e8, so a stamp is published as chk.ms minus its age
inline int64_t Stamp(uint64_t at, uint64_t now, uint64_t dur, int64_t none) {
    return now - at < dur ? static_cast<int64_t>(now % Wrap) - static_cast<int64_t>(now - at) : none;
}

// WHY: a stamp is chk.ms minus its age, so a running pop republishes when chk.ms wraps
inline uint64_t Key(bool live, uint64_t now) {
    return live ? 1 + 2 * (now / Wrap) : 0;
}

// WHY: the manifest keeps a tick by hand as the game day times 1e8 plus the milliseconds (chk.stamp), and chk.on.<row> reads it with this rule
inline bool Ticked(int64_t kept, int64_t today) {
    return today > 0 && kept / static_cast<int64_t>(Wrap) == today;
}

/// Which places of a row show what the game reports: the ones it held, then the ones ticked by hand, then the empty ones from the left.
inline std::vector<bool> Places(const std::vector<bool>& held, const std::vector<bool>& hand, int done) {
    std::vector<bool> on(hand.size(), false);
    int left = std::max(done, 0);
    const auto fill = [&](const auto& takes) {
        for (size_t i = 0; i < on.size() && left > 0; ++i)
            if (!on[i] && takes(i))
                on[i] = true, --left;
    };
    fill([&](size_t i) { return i < held.size() && held[i]; });
    fill([&](size_t i) { return hand[i]; });
    fill([](size_t) { return true; });
    return on;
}

struct Auto {
    bool on = false;
    bool pop = false;
    uint64_t at = 0;
    uint64_t off_at = 0;

    bool Live(uint64_t now) const { return pop && now - at < PopMs; }

    int64_t Step(bool now_on, uint64_t now) {
        if (now_on && !on) {
            pop = now - off_at >= OpenMs;
            at = now;
        } else if (!now_on) {
            if (on)
                off_at = now;
            pop = false;
        }
        on = now_on;
        return Live(now) ? Stamp(at, now, PopMs, None) : None;
    }
};

struct Once {
    uint64_t dur = 0;
    bool on = false;
    uint64_t at = 0;

    void Start(bool go, uint64_t now) {
        on = go;
        at = now;
    }
    bool Live(uint64_t now) const { return on && now - at < dur; }
    int64_t Ms(uint64_t now) const { return Live(now) ? Stamp(at, now, dur, None) : None; }
    uint64_t Key(uint64_t now) const { return chk_pop::Key(Live(now), now); }
};

} // namespace acnh::chk_pop
