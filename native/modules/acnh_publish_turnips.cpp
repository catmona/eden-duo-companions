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
    in.de = static_cast<Lang>(lang) == Lang::EUde;
    in.hour = s.h;
    in.width = [this](const std::string& t, int scale) { return widths.Measure(t) * scale / 10; };

    const int64_t ms = static_cast<int64_t>(live::NowMs());
    const bool still = turn_seen == 0 || ms - turn_seen > 1500; // Today was not on the screen
    turn_seen = ms;
    uint64_t key = Mix(static_cast<uint64_t>(today), static_cast<uint64_t>(lang));
    for (const int v : {in.now, in.buy, in.owned, in.hour >= 12 ? 1 : 0})
        key = Mix(key, static_cast<uint64_t>(v));
    key = MixBytes(key, in.price.data(), sizeof in.price);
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

} // namespace acnh
