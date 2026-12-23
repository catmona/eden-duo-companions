// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_crit_sky.h"

#include <cstdio>
#include <vector>

using namespace acnh;
using namespace acnh::critday;

static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #__VA_ARGS__);                      \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    constexpr uint32_t All = 0xffffff;
    std::vector<int> sky(24, 1);
    for (int h = 14; h < 17; ++h)
        sky[static_cast<size_t>(h)] = 4;
    sky[2] = 5;
    const uint32_t rain = (7u << 14) | (1u << 2);

    CHECK(Weather(All, 7, sky, 10).yes == All && Weather(All, 7, sky, 10).maybe == 0);
    CHECK(Weather(All, 4, sky, 10).yes == rain && Weather(All, 4, sky, 10).maybe == 0);
    CHECK(Weather(All, 3, sky, 10).yes == (All & ~rain));
    CHECK(Weather(All, 4, {}, 10).yes == All);

    CHECK(Weather(All, 4, sky, 2).yes == 1u << 2);
    CHECK(Weather(All, 3, sky, 2).yes == 0x1bu);
    CHECK(Weather(All, 3, sky, 2).maybe == (All & ~0x1fu));

    const std::vector<int> snow(24, 6);
    CHECK(Weather(All, 3, snow, 10).yes == 0 && Weather(All, 3, snow, 10).maybe == All);
    CHECK(Weather(All, 4, snow, 10).yes == 0 && Weather(All, 4, snow, 10).maybe == All);
    CHECK(Weather(All, 7, snow, 10).yes == All);

    CHECK(OverFirst(All, 0) == 0x1fu);
    CHECK(OverFirst(0, All) == (All & ~0x1fu));

    const auto need = [](int i) { return i == 0 ? 7 : i == 1 ? 3 : 4; };
    const auto split = [] {
        Split s;
        for (int i = 0; i < 3; ++i)
            s.now.push_back({i, 0xffffffu}), s.tomorrow.push_back({i, 0xffffffu});
        return s;
    };
    Split dry = split();
    Waits w = UnderSky(dry, sky, 10, need);
    CHECK(dry.now.size() == 2 && dry.now[0].first == 0 && dry.now[1].first == 1);
    CHECK(dry.later.size() == 1 && dry.later[0].first == 2);
    CHECK(dry.tomorrow.size() == 1 && dry.tomorrow[0].first == 0);
    CHECK(w.dry == 0 && w.unsure == 0);
    Split wet = split();
    UnderSky(wet, sky, 15, need);
    CHECK(wet.now.size() == 2 && wet.now[1].first == 2 && wet.later.size() == 1 && wet.later[0].first == 1);
    Split white = split();
    w = UnderSky(white, snow, 15, need);
    CHECK(white.now.size() == 1 && w.unsure == 2);
    Split unread = split();
    UnderSky(unread, {}, 15, need);
    CHECK(unread.now.size() == 3);

    std::printf("%s\n", fails ? "FAIL" : "acnh_crit_sky_test ok");
    return fails ? 1 : 0;
}
