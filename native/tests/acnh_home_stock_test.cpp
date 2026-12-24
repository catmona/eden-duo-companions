// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <cstdio>
#include <mutex>
#include <utility>
#include <vector>

#include "acnh_home_stock.h"
#include "acnh_stack_key.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

struct Thing {
    uint16_t id = 0xFFFE;
    uint32_t free = 0;
    bool Empty() const { return id == 0xFFFE; }
};

int main() {
    std::vector<Thing> chest(9000);
    for (size_t i = 0; i < chest.size(); ++i)
        chest[i] = {static_cast<uint16_t>(i % 450), static_cast<uint32_t>(i % 7)};
    chest[8999] = {};
    std::mutex m;
    int looks = 0;
    const auto look = [&](const Thing& t) {
        std::scoped_lock lock{m};
        ++looks;
        return std::pair{acnh::StackKey(t.id, t.free, t.id == 7 ? "DIYRecipe" : "Wood"), t.id == 7 ? 1 : static_cast<int>(t.free) + 1};
    };
    acnh::HomeStock home;
    const auto t0 = std::chrono::steady_clock::now();
    home.Update(chest, 1, look);
    CHECK(looks == 8999);
    for (int tick = 0; tick < 100; ++tick)
        home.Update(chest, 1, look);
    CHECK(looks == 8999);
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
    std::printf("9000 stored items, 101 ticks: %d lookups, %lld us\n", looks, static_cast<long long>(us));

    int cards = 0, wood = 0;
    for (const Thing& t : chest) {
        cards += t.id == 7 && t.free == 3;
        wood += t.id == 8 ? static_cast<int>(t.free) + 1 : 0;
    }
    CHECK(home.Of(acnh::StackKey(7, 3, "DIYRecipe")) == cards && cards > 0);
    CHECK(home.Of(acnh::StackKey(8, 5, "Wood")) == wood && wood > 0);
    CHECK(home.Of(acnh::StackKey(9999, 0, "")) == 0);

    std::vector<Thing> mixed(30, Thing{7, 0});
    for (size_t i = 0; i < mixed.size(); ++i)
        mixed[i].free = static_cast<uint32_t>(i);
    mixed.insert(mixed.end(), {{9, 4}, {8, 1}, {8, 2}, {9, 4}, {8, 3}});
    acnh::HomeStock kinds;
    CHECK(kinds.Most().slots == 0);
    kinds.Update(mixed, 1, look);
    looks -= static_cast<int>(mixed.size());
    CHECK(kinds.Most().id == 8 && kinds.Most().slots == 3);
    kinds.Update(std::vector<Thing>{{9, 1}, {8, 1}, {8, 1}, {9, 1}}, 2, look);
    looks -= 4;
    CHECK(kinds.Most().id == 9 && kinds.Most().slots == 2);

    chest[0] = {8, 29};
    home.Update(chest, 2, look);
    CHECK(looks == 2 * 8999);
    CHECK(home.Of(acnh::StackKey(8, 0, "Wood")) == wood + 30);
    home.Update(std::vector<Thing>{}, 0, look);
    CHECK(home.Of(acnh::StackKey(8, 0, "Wood")) == 0);
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
