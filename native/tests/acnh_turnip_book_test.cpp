// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The turnip book (acnh_turnip_book.h) and the forecast's week-to-week prior (acnh_turnips.h Transition).
// Build: clang++ -std=c++20 -I native/modules native/tests/acnh_turnip_book_test.cpp native/modules/acnh_turnips.cpp

#include <cstdio>
#include <cstdlib>

#include "acnh_turnip_book.h"
#include "acnh_turnips.h"

using namespace acnh::turnips;

static int fails = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                    \
            ++fails;                                                                                                   \
        }                                                                                                              \
    } while (0)

static Book Loaded(const Book& from) {
    Book b;
    int slot = Book::FirstSlot;
    for (int i = 0; slot != 0; ++i)
        slot = b.Load(slot, from.loaded ? from.Value(i) : 0);
    return b;
}

int main() {
    // packing keeps every field, a loss too
    BookWeek w;
    w.week = 2971;
    w.buy = 96;
    w.best = 538;
    w.half = 5;
    w.pattern = LargeSpike;
    w.count = 400;
    w.profit = -12345;
    w.sold = 3;
    BookWeek r;
    r.UnpackA(w.PackA());
    r.UnpackB(w.PackB());
    CHECK(r.week == 2971 && r.buy == 96 && r.best == 538 && r.half == 5 && r.pattern == LargeSpike);
    CHECK(r.count == 400 && r.profit == -12345 && r.sold == 1);
    CHECK(w.PackA() < (int64_t{1} << 51) && w.PackB() < (int64_t{1} << 51));

    // nothing is seen before the kept values are in; then a week with a sale in the shop
    Book b;
    std::array<int, 12> price{};
    b.See(2971, -1, 96, price, 1, 400, false);
    CHECK(b.cur.Empty());
    b = Loaded(Book{});
    CHECK(b.loaded && b.cur.Empty());
    b.See(2971, -1, 96, price, LargeSpike, 400, false); // the island is not told yet: nothing is recorded
    CHECK(b.cur.Empty());
    b.Island(Book::IslandOf(0x12345678));
    CHECK(b.island >= 1 && b.island <= 511 && Book::IslandOf(0) == 0);
    b.See(2971, -1, 96, price, LargeSpike, 400, false);
    CHECK(b.cur.week == 2971 && b.cur.buy == 96 && b.cur.count == 400 && b.cur.pattern == LargeSpike);
    price[5] = 538;
    b.See(2971, 5, 96, price, LargeSpike, 400, false); // outside: no sale
    b.See(2971, 5, 96, price, LargeSpike, 400, true);  // walks in
    CHECK(b.cur.best == 0);
    b.See(2971, 5, 96, price, LargeSpike, 0, true); // sells all
    CHECK(b.cur.best == 538 && b.cur.half == 5 && b.cur.profit == 400 * (538 - 96));
    b.See(2971, 5, 96, price, LargeSpike, 0, false);
    b.See(2971, 5, 96, price, LargeSpike, 0, true); // back in, nothing left: no second sale
    CHECK(b.cur.profit == 400 * (538 - 96));

    // over a restart, then the next week: last week's pattern for the odds
    Book c = Loaded(b);
    c.Island(b.island); // every tick tells the book its island first
    CHECK(c.cur.week == 2971 && c.cur.profit == b.cur.profit && c.cur.best == 538);
    std::array<int, 12> none{};
    c.See(2972, -1, 101, none, Fluctuating, 0, false);
    CHECK(c.past[0].week == 2971 && c.cur.week == 2972 && c.LastPattern() == LargeSpike);
    c.See(2974, -1, 99, none, Decreasing, 0, false); // a week skipped: last week not seen
    CHECK(c.past[0].week == 2972 && c.past[1].week == 2971 && c.LastPattern() == -1);

    // another island: its weeks leave the book, the first island's weeks come back only as far as the flags kept them
    const int isl_a = c.island;
    const int isl_b = isl_a % 511 + 1;
    CHECK(c.cur.island == isl_a && c.past[0].island == isl_a);
    Book d = Loaded(c);
    CHECK(d.island == 0 && d.cur.island == isl_a);
    d.Island(isl_a);
    CHECK(d.cur.island == isl_a && d.past[0].island == isl_a && d.past[1].island == isl_a); // packing keeps the island
    d.Island(isl_a); // the same island again: nothing leaves
    CHECK(d.cur.week == 2974 && d.past[0].week == 2972 && d.past[1].week == 2971);
    d.Island(isl_b);
    CHECK(d.cur.Empty() && d.past[0].Empty() && d.past[1].Empty() && d.LastPattern() == -1);
    d.See(2974, -1, 77, none, SmallSpike, 5, false);
    CHECK(d.cur.week == 2974 && d.cur.buy == 77 && d.cur.island == isl_b && d.past[0].Empty());

    // weeks kept before islands were told apart (island 0) belong to the first island seen
    BookWeek old;
    old.week = 2970;
    old.buy = 90;
    CHECK(old.island == 0 && old.PackA() >> 42 == 0);
    Book e;
    e.Load(Book::FirstSlot, 0); // cur A
    e.Load(Book::FirstSlot + 1, 0);
    e.Load(Book::FirstSlot + 2, old.PackA());
    e.Load(Book::FirstSlot + 3, old.PackB());
    for (int s2 = Book::FirstSlot + 4; s2 < Book::FirstSlot + Book::Flags; ++s2)
        e.Load(s2, 0);
    CHECK(e.loaded && e.past[0].week == 2970 && e.past[0].island == 0);
    e.Island(isl_a);
    CHECK(e.past[0].week == 2970 && e.past[0].island == isl_a);

    // the forecast before a price: the table row after a big spike, the long-run odds without one
    const Forecast f = Predict(100, none, LargeSpike);
    CHECK(f.percent[Fluctuating] == 50 && f.percent[LargeSpike] == 5 && f.percent[Decreasing] == 20 &&
          f.percent[SmallSpike] == 25);
    const Forecast g = Predict(100, none, Fluctuating);
    CHECK(g.percent[Fluctuating] == 20 && g.percent[LargeSpike] == 30 && g.percent[SmallSpike] == 35);
    std::printf("big spike -> %d %d %d %d; unknown -> ", f.percent[0], f.percent[1], f.percent[2], f.percent[3]);
    const Forecast u = Predict(100, none);
    std::printf("%d %d %d %d\n", u.percent[0], u.percent[1], u.percent[2], u.percent[3]);
    std::printf(fails ? "FAILED %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
