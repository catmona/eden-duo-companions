// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>

#include "acnh_new_day.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    acnh::new_day::Morning m;
    m.Step(100, 4);
    CHECK(!m.on && m.visit == 0);
    m.Step(101, 5);
    CHECK(m.on && m.visit == 1);
    m.Step(101, 11);
    CHECK(m.on);
    m.Step(101, 12);
    CHECK(!m.on && m.visit == 1);
    m.Step(101, 9);
    CHECK(!m.on);
    m.Step(102, 6);
    CHECK(m.on && m.visit == 2);
    m.Step(101, 6);
    CHECK(!m.on && m.visit == 2);
    m.Step(102, 15);
    CHECK(!m.on);
    std::printf(fails ? "new_day: %d FAIL\n" : "new_day: ok\n", fails);
    return fails ? 1 : 0;
}
