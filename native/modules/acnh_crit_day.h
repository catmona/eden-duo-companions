// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace acnh::critday {

// WHY: the game day turns at 5 AM, so hours 0-4 of the 1st keep the old month's creatures
constexpr uint32_t OverFirst(uint32_t old_month, uint32_t new_month) {
    return (old_month & 0x1fu) | (new_month & ~0x1fu);
}

/// A critter's hours (bit h) on three game days: the one that began yesterday at 5 AM, today's and
/// tomorrow's. Times are hours counted from today's midnight: 24 is the next midnight, 29 the next 5 AM.
struct Months {
    uint32_t was = 0, is = 0, next = 0;
    constexpr Months() = default;
    constexpr Months(uint32_t same) : was(same), is(same), next(same) {}
    constexpr Months(uint32_t w, uint32_t i, uint32_t n) : was(w), is(i), next(n) {}
    constexpr bool operator==(const Months&) const = default;

    constexpr uint32_t On(int x) const {
        return x < 5 ? was : x < 29 ? is : next;
    }
    constexpr bool Out(int x) const {
        return (On(x) >> (x % 24)) & 1;
    }
    /// The hours of today's date for a clock at h
    constexpr uint32_t Today(int h) const {
        return h < 5 ? OverFirst(was, is) : is;
    }
};

/// hours(mo) on day d of a month of `days` days
template <class Hours>
Months MonthsOn(int mo, int d, int days, Hours hours) {
    return {hours(d == 1 ? (mo + 10) % 12 + 1 : mo), hours(mo), hours(d >= days ? mo % 12 + 1 : mo)};
}

/// Critters still to catch: out now, out later today, or first out tomorrow
struct Split {
    std::vector<std::pair<int, Months>> now, later, tomorrow;
    int this_month = 0;
};

template <class Hours>
Split Classify(const std::vector<int>& todo, int h, Hours hours) {
    Split out;
    for (const int i : todo) {
        const Months m = hours(i);
        const uint32_t today = m.Today(h) & 0xffffff;
        out.this_month += today != 0;
        if ((today >> h) & 1)
            out.now.push_back({i, m});
        else if (today >> (h + 1))
            out.later.push_back({i, m});
        else if (OverFirst(m.is, m.next))
            out.tomorrow.push_back({i, m});
    }
    return out;
}

} // namespace acnh::critday
