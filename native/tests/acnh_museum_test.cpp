// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>

#include "acnh_museum.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    using acnh::museum::Takes;
    CHECK(Takes(0, "FtrInsectMonshirocho"));
    CHECK(Takes(1, "FtrFishKumanomi"));
    CHECK(Takes(2, "FtrDiveFishMizukurage"));
    CHECK(!Takes(2, "Pearl"));
    CHECK(!Takes(2, "PirateQuest"));
    for (const char* junk : {"TrashCan", "TrashBoot", "TrashTire", "DIYStone", "EggFish"})
        CHECK(!Takes(1, junk));
    for (const char* loose : {"SnowCrystal", "SnowCrystalLarge", "YutaroWisp", "Sakurapetal", "AutumnLeaf", "FeatherRed", "FeatherRainbow"})
        CHECK(!Takes(0, loose));
    CHECK(!Takes(1, "FtrDiveFishMizukurage"));
    CHECK(!Takes(0, ""));
    CHECK(!Takes(-1, "FtrInsectMonshirocho"));
    CHECK(!Takes(3, "FtrFishKumanomi"));
    std::printf(fails ? "acnh_museum_test FAIL %d\n" : "acnh_museum_test PASS\n", fails);
    return fails != 0;
}
