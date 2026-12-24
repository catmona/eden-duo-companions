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
    std::printf(fails ? "FAIL %d\n" : "PASS acnh_pick\n", fails);
    return fails != 0;
}
