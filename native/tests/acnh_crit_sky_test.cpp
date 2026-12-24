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
    CHECK(unread.tomorrow.size() == 2 && w.unsure == 1 && w.open == 1 && w.All() == 0);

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
    CHECK(o.wait == Wait::Snow && !(o.out >> 11 & 1) && (o.out >> 12 & 1));
    o = Look(1u << 20, 3, sky, 10);
    CHECK(o.out == 1u << 20 && o.wait == Wait::None);
    CHECK(Look(day, 3, {}, 14).out == day && Look(day, 3, {}, 14).wait == Wait::None);

    Split hidden;
    hidden.later.push_back({1, 0x1u << 15});
    w = UnderSky(hidden, sky, 10, need);
    CHECK(hidden.later.empty() && w.All() == 0 && w.open == 0);

    Split dawn;
    dawn.now.push_back({0, 0xffffffu});
    dawn.later.push_back({1, 0x7ffe0u});
    w = UnderSky(dawn, std::vector<int>(24, 1), 4, need);
    CHECK(w.All() == 0 && w.open == 1);
    Split blind;
    blind.now.push_back({2, 0xffffffu});
    w = UnderSky(blind, {}, 20, need);
    CHECK(blind.now.empty() && w.All() == 0 && w.unsure == 1);
    Split shut;
    shut.now.push_back({1, 0xffffffu});
    w = UnderSky(shut, std::vector<int>(24, 4), 10, need);
    CHECK(shut.now.empty() && w.dry == 1 && w.All() == 1);

    std::vector<int> wet_dawn(24, 1);
    for (int h = 5; h < 10; ++h)
        wet_dawn[static_cast<size_t>(h)] = 4;
    const uint32_t cricket = 0xfe00ffu;
    o = Look(cricket, 3, wet_dawn, 6);
    CHECK((o.out >> 17 & 1) && !(o.out >> 7 & 1) && o.wait == Wait::None);
    CHECK(Look(0x3ffu, 3, wet_dawn, 6).wait == Wait::None);
    CHECK(Look(0x7ffu, 3, wet_dawn, 6).wait == Wait::RainEnds);
    std::vector<int> wet_noon(24, 1);
    for (int h = 15; h < 19; ++h)
        wet_noon[static_cast<size_t>(h)] = 4;
    CHECK(Look(0xfe0000u, 3, wet_noon, 15).wait == Wait::RainEnds);
    std::vector<int> white_dawn(24, 1);
    for (int h = 5; h < 10; ++h)
        white_dawn[static_cast<size_t>(h)] = 6;
    CHECK(Look(cricket, 3, white_dawn, 6).wait == Wait::None);
    std::vector<int> wet_night(24, 1);
    for (int h = 14; h < 24; ++h)
        wet_night[static_cast<size_t>(h)] = 4;
    CHECK(Look(cricket, 4, wet_night, 7).wait == Wait::None);
    CHECK(Look(0xffffffu, 4, wet_night, 7).wait == Wait::Rain);

    std::vector<int> white_noon(24, 1);
    white_noon[14] = 6, white_noon[15] = 7;
    Split white_sky;
    white_sky.now.push_back({1, 0xffffffu});
    w = UnderSky(white_sky, white_noon, 14, need);
    CHECK(white_sky.later.size() == 1 && w.unsure == 1 && w.All() == 0);
    white_noon[14] = 4, white_noon[15] = 5;
    white_sky.now.assign(1, {1, 0xffffffu}), white_sky.later.clear();
    w = UnderSky(white_sky, white_noon, 14, need);
    CHECK(white_sky.later.size() == 1 && w.unsure == 0 && w.All() == 0);

    const uint32_t dry_out = Look(All, 3, white_noon, 16).out;
    CHECK(OutTill(All, dry_out, 3, 16) == -1);
    CHECK(OutTill(All, dry_out, 3, 2) == -1);
    CHECK(OutTill(All, dry_out, 3, 10) == 14);
    CHECK(OutTill(All, Look(All, 4, white_noon, 14).out, 4, 14) == 16);
    CHECK(OutTill(All, Look(All, 4, wet_night, 14).out, 4, 14) == 0);
    CHECK(OutTill(0x7fff0u, 0x7fff0u, 3, 10) == 19);
    CHECK(OutTill(0xe0000fu, 0xe0000fu, 3, 22) == 4);
    CHECK(OutTill(0xff001fu, 0xff001fu, 3, 22) == 5);
    CHECK(OutTill(0xff00ffu, 0xff00ffu, 7, 22) == 8);
    CHECK(OutTill(0xff00ffu, 0xff00ffu, 3, 22) == -1);

    constexpr uint32_t Gone = 0, Char = 0xff01ffu;
    CHECK(OutTill(Char, Char, 7, 22, Char) == 9 && OutTill(Char, Char, 7, 22, Gone) == 5);
    CHECK(OutTill(Char, Char, 3, 22, Char) == -1 && OutTill(Char, Char, 3, 22, Gone) == 5);
    CHECK(OutTill(Char, Char, 7, 2, Gone) == 9);
    CHECK(OutTill(All, All, 7, 10, Gone) == 5 && OutTill(All, dry_out, 3, 16, Gone) == 5);
    CHECK(OutTill(0x7fff0u, 0x7fff0u, 7, 10, Gone) == 19);
    CHECK(AllDay(All, All) && !AllDay(All, Gone) && !AllDay(Char, Char));

    std::printf("%s\n", fails ? "FAIL" : "acnh_crit_sky_test ok");
    return fails ? 1 : 0;
}
