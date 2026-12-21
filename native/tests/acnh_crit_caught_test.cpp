// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>

#include "acnh_crit_caught.h"

using acnh::chk_pop::Stamp;
using acnh::chk_pop::Wrap;
using acnh::crit_caught::Key;
using acnh::crit_caught::Phase;
using acnh::motion::CaughtBandMs;
using acnh::motion::ListOutMs;

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

static void BandAcrossTheWrapChangesItsKey() {
    const uint64_t at = 6 * Wrap - ListOutMs - 1000;
    const uint64_t before = at + ListOutMs + 500;
    const uint64_t after = at + ListOutMs + 1500;
    CHECK(Phase(at, before) == 2 && Phase(at, after) == 2);
    const uint64_t dur = ListOutMs + CaughtBandMs;
    CHECK(Stamp(at, before, dur, 0) != Stamp(at, after, dur, 0));
    CHECK(Key(at, before) != Key(at, after));
}

static void KeyHoldsWithinOneWrap() {
    const uint64_t at = 2 * Wrap + 5000;
    CHECK(Key(at, at + 10) == Key(at, at + 300));
    CHECK(Key(at, at + ListOutMs + 10) == Key(at, at + ListOutMs + 3000));
    CHECK(Key(at, at + 10) != Key(at, at + ListOutMs + 10));
}

static void KeyAfterTheBandIsTheNoneKey() {
    const uint64_t at = 6 * Wrap - 100;
    const uint64_t end = at + ListOutMs + CaughtBandMs;
    CHECK(Phase(at, end) == 0);
    CHECK(Key(at, end) == Key(0, end));
    CHECK(Key(0, 3 * Wrap) == Key(0, 9 * Wrap + 7));
}

int main() {
    BandAcrossTheWrapChangesItsKey();
    KeyHoldsWithinOneWrap();
    KeyAfterTheBandIsTheNoneKey();
    if (fails)
        return 1;
    std::printf("acnh_crit_caught_test: ok\n");
    return 0;
}
