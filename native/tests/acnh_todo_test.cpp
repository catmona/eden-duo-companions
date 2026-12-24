// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_todo.h"

#include <cstdio>

using namespace acnh::todo;

static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #__VA_ARGS__);                      \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    constexpr int64_t Day = 20445;
    const auto made = [](int64_t day, int repeat, int what) { return day * 10000 + repeat * 100 + what; };
    const auto ticked = [](int64_t day) { return day * 100000000 + 4242; };

    CHECK(List({0, 0, 0}, {0, 0, 0}, Day).empty());
    CHECK(List({made(Day, 0, 1), 0, 0}, {0, 0, 0}, Day) == std::vector<Own>{{1, 0}});
    CHECK(List({0, made(Day, 1, 12), made(Day, 2, 4)}, {0, 0, 0}, Day) == std::vector<Own>{{12, 1}, {4, 2}});

    CHECK(List({made(Day - 1, 1, 3), 0, 0}, {ticked(Day), 0, 0}, Day).size() == 1);
    CHECK(List({made(Day - 1, 1, 3), 0, 0}, {ticked(Day - 1), 0, 0}, Day).empty());
    CHECK(List({made(Day - 1, 0, 3), 0, 0}, {ticked(Day - 1), 0, 0}, Day).size() == 1);
    CHECK(List({made(Day, 1, 3), 0, 0}, {ticked(Day - 3), 0, 0}, Day).size() == 1);
    CHECK(List({made(Day, 1, 3), 0, 0}, {-ticked(Day), 0, 0}, Day).size() == 1);
    CHECK(List({made(Day, 0, 13), 0, 0}, {0, 0, 0}, Day).empty());

    const Guest redd{"Redd", true}, saharah{"Saharah", true}, wisp{"Wisp"}, kicks{"Kicks"};
    CHECK(Joined({redd, saharah}, false) == "Shop with Redd and Saharah" && Joined({redd, saharah}, true) == "Bei Redd und Saharah einkaufen");
    CHECK(Joined({redd, kicks, wisp}, false) == "Errands: Redd, Kicks and Wisp" && Joined({wisp, redd}, true) == "Zu erledigen: Wisp und Redd");

    std::printf(fails ? "FAIL %d\n" : "PASS acnh_todo\n", fails);
    return fails != 0;
}
