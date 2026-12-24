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
    using acnh::critday::Classify;
    const std::vector<int> todo{0, 1, 2};

    {
        const auto s = Classify(todo, 11, 21, true, Hours);
        CHECK(s.now.empty());
        CHECK(s.later.size() == 1 && s.later[0].first == 2);
        CHECK(s.tomorrow.size() == 1 && s.tomorrow[0].first == 1 && s.tomorrow[0].second == Day);
        CHECK(s.this_month == 2);
    }
    {
        const auto s = Classify(todo, 11, 21, false, Hours);
        CHECK(s.tomorrow.size() == 1 && s.tomorrow[0].first == 0 && s.tomorrow[0].second == Day);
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
        acnh::critday::Card c;
        const std::vector<int> want{4, 7, 9};
        c.Open(1);
        CHECK(c.at == -1);
        c.rows[0] = 4, c.rows[1] = 7, c.rows[2] = 9;
        c.Listed();
        CHECK(c.at == 7);
        c.NewList();
        c.Open(0);
        CHECK(c.at == -1);
        c.rows[0] = 4, c.rows[1] = 7, c.rows[2] = 9;
        c.Listed();
        CHECK(c.at == 4);
        c.Open(1);
        CHECK(c.at == 7);
        c.rows[0] = 7, c.rows[1] = 9, c.rows[2] = -1;
        c.Step(want);
        CHECK(c.at == 7);
        c.rows[0] = 9, c.rows[1] = -1;
        c.Step(want);
        CHECK(c.at == 7);
        c.Step({4, 9});
        CHECK(c.at == -1);
        c.Open(1);
        CHECK(c.at == -1);
        c.Open(-1);
        CHECK(c.at == -1);
        c.Open(acnh::critday::Card::Rows);
        CHECK(c.at == -1);
    }
    {
        using acnh::critday::UnderNow;
        CHECK(UnderNow(12, 360, 24) == 0b000011);
        CHECK(UnderNow(16, 360, 24) == 0b000010);
        CHECK(UnderNow(22, 360, 24) == 0b000100);
        CHECK(UnderNow(27, 360, 24) == 0 && UnderNow(180, 360, 24) == 0);
        CHECK(UnderNow(348, 360, 24) == 0b011000);
        for (int x = 12; x <= 348; ++x) {
            const unsigned u = UnderNow(x, 360, 24);
            CHECK((u & 7) != 7 && (u >> 3) != 7);
        }
    }
    std::printf(fails ? "crit_day: %d FAIL\n" : "crit_day: ok\n", fails);
    return fails ? 1 : 0;
}
