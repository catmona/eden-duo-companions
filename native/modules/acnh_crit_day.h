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
    constexpr Months() = default;
    constexpr Months(uint32_t same) : is(same), next(same), after(same) {}
    constexpr Months(uint32_t i, uint32_t n, uint32_t a) : is(i), next(n), after(a) {}
    constexpr bool operator==(const Months&) const = default;

    constexpr uint32_t On(int x) const {
        return x < 24 ? is : x < 48 ? next : after;
    }
    constexpr bool Out(int x) const {
        return (On(x) >> (x % 24)) & 1;
    }
};

template <class Hours>
Months MonthsOn(int mo, int d, int days, Hours hours) {
    const int then = mo % 12 + 1;
    return {hours(mo), hours(d >= days ? then : mo), hours(d + 1 >= days ? then : mo)};
}

struct Split {
    std::vector<std::pair<int, Months>> now, later, tomorrow;
    std::vector<int> absent, order;
    int this_month = 0;
};

struct Coming {
    int month = 0;
    bool first = false, again = false;
    std::vector<int> who;
};
template <class Hours>
Coming NextMonth(const std::vector<int>& absent, int mo, Hours hours) {
    Coming o;
    for (int d = 1; d <= 12 && o.who.empty(); ++d) {
        o.month = (mo - 1 + d) % 12 + 1;
        for (const int i : absent)
            if (hours(i, o.month))
                o.who.push_back(i);
    }
    for (const int i : o.who) {
        bool seen = false;
        for (int m = 1; m <= mo; ++m)
            seen |= hours(i, m) != 0;
        (seen ? o.again : o.first) = true;
    }
    return o;
}

template <class Hours>
Split Classify(const std::vector<int>& todo, int h, Hours hours) {
    Split out;
    out.order = todo;
    for (const int i : todo) {
        const Months m = hours(i);
        const uint32_t today = m.is & 0xffffff;
        out.this_month += today != 0;
        if ((today >> h) & 1)
            out.now.push_back({i, m});
        else if (today >> (h + 1))
            out.later.push_back({i, m});
        else if (m.next)
            out.tomorrow.push_back({i, m});
        else
            out.absent.push_back(i);
    }
    return out;
}

} // namespace acnh::critday
