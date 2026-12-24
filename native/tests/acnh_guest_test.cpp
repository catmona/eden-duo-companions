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

int main() {
    constexpr Stay all, jack{17, 0}, wisp{19, 5}, owl{20, 4}, daisy{5, 12}, tourney{5, 20};
    for (int h = 0; h < 24; ++h) {
        CHECK(all.Now(h));
        CHECK(jack.Now(h) == (h >= 17));
        CHECK(wisp.Now(h) == (h >= 19 || h < 5));
        CHECK(owl.Now(h) == (h >= 20 || h < 4));
        CHECK(daisy.Now(h) == (h >= 5 && h < 12));
        CHECK(tourney.Now(h) == (h >= 5 && h < 20));
    }
    CHECK(VisitorStay("boc").to == 12 && VisitorStay("tkkA").from == 18 && VisitorStay("gstA").from == 19);
    CHECK(VisitorStay("gulB").Now(3) && VisitorStay("gulB").Now(10) && VisitorStay("fox").Now(23));
    std::set<std::string_view> ev;
    for (const Host& h : Hosts)
        CHECK(ev.insert(h.event).second && h.who.size() == 3);

    CHECK(Pick({}, 10) == -1);
    CHECK(Pick({{"fox"}}, 10) == 0);
    CHECK(Pick({{"boc", daisy}}, 11) == 0 && Pick({{"boc", daisy}}, 12) == -1);
    CHECK(Pick({{"boc", daisy, true}}, 15) == 0);
    CHECK(Pick({{"fox", all, true}, {"ows", owl}}, 10) == 0 && Pick({{"fox", all, true}, {"ows", owl}}, 21) == 1);
    CHECK(Pick({{"pkn", jack}, {"skk"}}, 10) == 1 && Pick({{"pkn", jack}, {"skk"}}, 18) == 0);
    CHECK(Pick({{"pkn", jack, true}, {"skk", all, true}}, 18) == 0);

    CHECK(TileShift(79) == 0 && TileShift(95) == 0 && TileShift(100) == 0);
    CHECK(TileShift(101) == 1 && TileShift(109) == 5 && TileShift(119) == 10);
    CHECK(TileClear(95, 75) && TileClear(109, 37) && TileClear(119, 37));
    CHECK(!TileClear(95, 101) && !TileClear(110, 101) && TileClear(79, 101));
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
