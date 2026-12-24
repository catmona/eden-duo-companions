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
    {
        Snap s;
        home_island::House(s, true);
        CHECK(s.house_level == 2 && s.house_loan == 98000 && s.house_paid == 98000);
    }
    Snap s;
    home_island::House(s, false);
    CHECK(s.house_level == -1);
    CHECK(s.house_loan == -1);
    CHECK(s.house_paid == -1);
    CHECK(s.chest_cap == 5000 && s.bank == 1200);
    home_island::Known known;
    const auto step = [&](uint32_t land, uint64_t now, bool read = true, uint64_t save = 100, uint64_t person = 200) {
        return known.Step(save, person, read, 7, land, now);
    };
    CHECK(step(7, 0, false) == -1);
    CHECK(step(7, 1000) == 1);
    CHECK(step(0, 1016, false) == 1);
    CHECK(step(0, 1500, false) == 1);
    CHECK(step(0, 1501, false) == -1);
    CHECK(step(7, 2000) == 1);
    CHECK(step(0, 2016) == -1);
    CHECK(step(0, 2032, false) == -1);
    CHECK(step(8, 2048) == 0);
    CHECK(step(8, 2064, false) == 0);
    CHECK(step(7, 3000) == 1);
    CHECK(step(7, 3016, false, 101) == -1);
    CHECK(step(7, 4000) == 1);
    CHECK(step(7, 4016, false, 100, 201) == -1);
    CHECK(step(7, 5000) == 1);
    known.Reset();
    CHECK(step(7, 5016, false) == -1);
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
