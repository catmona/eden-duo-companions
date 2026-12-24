// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include <array>
#include <vector>

#include "acnh_ward_keep.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

struct Item {
    uint16_t id = 0xFFFE;
};
struct Snapshot {
    bool pockets_ok = false;
    std::array<Item, 40> pockets{};
    std::array<Item, 8> worn{};
    std::vector<Item> chest;
};

int main() {
    Snapshot s;
    CHECK(acnh::ward::Keeps(4000, s));
    s.pockets_ok = true;
    s.pockets[3].id = 4000;
    s.chest.resize(80);
    CHECK(acnh::ward::Keeps(4000, s));
    s.pockets[3] = {};
    s.worn[2].id = 4000;
    CHECK(acnh::ward::Keeps(4000, s));
    s.worn[2] = {};
    CHECK(!acnh::ward::Keeps(4000, s));
    s.chest[9].id = 4000;
    CHECK(acnh::ward::Keeps(4000, s));
    s.chest.clear();
    CHECK(acnh::ward::Keeps(4000, s));
    s.chest.resize(80);
    s.pockets_ok = false;
    CHECK(acnh::ward::Keeps(4000, s));
    CHECK(!acnh::ward::Keeps(0xFFFE, s));
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
