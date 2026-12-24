// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>

#include "acnh_chk_pop.h"
#include "acnh_field_watch.h"

using acnh::chk_pop::Auto;
using acnh::chk_pop::None;
using acnh::chk_pop::Wrap;

static int fails = 0;
#define CHECK(...)                                                                                   \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #__VA_ARGS__);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

constexpr uint32_t Isle = 77 << 10 | 5, Other = 77 << 10 | 6;

static int64_t Age(int64_t stamp, uint64_t now) {
    return stamp == None ? 1000000000 : static_cast<int64_t>(now % Wrap) - stamp;
}

static bool Pops(int64_t stamp, uint64_t now) {
    const int64_t a = Age(stamp, now);
    return a >= 0 && a < acnh::chk_pop::PopMs;
}

static void DonePopsOnce() {
    Auto c{false, false, 0, 1000};
    const uint64_t t = 5000;
    CHECK(Age(c.Step(true, t), t) == 0);
    CHECK(Age(c.Step(true, t + 300), t + 300) == 300);
}

static void PopNeverReplaysAfterTheWrap() {
    Auto c{false, false, 0, 1000};
    const uint64_t t = 5000;
    c.Step(true, t);
    CHECK(!Pops(c.Step(true, t + 5000), t + 5000));
    CHECK(!Pops(c.Step(true, t + Wrap), t + Wrap));
    CHECK(!Pops(c.Step(true, t + Wrap + 100), t + Wrap + 100));
    CHECK(!Pops(c.Step(true, t + 3 * Wrap + 1), t + 3 * Wrap + 1));
}

static void PopAcrossTheWrapKeepsItsAge() {
    Auto c{false, false, 0, 0};
    const uint64_t t = 7 * Wrap - 100;
    CHECK(Age(c.Step(true, t), t) == 0);
    CHECK(Age(c.Step(true, t + 300), t + 300) == 300);
}

static void StampEndsAfterItsCurve() {
    using acnh::chk_pop::Stamp;
    const uint64_t at = 3 * Wrap - 50;
    CHECK(Stamp(at, at + 100, 4400, 0) == static_cast<int64_t>((at + 100) % Wrap) - 100);
    CHECK(Age(Stamp(at, at + 100, 4400, 0), at + 100) == 100);
    CHECK(Stamp(at, at + 4400, 4400, 0) == 0);
}

static void FlipTooSoonAfterOpenDoesNotPop() {
    Auto c{true, false, 0, 0};
    c.Step(false, 10000);
    CHECK(c.Step(true, 11000) == None);
}

static void PopAcrossTheWrapChangesItsKey() {
    using acnh::chk_pop::Key;
    Auto c{false, false, 0, 0};
    const uint64_t t = 4 * Wrap - 200;
    c.Step(true, t);
    CHECK(c.Live(t + 100) && c.Live(t + 300));
    CHECK(Key(c.Live(t + 100), t + 100) != Key(c.Live(t + 300), t + 300));
    CHECK(Key(c.Live(t + 300), t + 300) != 0);
    CHECK(Key(c.Live(t + 400), t + 400) == Key(c.Live(t + 300), t + 300));
    CHECK(Key(c.Live(t + 800), t + 800) == 0);
}

static void HandTickCountsOnItsOwnDay() {
    using acnh::chk_pop::Ticked;
    CHECK(Ticked(20794LL * 100000000 + 86403000, 20794));
    CHECK(Ticked(20794LL * 100000000, 20794));
    CHECK(!Ticked(20793LL * 100000000 + 99999999, 20794));
    CHECK(!Ticked(0, 20794));
    CHECK(!Ticked(0, 0));
}

static void AReportFillsTheHandTicksFirst() {
    using acnh::chk_pop::Places;
    using Row = std::vector<bool>;
    const Row none(5, false), fourth{false, false, false, true, false};
    CHECK(Places(none, fourth, 0) == none);
    CHECK(Places(none, fourth, 1) == fourth);
    CHECK(Places(fourth, fourth, 2) == Row{true, false, false, true, false});
    CHECK(Places(none, none, 2) == Row{true, true, false, false, false});
    CHECK(Places({true, false, false, false, false}, fourth, 1) == Row{true, false, false, false, false});
    CHECK(Places({true, false, false, false, false}, fourth, 2) == Row{true, false, false, true, false});
    CHECK(Places({true, true, false, false, false}, none, 1) == Row{true, false, false, false, false});
    CHECK(Places({}, fourth, 9) == Row(5, true));
    CHECK(Places({}, {}, 1).empty());
}

static void ARestartKeepsTheFilledPlaces() {
    using acnh::chk_pop::Kept;
    using Row = std::vector<bool>;
    const int64_t day = 20794;
    const Row none(5, false), fourth{false, false, false, true, false}, both{true, false, false, true, false};
    Kept before;
    CHECK(before.Save() == 0);
    CHECK(before.Fill(day, Isle, 11, none, true, 1) == Row{true, false, false, false, false});
    CHECK(before.Fill(day, Isle, 11, fourth, false, 0) == none);
    CHECK(before.Fill(day, Isle, 11, fourth, true, 1) == Row{true, false, false, false, false});
    Kept after;
    after.Load(before.Save());
    CHECK(after.Fill(day, Isle, 11, fourth, true, 1) == Row{true, false, false, false, false});
    CHECK(after.Fill(day, Isle, 11, fourth, true, 2) == both);
    CHECK(after.Fill(day, Isle, 4, none, true, 1) == Row{true, false, false, false, false});
    CHECK(after.Fill(day, Isle, 11, none, true, 2) == both);
    CHECK(after.Save() > 0 && after.Save() < (int64_t{1} << 51));
    Kept next;
    next.Load(after.Save());
    CHECK(next.Fill(day + 1, Isle, 11, fourth, true, 1) == fourth);
    next.Load(after.Save());
    CHECK(next.Fill(day + 1, Isle, 11, none, true, 1) == fourth);
    Kept late;
    CHECK(late.Fill(day, Isle, 11, fourth, true, 1) == fourth);
    late.Load(before.Save());
    CHECK(late.Fill(day, Isle, 11, fourth, true, 1) == Row{true, false, false, false, false});
    CHECK(late.Fill(0, Isle, 11, fourth, true, 1) == none);
    CHECK(late.Fill(day, Isle, 11, fourth, true, 1) == Row{true, false, false, false, false});
}

static void TheFilledPlacesBelongToOneIsland() {
    using acnh::chk_pop::Kept;
    using Row = std::vector<bool>;
    const int64_t day = 20794;
    const Row none(5, false), fourth{false, false, false, true, false}, first{true, false, false, false, false};
    Kept a;
    CHECK(a.Fill(day, Isle, 4, none, true, 1) == first);
    CHECK(a.Fill(day, 0, 4, fourth, true, 1) == first);
    CHECK(a.Fill(day, Other, 4, fourth, false, 0) == none);
    CHECK(a.Fill(day, Isle, 4, fourth, true, 1) == first);
    const int64_t kept = a.Save();
    CHECK(kept > 0 && kept < int64_t{1} << 51);
    CHECK(a.Fill(day, Other, 4, fourth, true, 1) == fourth);
    Kept b;
    b.Load(kept);
    CHECK(b.Fill(day, Other, 4, fourth, true, 1) == fourth);
    Kept c;
    CHECK(c.Fill(day, Other, 4, fourth, true, 1) == fourth);
    c.Load(kept);
    CHECK(c.Fill(day, Other, 4, none, true, 1) == fourth);
}

static void AtFiveTheOldCountsAreNotTheNewDays() {
    using acnh::chk_pop::Kept;
    using acnh::field_watch::Tiles;
    using acnh::field_watch::Watch;
    using Row = std::vector<bool>;
    const int64_t day = 20794;
    const Row none(5, false), fourth{false, false, false, true, false};
    const Tiles five{.valid = true, .rocks = 5}, one{.valid = true, .rocks = 1};
    Watch w;
    Kept k;
    const auto fill = [&](int64_t today, uint32_t island, const Row& hand) {
        const auto c = w.Counts(today, island);
        return k.Fill(today, island, 4, hand, c.ok_rocks, c.rocks);
    };
    w.Update(day, day, Isle, true, five);
    CHECK(fill(day, Isle, none) == Row(5, true));
    CHECK(fill(day, 0, none) == Row(5, true));
    CHECK(fill(day + 1, Isle, none) == none);
    CHECK(fill(day + 1, Isle, fourth) == none);
    w.Update(day + 1, day, Isle, true, five);
    CHECK(fill(day + 1, Isle, fourth) == none);
    w.Update(day + 1, day + 1, Isle, true, one);
    CHECK(fill(day + 1, Isle, fourth) == fourth);
    CHECK(fill(day + 1, Other, fourth) == none);
    w.Update(day + 1, day + 1, Other, true, one);
    CHECK(fill(day + 1, Other, none) == Row{true, false, false, false, false});
}

int main() {
    DonePopsOnce();
    PopNeverReplaysAfterTheWrap();
    PopAcrossTheWrapKeepsItsAge();
    FlipTooSoonAfterOpenDoesNotPop();
    StampEndsAfterItsCurve();
    PopAcrossTheWrapChangesItsKey();
    HandTickCountsOnItsOwnDay();
    AReportFillsTheHandTicksFirst();
    ARestartKeepsTheFilledPlaces();
    TheFilledPlacesBelongToOneIsland();
    AtFiveTheOldCountsAreNotTheNewDays();
    if (fails)
        return 1;
    std::printf("acnh_chk_pop_test: ok\n");
    return 0;
}
