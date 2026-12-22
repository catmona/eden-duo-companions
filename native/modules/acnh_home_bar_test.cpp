// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#include "acnh_home_bar.h"
#include "acnh_ev_new.h"
#include "acnh_press.h"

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

// WHY: how far the south beach reaches depends on the island: the longest seen ends 284 px below the middle of the zoom area at kHomePpu (page y 870 at dy 47)
static constexpr double kLandSouthPx = 284.0;

static double FadeAlpha(double t) {
    return 1.0 - motion::EaseInOut(t / motion::BarFadeMs);
}

static double IslandPastPanel(const Frame& f, int rows) {
    return kMapMidPx + f.dy + kLandSouthPx - (BarTopPx(rows) + f.sink);
}

static void CheckCloseAndBack(int rows) {
    constexpr double Faint = 0.15, Mostly = 0.5, TickMs = 1000.0 / 60.0;
    constexpr uint64_t tap = 20000, sig = 5;
    const auto* low = std::min_element(std::begin(motion::PressCurve), std::end(motion::PressCurve),
                                       [](const motion::Key& a, const motion::Key& b) { return a.value < b.value; });
    const uint64_t dip = static_cast<uint64_t>(std::ceil(low->frame * motion::FrameMs));
    Bar b;
    b.Step(tap - 1000, rows, sig);
    CHECK(b.Close(tap));
    uint64_t start = 0, land = 0, rest = 0;
    Frame was[2000];
    for (uint64_t t = 0; t < 1000; ++t) {
        const Frame f = was[t] = b.Step(tap + t, rows, sig);
        if (!start && (f.on == 0 || f.sink != 0))
            start = t;
        if (!land && f.dy != HomeMapDy(rows))
            land = t;
        if (f.dy != HomeMapDy(0))
            rest = t + 1;
        if (IslandPastPanel(f, rows) > 0) {
            const double age = static_cast<double>(t) - motion::BarCloseLeadMs;
            CHECK(FadeAlpha(age) <= Faint);
            CHECK(FadeAlpha(age - TickMs) < Mostly);
        }
    }
    CHECK(start >= dip && start == static_cast<uint64_t>(motion::BarCloseLeadMs));
    CHECK(land > start && rest <= 450);
    const uint64_t frame = static_cast<uint64_t>(motion::FrameMs);
    for (uint64_t t = 0; t + frame <= rest; ++t) {
        const auto alpha = [](uint64_t at) { return FadeAlpha(static_cast<double>(at) - motion::BarCloseLeadMs); };
        bool dips = false, fades = false, moves = false;
        for (uint64_t at = t + 1; at <= t + frame; ++at) {
            dips = dips || std::abs(press::Dip(t) - press::Dip(at)) >= 20;
            fades = fades || alpha(t) - alpha(at) >= 0.05;
            moves = moves || was[t].dy != was[at].dy;
        }
        CHECK(dips || fades || moves);
    }

    const uint64_t back = tap + 5000;
    for (uint64_t t = 0; t < 1000; ++t) {
        const Frame f = b.Step(back + t, rows, sig + 1);
        if (IslandPastPanel(f, rows) > 0)
            CHECK(1.0 - FadeAlpha(static_cast<double>(t)) <= Faint);
    }
}

int main() {
    for (int rows = 1; rows <= 3; ++rows)
        CheckCloseAndBack(rows);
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

    const uint64_t tap = t0 + 1000, fade = tap + motion::BarCloseLeadMs, follow = fade + motion::MapFollowMs;
    CHECK(b.Close(tap));
    CHECK(!b.Close(tap + 10) && !b.Taps(tap + 10));
    f = b.Step(tap + 20, 2, sig);
    CHECK(f.n == 2 && f.on == 1 && f.dy == -42 && f.rows == 2 && f.sink == 0);
    f = b.Step(fade + 10, 2, sig);
    CHECK(f.n == 2 && f.on == 0 && f.rows == 2 && f.sink <= 1 && f.dy == -42);
    f = b.Step(fade + motion::BarFadeMs / 2, 2, sig);
    CHECK(f.n == 2 && f.on == 0 && f.sink == motion::BarSinkPx / 2 && f.dy == -42);
    f = b.Step(follow + 10, 2, sig);
    CHECK(f.n == 2 && f.on == 0 && f.rows == 2 && f.dy >= -31 && f.dy <= -29);
    f = b.Step(follow + 100, 2, sig);
    CHECK(f.on == 0 && f.dy >= 55 && f.dy <= 57);
    f = b.Step(fade + motion::BarFadeMs + 1, 2, sig);
    CHECK(f.n == 0 && f.on == 0 && f.rows == 0 && f.sink == 0);
    f = b.Step(follow + 167, 2, sig);
    CHECK(f.dy == 54);
    f = b.Step(follow + motion::MapLandMs + 1, 2, sig);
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

    const uint64_t back = tap + 6000, rise = back;
    f = b.Step(back, 3, sig + 1);
    CHECK(!b.Closed() && f.n == 3 && f.on == 1 && f.dy == 47 && f.rows == 3 && f.sink == motion::BarSinkPx);
    CHECK(!b.Taps(back));
    f = b.Step(back + 16, 3, sig + 1);
    CHECK(f.on == 1 && f.sink == motion::BarSinkPx && f.dy >= 19 && f.dy <= 21);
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
