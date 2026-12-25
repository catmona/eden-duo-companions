// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>

#include "acnh_shops.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

using namespace acnh::shops;

namespace {
constexpr int Cranny = 0, Tailor = 1, Leif = 5;

bool Opens(int shop, Ordinance o, int h) {
    const auto before = Now(shop, o, h - 1, 59), at = Now(shop, o, h, 0);
    return before && at && !before->open && before->hour == h && at->open;
}
bool Closes(int shop, Ordinance o, int h) {
    const auto before = Now(shop, o, h - 1, 59), at = Now(shop, o, h, 0);
    return before && at && before->open && before->hour == h && before->left == 1 && !at->open;
}

void TheOrdinance() {
    CHECK(OrdinanceOf(0, 0) == Ordinance::None);
    CHECK(OrdinanceOf(1, 0) == Ordinance::EarlyBird);
    CHECK(OrdinanceOf(0, 1) == Ordinance::NightOwl);
    CHECK(OrdinanceOf(-1, 0) == Ordinance::Unknown && OrdinanceOf(0, -1) == Ordinance::Unknown);
    CHECK(OrdinanceOf(-1, 1) == Ordinance::Unknown);
}

void TheTwoShops() {
    CHECK(Opens(Cranny, Ordinance::None, 8) && Closes(Cranny, Ordinance::None, 22));
    CHECK(Opens(Cranny, Ordinance::EarlyBird, 7) && Closes(Cranny, Ordinance::EarlyBird, 22));
    CHECK(Opens(Cranny, Ordinance::NightOwl, 8) && Closes(Cranny, Ordinance::NightOwl, 23));
    CHECK(Opens(Tailor, Ordinance::None, 9) && Closes(Tailor, Ordinance::None, 21));
    CHECK(Opens(Tailor, Ordinance::EarlyBird, 8) && Closes(Tailor, Ordinance::EarlyBird, 21));
    CHECK(Opens(Tailor, Ordinance::NightOwl, 9) && Closes(Tailor, Ordinance::NightOwl, 22));
    CHECK(!Now(Cranny, Ordinance::None, 2, 0)->open && Now(Cranny, Ordinance::None, 2, 0)->hour == 8);
}

void NotRead() {
    CHECK(!Now(Cranny, Ordinance::Unknown, 12, 0));
    CHECK(!Now(Tailor, Ordinance::Unknown, 12, 0));
    CHECK(Now(Leif, Ordinance::Unknown, 12, 0)->open);
}

void HarvsPlazaNeverMoves() {
    for (int shop = 2; shop < 8; ++shop) {
        CHECK(HoursOf(shop, Ordinance::EarlyBird).open == kHours[static_cast<std::size_t>(shop)].open);
        CHECK(HoursOf(shop, Ordinance::NightOwl).close == kHours[static_cast<std::size_t>(shop)].close);
        CHECK(!Now(shop, Ordinance::None, 4, 59)->open && Now(shop, Ordinance::None, 5, 0)->open);
    }
}
} // namespace

int main() {
    TheOrdinance();
    TheTwoShops();
    NotRead();
    HarvsPlazaNeverMoves();
    std::printf("acnh shops: %s\n", fails ? "FAIL" : "all checks passed");
    return fails ? 1 : 0;
}
