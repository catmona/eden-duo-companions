// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include <set>
#include <string>

#include "acnh_guest.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

using namespace acnh::guest;

static bool here(const Stay& s, int h) {
    return s.At(h) == When::Here;
}

int main() {
    constexpr Stay all, jack{17, 0}, wisp{20, 5}, owl{20, 4}, daisy{5, 12}, tourney{5, 20};
    for (int h = 0; h < 24; ++h) {
        CHECK(here(all, h));
        CHECK(here(jack, h) == (h >= 17));
        CHECK(here(wisp, h) == (h >= 20 || h < 5));
        CHECK(here(owl, h) == (h >= 20 || h < 4));
        CHECK(here(daisy, h) == (h >= 5 && h < 12));
        CHECK(here(tourney, h) == (h >= 5 && h < 20));
    }
    CHECK(VisitorStay("boc").to == 12 && VisitorStay("tkkA").from == 5 && VisitorStay("tkkA").to == 0 && VisitorStay("gstA").from == 20);
    CHECK(here(VisitorStay("gulB"), 3) && here(VisitorStay("gulB"), 10) && here(VisitorStay("fox"), 23));
    CHECK(here(VisitorStay("skk"), 21) && VisitorStay("skk").At(22) == When::Gone && VisitorStay("slo").At(2) == When::Gone);
    CHECK(jack.At(10) == When::Later && jack.At(1) == When::Gone && daisy.At(3) == When::Gone && owl.At(4) == When::Gone);
    std::set<std::string_view> ev;
    for (const Host& h : Hosts)
        CHECK(ev.insert(h.event).second && h.who.size() == 3);

    CHECK(Pick({}, 10) == -1);
    CHECK(Pick({{"fox"}}, 10) == 0);
    CHECK(Pick({{"boc", daisy}}, 11) == 0 && Pick({{"boc", daisy}}, 12) == -1);
    CHECK(Pick({{"boc", daisy, true}}, 11) == 0 && Pick({{"boc", daisy, true}}, 15) == -1);
    CHECK(Pick({{"fox", all, true}, {"ows", owl}}, 10) == 0 && Pick({{"fox", all, true}, {"ows", owl}}, 21) == 1);
    CHECK(Pick({{"pkn", jack}, {"skk"}}, 10) == 1 && Pick({{"pkn", jack}, {"skk"}}, 18) == 0);
    CHECK(Pick({{"pkn", jack, true}, {"skk", all, true}}, 18) == 0);

    {
        const Listed day = List({{"boc", daisy, true}, {"skk", {5, 22}}, {"pkn", jack}, {"hgh", {5, 22}, true}}, 23, 6);
        CHECK(day.show.size() == 3 && day.all == 3 && day.done == 2 && day.more == 0 && day.show[1].who == "pkn");
        CHECK(List({{"boc", daisy}}, 3, 6).show.empty() && List({{"pkn", jack}}, 10, 6).show.size() == 1);
        const Listed full = List({{"a", all, true}, {"b"}, {"c"}, {"d"}, {"e"}, {"f"}, {"g"}, {"h"}}, 10, 6);
        CHECK(full.show.size() == 6 && full.more == 3 && full.all == 8 && full.done == 1 && full.show[0].who == "b");
        CHECK(List({{"a"}, {"b"}, {"c"}, {"d"}, {"e"}, {"f"}}, 10, 6).more == 0);
    }
    CHECK(TileScale(79) == 1000 && TileScale(100) == 1000 && TileScale(110) == 870 && TileScale(112) == 800);
    for (int w = 60; w <= 114; ++w)
        CHECK(w * TileScale(w) / 1000 <= (w > TileRoom ? 96 : TileRoom));
    CHECK(TileClear(95, 75) && TileClear(109, 37) && TileClear(114, 80));
    CHECK(!TileClear(95, 101) && TileClear(114, 104) && TileClear(79, 101));
    {
        using X = std::vector<long>;
        CHECK((Seats({{63}, {40}, {90}, {68}, {56}}, 3, 170, 260) == X{85, 170, 255, 128, 213}));
        const X six = Seats({{50, 72}, {94}, {79, 88}, {94}, {72}, {53}}, 3, 170, 260);
        CHECK(six[1] - six[0] == six[2] - six[1] && six[4] - six[3] == six[5] - six[4] && six[1] - six[0] <= six[4] - six[3] + 4);
        CHECK(six[0] - 36 >= 36 && six[2] + 44 <= 304 && six[3] - 47 >= 40 && six[5] + 35 <= 300);
        const X wide = Seats({{100}, {80}, {50}, {60}, {60}, {60}}, 3, 170, 260);
        CHECK(wide[0] - 50 >= 40 && wide[2] + 35 <= 300 && wide[1] - wide[0] == 95);
    }
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
