// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
// A close flag (acnh_close_mark.h) reads "closing" for the shrink only, so a later return to Home does not shrink into that tile.
// Build: clang++ -std=c++20 -I native/modules native/tests/acnh_close_mark_test.cpp

#include <cstdio>

#include "acnh_close_mark.h"

using acnh::close_mark::Leaving;
using acnh::motion::UiFromMs;

static int fails = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                    \
            ++fails;                                                                                                   \
        }                                                                                                              \
    } while (0)

int main() {
    const uint64_t at = 50000;
    CHECK(!Leaving(false, at, at));
    CHECK(Leaving(true, at, at));
    CHECK(Leaving(true, at + UiFromMs - 1, at));
    CHECK(!Leaving(true, at + UiFromMs, at));
    CHECK(!Leaving(true, at + 60000, at));
    CHECK(!Leaving(false, at + 1, at));
    std::printf(fails ? "%d FAIL\n" : "close_mark ok\n", fails);
    return fails ? 1 : 0;
}
