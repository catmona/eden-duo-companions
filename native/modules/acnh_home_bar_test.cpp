// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#include "acnh_home_bar.h"
#include "acnh_ev_new.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace acnh;
using namespace acnh::home_bar;
static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__);                             \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    CHECK(HomeMapDy(0) == 47 && HomeMapDy(1) == -6 && HomeMapDy(2) == -42 && HomeMapDy(3) == -78 &&
          HomeMapDy(7) == -78);
    for (int rows = 0; rows <= 3; ++rows) {
        const double land = kMapMidPx + HomeMapDy(rows) + kLandMidPx;
        const double space = (kRibbonTailBottomPx + BarTopPx(rows)) / 2;
        CHECK(std::abs(land - space) <= 1.0);
    }

    Bar b;
    const uint64_t t0 = 10000, sig = 77;
    Frame f = b.Step(t0, 2, sig);
    CHECK(f.n == 2 && f.on == 1 && f.dy == -42 && f.rows == 2 && f.sink == 0);
    f = b.Step(t0 + 100, 3, sig);
    CHECK(f.n == 3 && f.on == 1 && f.dy == -78 && f.rows == 3);
    f = b.Step(t0 + 200, 2, sig);
    CHECK(f.dy == -42 && b.Taps(t0 + 200));

    const uint64_t tap = t0 + 1000, fade = tap + motion::BarCloseLeadMs;
    CHECK(b.Close(tap));
    CHECK(!b.Close(tap + 10) && !b.Taps(tap + 10));
    f = b.Step(tap + 20, 2, sig);
    CHECK(f.n == 2 && f.on == 1 && f.dy == -42 && f.rows == 2 && f.sink == 0);
    f = b.Step(fade + 10, 2, sig);
    CHECK(f.n == 2 && f.on == 0 && f.rows == 2 && f.sink <= 1 && f.dy > -42 && f.dy <= -25);
    f = b.Step(fade + motion::BarFadeMs / 2, 2, sig);
    CHECK(f.n == 2 && f.on == 0 && f.sink == motion::BarSinkPx / 2 && f.dy > 47);
    f = b.Step(fade + 167, 2, sig);
    CHECK(f.dy == 54);
    f = b.Step(fade + motion::BarFadeMs + 1, 2, sig);
    CHECK(f.n == 0 && f.on == 0 && f.rows == 0 && f.sink == 0);
    f = b.Step(fade + motion::MapLandMs + 1, 2, sig);
    CHECK(f.dy == 47);
    Bar m;
    m.Step(t0, 3, sig);
    m.Close(tap);
    int top = -1000, prev = HomeMapDy(3), dir = 0, turns = 0;
    for (uint64_t t = tap; t < tap + 1000; t += 5) {
        const Frame g = m.Step(t, 3, sig);
        top = std::max(top, g.dy);
        const int d = g.dy > prev ? 1 : g.dy < prev ? -1 : 0;
        turns += d != 0 && dir != 0 && d != dir;
        dir = d ? d : dir;
        prev = g.dy;
        CHECK(g.dy >= HomeMapDy(3) && g.dy <= HomeMapDy(0) + 26);
    }
    CHECK(top >= HomeMapDy(0) + 20 && prev == HomeMapDy(0) && turns == 3);

    f = b.Step(tap + 5000, 2, sig);
    CHECK(b.Closed() && f.n == 0 && f.dy == 47);
    f = b.Step(tap + 5100, 3, sig);
    CHECK(b.Closed() && f.n == 0 && f.dy == 47);
    f = b.Step(tap + 5200, 0, sig);
    CHECK(b.Closed() && f.n == 0 && f.dy == 47);
    f = b.Step(tap + 5300, 3, sig);
    CHECK(b.Closed() && f.n == 0 && f.dy == 47 && !b.Taps(tap + 5300));

    const uint64_t back = tap + 6000, rise = back + motion::BarRiseLeadMs;
    f = b.Step(back, 3, sig + 1);
    CHECK(!b.Closed() && f.n == 3 && f.on == 0 && f.dy == 47 && f.rows == 3 && f.sink == motion::BarSinkPx);
    CHECK(!b.Taps(back));
    f = b.Step(rise - 1, 3, sig + 1);
    CHECK(f.on == 0 && f.sink == motion::BarSinkPx && f.dy < 47 && f.dy > -78);
    f = b.Step(rise + motion::BarFadeMs / 2, 3, sig + 1);
    CHECK(f.on == 1 && f.n == 3 && f.sink == motion::BarSinkPx / 2 && f.dy < -78);
    CHECK(!b.Taps(rise + motion::BarFadeMs / 2 - 1) && b.Taps(rise + motion::BarFadeMs / 2));
    f = b.Step(back + 2000, 3, sig + 1);
    CHECK(f.dy == -78 && f.on == 1 && f.n == 3 && f.sink == 0);

    f = b.Step(back + 3000, 0, sig + 2);
    CHECK(f.n == 0 && f.on == 0 && f.dy == 47 && !b.Closed());
    CHECK(!b.Close(back + 3001));
    f = b.Step(back + 3002, 0, sig + 2);
    CHECK(f.dy == 47 && f.n == 0);
    f = b.Step(back + 3100, 1, sig + 3);
    CHECK(f.n == 1 && f.on == 1 && f.dy == -6);

    CHECK(ev_new::Id(8, "a", false) == ev_new::Id(8, "b", false) && ev_new::Id(8, "a", false) != ev_new::Id(11, "a", false));
    CHECK(ev_new::Id(10, "a", true) != ev_new::Id(10, "a", false) && ev_new::Id(3, "gul", false) == ev_new::Key(3, "gul", false));

    std::printf("%s (%d)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
