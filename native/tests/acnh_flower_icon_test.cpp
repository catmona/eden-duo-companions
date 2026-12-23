// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>

#include "acnh_flower_icon.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    using acnh::OwnFlowerIcon;
    CHECK(OwnFlowerIcon("PltRoseRed0", "PltRose0", "Durian"));
    CHECK(OwnFlowerIcon("PltAnemoneRed0", "PltAnemone0", "PltLemon"));
    CHECK(!OwnFlowerIcon("PltRoseRed0", "PltRose0", "PltRose0"));
    CHECK(!OwnFlowerIcon("PltRoseRed0", "PltRose0", "PltRoseRed"));
    CHECK(!OwnFlowerIcon("Durian", "PltRose0", "Durian"));
    CHECK(!OwnFlowerIcon("PltRoseRed0", "Apple", "Durian"));
    CHECK(!OwnFlowerIcon("Plt", "PltRose0", "Durian"));
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
