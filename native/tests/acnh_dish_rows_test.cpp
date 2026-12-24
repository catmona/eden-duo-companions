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
using acnh::pub::DishLack;
using acnh::pub::DishThing;
using acnh::pub::ThingsOfDish;

int main() {
    using All = std::vector<size_t>;
    constexpr int Room = 900, More = 60;
    for (int w : {180, 260, 460})
        for (size_t ready = 0; ready <= 14; ++ready)
            for (size_t missing = 0; missing <= 6; ++missing) {
                std::vector<int> wide;
                for (size_t k = 0; k < ready; ++k)
                    wide.push_back(w - static_cast<int>(k * 37 % 90));
                const auto r = RowsOfDishes(wide, missing, Room, More);
                CHECK(r.ready.size() + r.ready_left == ready && r.missing + r.missing_left == missing);
                CHECK(r.lines + static_cast<int>(r.missing) <= 3);
                CHECK(r.Height() <= 218);
                CHECK((r.Height() == 0) == (ready + missing == 0));
                CHECK((r.lines == 0) == (ready == 0));
                CHECK(ready == 0 || !r.ready.empty());
                CHECK(missing == 0 || r.missing > 0);
                CHECK(missing < 2 || ready == 0 || r.missing == 2);
                CHECK(r.ready_left == 0 || r.ready_end + acnh::pub::DishReadyGap + More <= Room);
                size_t cols = 0;
                while (cols < r.ready.size() && r.ready[cols].line == 0)
                    ++cols;
                for (size_t k = 0; k < r.ready.size(); ++k) {
                    CHECK(r.ready[k].k == k && r.ready[k].x + wide[k] <= Room);
                    CHECK(r.ready[k].x == r.ready[k % cols].x && r.ready[k].line == static_cast<int>(k / cols));
                    CHECK(k % cols == 0 || r.ready[k].x >= r.ready[k - 1].x + wide[k - 1] + acnh::pub::DishReadyGap);
                }
            }
    const auto six = RowsOfDishes({200, 200, 200, 200, 200, 200}, 0, Room, More);
    CHECK(six.lines == 2 && six.ready_left == 0 && six.Height() == 118);
    const auto uneven = RowsOfDishes({200, 300, 250, 260}, 0, 600, More);
    CHECK(uneven.lines == 2 && uneven.ready[1].x == 278 && uneven.ready[3].x == 278);
    const auto mixed = RowsOfDishes({200, 200, 200, 200, 200}, 5, Room, More);
    CHECK(mixed.lines == 1 && mixed.ready.size() == 3 && mixed.ready_left == 2 && mixed.ready_end == 656 && mixed.missing == 2 && mixed.missing_left == 3);
    CHECK(mixed.MissingY() == 76 && mixed.Height() == 218);
    const auto things = [&](std::vector<DishThing> t, int room, const All& named, const All& bare, size_t left) {
        const auto r = ThingsOfDish(t, room, 30);
        return r.named == named && r.bare == bare && r.left == left;
    };
    CHECK(things({{100, 32}, {100, 32}}, 222, {0, 1}, {}, 0));
    CHECK(things({{100, 32}, {100, 32}}, 221, {0}, {1}, 0));
    CHECK(things({{100, 32}, {100, 32}}, 154, {0}, {1}, 0));
    CHECK(things({{100, 32}, {100, 32}}, 153, {}, {0, 1}, 0));
    CHECK(things({{300, 32}, {100, 32}, {100, 70}}, 334, {1, 2}, {0}, 0));
    CHECK(things({{300, 32}, {100, 32, true}, {40, 32}}, 220, {1, 2}, {0}, 0));
    CHECK(things({{100, 32}, {90, 32, true}, {80, 32}}, 190, {1}, {0, 2}, 0));
    CHECK(things({{100, 32}, {100, 32}, {100, 32}}, 122, {}, {0, 1}, 1));
    CHECK(things({}, 100, {}, {}, 0));
    CHECK((DishLack{0, 2, 2}.Before({0, 3, 1})) && !(DishLack{0, 3, 1}.Before({0, 2, 2})));
    CHECK((DishLack{0, 3, 1}.Before({0, 3, 2})) && !(DishLack{0, 3, 2}.Before({0, 3, 1})) && !(DishLack{0, 3, 1}.Before({0, 3, 1})));
    CHECK((DishLack{1, 0, 0}.Before({0, 1, 1})) && (DishLack{3, 0, 0}.Before({1, 0, 0})));
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
