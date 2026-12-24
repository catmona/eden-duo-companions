// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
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

using acnh::pub::RowsOfDishes;
using acnh::pub::ThingsThatFit;

int main() {
    using All = std::vector<size_t>;
    constexpr int Room = 900;
    for (int w : {180, 260, 460})
        for (size_t ready = 0; ready <= 6; ++ready)
            for (size_t missing = 0; missing <= 6; ++missing) {
                const auto r = RowsOfDishes(std::vector<int>(ready, w), missing, Room);
                CHECK(r.ready.size() + r.missing + r.left == ready + missing);
                CHECK(r.lines + static_cast<int>(r.missing) <= 3);
                CHECK(r.Height() <= 212);
                CHECK((r.Height() == 0) == (ready + missing == 0));
                CHECK((r.lines == 0) == (ready == 0));
                CHECK(ready == 0 || !r.ready.empty());
                CHECK(missing == 0 || r.missing > 0);
                CHECK(missing < 2 || ready == 0 || r.missing == 2);
                for (size_t k = 0; k < r.ready.size(); ++k) {
                    CHECK(r.ready[k].k == k);
                    CHECK(r.ready[k].x + w <= Room);
                    CHECK(k == 0 || r.ready[k].line > r.ready[k - 1].line || r.ready[k].x >= r.ready[k - 1].x + w + acnh::pub::DishReadyGap);
                }
            }
    const auto six = RowsOfDishes({200, 200, 200, 200, 200, 200}, 0, Room);
    CHECK(six.lines == 2 && six.left == 0 && six.Height() == 116);
    const auto mixed = RowsOfDishes({200, 200, 200, 200, 200}, 5, Room);
    CHECK(mixed.lines == 1 && mixed.ready.size() == 4 && mixed.missing == 2 && mixed.left == 4 && mixed.MissingY() == 74 && mixed.Height() == 212);
    CHECK(RowsOfDishes({200, 200, 200, 200, 200}, 1, Room).left == 0);
    CHECK(ThingsThatFit({100, 100}, 222, 90) == All({0, 1}));
    CHECK(ThingsThatFit({100, 100}, 221, 90) == All({0}));
    CHECK(ThingsThatFit({100, 100}, 211, 90).empty());
    CHECK(ThingsThatFit({100, 100, 100}, 334, 90) == All({0, 1}));
    CHECK(ThingsThatFit({300, 100, 100}, 334, 90) == All({1, 2}));
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
