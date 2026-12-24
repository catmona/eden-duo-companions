// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdint>
#include <cstdio>

#include "acnh_crit_day.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

namespace {
constexpr uint32_t Span(int a, int b) {
    uint32_t m = 0;
    for (int h = a; h < b; ++h)
        m |= 1u << h;
    return m;
}
constexpr uint32_t Day = Span(4, 19);
constexpr uint32_t Night = Span(23, 24) | Span(0, 4);

uint32_t Hours(int i, int mo) {
    if (i == 0)
        return mo <= 11 ? Day : 0;
    if (i == 1)
        return mo >= 12 ? Day : 0;
    return Night;
}
} // namespace

int main() {
    const std::vector<int> todo{0, 1, 2};
    const auto Classify = [](const std::vector<int>& list, int mo, int h, bool last_day, auto hours) {
        return acnh::critday::Classify(list, h, [&](int i) {
            return acnh::critday::MonthsOn(mo, last_day ? 30 : 15, 30, [&](int m) { return hours(i, m); });
        });
    };

    {
        const auto s = Classify(todo, 11, 21, true, Hours);
        CHECK(s.now.empty());
        CHECK(s.later.size() == 1 && s.later[0].first == 2);
        CHECK(s.tomorrow.size() == 1 && s.tomorrow[0].first == 1 && s.tomorrow[0].second.next == Day);
        CHECK(s.this_month == 2);
    }
    {
        const auto s = Classify(todo, 11, 21, false, Hours);
        CHECK(s.tomorrow.size() == 1 && s.tomorrow[0].first == 0 && s.tomorrow[0].second.next == Day);
    }
    {
        const auto s = Classify(todo, 11, 12, true, Hours);
        CHECK(s.now.size() == 1 && s.now[0].first == 0);
        CHECK(s.tomorrow.size() == 1 && s.tomorrow[0].first == 1);
    }
    {
        const auto s = Classify(todo, 12, 21, true, Hours);
        CHECK(s.tomorrow.size() == 1 && s.tomorrow[0].first == 0);
    }
    {
        const auto months = [](int mo, int d, int days) { return acnh::critday::MonthsOn(mo, d, days, [](int m) { return static_cast<uint32_t>(m); }); };
        CHECK(months(6, 28, 30) == acnh::critday::Months(6, 6, 6));
        CHECK(months(6, 29, 30) == acnh::critday::Months(6, 6, 7));
        CHECK(months(6, 30, 30) == acnh::critday::Months(6, 7, 7));
        CHECK(months(12, 31, 31) == acnh::critday::Months(12, 1, 1));
        CHECK(months(1, 1, 31) == acnh::critday::Months(1, 1, 1));
        CHECK(months(2, 28, 29) == acnh::critday::Months(2, 2, 3));
    }
    std::printf(fails ? "crit_day: %d FAIL\n" : "crit_day: ok\n", fails);
    return fails ? 1 : 0;
}
