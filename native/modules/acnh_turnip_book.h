// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The turnip book: what the companion saw of this week and of the last three, kept over a restart in eight persist
// flags (tb.k0 .. tb.k7, kept slots 355-362; manifest patch_v5turnips.py with keptflags.py, module half acnh_kept.h).
// The save holds this week only (Daisy Mae's price, the twelve prices, this week's pattern); the book adds last
// week's pattern for the odds (Transition in acnh_turnips.h) and the Past weeks card.
//
// Recorded from what the module reads, nothing typed: the buy price and the pattern from the save; "bought" = the
// most turnips seen in the pockets that week; a sale = turnips leaving the pockets while the player is inside Nook's
// Cranny on a day with a price, at that half-day's price. Profit = what those sales made over the buy price.
//
// The flags belong to the companion, not to a save: every week carries the island it was seen on (nine bits of the land
// id, 1-511; A's bits 42-50). Island() tells the book which island is loaded; weeks of another island are dropped, and
// weeks kept before this field existed (island 0) are taken over by the first island seen. Nothing is recorded before
// the island is known, so a second save never mixes into the first one's book.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace acnh::turnips {

struct BookWeek {
    int64_t week = 0;   ///< the week's Sunday as a game day number / 7 (0 = empty)
    int buy = 0;        ///< Daisy Mae's price
    int best = 0;       ///< the best price a sale was seen at, 0 = none
    int half = -1;      ///< its half-day, 0-11 = Mon AM .. Sat PM
    int pattern = -1;   ///< the week's pattern from the save, -1 = not read
    int64_t count = 0;  ///< the most turnips seen in the pockets
    int64_t profit = 0; ///< sales minus their buy price
    int64_t sold = 0;   ///< turnips seen sold
    int island = 0;     ///< the island it was seen on (1-511), 0 = kept before islands were told apart

    bool Empty() const { return week == 0; }
    // A: week 14 bits | buy 10 | best 10 | half 4 | pattern + 1 3 = 41 bits, bit 41 = a sale was seen, island 9 bits
    // (42-50, below 2^51).  B: count 20 | profit + 2^30 31 = 51 bits.
    int64_t PackA() const {
        if (week <= 0)
            return 0;
        return (week & 0x3FFF) | int64_t{std::clamp(buy, 0, 1023)} << 14 | int64_t{std::clamp(best, 0, 1023)} << 24 |
               int64_t{std::clamp(half, -1, 11) + 1} << 34 | int64_t{std::clamp(pattern, -1, 3) + 1} << 38 |
               int64_t{sold > 0 ? 1 : 0} << 41 | int64_t{std::clamp(island, 0, 511)} << 42;
    }
    int64_t PackB() const {
        if (week <= 0)
            return 0;
        return std::clamp<int64_t>(count, 0, (1 << 20) - 1) |
               std::clamp<int64_t>(profit + (int64_t{1} << 30), 0, (int64_t{1} << 31) - 1) << 20;
    }
    void UnpackA(int64_t v) {
        week = v & 0x3FFF;
        buy = static_cast<int>(v >> 14 & 1023);
        best = static_cast<int>(v >> 24 & 1023);
        half = static_cast<int>(v >> 34 & 15) - 1;
        pattern = static_cast<int>(v >> 38 & 7) - 1;
        sold = v >> 41 & 1;
        island = static_cast<int>(v >> 42 & 511);
    }
    void UnpackB(int64_t v) {
        if (v == 0) {
            count = profit = 0;
            return;
        }
        count = v & ((1 << 20) - 1);
        profit = (v >> 20 & ((int64_t{1} << 31) - 1)) - (int64_t{1} << 30);
    }
};

class Book {
public:
    static constexpr int FirstSlot = 355, Flags = 8; ///< kept slots 355-362 (keptflags.py; after the ribbon's 354)
    static constexpr int Weeks = 3;

    BookWeek cur;                       ///< this week, as far as seen
    std::array<BookWeek, Weeks> past{}; ///< the weeks before, newest first
    bool loaded = false;
    int island = 0; ///< the island that is loaded (1-511), 0 = not told yet

    /// The island of the save in the game: 1-511 from its land id, 0 = not known. Weeks seen on another island leave
    /// the book (the flags keep one island's weeks); weeks without an island are this one's.
    static int IslandOf(uint32_t land_id) { return land_id ? static_cast<int>(land_id % 511) + 1 : 0; }
    void Island(int id) {
        if (!loaded || id <= 0 || id == island)
            return;
        island = id;
        const auto mine = [id](BookWeek& w) {
            if (w.Empty())
                return false;
            if (w.island == 0)
                w.island = id;
            return w.island == id;
        };
        if (!mine(cur))
            cur = {};
        size_t n = 0;
        for (size_t k = 0; k < past.size(); ++k)
            if (mine(past[k]))
                past[n++] = past[k];
        for (; n < past.size(); ++n)
            past[n] = {};
        last_owned = -1;
    }

    /// One kept flag came in (slot FirstSlot + i). Returns the next slot, 0 after the last.
    int Load(int slot, int64_t v) {
        const int i = slot - FirstSlot;
        BookWeek& w = i < 2 ? cur : past[static_cast<size_t>(i / 2 - 1)];
        if (i % 2 == 0)
            w.UnpackA(v);
        else
            w.UnpackB(v);
        if (i + 1 >= Flags) {
            loaded = true;
            return 0;
        }
        return slot + 1;
    }
    int64_t Value(int i) const {
        const BookWeek& w = i < 2 ? cur : past[static_cast<size_t>(i / 2 - 1)];
        return i % 2 == 0 ? w.PackA() : w.PackB();
    }

    /// Every read with the clock and the turnip prices. `week` = the Sunday's game day / 7, `now` = the half-day
    /// (-1 Sunday), `owned` = turnips in the pockets (-1 = not read), `in_shop` = inside Nook's Cranny, `stored` = turnips
    /// in storage at home (-1 = not read; save11c C6: the week's count holds the pockets and storage together, a sale
    /// is still a drop in the pockets inside the shop).
    void See(int64_t week, int now, int buy, const std::array<int, 12>& price, int pattern, int owned, bool in_shop,
             int stored = -1) {
        if (!loaded || week <= 0 || island <= 0)
            return;
        week &= 0x3FFF;
        if (cur.week != week) {
            if (!cur.Empty() && cur.week < week) { // a new week: this one goes into the past
                for (size_t k = Weeks - 1; k > 0; --k)
                    past[k] = past[k - 1];
                past[0] = cur;
            }
            cur = {};
            cur.week = week;
            cur.island = island;
            last_owned = -1;
        }
        if (buy > 0)
            cur.buy = buy;
        if (pattern >= 0 && pattern <= 3)
            cur.pattern = pattern;
        if (owned < 0)
            return;
        cur.count = std::max<int64_t>(cur.count, static_cast<int64_t>(owned) + std::max(stored, 0));
        const int p = now >= 0 ? price[static_cast<size_t>(now)] : 0;
        if (in_shop && p > 0 && last_owned > owned) {
            const int64_t n = last_owned - owned;
            cur.sold += n;
            cur.profit += n * (p - cur.buy);
            if (p > cur.best) {
                cur.best = p;
                cur.half = now;
            }
        }
        last_owned = in_shop ? owned : -1; // a drop counts only from one look inside the shop to the next
    }

    /// Last week's pattern, -1 when the book did not see last week.
    int LastPattern() const {
        return !past[0].Empty() && past[0].week == cur.week - 1 ? past[0].pattern : -1;
    }

private:
    int64_t last_owned = -1;
};

} // namespace acnh::turnips
