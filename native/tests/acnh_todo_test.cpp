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
    const auto room = [](size_t n) { return [n](const std::string& t) { return t.size() <= n; }; };
    CHECK(Joined({redd, saharah}, false, room(26)) == "Shop with Redd and Saharah" && Joined({redd, saharah}, true, room(30)) == "Bei Redd und Saharah einkaufen");
    CHECK(Joined({redd, saharah}, false, room(25)) == "Shop: Redd and Saharah" && Joined({redd, saharah}, true, room(29)) == "Einkauf: Redd und Saharah");
    CHECK(Joined({redd, kicks, wisp}, false, room(29)) == "Errands: Redd, Kicks and Wisp" && Joined({wisp, redd}, true, room(27)) == "Zu erledigen: Wisp und Redd");
    CHECK(Joined({redd, kicks, wisp}, false, room(28)) == "See Redd, Kicks and Wisp" && Joined({wisp, redd}, true, room(26)) == "Zu Wisp und Redd");
    CHECK(Joined({redd, kicks, wisp}, false, room(23)) == "Redd, Kicks, Wisp" && Joined({redd, kicks, wisp}, false, room(16)) == "Redd, Kicks +1");
    CHECK(Joined({redd, kicks, wisp, saharah}, false, room(12)) == "Redd +3" && Joined({redd, kicks}, false, room(3)) == "Redd +1");

    CHECK(Gift("Cephalobot", false, room(40)) == "Cephalobot's birthday gift" && Gift("Tiansheng", true, room(40)) == "Geschenk für Tiansheng");
    CHECK(Gift("Cephalobot", false, room(25)) == "Gift for Cephalobot" && Gift("Cephalobot", false, room(18)) == "Gift: Cephalobot");
    CHECK(Gift("Tiansheng", true, room(20)) == "Geschenk: Tiansheng" && Gift("Tiansheng", true, room(18)) == "Für Tiansheng");
    CHECK(Gift("Cephalobot", false, room(5)) == "Cephalobot" && Gift("Tiansheng", true, room(5)) == "Tiansheng");

    std::printf(fails ? "FAIL %d\n" : "PASS acnh_todo\n", fails);
    return fails != 0;
}
