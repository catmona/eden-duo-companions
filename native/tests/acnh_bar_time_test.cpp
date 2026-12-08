// SPDX-License-Identifier: GPL-3.0-or-later
// The Home bar's countdown and its urgent (orange) last hour (acnh_bar_time.h).
// Build: clang++ -std=c++20 -I native/modules native/tests/acnh_bar_time_test.cpp

#include <cstdio>

#include "acnh_bar_time.h"

using namespace acnh::bar_time;

static int fails = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                    \
            ++fails;                                                                                                   \
        }                                                                                                              \
    } while (0)

int main() {
    // counts down in the last 6 h only, never when ended or the clock is stale
    CHECK(Timed(true, false, 1));
    CHECK(Timed(true, false, 6 * 60));
    CHECK(!Timed(true, false, 6 * 60 + 1));
    CHECK(!Timed(true, false, 0));
    CHECK(!Timed(true, false, -5));
    CHECK(!Timed(false, false, 30));
    CHECK(!Timed(true, true, 30)); // the label says when already
    // orange in the last hour, and only on a line that counts down
    CHECK(Urgent(true, false, 60));
    CHECK(Urgent(true, false, 1));
    CHECK(!Urgent(true, false, 61));
    CHECK(!Urgent(true, false, 170));
    CHECK(!Urgent(false, false, 30)); // stale clock: no time, so no orange
    CHECK(!Urgent(true, true, 30));
    CHECK(!Urgent(true, false, 0));
    static_assert(Urgent(true, false, UrgentMin) && !Urgent(true, false, UrgentMin + 1));
    if (fails)
        return 1;
    std::printf("acnh_bar_time_test ok\n");
    return 0;
}
