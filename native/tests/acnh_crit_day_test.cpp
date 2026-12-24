// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdint>
#include <cstdio>

#include "acnh_crit_sky.h"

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
    const auto sort = [&](int mo, int h, bool last_day) {
        return acnh::critday::Sort(todo, mo, h, std::vector<int>(24, 1), [&](int i) { return acnh::critday::MonthsOn(mo, last_day ? 30 : 15, 30, [&](int m) { return Hours(i, m); }); }, [](int) { return 7; }, Hours);
    };
    using acnh::critday::When;

    {
        const auto s = sort(11, 21, true);
        CHECK(s.now.empty() && s.soon.size() == 3);
        CHECK(s.soon[0].i == 2 && s.soon[0].when == When::Today && s.soon[0].at == 23);
        CHECK(s.soon[1].i == 1 && s.soon[1].when == When::Clock && s.soon[1].at == 28 && s.soon[1].hours == Day);
        CHECK(s.soon[2].i == 0 && s.soon[2].when == When::Month && s.soon[2].month == 1);
        CHECK(s.this_month == 2);
    }
    {
        const auto s = sort(11, 21, false);
        CHECK(s.soon[1].i == 0 && s.soon[1].when == When::Clock && s.soon[1].hours == Day);
        CHECK(s.soon[2].i == 1 && s.soon[2].when == When::Month && s.soon[2].month == 12);
    }
    {
        const auto s = sort(11, 12, true);
        CHECK(s.now == std::vector<int>{0});
        CHECK(s.soon.size() == 2 && s.soon[0].i == 2 && s.soon[1].i == 1 && s.soon[1].at == 28);
    }
    {
        const auto s = sort(12, 21, true);
        CHECK(s.soon.size() == 3 && s.soon[1].i == 0 && s.soon[1].when == When::Clock);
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
