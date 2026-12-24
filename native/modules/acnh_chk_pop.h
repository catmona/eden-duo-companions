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

// WHY: the manifest's longest curve on a check stamp is n.o<i> = n.a<i> < 700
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

// WHY: the runtime keeps one number per flag, so the places the day's reports filled stand in it as 16 bits under their game day and the island id's low 10 bits (0: not read)
struct Kept {
    static constexpr int Slot = 365, Bits = 16, LandBits = 10;
    int64_t day = 0;
    int64_t of = 0;
    int64_t bits = 0;

    static constexpr int64_t Low(int n) { return (int64_t{1} << n) - 1; }
    int64_t Save() const { return bits ? (day << LandBits | of) << Bits | bits : 0; }
    void Load(int64_t kept) {
        const int64_t in = kept >> Bits & Low(LandBits), on = kept >> (Bits + LandBits);
        if (kept <= 0 || on <= 0 || (day && day != on) || (of && in && of != in))
            return;
        day = on;
        of = of ? of : in;
        bits |= kept & Low(Bits);
    }
    std::vector<bool> Fill(int64_t today, uint32_t island, int first, const std::vector<bool>& hand, bool known, int done) {
        if (!known || today <= 0)
            return std::vector<bool>(hand.size(), false);
        const int64_t in = island & Low(LandBits);
        if (day != today || (of && in && of != in))
            day = today, of = 0, bits = 0;
        of = of ? of : in;
        std::vector<bool> held;
        for (size_t i = 0; i < hand.size(); ++i)
            held.push_back(bits >> (static_cast<size_t>(first) + i) & 1);
        const std::vector<bool> on = Places(held, hand, done);
        for (size_t i = 0; i < on.size(); ++i) {
            const int64_t bit = int64_t{1} << (static_cast<size_t>(first) + i);
            bits = on[i] ? bits | bit : bits & ~bit;
        }
        return on;
    }
};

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
