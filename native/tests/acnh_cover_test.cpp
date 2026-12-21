// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cstdio>

#include "acnh_cover.h"

using acnh::cover::Lifts;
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
    CHECK(Lifts(0, true, false, true));
    CHECK(Lifts(-5, false, false, true));
    CHECK(Lifts(100, false, true, false));
    CHECK(!Lifts(100, false, false, false));
    std::printf(fails ? "%d FAIL\n" : "cover ok\n", fails);
    return fails ? 1 : 0;
}
