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
    using namespace acnh::museum;
    CHECK(DeskOf(-1, -1, -1, -1) == Desk::Unread && DeskOf(0, 0, 0, 0) == Desk::Nook && DeskOf(1, 0, 0, 0) == Desk::Tent);
    CHECK(DeskOf(2, 0, 0, 0) == Desk::Open && DeskOf(2, 1, 0, 0) == Desk::Shut && DeskOf(2, -1, 1, 1) == Desk::Open);
    CHECK(DeskOf(3, 1, 0, 0) == Desk::Open && DeskOf(3, 0, 1, 0) == Desk::Shut && DeskOf(4, 0, 0, 0) == Desk::Open && DeskOf(4, 0, 0, 1) == Desk::Shut);
    const auto names = [](Desk d, std::string_view who) {
        int n = 0;
        for (const bool de : {false, true}) {
            const Words w = Say(d, de);
            for (const char* t : {w.band, w.bring, w.lack, w.wants, w.give})
                n += std::string_view{t}.find(who) != std::string_view::npos;
        }
        return n;
    };
    CHECK(names(Desk::Nook, "Tom Nook") == 8 && names(Desk::Open, "Tom Nook") == 0);
    CHECK(names(Desk::Open, "Blathers") == 5 && names(Desk::Open, "Eugen") == 5 && names(Desk::Tent, "Blathers") == 5);
    CHECK(names(Desk::Unread, "Blathers") + names(Desk::Unread, "Eugen") + names(Desk::Unread, "Tom Nook") == 0);
    CHECK(!*Say(Desk::Unread, false).give && *Say(Desk::Shut, true).give);
    std::printf(fails ? "acnh_museum_test FAIL %d\n" : "acnh_museum_test PASS\n", fails);
    return fails != 0;
}
