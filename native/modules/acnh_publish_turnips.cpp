// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing: the turnips page (acnh_turnip_page.h), opened from the checklist.

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cstdio>
#include <string>

#include "acnh_calendar.h"
#include "acnh_catalog.h"
#include "acnh_field.h"
#include "acnh_lang.h"

namespace acnh {

using namespace pub;

void Publisher::BuildTurnips(const live::LiveSnapshot& s) {
    if (!s.clock_ok || !s.kabu_ok || lang < 0)
        return; // the last good values stay
    turnips::PageInput in;
    const int64_t today = GameDay(s);
    const int wday = static_cast<int>((today + 4) % 7); // 0 = Sunday, from 5 AM to 5 AM
    in.now = wday == 0 ? -1 : (wday - 1) * 2 + (s.h >= 12 || s.h <= 4 ? 1 : 0);
    const auto bells = [](uint32_t v) { return v < 10000 ? static_cast<int>(v) : 0; };
    in.buy = bells(s.kabu_sun);
    for (size_t i = 0; i < in.price.size(); ++i)
        in.price[i] = bells(s.kabu[i + 2]);
    const size_t slots = std::min(s.pockets.size(), static_cast<size_t>(std::max<int>(s.pocket_slots, 0)));
    for (size_t i = 0; i < slots; ++i)
        in.owned += field::Turnips(s.pockets[i].id);
    // save11c C6: storage at home (the save's ItemChest, read on every page); an unread storage stays -1, never 0
    if (!s.chest.empty()) {
        in.stored = 0;
        for (const live::Item& it : s.chest)
            in.stored += field::Turnips(it.id);
    }
    in.de = static_cast<Lang>(lang) == Lang::EUde;
    in.hour = s.h;
    in.width = [this](const std::string& t, int scale) { return widths.Measure(t) * scale / 10; };

    const int64_t ms = static_cast<int64_t>(live::NowMs());
    const bool still = turn_seen == 0 || ms - turn_seen > 1500; // Today was not on the screen
    turn_seen = ms;
    uint64_t key = Mix(static_cast<uint64_t>(today), static_cast<uint64_t>(lang));
    for (const int v : {in.now, in.buy, in.owned, in.stored, in.hour >= 12 ? 1 : 0})
        key = Mix(key, static_cast<uint64_t>(v));
    key = MixBytes(key, in.price.data(), sizeof in.price);
    in.last = book.LastPattern();
    key = Mix(key, static_cast<uint64_t>(in.last + 1));
    for (int i = 2; i < turnips::Book::Flags; ++i) // the past weeks as the book keeps them
        key = Mix(key, static_cast<uint64_t>(book.Value(i)));
    if (key != o_turn.key) {
        const cal::Date d = cal::DateOf(today - wday);
        char lab[8];
        std::snprintf(lab, sizeof lab, "%04d", 200 + d.m);
        const std::string mon = Msg("LayoutMsg/MenuBookDetail", lab, std::string{MonthShort[d.m - 1]} + ".");
        in.week = in.de ? "Woche ab " + std::to_string(d.d) + ". " + mon : "Week of " + mon + " " + std::to_string(d.d);
        // they spoil when the next week starts: next Sunday, 5 AM
        const cal::Date sp = cal::DateOf(today - wday + 7);
        std::snprintf(lab, sizeof lab, "%04d", 200 + sp.m);
        const std::string sm = Msg("LayoutMsg/MenuBookDetail", lab, std::string{MonthShort[sp.m - 1]} + ".");
        in.spoil = in.de ? "So. " + std::to_string(sp.d) + ". " + sm + ", 5 Uhr"
                         : "Sun. " + sm + " " + std::to_string(sp.d) + ", 5 AM";
        // the book's past weeks: "Week of Nov. 29" the same way as this week's
        const auto week_of = [&](int64_t sunday) {
            const cal::Date w = cal::DateOf(sunday);
            std::snprintf(lab, sizeof lab, "%04d", 200 + w.m);
            const std::string m = Msg("LayoutMsg/MenuBookDetail", lab, std::string{MonthShort[w.m - 1]} + ".");
            return in.de ? "Woche ab " + std::to_string(w.d) + ". " + m : "Week of " + m + " " + std::to_string(w.d);
        };
        const int64_t this_week = book.cur.week;
        for (const turnips::BookWeek& b : book.past) {
            if (b.Empty() || (this_week > 0 && b.week >= this_week))
                continue;
            turnips::PastWeek p;
            p.week = week_of((b.week - 1) * 7 + 3); // TurnipBook: week = sunday / 7 + 1, Sundays fall on 3 mod 7
            p.count = b.count;
            p.buy = b.buy;
            p.best = b.best;
            p.half = b.half;
            p.profit = b.profit;
            in.past.push_back(std::move(p));
        }
        turn_page.Set(in, ms, still);
        o_turn.key = key;
    } else if (!turn_moves) {
        return;
    }
    turn_moves = turn_page.Moving(ms); // when this turns false, the values at rest are still written below
    turn_page.Facts(ms);
    o_turn.ints = turn_page.ints;
    o_turn.texts = turn_page.texts;
}

/// The turnip book sees every read with the turnip prices (the Nook's Cranny moment reads them with the pockets) and
/// publishes its eight numbers to keep (tb.v0-7; tb.wait until the kept ones came in, patch_v5turnips.py saves them).
void Publisher::TurnipBook(const live::LiveSnapshot& s, Out& o) {
    // the weeks are kept per island: the field read says whose island is loaded (its own, field_ok), another save's
    // weeks leave the book and nothing is recorded before the island is known
    if (xs.field_ok)
        book.Island(turnips::Book::IslandOf(xs.land_id));
    if (s.clock_ok && s.kabu_ok) {
        const int64_t today = GameDay(s);
        const int wday = static_cast<int>((today + 4) % 7);
        const int now = wday == 0 ? -1 : (wday - 1) * 2 + (s.h >= 12 || s.h <= 4 ? 1 : 0);
        const auto bells = [](uint32_t v) { return v < 10000 ? static_cast<int>(v) : 0; };
        std::array<int, 12> price{};
        for (size_t i = 0; i < price.size(); ++i)
            price[i] = bells(s.kabu[i + 2]);
        int owned = -1;
        if (s.pockets_ok) {
            owned = 0;
            const size_t slots = std::min(s.pockets.size(), static_cast<size_t>(std::max<int>(s.pocket_slots, 0)));
            for (size_t i = 0; i < slots; ++i)
                owned += field::Turnips(s.pockets[i].id);
        }
        int stored = -1; // save11c C6: storage at home, -1 when not read
        if (!s.chest.empty()) {
            stored = 0;
            for (const live::Item& it : s.chest)
                stored += field::Turnips(it.id);
        }
        const int64_t sunday = today - wday;
        const int64_t week = (sunday >= 0 ? sunday : sunday - 6) / 7 + 1; // 1 and on (0 = an empty week)
        book.See(week, now, bells(s.kabu_sun), price, s.kabu_pat <= 3 ? static_cast<int>(s.kabu_pat) : -1, owned,
                 shop_in, stored);
    }
    o.I("tb.wait", book.loaded ? 0 : 1);
    for (int i = 0; i < turnips::Book::Flags; ++i)
        o.I("tb.v" + std::to_string(i), book.loaded ? book.Value(i) : 0);
}

} // namespace acnh
