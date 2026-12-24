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
    const auto of = [](uint32_t is, uint32_t next, uint32_t after) { return [=](int) { return Months{is, next, after}; }; };
    const auto never = [](int, int) { return 0u; };
    const auto is = [](const Lists& s, std::vector<int> now, std::vector<int> soon) {
        std::vector<int> at;
        for (const Soon& c : s.soon)
            at.push_back(c.i);
        return s.now == now && at == soon;
    };
    const std::vector<int> three{0, 1, 2};
    Lists s = Sort(three, 6, 10, sky, of(All, All, All), need, never);
    CHECK(is(s, {0, 1}, {2}) && s.soon[0].when == When::Today && s.soon[0].at == 14 && s.dry == 0 && s.wet == 0 && s.unsure == 0);
    s = Sort(three, 6, 15, sky, of(All, All, All), need, never);
    CHECK(is(s, {0, 2}, {1}) && s.soon[0].when == When::Today && s.soon[0].at == 17);
    s = Sort(three, 6, 15, snow, of(All, All, All), need, never);
    CHECK(is(s, {0}, {1, 2}) && s.unsure == 2 && s.soon[0].when == When::Weather && s.soon[0].at == 15);
    s = Sort(three, 6, 15, {}, of(All, All, All), need, never);
    CHECK(is(s, {0}, {1, 2}) && s.unsure == 2 && s.dry == 0 && s.wet == 0 && s.soon[1].when == When::Weather);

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

    s = Sort({1}, 6, 10, sky, of(1u << 15, 0, 0), need, never);
    CHECK(is(s, {}, {}) && s.dry == 0 && s.this_month == 1);
    // WHY: the wasp, the ant and the fly have no hour in any month of InsectAppearParam: a tree, old turnips or trash bring them, on any day
    const Months any = MonthsOn(6, 14, 30, [](int) { return 0u; });
    CHECK(any.any && any.Out(3) && any.Out(30) && any.Out(70) && !(any.is | any.next | any.after));
    CHECK(!MonthsOn(6, 14, 30, [](int mo) { return mo == 1 ? 1u : 0u; }).any);
    CHECK(Next(any, 7, sky, 14, 14, 24).any && Next(any, 7, sky, 14, 14, 24).all_day && !Next(Months{All}, 7, sky, 14, 14, 24).any);
    s = Sort({1}, 6, 10, sky, [&](int) { return any; }, [](int) { return 7; }, never);
    CHECK(is(s, {1}, {}) && s.this_month == 1);
    s = Sort({1}, 6, 10, sky, of(0, 0, 0), need, never);
    CHECK(is(s, {}, {}) && s.this_month == 0);
    // WHY: only when dry weather is all that every one of them waits for may a page say so
    const auto dry_day = [&](int i) { return i == 2 ? Months{1u << 20} : Months{0x7fff0}; };
    s = Sort({1}, 6, 15, sky, dry_day, [](int) { return 3; }, never);
    CHECK(is(s, {}, {1}) && s.AllDry(1));
    s = Sort({1, 2}, 6, 15, sky, dry_day, [](int) { return 3; }, never);
    CHECK(is(s, {}, {1, 2}) && !s.AllDry(2));
    s = Sort({1}, 6, 10, sky, of(1u << 15, 1u << 15, 1u << 15), need, never);
    CHECK(is(s, {}, {1}) && s.soon[0].when == When::Weather && s.soon[0].at == 39);

    const auto pages = [](int i, int mo) { return i == 9 || (i == 3 && mo == 9) || (i == 7 && mo == 7) || (i == 5 && mo == 6) ? 0x4000u : 0u; };
    s = Sort({7, 3, 9, 5}, 6, 14, sky, [&](int i) { return Months{pages(i, 6)}; }, [](int) { return 7; }, pages);
    CHECK(is(s, {9, 5}, {7, 3}) && s.soon[0].month == 7 && s.soon[1].month == 9 && s.soon[1].hours == 0x4000u);
    std::vector<int> clears(24, 4);
    std::fill_n(clears.begin(), 5, 1);
    s = Sort({7, 3}, 6, 14, clears, [](int i) { return Months{i == 7 ? 0x10u : 0x4010u}; }, [](int i) { return i; }, never);
    CHECK(is(s, {}, {7, 3}) && s.soon[0].when == When::Clock && s.soon[0].at == 28 && s.soon[1].when == When::Clock && s.soon[1].at == 28);
    CHECK(HoursWord(0x7fff0u, true) == "4 - 19 Uhr" && HoursWord(0x7fff0u, false) == "4 AM - 7 PM");
    CHECK(HoursWord(0xe0fe0fu, true) == "9 - 16, 21 - 4 Uhr" && HoursWord(0xffffffu, true) == "Ganztägig");

    s = Sort({0, 1}, 6, 4, std::vector<int>(24, 1), [](int i) { return Months{i ? 0x7ffe0u : 0xffffffu}; }, need, never);
    CHECK(is(s, {0}, {1}) && s.unsure == 0 && s.dry == 0 && s.soon[0].when == When::Weather && s.soon[0].at == 5);
    s = Sort({2}, 6, 20, {}, of(All, All, All), need, never);
    CHECK(is(s, {}, {2}) && s.unsure == 1 && s.wet == 0);
    s = Sort({1}, 6, 10, std::vector<int>(24, 4), of(All, All, All), need, never);
    CHECK(is(s, {}, {1}) && s.dry == 1 && s.wet == 0 && s.soon[0].when == When::Weather && s.soon[0].at == 29);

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
    s = Sort({1}, 6, 14, white_noon, of(All, All, All), need, never);
    CHECK(is(s, {}, {1}) && s.unsure == 1 && s.dry == 0 && s.soon[0].when == When::Today && s.soon[0].at == 16);
    white_noon[14] = 4, white_noon[15] = 5;
    s = Sort({1}, 6, 14, white_noon, of(All, All, All), need, never);
    CHECK(is(s, {}, {1}) && s.unsure == 0 && s.dry == 0 && s.soon[0].at == 16);

    const auto word = [&](const Months& m, int n, const std::vector<int>& in, int h, bool de, Been been = Been::Unknown) {
        const Lists l = Sort({0}, 6, h, in, [&](int) { return m; }, [&](int) { return n; }, [](int, int mo) { return mo == 9 ? 1u : 0u; });
        return l.soon.empty() ? std::string{} : SoonWord(l.soon[0], m, n, in, h, "Sept.", been, de);
    };
    const std::vector<int> fair(24, 1), pours(24, 4);
    CHECK(word(Months{0u, All, All}, 7, fair, 21, false) == "From midnight" && word(Months{0u, All, All}, 7, fair, 21, true) == "Ab Mitternacht");
    CHECK(word(Months{0u, day, day}, 7, fair, 0, false) == "Tomorrow 4 AM" && word(Months{0u, day, day}, 7, fair, 23, true) == "Morgen 4 Uhr");
    CHECK(word(Months{All}, 4, fair, 12, false) == "Only in rain" && word(Months{All}, 4, {}, 12, true) == "Nur bei Regen");
    CHECK(word(Months{All}, 3, pours, 12, false) == "Only when dry" && word(Months{All}, 3, {}, 12, true) == "Nur ohne Regen");
    CHECK(word(Months{All}, 3, snow, 12, false) == "Maybe in snow" && word(Months{All}, 4, snow, 12, true) == "Bei Schnee vielleicht");
    CHECK(word(Months{0u, All, All}, 4, fair, 12, false) == "Tomorrow, only in rain" && word(Months{0u, day & ~0x1fu, day}, 3, fair, 12, true) == "Morgen, nur ohne Regen");
    CHECK(word(Months{0u}, 7, fair, 12, false) == "From Sept." && word(Months{0u}, 7, fair, 12, true) == "Ab Sept.");
    CHECK(word(Months{0u}, 7, fair, 12, false, Been::Yes) == "Back in Sept." && word(Months{0u}, 7, fair, 12, true, Been::Yes) == "Wieder ab Sept.");
    CHECK(word(Months{0u}, 7, fair, 12, false, Been::No) == "New in Sept." && word(Months{0u}, 7, fair, 12, true, Been::No) == "Neu ab Sept.");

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

    using acnh::critday::LeadWord;
    using acnh::critday::Mark;
    CHECK(LeadWord(Mark::RainEnds, 16, false).full == "When the rain stops, 4 PM" && LeadWord(Mark::RainEnds, 16, false).brief == "From 4 PM");
    CHECK(LeadWord(Mark::Rain, 14, true).full == "Wenn der Regen beginnt, 14 Uhr" && LeadWord(Mark::Rain, 14, true).brief == "Ab 14 Uhr");
    CHECK(LeadWord(Mark::Snow, 16, false).full == "From 4 PM, maybe sooner in snow");

    using acnh::critday::LastDays;
    CHECK(LastDays(7, false).empty() && LastDays(-1, true).empty() && LastDays(6, false) == "6 days left" && LastDays(3, true) == "noch 3 Tage");
    CHECK(LastDays(1, false) == "1 day left" && LastDays(1, true) == "noch 1 Tag" && LastDays(0, false) == "Last day today" && LastDays(0, true) == "Heute letzter Tag");

    std::printf("%s\n", fails ? "FAIL" : "acnh_crit_sky_test ok");
    return fails ? 1 : 0;
}
