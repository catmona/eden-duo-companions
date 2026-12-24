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
    CHECK(Weather(All, 7, {}, 10).yes == All && Weather(All, 3, {}, 10).yes == 0 && Weather(All, 3, {}, 10).maybe == All);
    CHECK(Weather(All, 4, {}, 10).yes == 0 && Weather(All, 4, {}, 10).maybe == All);

    CHECK(Weather(All, 4, sky, 2).yes == 1u << 2);
    CHECK(Weather(All, 3, sky, 2).yes == 0x1bu);
    CHECK(Weather(All, 3, sky, 2).maybe == (All & ~0x1fu));

    const std::vector<int> snow(24, 6);
    CHECK(Weather(All, 3, snow, 10).yes == 0 && Weather(All, 3, snow, 10).maybe == All);
    CHECK(Weather(All, 4, snow, 10).yes == 0 && Weather(All, 4, snow, 10).maybe == All);
    CHECK(Weather(All, 7, snow, 10).yes == All);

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
    CHECK(dry.tomorrow.size() == 3 && dry.tomorrow[0].first == 0);
    CHECK(w.dry == 0 && w.unsure == 0);
    Split wet = split();
    UnderSky(wet, sky, 15, need);
    CHECK(wet.now.size() == 2 && wet.now[1].first == 2 && wet.later.size() == 1 && wet.later[0].first == 1);
    Split white = split();
    w = UnderSky(white, snow, 15, need);
    CHECK(white.now.size() == 1 && w.unsure == 2);
    Split unread = split();
    w = UnderSky(unread, {}, 15, need);
    CHECK(unread.now.size() == 1 && unread.now[0].first == 0);
    CHECK(unread.tomorrow.size() == 1 && w.unsure == 2 && w.open == 2 && w.All() == 0);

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

    const std::vector<int> pages{7, 3, 9, 5};
    Split book = Classify(pages, 14, [](int i) { return i == 9 ? Months{0x4000u} : i == 3 ? Months{0u} : Months{0x10u, 0u, 0u}; });
    UnderSky(book, sky, 14, [](int) { return 7; });
    CHECK(book.now.size() == 1 && (book.absent == std::vector<int>{7, 3, 5}));
    std::vector<int> clears(24, 4);
    std::fill_n(clears.begin(), 5, 1);
    Split week = Classify({7, 3}, 14, [](int i) { return Months{i == 7 ? 0x10u : 0x4010u}; });
    UnderSky(week, clears, 14, [](int i) { return i; });
    CHECK(week.now.empty() && week.tomorrow.size() == 2 && week.tomorrow.front().first == 7);
    CHECK(HoursWord(0x7fff0u, true) == "4 - 19 Uhr" && HoursWord(0x7fff0u, false) == "4 AM - 7 PM");
    CHECK(HoursWord(0xe0fe0fu, true) == "9 - 16, 21 - 4 Uhr" && HoursWord(0xffffffu, true) == "Ganztägig");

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

    const auto till = [&](uint32_t own, const std::vector<int>& in, int n, int from, uint32_t tomorrow) {
        const Stay st = Next(Months{own, tomorrow, tomorrow}, n, in, from, from, from + 1);
        return st.all_day ? 24 : st.by_sky ? -1 : st.to % 24;
    };
    CHECK(till(All, white_noon, 3, 16, All) == -1);
    CHECK(till(All, white_noon, 3, 2, All) == -1);
    CHECK(till(All, white_noon, 3, 10, All) == 14);
    CHECK(till(All, white_noon, 4, 14, All) == 16);
    CHECK(till(All, wet_night, 4, 14, All) == 0);
    CHECK(till(0x7fff0u, sky, 7, 10, 0x7fff0u) == 19);
    CHECK(till(0xe0000fu, wet_dawn, 3, 22, 0xe0000fu) == 4);
    CHECK(till(0xff001fu, wet_dawn, 3, 22, 0xff001fu) == 5);
    CHECK(till(0xff00ffu, wet_dawn, 7, 22, 0xff00ffu) == 8);
    CHECK(till(0xff00ffu, wet_dawn, 3, 22, 0xff00ffu) == -1);

    constexpr uint32_t Gone = 0, Char = 0xff01ffu;
    CHECK(till(Char, wet_dawn, 7, 22, Char) == 9 && till(Char, wet_dawn, 7, 22, Gone) == 0);
    CHECK(till(Char, wet_dawn, 3, 22, Char) == -1 && till(Char, wet_dawn, 3, 22, Gone) == 0);
    CHECK(till(Char, wet_dawn, 7, 2, Gone) == 9);
    CHECK(till(All, wet_dawn, 7, 10, Gone) == 0 && till(All, white_noon, 3, 16, Gone) == 0);
    CHECK(till(0x7fff0u, sky, 7, 10, Gone) == 19);
    CHECK(till(All, sky, 7, 10, All) == 24 && till(Char, sky, 7, 17, Char) == 9);
    CHECK(till(All, sky, 7, 0, Gone) == 24 && till(All, sky, 7, 1, Gone) == 0 && till(All, sky, 7, 6, Gone) == 0);

    std::printf("%s\n", fails ? "FAIL" : "acnh_crit_sky_test ok");
    return fails ? 1 : 0;
}
