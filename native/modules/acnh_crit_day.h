// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace acnh::critday {

// WHY: the game picks creatures by the clock's own month, so a new month's come at midnight, not at the game day's 5 AM
struct Months {
    uint32_t is = 0, next = 0, after = 0;
    // WHY: InsectAppearParam gives the wasp, the ant and the fly no hour in any month: a shaken tree, old turnips or trash bring them, on any day at any hour
    bool any = false;
    constexpr Months() = default;
    constexpr Months(uint32_t same) : is(same), next(same), after(same) {}
    constexpr Months(uint32_t i, uint32_t n, uint32_t a) : is(i), next(n), after(a) {}
    constexpr bool operator==(const Months&) const = default;

    constexpr uint32_t On(int x) const {
        return x < 24 ? is : x < 48 ? next : after;
    }
    constexpr bool Out(int x) const {
        return any || ((On(x) >> (x % 24)) & 1);
    }
};

template <class Hours>
Months MonthsOn(int mo, int d, int days, Hours hours) {
    const int then = mo % 12 + 1;
    Months m{hours(mo), hours(d >= days ? then : mo), hours(d + 1 >= days ? then : mo)};
    m.any = true;
    for (int x = 1; x <= 12 && m.any; ++x)
        m.any = !hours(x);
    return m;
}

template <class Hours, class Days>
int LastOut(int mo, int d, Hours hours, Days days) {
    if (hours(mo))
        return 0;
    int ago = d;
    for (int back = 1; back < 12; ++back) {
        const int m = (mo - 1 - back + 12) % 12 + 1;
        if (hours(m))
            return ago;
        ago += days(m);
    }
    return -1;
}

enum class Been { Unknown, No, Yes };
constexpr Been HasBeen(int ago, int64_t player_days) {
    return player_days < 0 ? Been::Unknown : ago >= 0 && ago <= player_days ? Been::Yes : Been::No;
}

} // namespace acnh::critday
