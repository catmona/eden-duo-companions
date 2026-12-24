// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include <string_view>
#include <vector>

#include "acnh_dish_rows.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

static bool Is(std::string_view dishes, int cols, const std::vector<size_t>& shown) {
    const auto r = acnh::pub::RowsOfDishes(dishes.size(), [&](size_t k) { return dishes[k] == 's'; });
    return r.cols == cols && r.shown == shown;
}

int main() {
    CHECK(Is("", 3, {}));
    CHECK(Is("ss", 3, {0, 1}));
    CHECK(Is("ssssssss", 3, {0, 1, 2, 3, 4, 5}));
    CHECK(Is("ssssLss", 3, {0, 1, 2, 3, 5, 6}));
    CHECK(Is("sssssLs", 3, {0, 1, 2, 3, 4, 6}));
    CHECK(Is("sssssL", 3, {0, 1, 2, 3, 4}));
    CHECK(Is("ssssL", 2, {0, 1, 2, 3}));
    CHECK(Is("sLssssss", 2, {0, 1, 2, 3}));
    CHECK(Is("L", 2, {0}));
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
