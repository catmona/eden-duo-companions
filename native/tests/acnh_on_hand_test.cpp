// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include <vector>

#include "acnh_on_hand.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

struct Slot {
    unsigned id = 0;
    bool Empty() const { return id == 0; }
};

int main() {
    const std::vector<Slot> bag{{7}, {}, {99}, {99}};
    const auto value = [](unsigned id) -> long long { return id == 99 ? 99000 : 0; };
    CHECK(acnh::on_hand::Cash(48210, bag, 4, value) == 48210 + 2 * 99000);
    CHECK(acnh::on_hand::Cash(48210, bag, 3, value) == 48210 + 99000);
    CHECK(acnh::on_hand::Cash(48210, bag, 0, value) == 48210);
    CHECK(acnh::on_hand::Cash(-1, bag, 4, value) == -1);
    CHECK(acnh::on_hand::AnotherIsland("MysteryTour"));
    CHECK(acnh::on_hand::AnotherIsland("KappeiIsland01"));
    CHECK(!acnh::on_hand::AnotherIsland("MainField"));
    CHECK(!acnh::on_hand::AnotherIsland("PlayerHouse0"));
    CHECK(acnh::on_hand::StorageHere("PlayerHouse0", 1));
    CHECK(!acnh::on_hand::StorageHere("PlayerHouse0", 0));
    CHECK(acnh::on_hand::StorageHere("PlayerHouse0", -1));
    CHECK(!acnh::on_hand::StorageHere("MysteryTour", 1));
    for (const char* away : {"MysteryTour", "KappeiIsland01", "IdrHotelLobby", "HotelRoom", "PhotoStudioIsland", "Paradise01"})
        CHECK(!acnh::on_hand::OnHomeIsland(away, 1));
    CHECK(acnh::on_hand::OnHomeIsland("MainField", 1) && acnh::on_hand::OnHomeIsland("PlayerHouse0", -1) && acnh::on_hand::OnHomeIsland("", -1));
    CHECK(!acnh::on_hand::OnHomeIsland("MainField", 0));
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
