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

// WHY: how far the south beach reaches depends on the island: one measured on a device ends 284 px below the middle of the zoom area at kHomePpu (page y 870 at dy 47); no island's map goes past the zoom area's own edge
static constexpr double kLandSouthPx = 284.0, kZoomSouthPx = kZoomH / 2 * kHomePpu;

static double FadeAlpha(double t) {
    return 1.0 - motion::EaseInOut(t / motion::BarFadeMs);
}

static double IslandPastPanel(const Frame& f, int rows, double south = kLandSouthPx) {
    return kMapMidPx + f.dy + south - (BarTopPx(rows) + f.sink);
}

// WHY: the runtime's own group fade (mod_pages.cpp UpdateGroupAnims): a position that runs linearly from where it is when the gate flips
struct RuntimeFade {
    bool open = true;
    double pos = 1.0, from = 1.0, start = -1e9;
    double Alpha(double now, bool on) {
        Run(now);
        if (on != open) {
            open = on;
            from = pos;
            start = now;
        }
        return motion::EaseInOut(pos);
    }
    void Run(double now) {
        const double to = open ? 1.0 : 0.0, span = std::abs(to - from) * motion::BarFadeMs;
        pos = now - start >= span ? to : from + (to - from) * (now - start) / span;
    }
};

static void CheckInterrupted(int rows) {
    constexpr uint64_t t0 = 50000;
    constexpr double AnyIsland = 0.30;
    for (uint64_t gap = motion::BarFadeMs / 2; gap <= static_cast<uint64_t>(motion::MapLandMs); ++gap) {
        Bar b, alone;
        for (Bar* x : {&b, &alone}) {
            x->Step(t0 - 2000, rows, 1);
            CHECK(x->Close(t0 - 1500));
            x->Step(t0 - 1000, rows, 1);
            x->Step(t0 - 1, rows, 1);
        }
        RuntimeFade fade;
        fade.open = false;
        fade.pos = fade.from = 0.0;
        const uint64_t tap = t0 + gap, leave = tap + motion::BarCloseLeadMs + motion::MapFollowMs;
        Frame was = b.Step(t0, rows, 2);
        fade.Alpha(static_cast<double>(t0), was.on != 0);
        alone.Step(t0, rows, 2);
        for (uint64_t t = t0 + 1; t < t0 + 1000; ++t) {
            if (t == tap)
                CHECK(b.Close(t));
            const Frame f = b.Step(t, rows, 2), g = alone.Step(t, rows, 2);
            CHECK(t > leave || f.dy == g.dy);
            CHECK(t >= tap || (f.sink == g.sink && f.on == 1));
            CHECK(std::abs(f.dy - was.dy) <= 3);
            CHECK(f.n == 0 || std::abs(f.sink - was.sink) <= 1);
            const double alpha = fade.Alpha(static_cast<double>(t), f.on != 0);
            CHECK(f.n == 0 || std::abs(f.sink - motion::BarSinkPx * (1.0 - alpha)) <= 0.51);
            if (IslandPastPanel(f, rows, kZoomSouthPx) > 0)
                CHECK(alpha <= AnyIsland);
            was = f;
        }
        CHECK(was.n == 0 && was.dy == HomeMapDy(0));
    }
    for (uint64_t gap = 1; gap < 500; ++gap) {
        Bar b;
        b.Step(t0 - 1000, rows, 1);
        CHECK(b.Close(t0));
        RuntimeFade fade;
        Frame was = b.Step(t0, rows, 1);
        for (uint64_t t = t0 + 1; t < t0 + 1200; ++t) {
            const Frame f = b.Step(t, rows, t < t0 + gap ? 1 : 2);
            const double alpha = fade.Alpha(static_cast<double>(t), f.on != 0);
            CHECK(std::abs(f.dy - was.dy) <= 3);
            CHECK(f.n == 0 || was.n == 0 || std::abs(f.sink - was.sink) <= 1);
            CHECK(f.n == 0 || std::abs(f.sink - motion::BarSinkPx * (1.0 - alpha)) <= 0.51);
            was = f;
        }
        CHECK(!b.Closed() && was.n == rows && was.on == 1 && was.sink == 0 && was.dy == HomeMapDy(rows));
        CHECK(b.Taps(t0 + 1200));
    }
}

static void CheckCloseAndBack(int rows) {
    constexpr double Faint = 0.15, AnyIsland = 0.30, Mostly = 0.5, TickMs = 1000.0 / 60.0;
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
        if (IslandPastPanel(f, rows, kZoomSouthPx) > 0) {
            const double age = static_cast<double>(t) - motion::BarCloseLeadMs;
            CHECK(FadeAlpha(age) <= AnyIsland);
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
            dips = dips || std::abs(press::Dip(t, "ev_bar_close") - press::Dip(at, "ev_bar_close")) >= 20;
            fades = fades || alpha(t) - alpha(at) >= 0.05;
            moves = moves || was[t].dy != was[at].dy;
        }
        CHECK(dips || fades || moves);
    }
    for (uint64_t t = 0; t < 100; ++t)
        CHECK(press::Dip(t, "ev_bar_close") <= 950 && FadeAlpha(static_cast<double>(t) - motion::BarCloseLeadMs) >= 0.95);

    const uint64_t back = tap + 5000;
    for (uint64_t t = 0; t < 1000; ++t) {
        const Frame f = b.Step(back + t, rows, sig + 1);
        if (IslandPastPanel(f, rows) > 0)
            CHECK(1.0 - FadeAlpha(static_cast<double>(t)) <= Faint);
        if (IslandPastPanel(f, rows, kZoomSouthPx) > 0)
            CHECK(1.0 - FadeAlpha(static_cast<double>(t)) <= Faint);
    }
}

int main() {
    for (int rows = 1; rows <= 3; ++rows) {
        CheckCloseAndBack(rows);
        CheckInterrupted(rows);
    }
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
