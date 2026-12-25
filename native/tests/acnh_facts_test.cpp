// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include <vector>

#include "acnh_facts.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

using namespace acnh::facts;

namespace {
std::vector<int> Dry() {
    return std::vector<int>(24, 1);
}
std::vector<int> With(int from, int to, int type) {
    auto v = Dry();
    for (int h = from; h != to; h = (h + 1) % 24)
        v[static_cast<std::size_t>(h)] = type;
    return v;
}

void InterestCap() {
    CHECK(Interest(0) == 0);
    CHECK(Interest(-1) == 0);
    CHECK(Interest(1'999) == 0);
    CHECK(Interest(1'385'000) == 692);
    CHECK(Interest(19'998'000) == 9'999);
    CHECK(Interest(20'000'000) == 9'999);
    CHECK(Interest(999'999'999) == 9'999);
}

void NextPayment() {
    CHECK(FirstAfter(12, 31, 31).month == 1 && FirstAfter(12, 31, 31).days == 1);
    CHECK(FirstAfter(1, 1, 31).month == 2 && FirstAfter(1, 1, 31).days == 31);
    CHECK(FirstAfter(2, 29, 29).month == 3 && FirstAfter(2, 29, 29).days == 1);
    CHECK(FirstAfter(2, 28, 29).days == 2);
}

void SnowIsNoRain() {
    CHECK(Fallen(4, true) == 6 && Fallen(5, true) == 7);
    CHECK(Fallen(4, false) == 4 && Fallen(5, false) == 5);
    CHECK(Fallen(3, true) == 3 && Fallen(6, true) == 6);
    CHECK(Rain(4) && Rain(5) && !Rain(6) && !Rain(7) && !Rain(3));
    CHECK(Snow(6) && Snow(7) && !Snow(5));
    CHECK(Wet(4) && Wet(7) && !Wet(3));
}

void TheSky() {
    CHECK(Read({}, 10).now == -1);
    const auto morning = With(8, 11, 4);
    CHECK(!Read(morning, 7).fell && Read(morning, 7).next == 8);
    CHECK(Rain(Read(morning, 10).now) && Read(morning, 10).fell && Read(morning, 10).next == 11);
    CHECK(!Wet(Read(morning, 11).now) && Read(morning, 11).fell && Read(morning, 11).next == -1);
    CHECK(Read(morning, 2).fell && !Wet(Read(morning, 2).now));

    const auto late = With(2, 4, 6);
    CHECK(Read(late, 22).next == 2 && Snow(Read(late, 22).next_type) && !Read(late, 22).same);
    CHECK(Read(late, 1).next == 2);
    CHECK(Read(late, 3).fell && Read(late, 3).next == 4);
    CHECK(Read(late, 4).next == -1 && Read(late, 4).same);
    CHECK(!Read(late, 5).fell && Read(late, 5).next == 2);

    const auto dawn = With(5, 7, 5);
    CHECK(Read(dawn, 4).next == -1 && Read(dawn, 4).same);
    CHECK(Rain(Read(dawn, 5).now));

    CHECK(Read(Dry(), 5).same && Read(Dry(), 4).same);
    CHECK(Read(With(9, 10, 2), 8).same == false && Read(With(9, 10, 2), 8).next == -1);
}

void InThisWeather() {
    for (int t = 0; t < 8; ++t)
        CHECK(MayAppear(7, t) == May::Yes);
    CHECK(MayAppear(7, -1) == May::Yes);
    CHECK(MayAppear(3, 1) == May::Yes && MayAppear(3, 4) == May::No);
    CHECK(MayAppear(4, 1) == May::No && MayAppear(4, 5) == May::Yes);
    CHECK(MayAppear(3, 6) == May::Unknown && MayAppear(4, 7) == May::Unknown);
    CHECK(MayAppear(3, -1) == May::Unknown && MayAppear(-1, 1) == May::Unknown);
}

void EventHours() {
    CHECK(PartOf(9, 18, 5) == Part::Before && PartOf(9, 18, 8) == Part::Before);
    CHECK(PartOf(9, 18, 9) == Part::On && PartOf(9, 18, 17) == Part::On);
    CHECK(PartOf(9, 18, 18) == Part::Over && PartOf(9, 18, 4) == Part::Over);
    CHECK(PartOf(17, 0, 23) == Part::On && PartOf(17, 0, 0) == Part::Over);
    CHECK(PartOf(23, 2, 22) == Part::Before && PartOf(23, 2, 1) == Part::On && PartOf(23, 2, 2) == Part::Over);
    CHECK(PartOf(5, 5, 5) == Part::On && PartOf(5, 5, 4) == Part::On);
}
void TurnipHalves() {
    CHECK(TurnipHalf(0, 9) == -1);
    CHECK(TurnipHalf(1, 5) == 0);
    CHECK(TurnipHalf(1, 11) == 0);
    CHECK(TurnipHalf(1, 12) == 1);
    CHECK(TurnipHalf(1, 23) == 1);
    CHECK(TurnipHalf(1, 4) == 1);
    CHECK(TurnipHalf(6, 11) == 10);
    CHECK(TurnipHalf(6, 0) == 11);
}

void HowLong() {
    const std::vector<int> all(24, 5);
    for (int h = 0; h < 24; ++h)
        CHECK(HeldFor(all, h) == (h >= 5 && h < 19 ? Held::Day : Held::Night));
    std::vector<int> eve(24, 4);
    for (int h = 8; h < 12; ++h)
        eve[static_cast<std::size_t>(h)] = 2;
    CHECK(HeldFor(eve, 12) == Held::RestOfDay && HeldFor(eve, 18) == Held::RestOfDay);
    CHECK(HeldFor(eve, 19) == Held::Night && HeldFor(eve, 4) == Held::Night);
    std::vector<int> late(24, 3);
    for (int h = 1; h < 5; ++h)
        late[static_cast<std::size_t>(h)] = 4;
    CHECK(HeldFor(late, 1) == Held::RestOfNight && HeldFor(late, 4) == Held::RestOfNight);
    std::vector<int> heavier(24, 6);
    heavier[17] = 7;
    CHECK(HeldFor(heavier, 18) == Held::RestOfDay && HeldFor(heavier, 20) == Held::Night);
    std::vector<int> stars(24, 0);
    stars[21] = 1;
    CHECK(HeldFor(stars, 22) == Held::Night && HeldFor(stars, 5) == Held::Day);
    stars[12] = 1;
    CHECK(HeldFor(stars, 13) == Held::RestOfDay && HeldFor(stars, 22) == Held::Night);
    CHECK(HeldFor({}, 12) == Held::RestOfDay && !Dark(18) && Dark(19) && Dark(5) && !Dark(6));
    std::vector<int> mixed(24, 1);
    mixed[9] = mixed[16] = 0;
    CHECK(HeldFor(mixed, 14) == Held::RestOfDay && HeldFor(mixed, 14, true) == Held::Day);
    CHECK(SkyWord(1, 14, true) == SkyWord(0, 14, true) && SkyWord(1, 14) != SkyWord(0, 14));
}
} // namespace

int main() {
    {
        auto v = With(12, 14, 4);
        for (int h : {14, 15, 16})
            v[static_cast<std::size_t>(h)] = 5;
        Sky k = Read(v, 12);
        CHECK(k.now == 4 && !k.same && k.next == 17 && k.turn == 14 && k.turn_type == 5);
        k = Read(v, 15);
        CHECK(k.now == 5 && k.next == 17 && k.turn == -1);
        k = Read(v, 9);
        CHECK(k.next == 12 && k.turn == -1);
        std::vector<int> all(24, 4);
        for (int h = 14; h < 24; ++h)
            all[static_cast<std::size_t>(h)] = 5;
        k = Read(all, 9);
        CHECK(k.next == -1 && !k.same && k.turn == 14 && k.turn_type == 5);
        k = Read(all, 20);
        CHECK(k.next == -1 && k.turn == 0 && k.turn_type == 4);
        CHECK(Interest(MostInterest * 2000) == MostInterest && Interest(MostInterest * 2000 - 1) < MostInterest);
    }
    InterestCap();
    NextPayment();
    SnowIsNoRain();
    TheSky();
    HowLong();
    InThisWeather();
    EventHours();
    TurnipHalves();
    std::printf("acnh facts: %s\n", fails ? "FAIL" : "all checks passed");
    return fails ? 1 : 0;
}
