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
    CHECK(DeskOf(2, 0, 0, 0) == Desk::Open && DeskOf(2, 1, 0, 0) == Desk::Site && DeskOf(2, 0, 1, 1) == Desk::Open);
    CHECK(DeskOf(2, -1, 1, 1) == Desk::Unread && DeskOf(1, -1, 0, 0) == Desk::Unread && DeskOf(3, 0, -1, 0) == Desk::Unread && DeskOf(4, 0, 0, -1) == Desk::Unread);
    CHECK(DeskOf(0, -1, -1, -1) == Desk::Nook && DeskOf(3, -1, 0, -1) == Desk::Open && DeskOf(1, 1, 0, 0) == Desk::Site);
    CHECK(DeskOf(3, 1, 0, 0) == Desk::Open && DeskOf(3, 0, 1, 0) == Desk::Shut && DeskOf(4, 0, 0, 0) == Desk::Open && DeskOf(4, 0, 0, 1) == Desk::Shut);
    for (const Find f : {Find::Bug, Find::Fish}) {
        CHECK(DeskFor(Desk::Nook, f, 0, 0) == Desk::Nook && DeskFor(Desk::Nook, f, 0, 4) == Desk::Nook && DeskFor(Desk::Nook, f, 0, 5) == Desk::Keep);
        CHECK(DeskFor(Desk::Nook, f, 0, -1) == Desk::Unread);
    }
    CHECK(DeskFor(Desk::Nook, Find::Sea, 0, 2) == Desk::Unread && DeskFor(Desk::Nook, Find::Sea, 0, 5) == Desk::Keep);
    CHECK(DeskFor(Desk::Nook, Find::Fossil, 0, 0) == Desk::Keep && DeskFor(Desk::Nook, Find::Art, 0, -1) == Desk::Keep);
    for (const Find f : {Find::Bug, Find::Fish, Find::Sea, Find::Fossil}) {
        CHECK(DeskFor(Desk::Tent, f, 1, 14) == Desk::Tent && DeskFor(Desk::Tent, f, 1, 15) == Desk::Unread && DeskFor(Desk::Tent, f, 1, -1) == Desk::Unread);
        CHECK(DeskFor(Desk::Open, f, 2, -1) == Desk::Open && DeskFor(Desk::Site, f, 2, 20) == Desk::Site && DeskFor(Desk::Shut, f, 3, 99) == Desk::Shut);
    }
    CHECK(DeskFor(Desk::Tent, Find::Art, 1, 3) == Desk::Keep && DeskFor(Desk::Open, Find::Art, 2, 70) == Desk::Unread && DeskFor(Desk::Open, Find::Art, 3, 70) == Desk::Open);
    CHECK(DeskFor(Desk::Unread, Find::Bug, -1, 3) == Desk::Unread);
    CHECK(FindOf(0) == Find::Bug && FindOf(3) == Find::Fossil && FindOf(4) == Find::Art && FindOf(5) == Find::Art);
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
    for (const bool de : {false, true})
        for (const Desk d : {Desk::Nook, Desk::Tent, Desk::Site, Desk::Shut, Desk::Open})
            CHECK(std::string_view{Say(d, de).give} != Say(d, de).wants && std::string_view{Say(d, de).give} != Say(d, de).bring);
    CHECK(!*Say(Desk::Unread, false).give && *Say(Desk::Shut, true).give);
    CHECK(names(Desk::Site, "Tom Nook") + names(Desk::Keep, "Tom Nook") == 0 && names(Desk::Site, "Blathers") == 4 && names(Desk::Keep, "Blathers") == 3);
    CHECK(!*Say(Desk::Keep, true).give && std::string_view{Say(Desk::Site, false).where} == "The museum is being built");
    for (const bool de : {false, true}) {
        for (const Desk d : {Desk::Unread, Desk::Nook, Desk::Tent, Desk::Site})
            for (const char* t : {Given(d, de).catch_band, Given(d, de).card, Given(d, de).bag, Given(d, de).box})
                CHECK(std::string_view{t}.find("useum") == std::string_view::npos);
        CHECK(std::string_view{Given(Desk::Nook, de).box}.starts_with("Tom Nook") && std::string_view{Given(Desk::Nook, de).face} == "rco");
        CHECK(std::string_view{Given(Desk::Tent, de).box} == Given(Desk::Open, de).box && std::string_view{Given(Desk::Tent, de).face} == "owl");
        CHECK(std::string_view{Given(Desk::Shut, de).catch_band} == Given(Desk::Open, de).catch_band);
    }
    std::printf(fails ? "acnh_museum_test FAIL %d\n" : "acnh_museum_test PASS\n", fails);
    return fails != 0;
}
