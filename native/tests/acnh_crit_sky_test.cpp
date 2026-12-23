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
    CHECK(Weather(All, 7, {}, 10).yes == All && Weather(All, 3, {}, 10).yes == All);
    CHECK(Weather(All, 4, {}, 10).yes == 0 && Weather(All, 4, {}, 10).maybe == All);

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
    w = UnderSky(unread, {}, 15, need);
    CHECK(unread.now.size() == 2 && unread.now[1].first == 1);
    CHECK(unread.tomorrow.size() == 2 && w.other == 1 && w.unsure == 0 && w.All() == 1);

    const uint32_t day = 0x7fff0;
    Outlook o = Look(day, 3, sky, 14);
    CHECK(o.out == (day & ~rain) && o.wait == Wait::RainEnds);
    o = Look(day, 3, sky, 13);
    CHECK(o.out == (day & ~rain) && o.wait == Wait::None);
    o = Look(day, 7, sky, 14);
    CHECK(o.out == day && o.wait == Wait::None);
    o = Look(All, 4, sky, 10);
    CHECK(o.out == rain && o.wait == Wait::Rain);
    CHECK(Look(day, 3, sky, 3).out == day && Look(day, 3, sky, 3).wait == Wait::None);
    std::vector<int> white_morning(24, 2);
    for (int h = 5; h < 12; ++h)
        white_morning[static_cast<size_t>(h)] = 6;
    o = Look(day, 3, white_morning, 10);
    CHECK(o.wait == Wait::SnowEnds && !(o.out >> 11 & 1) && (o.out >> 12 & 1));
    o = Look(1u << 20, 3, sky, 10);
    CHECK(o.out == 1u << 20 && o.wait == Wait::None);
    CHECK(Look(day, 3, {}, 14).out == day && Look(day, 3, {}, 14).wait == Wait::None);

    Split hidden;
    hidden.later.push_back({1, 0x1u << 15});
    w = UnderSky(hidden, sky, 10, need);
    CHECK(hidden.later.empty() && w.other == 1);

    std::printf("%s\n", fails ? "FAIL" : "acnh_crit_sky_test ok");
    return fails ? 1 : 0;
}
