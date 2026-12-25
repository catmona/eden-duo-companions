// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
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

struct Card {
    static constexpr int Rows = 11;
    int at = -1, asked = -1;
    bool listed = false;
    int rows[Rows] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};

    void Open(int row) {
        const bool some = row >= 0 && row < Rows;
        at = some && listed ? rows[row] : -1;
        asked = some && !listed ? row : -1;
    }
    void NewList() {
        *this = {};
    }
    void Listed() {
        listed = true;
        if (asked >= 0)
            at = rows[asked];
        asked = -1;
    }

    void Step(const std::vector<int>& todo) {
        if (at >= 0 && std::find(todo.begin(), todo.end(), at) == todo.end())
            at = -1;
    }
};

constexpr double DotAt(int h, int i) {
    return 4 + (h - 8) / 4.0 * (1.5 + 1.5 * i);
}

constexpr unsigned UnderNow(double x, double wide, int h) {
    unsigned bits = 0;
    for (int i = 0; i < 3; ++i) {
        const double l = x - DotAt(h, i), r = wide - x - DotAt(h, i);
        bits |= (l > -5 && l < 5 ? 1u : 0u) << i | (r > -5 && r < 5 ? 1u : 0u) << (3 + i);
    }
    return bits;
}

} // namespace acnh::critday
