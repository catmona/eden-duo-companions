// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>

#include "acnh_stage.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    using namespace acnh::stage;
    CHECK(NookTour("MysteryTour") && !NookTour("KappeiIsland") && !NookTour("MainField") && !NookTour(""));
    CHECK(BoatTour("KappeiIsland") && BoatTour("KappeiIsland01") && !BoatTour("MysteryTour") && !BoatTour(""));
    CHECK(OnTour("MysteryTour") && OnTour("KappeiIsland") && !OnTour("MainField") && !OnTour("") && !OnTour("PlayerHouse0"));
    CHECK(TourRead(23, 7, 0) && TourRead(0, 1, 23));
    CHECK(!TourRead(23, 0, -1));
    CHECK(!TourRead(23, 0, 5));
    CHECK(!TourRead(-1, 7, 5));
    CHECK(!TourRead(23, 7, -1));
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
