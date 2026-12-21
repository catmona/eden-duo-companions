// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
// The Home Nook Miles header pill: its tier holds the word as the device draws it (acnh_miles_pill.h).
// Build: clang++ -std=c++20 -I native/modules native/tests/acnh_miles_pill_test.cpp

#include <cstdio>

#include "acnh_miles_pill.h"

using namespace acnh::miles_pill;

static int fails = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                    \
            ++fails;                                                                                                   \
        }                                                                                                              \
    } while (0)

static bool Holds(int word_w) {
    return Drawn(word_w) + 2 * Pad <= Plate + Step * Tier(word_w);
}

int main() {
    CHECK(Tier(0) == 0);
    CHECK(Tier(100) == 0);
    CHECK(Tier(100000) == MaxK);
    for (int w = 0; w < 1000; ++w) {
        CHECK(Tier(w) >= 0 && Tier(w) <= MaxK);
        if (Tier(w) < MaxK)
            CHECK(Holds(w));
        if (w > 0)
            CHECK(Tier(w) >= Tier(w - 1));
    }
    // a word measured just inside a tier's plate is drawn 6% wider: it takes the next tier
    const int w = 2 * (Plate + Step * 3 - 2 * Pad);
    CHECK(w * 5 / 10.0 + 2 * Pad <= Plate + Step * 3);
    CHECK(Tier(w) > 3);
    CHECK(Holds(w));
    CHECK(Room(MaxK, 0));
    CHECK(Room(0, 2 * (Right - Plate - Gap) * 100 / 106 - 2));
    CHECK(!Room(0, 2 * (Right - Plate - Gap)));
    CHECK(Room(2, 300) && !Room(10, 300));
    if (fails)
        return 1;
    std::printf("acnh_miles_pill_test ok\n");
    return 0;
}
