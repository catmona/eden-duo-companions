// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdint>
#include <cstdio>

#include "acnh_home_island.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

struct Snap {
    int house_level = 2, chest_cap = 5000;
    int64_t house_loan = 98000, house_paid = 98000, bank = 1200;
};

int main() {
    using namespace acnh;
    CHECK(home_island::Of(7, 7) == 1);
    CHECK(home_island::Of(7, 8) == 0);
    CHECK(home_island::Of(0, 8) == -1);
    CHECK(home_island::Of(7, 0) == -1);
    for (const int home : {1, -1}) {
        Snap s;
        home_island::House(s, home);
        CHECK(s.house_level == 2 && s.house_loan == 98000 && s.house_paid == 98000);
    }
    Snap s;
    home_island::House(s, 0);
    CHECK(s.house_level == -1);
    CHECK(s.house_loan == -1);
    CHECK(s.house_paid == -1);
    CHECK(s.chest_cap == 5000 && s.bank == 1200);
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
