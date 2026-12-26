// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cstdio>

#include "acnh_cover.h"

using acnh::cover::Lifts;
using acnh::cover::Shows;
using namespace acnh::motion;

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

// WHY: Pockets' cover fade (manifest) and the runtime's 60 Hz frame
constexpr int FadeMaxMs = 180, TickMs = 17;

static int FirstLift(int quiet_at, bool entering) {
    for (int t = 0; t <= 2000; t += TickMs)
        if (Lifts(t, false, quiet_at >= 0 && t >= quiet_at, entering))
            return t;
    return -1;
}

/// Pockets' paper (pg.cover.pockets: seen and pg.pics), as the publisher runs it: when it lifts.
static int PocketsLift(int in_at, int tick) {
    bool seen = false, capped = false;
    for (int t = 0; t <= 2000; t += tick) {
        const bool quiet = in_at >= 0 && t >= in_at;
        if (!seen && Lifts(t, false, quiet, true))
            seen = true, capped = !quiet;
        if (seen && Shows(t, capped, false, quiet))
            return t;
    }
    return -1;
}

int main() {
    const int shortest = std::min(PageOpenMs, GrowMs);
    int bad = 0;
    for (int quiet_at = -1; quiet_at <= 600; ++quiet_at) {
        const int at = FirstLift(quiet_at, true);
        if (at < 0 || at + FadeMaxMs + TickMs > shortest) {
            if (bad++ < 4)
                std::printf(
                    "cover lifts at %d ms (pictures in at %d): fade ends in the transition\n", at,
                    quiet_at);
        }
    }
    CHECK(bad == 0);
    CHECK(FirstLift(-1, true) + FadeMaxMs + TickMs <= shortest);
    CHECK(FirstLift(-1, false) >= CoverHoldMs);
    bad = 0;
    for (int tick : {16, 17, 33})
        for (int in_at = -1; in_at <= 1700; ++in_at) {
            const int at = PocketsLift(in_at, tick);
            if (at < 0 || (at > 150 && at < 300)) {
                if (bad++ < 4)
                    std::printf("Pockets' paper lifts at %d ms (pictures in at %d)\n", at, in_at);
            }
        }
    CHECK(bad == 0);
    // pictures asked for ahead: all in at the first frame that could ask for more, or a moment later, they fade in while the page grows; never in its last part
    bad = 0;
    for (int tick : {16, 17, 33})
        for (int in_at = 0; in_at <= 1700; ++in_at) {
            int at = 0;
            while (!Shows(at, false, true, at >= in_at))
                at += tick;
            if (at < CoverQuietMs || (at + FadeMaxMs + TickMs > GrowMs && at < CoverHoldMs) || (in_at <= CoverQuietMs && at > PicsEarlyMs) || (in_at <= PicsEarlyMs - tick && at > PicsEarlyMs))
                ++bad;
        }
    CHECK(bad == 0);
    CHECK(!Shows(CoverQuietMs, true, false, true) && Shows(CoverHoldMs, true, false, true));
    CHECK(Lifts(0, true, false, true));
    CHECK(Lifts(-5, false, false, true));
    CHECK(Lifts(100, false, true, false));
    CHECK(!Lifts(100, false, false, false));
    std::printf(fails ? "%d FAIL\n" : "cover ok\n", fails);
    return fails ? 1 : 0;
}
