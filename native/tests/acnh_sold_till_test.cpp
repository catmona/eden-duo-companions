// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>

#include "acnh_sold_best.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    acnh::sold_best::Till t;
    t.Open(12000, 0);
    CHECK(t.Step(12000, 100) == 0 && !t.Moving());
    CHECK(t.Step(15000, 200) == 0 && t.Moving());
    CHECK(t.Step(15000, 700) == 3000 && !t.Moving());
    CHECK(t.Step(15000, 900) == 0);

    CHECK(t.Step(5000, 1000) == 0);
    CHECK(t.Step(15000, 1100) == 0);
    CHECK(t.Step(15000, 9000) == 0 && !t.Moving());

    CHECK(t.Step(25000, 9100) == 0);
    CHECK(t.Step(15000, 9200) == 0);
    CHECK(t.Step(15000, 9900) == 0);

    CHECK(t.Step(11000, 10000) == 0);
    CHECK(t.Step(11000, 10600) == 0 && !t.Moving());
    CHECK(t.Step(12000, 10700) == 0);
    CHECK(t.Step(12000, 11300) == 1000);

    CHECK(t.Step(13000, 12000) == 0);
    CHECK(t.Step(14000, 12300) == 0);
    CHECK(t.Step(14000, 12800) == 2000);
    if (!fails)
        std::printf("PASS acnh_sold_till_test\n");
    return fails != 0;
}
