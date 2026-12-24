// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include "acnh_photo_keep.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    acnh::PhotoKeep p;
    p.For(1);
    CHECK(p.Due(10000));
    p.Take({0xFF, 0xD8, 1}, 7);
    CHECK(p.rev == 1 && !p.jpeg.empty());
    p.For(1);
    CHECK(!p.Due(12000) && p.rev == 1 && !p.jpeg.empty());
    p.For(2);
    CHECK(p.jpeg.empty() && p.rev == 2);
    CHECK(p.Due(12100));
    p.For(2);
    CHECK(p.jpeg.empty() && p.rev == 2);
    p.For(1);
    CHECK(p.Due(12200));
    p.Take({0xFF, 0xD8, 1}, 7);
    CHECK(!p.jpeg.empty() && p.jpeg[2] == 1);
    const uint64_t rev = p.rev;
    p.Drop();
    CHECK(p.jpeg.empty() && p.rev == rev + 1);
    p.For(1);
    CHECK(p.Due(12300));
    p.Take({0xFF, 0xD8, 1}, 7);
    CHECK(!p.jpeg.empty() && p.rev == rev + 2);
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
