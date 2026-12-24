// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_pick.h"

#include <cstdio>

static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #__VA_ARGS__);                      \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    using acnh::pick::Row;
    CHECK(Row({}, 30, 2) == -1);
    CHECK(Row({10, 20, 30, 40}, 30, 2) == 2);
    CHECK(Row({20, 30, 40}, 30, 2) == 1);
    CHECK(Row({5, 10, 20, 30, 40}, 30, 2) == 3);
    CHECK(Row({10, 20, 40}, 30, 2) == 2);
    CHECK(Row({10, 20}, 30, 2) == 1);
    CHECK(Row({10, 20}, -1, 0) == 0);
    acnh::pick::Picks p;
    p.now = {30, 2};
    CHECK(p.Bench(true) && !p.Bench(true) && p.now.id == 30);
    p.now = {};
    p.now = {10, 0};
    CHECK(p.Bench(false) && p.now.id == 30 && p.now.place == 2);
    p.Bench(true);
    p.Opened();
    CHECK(p.Bench(false) && p.now.id == -1);
    p.tap = 3;
    CHECK(p.Bench(true) && p.tap == -1);
    p.tap = 3;
    p.Bench(true);
    CHECK(p.tap == 3);
    p.Opened();
    CHECK(p.tap == -1);
    std::printf(fails ? "FAIL %d\n" : "PASS acnh_pick\n", fails);
    return fails != 0;
}
