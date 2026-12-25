// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "acnh_calendar.h"
#include "acnh_catalog.h"
#include "acnh_crit_caught.h"
#include "acnh_crit_day.h"
#include "acnh_crit_sky.h"
#include "acnh_critters.h"
#include "acnh_goods.h"
#include "acnh_lang.h"
#include "acnh_miles_pill.h"

namespace acnh {

constexpr int FactX = 548, FactPad = 20, FactGap = 12, FactBarX = 760, FactBarW = 360, FactBarMin = 200, FactBoxX = 882, FactBoxBarW = 220;

namespace {

std::string CoveredDots(uint32_t hours, int x, int wide) {
    if ((hours & 0x800001) != 0x800001 || (hours & 0xffffff) == 0xffffff)
        return "";
    const unsigned under = critday::UnderNow(x, wide, 24);
    return under ? "&skip=" + std::to_string(under) : "";
}

}

using namespace pub;

int Publisher::CritCaughtPhase() const {
    return crit_caught::Phase(crit_caught_ms, live::NowMs());
}

void Publisher::CritV5(const live::LiveSnapshot& s, int k, const std::vector<int>& todo) {
    Catalog* cat = services.catalog;
    const bool de = lang == static_cast<int>(Lang::EUde);
    const auto& all = cat->Critters(k);
    const auto tw = [&](const std::string& t, int scale) { return widths.Measure(t) * scale / 10; };
    static const char* const KindEn[] = {"insects", "fish", "sea creatures"};
    static const char* const KindDe[] = {"Insekten", "Fische", "Meerestiere"};
    const int left = static_cast<int>(todo.size());
    static const char* const OneEn[] = {"insect", "fish", "sea creature"};
    static const char* const OneDe[] = {"Insekt", "Fisch", "Meerestier"};
    const std::string sub = de ? "Noch " + std::to_string(left) + " " + (left == 1 ? OneDe : KindDe)[k] + " zu fangen"
                               : std::to_string(left) + " " + (left == 1 ? OneEn : KindEn)[k] + " still to catch";
    o_crit.T("crit.v5.left", sub);
    const int subw = sub.empty() ? 0 : DrawnW(widths, sub, 26);
    o_crit.I("crit.v5.tipx", 430 + (subw > 0 ? subw + 10 : 0) + 23);
    o_crit.I("crit.v5.ok", s.clock_ok && s.hemi >= 0 ? 1 : 0);
    const auto mon = [&](int mo) { return MonthWord(mo); };
    struct Row {
        int i;
        uint32_t hours, out;
        bool leaving;
        critday::Stay stay;
        std::string status, tail, when, lead, brief;
        bool by_weather, any;
    };
    const std::vector<int> sky = WeatherDay();
    const auto need = [&](int i) { return CritterWeather(*cat, k, all[i].item); };
    const auto make_row = [&](int i, bool here) {
        const critday::Months m = CritterMonths(*cat, k, all[i].item, s);
        const critday::Stay stay = critday::Next(m, need(i), sky, s.h, s.h, 24);
        const bool goes_on = m.any || CritterHours(*cat, k, all[i].item, s.mo % 12 + 1, s.hemi) != 0;
        Row r{i, m.is, critday::Look(m.is, need(i), sky, s.h).out, !goes_on, stay, {}, {}, {}, {}, {}, false, m.any};
        const critday::Mark mark = critday::Label(m, goes_on, need(i), sky, s.h, here);
        if (mark == critday::Mark::LastMonth) {
            const std::string d = std::to_string(cal::MonthDays(s.y, s.mo));
            const std::string last = de ? d + ". " + mon(s.mo) : mon(s.mo) + " " + d;
            r.status = (de ? "Bis " : "Until ") + last, r.tail = (de ? "bis " : "until ") + last;
        }
        if (!here) {
            const critday::Lead lead = critday::LeadWord(mark, stay.from, de);
            r.lead = lead.full, r.brief = lead.brief;
        }
        return r;
    };
    std::vector<Row> now, later;
    critday::Lists lists;
    const bool known = s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12 && CritterHoursRead(*cat, k);
    if (known) {
        const auto hours_in = [&](int i, int mo) { return CritterHours(*cat, k, all[i].item, mo, s.hemi); };
        const auto month_of = [&](int i) { return CritterMonths(*cat, k, all[i].item, s); };
        lists = critday::Sort(todo, s.mo, s.h, sky, month_of, need, hours_in);
        for (const int i : lists.now)
            now.push_back(make_row(i, true));
        for (const critday::Soon& c : lists.soon) {
            if (c.when == critday::When::Today) {
                later.push_back(make_row(c.i, false));
                continue;
            }
            later.push_back({c.i, c.hours, c.hours, false, c.stay, {}, {}, SoonText(k, all[c.i].item, c, s), {}, {}, c.when == critday::When::Weather, false});
        }
    }
    std::stable_sort(now.begin(), now.end(), [](const Row& a, const Row& b) { return a.leaving != b.leaving ? a.leaving : a.any < b.any; });
    const int nh = static_cast<int>(now.size()), nl = static_cast<int>(later.size());
    constexpr int HereRows = 5, CrittersRows = 7, CpediaRows = 8, TSlots = 6, LSlots = 7;
    const int nm = lists.this_month;
    const auto N = [](int n) { return std::to_string(n); };
    // WHY: a caught row fades out as the game's Post_ListOut (400 ms)
    {
        int gone = -1;
        const bool same = crit_shown_k == k && crit_shown_list == crit_list;
        if (!same)
            crit_caught_ms = 0;
        if (s.clock_ok && same &&
            crit_shown_n == static_cast<int>(todo.size()) + 1)
            for (int r = 0; r < static_cast<int>(crit_shown.size()); ++r)
                if (std::find(todo.begin(), todo.end(), crit_shown[r]) == todo.end())
                    gone = gone == -1 ? r : -2;
        if (gone >= 0) {
            crit_gone_i = crit_shown[gone];
            crit_gone_r = gone;
            crit_gone_h = s.h;
            crit_gone_mi = s.mi;
            crit_caught_ms = live::NowMs();
        }
        crit_shown.clear();
        for (int r = 0; r < std::min(nh, HereRows); ++r)
            crit_shown.push_back(now[r].i);
        crit_shown_k = k;
        crit_shown_list = crit_list;
        crit_shown_n = static_cast<int>(todo.size());
    }
    const int phase = CritCaughtPhase();
    if (!phase)
        crit_caught_ms = 0;
    int hole = -1;
    if (phase && crit_gone_r >= 0 && crit_gone_r < HereRows) {
        const int r = std::min(crit_gone_r, static_cast<int>(now.size()));
        now.insert(now.begin() + r, make_row(crit_gone_i, true));
        if (phase == 2)
            hole = r;
    }
    const int nd = static_cast<int>(now.size());
    const bool one = known && nd == 0 && nl > 0;
    // WHY: patch_r1223fu30.py: the Critters page has room for seven rows in two cards, the Critterpedia for eight, one card alone for eight on both
    const int above = std::clamp(nd, 1, HereRows), LaterRows = one ? 3 : CrittersRows - above, LaterRowsC = one ? 3 : CpediaRows - above;
    const std::vector<Row>& up = one ? later : now;
    const int nu = std::min(one ? nl : nd, HereRows), lo = one ? HereRows : 0, nt = std::clamp(nl - lo, 0, LaterRows);
    o_crit.I("crit.v5.one", one ? 1 : 0);
    const bool sky_read = sky.size() == 24;
    const std::string here = nd <= HereRows ? std::string{} : N(HereRows) + (de ? " von " : " of ") + N(nd) + (de ? " jetzt da  ·  " : " here now  ·  ");
    const std::string why = nh ? ""
                            : !known       ? CrittersUnread(s, de)
                            : lists.unsure && !sky_read ? (de ? "Was da ist, hängt vom Wetter ab" : "What is out depends on the weather")
                            : lists.unsure ? (de ? "Bei Schnee unsicher, was da ist" : "Not sure what is out in the snow")
                            : lists.AllDry(left) ? (de ? "Der Rest wartet auf trockenes Wetter" : "The rest wait for dry weather")
                            : de           ? "Gerade ist nichts Neues draußen"
                                           : "Nothing new is out right now";
    o_crit.T("crit.v5.hn", !known    ? std::string{}
                           : one     ? why
                           : nm == 0 ? std::string{de ? "Diesen Monat keine mehr" : "None to catch this month"}
                           : de      ? here + N(nm) + " diesen Monat"
                                     : here + N(nm) + " this month");
    o_crit.T("crit.v5.more", !known || one || nd <= HereRows ? std::string{} : (de ? "und " : "and ") + N(nd - HereRows) + (de ? MoreDe(nd - HereRows, k) : " more"));
    o_crit.T("crit.v5.tn", one ? std::string{}
                            : nl > LaterRows ? (de ? N(LaterRows) + " von " + N(nl) + " kommen noch" : N(LaterRows) + " of " + N(nl) + " to come")
                            : nl > 0     ? N(nl) + (!de ? " to come" : nl == 1 ? " kommt noch" : " kommen noch")
                                         : std::string{});
    // WHY: critic 12-20 (D17): the Critterpedia's two headers said one count two ways; both say crit.v5.left's line
    o_crit.T("crit.v5.stc", !s.clock_ok ? "" : one ? sub + "\n" + why : sub);
    o_crit.I("crit.t.n", nt);
    o_crit.T("crit.h.empty", one ? std::string{} : why);
    o_crit.I("crit.h.ey", why.find('\n') != std::string::npos ? -14 : 0);
    o_crit.I("crit.clk", known ? 1 : 0);
    o_crit.T("crit.t.empty", !later.empty() ? ""
                             : !known       ? std::string{}
                             : todo.empty() ? (de ? "Alles gefangen" : "All caught")
                             : de           ? "Alles, was noch fehlt, ist gerade da"
                                            : "Everything still missing is out now");
    const auto water = [&](const CritterInfo& info) {
        if (k == 0)
            return 3;
        if (k == 2)
            return 2;
        const std::string p = info.place[0];
        return p.find("Pond") != std::string::npos ? 1
               : p.find("Sea") != std::string::npos || p.find("Pier") != std::string::npos ? 2
                                                                                            : 0;
    };
    const auto pic = [&](int i, const CritterInfo& info, int w, int h) {
        return std::string{Key} + "ui/crit/wpic/" + std::to_string(k) + "/" + std::to_string(all[i].uid) +
               "?w=" + std::to_string(w) + "&h=" + std::to_string(h) + "&water=" + std::to_string(water(info));
    };
    const auto price = [&](int i) {
        const auto* it = cat->FindItem(all[i].item);
        return it && it->price > 0 ? Num(it->price / 4) : std::string{};
    };
    const auto name = [&](int i) {
        return ItemTitle(s, all[i].item);
    };
    const auto months = [&](int i) {
        int m = 0;
        for (int mo = 1; mo <= 12; ++mo)
            if (CritterHours(*cat, k, all[i].item, mo, s.hemi))
                m |= 1 << (mo - 1);
        if (m == 0xfff)
            return std::string{de ? "Ganzjährig" : "All year"};
        int start = 0;
        while ((m >> start) & 1)
            ++start;
        std::string out;
        for (int d = 0; d < 12;) {
            const int a = (start + d) % 12;
            if (!((m >> a) & 1)) {
                ++d;
                continue;
            }
            int n = 0;
            while (n < 12 && ((m >> ((a + n) % 12)) & 1))
                ++n;
            if (!out.empty())
                out += ", ";
            out += n == 1 ? mon(a + 1) : mon(a + 1) + " - " + mon((a + n - 1) % 12 + 1);
            d += n;
        }
        return out;
    };
    static const char* const ShEn[] = {"Tiny", "Small", "Medium", "Large", "Very large", "Huge", "Long", "Finned"};
    static const char* const ShDe[] = {"Winzig", "Klein", "Mittel", "Groß", "Sehr groß", "Riesig", "Lang", "Mit Flosse"};
    static const int Oval[][2] = {{14, 6}, {22, 8}, {30, 10}, {38, 12}, {48, 15}, {60, 18}, {60, 10}, {38, 12}};
    const std::string sep = "  \xc2\xb7  ";
    constexpr int LineX = 232, Right = 1180, BarX = 564, BarW = 436, PriceLift = 15, CpediaPriceLift = 16, TipW = 44;
    o_crit.I("crit.h.n", nu);
    // WHY: patch_r1223fu30.py: the manifest's cards end 13 px (the first), 15 px (the second, Critters) and 11 px (the second, Critterpedia) below their last strip, 18 is the air at the strip's other sides
    constexpr int EdgeAir = 5, NextAir = 3, NextAirC = 7;
    constexpr int PillPad = 44;
    // WHY: the empty tile (pe.crit) is 136 px tall, one row is 86 px: the card holds the tile when nothing is out
    const int card_dy = (one ? (nu + nt - HereRows) * 86 : -(HereRows - std::clamp(nd, 1, HereRows)) * 86 + (nd == 0 ? 50 : 0)) + (one || nd ? EdgeAir : 0);
    // WHY: patch_r1223fu30.py: the slots of the second card start this far below the sixth slot of the first one, on each of the two pages
    const int here_dy = one ? -118 : card_dy, cpedia_dy = one ? -126 : card_dy;
    o_crit.I("crit.v5.cdy", card_dy);
    o_crit.I("crit.v5.dy", here_dy);
    o_crit.I("crit.l.dy", cpedia_dy);
    // WHY: the runtime cuts height x value / max to whole pixels, so the value is in tenths of a pixel, half a pixel up (max: patch_r1223fu30.py)
    const auto fill = [&](const char* key, int px) { o_crit.I(key, px * 10 + 5); };
    fill("crit.v5.hf0", 399 + card_dy);
    fill("crit.v5.hf1", 402 + card_dy);
    fill("crit.v5.hf2", 412 + card_dy);
    o_crit.I("crit.gone.r", phase ? hole >= 0 ? hole : std::min(crit_gone_r, nd - 1) : -1);
    o_crit.I("crit.caught.ms", phase ? chk_pop::Stamp(crit_caught_ms, live::NowMs(), motion::ListOutMs + motion::CaughtBandMs, 0) : 0);
    o_crit.I("crit.band.on", hole >= 0 ? 1 : 0);
    if (hole >= 0) {
        char at[24];
        const int h12 = crit_gone_h % 12 == 0 ? 12 : crit_gone_h % 12;
        if (de)
            std::snprintf(at, sizeof at, "%d:%02d", crit_gone_h, crit_gone_mi);
        else
            std::snprintf(at, sizeof at, "%d:%02d %s", h12, crit_gone_mi, crit_gone_h < 12 ? "AM" : "PM");
        crit_band_t1 = de ? name(crit_gone_i) + " um " + at + " Uhr gefangen" : name(crit_gone_i) + " caught at " + at;
        crit_band_t2 = museum::Say(MuseumDesk(s, static_cast<museum::Find>(k)), de).bring;
        crit_band_y = hole * 86;
        crit_band_off = 0;
    } else if (!crit_band_off && !crit_band_t1.empty()) {
        crit_band_off = live::NowMs();
    } else if (crit_band_off && live::NowMs() - crit_band_off >= motion::PageTailMs) {
        crit_band_t1.clear();
        crit_band_t2.clear();
        crit_band_y = 0;
        crit_band_off = 0;
    }
    o_crit.I("crit.band.y", crit_band_y);
    o_crit.T("crit.band.t1", crit_band_t1);
    o_crit.T("crit.band.t2", crit_band_t2);
    // WHY: patch_r1223fu31.critter_names: every name keeps 34 px; where one runs past the bars' start (BarX), all bars and their hours start further right
    constexpr int NameX = 228, NameAir = 6;
    int longest = 0;
    for (int r = 0; r < std::min(nd, HereRows); ++r)
        longest = std::max(longest, r != hole ? pub::LineW(widths, name(now[r].i), 34) : 0);
    for (int r = 0; r < std::min(nl, lo + LaterRowsC); ++r)
        longest = std::max(longest, pub::LineW(widths, name(later[r].i), 34));
    const auto wide = [](int w) { return static_cast<int>(w * miles_pill::DeviceWide); };
    const auto soon_of = [&](const Row& row) {
        return row.any ? critday::HoursWord(0xffffff, de) : row.lead + row.when + (row.by_weather ? sep + critday::HoursWord(row.hours, de) : "");
    };
    const auto short_place = [&](const CritterInfo& info) {
        std::string p = info.place[de];
        for (const char* cut : {", on the ", ", auf der "}) {
            const size_t at = p.find(cut);
            if (at != std::string::npos)
                p = p.substr(0, at) + " (" + p.substr(at + std::string{cut}.size()) + ")";
        }
        return p;
    };
    // WHY: a later row says when and where beside its bar: the bars start further right for that too, as far as the axis keeps its five hours
    constexpr int LineAir = 10, AllHours = 100;
    const int beyond = std::clamp(NameX + longest + NameAir - BarX, 0, BarW / 2);
    int words = 0;
    for (int r = 0; r < std::min(nl, lo + LaterRowsC); ++r)
        if (const Row& row = later[r]; row.out && !row.any && !(row.lead + row.when).empty()) {
            const CritterInfo info = FindCritterInfo(*cat, k, all[row.i].item);
            const std::string place = short_place(info), where = row.by_weather ? place.substr(0, place.find(',')) : place;
            const auto end = [&](const std::string& at) { return LineX + wide(tw(soon_of(row) + sep + at, 4)) + LineAir - BarX; };
            const int full = end(where), brief = end(info.near[de]);
            words = std::max(words, full <= (beyond > AllHours ? BarW / 2 : AllHours) ? full : brief <= AllHours ? brief : 0);
        }
    const int bar_left = std::max(words, beyond);
    const double bar_step = (BarW - bar_left - 24) / 24.0;
    for (int q = 0; q < 5; ++q)
        o_crit.I("crit.ax.x" + std::to_string(q), std::lround(bar_left + q * 6 * (bar_step - (BarW - 24) / 24.0)));
    // WHY: "12 AM" is about 62 px wide; closer than that the hours between leave
    const bool all_hours = 6 * bar_step >= 78;
    int axis = 0;
    for (int r = 0; r < std::min(nd, HereRows); ++r)
        axis |= r != hole && (now[r].out & 0xffffff) != 0xffffff;
    o_crit.I("crit.ax.on", axis);
    o_crit.T("crit.ax.a", de ? "0 Uhr" : "12 AM");
    o_crit.T("crit.ax.m", !all_hours ? "" : de ? "6 Uhr" : "6 AM");
    o_crit.T("crit.ax.n", de ? "12 Uhr" : "noon");
    o_crit.T("crit.ax.e", !all_hours ? "" : de ? "18 Uhr" : "6 PM");
    o_crit.T("crit.ax.b", de ? "24 Uhr" : "12 AM");
    const auto mshadow = [&](const CritterInfo& info) {
        const int sh = k == 0 ? -1 : info.shadow;
        return sh >= 0 && sh < 8 ? std::string{(de ? ShDe : ShEn)[sh]} : std::string{};
    };
    const auto row_words = [&](const Row& row, const CritterInfo& info, const std::string& tail, int room) {
        const std::string place = short_place(info), hrs = critday::HoursWord(row.hours, de), end = tail.empty() ? tail : sep + tail;
        const std::string cut = place.substr(0, place.find(',')), near = info.near[de];
        const std::string soon = soon_of(row), where = row.by_weather ? cut : place;
        const std::string brief = row.brief.empty() ? soon : row.brief;
        const std::vector<std::string> tries = !soon.empty()      ? std::vector{soon + sep + where + end, soon + sep + cut + end, soon + sep + near + end, soon + end, soon + sep + where, soon + sep + cut, soon + sep + near, soon, brief + sep + near, brief, row.when}
                                               : row.tail.empty() ? std::vector{hrs + sep + place + end, hrs + sep + cut + end, hrs + sep + place, hrs + sep + cut, hrs}
                                                                  : std::vector{hrs + sep + place + end, hrs + sep + cut + end, hrs + end, hrs + sep + place, hrs + sep + cut, hrs};
        const auto fits = [&](const std::string& t) { return wide(tw(t, 4)) <= room; };
        const auto best = std::find_if(tries.begin(), tries.end(), fits);
        return best == tries.end() ? tries.back() : *best;
    };
    const auto line_room = [&](const Row& row, const std::string& word) {
        const int bell = Right - tw(price(row.i), TypeScale(34)) - 10 - 34;
        return word.empty() ? bell - 12 - LineX : std::min(Right - tw(word, 4) - 12 - 60 - 12 - LineX, 700);
    };
    const auto pill_w = [&](const Row& row) { return tw(row.status, 4) + PillPad; };
    const auto pill_at = [&](const Row& row) { return LineX + pub::LineW(widths, name(row.i), 34) + 2; };
    const auto pill_fits = [&](const Row& row) {
        return !row.status.empty() && pill_at(row) + pill_w(row) + TipW + 8 <= Right - tw(price(row.i), TypeScale(34)) - 10 - 34;
    };
    const auto put_row = [&](const std::string& p, const Row* row) {
        const int row_dy = p.starts_with("crit.t.") ? here_dy : 0;
        if (!row) {
            for (const char* q : {"on", "leave.on", "sh.on", "bar.on", "now.on", "day.on", "leave.w"})
                o_crit.I(p + q, 0);
            o_crit.I(p + "pry", row_dy);
            return;
        }
        const CritterInfo info = FindCritterInfo(*cat, k, all[row->i].item);
        o_crit.I(p + "on", 1);
        o_crit.T(p + "name", name(row->i));
        const std::string pr = price(row->i);
        o_crit.T(p + "price", pr);
        o_crit.I(p + "bellx", Right - tw(pr, 4) - 24 - 15);
        o_crit.I(p + "bellx5", Right - DrawnW(widths, pr, 34) - 10 - 30);
        o_crit.I(p + "bellx6", Right - tw(pr, TypeScale(34)) - 10 - 34);
        o_crit.T(p + "pic", pic(row->i, info, 150, 56));
        const std::string word = mshadow(info);
        const bool beside = pill_fits(*row);
        const std::string pill = beside ? row->status : std::string{};
        const std::string tail = beside ? std::string{} : !row->tail.empty() ? row->tail : !row->status.empty() ? row->status : row->lead.empty() && row->when.empty() && !row->any ? months(row->i) : std::string{};
        o_crit.T(p + "line", row_words(*row, info, tail, line_room(*row, word)));
        o_crit.T(p + "leave", pill);
        o_crit.I(p + "leave.on", pill.empty() ? 0 : 1);
        const int pw = pill_w(*row), pill_x = pill_at(*row);
        o_crit.I(p + "leave.x", pill_x);
        o_crit.I(p + "leave.w", pill.empty() ? 0 : pw);
        o_crit.I(p + "leave.cx", pill_x + pw / 2);
        o_crit.I(p + "tip.x", pill_x + pw + TipW - 16);
        o_crit.T(p + "sh", word);
        o_crit.I(p + "sh.on", word.empty() ? 0 : 1);
        o_crit.I(p + "pry", row_dy - (word.empty() ? 0 : PriceLift));
        if (!word.empty()) {
            const int sh = info.shadow;
            o_crit.T(p + "oval", std::string{Key} + "ui/crit/oval?w=60&h=18&ew=" + std::to_string(Oval[sh][0]) + "&eh=" + std::to_string(Oval[sh][1]));
            o_crit.I(p + "ovx", Right - tw(word, 4) - 12 - 60);
        }
        const bool bar = row->out && (row->out & 0xffffff) != 0xffffff;
        o_crit.I(p + "bar.on", bar ? 1 : 0);
        const bool marked = row->out && row->when.empty();
        o_crit.I(p + "now.on", marked ? 1 : 0);
        o_crit.I(p + "day.on", row->out ? 1 : 0);
        const int now_at = 12 + static_cast<int>((s.h + s.mi / 60.0) * bar_step);
        char mask[8];
        std::snprintf(mask, sizeof mask, "%06x", static_cast<unsigned>(row->out & 0xffffff));
        o_crit.T(p + "bar", std::string{Key} + "ui/crit/hours?m=" + mask + "&w=" + std::to_string(BarW) + "&h=24&wrap=1" + (bar_left ? "&left=" + std::to_string(bar_left) : std::string{}) + (marked ? CoveredDots(row->out, now_at, BarW - bar_left) : std::string{}));
        o_crit.I(p + "now.x", bar_left + now_at - 5);
    };
    for (int r = 0; r < HereRows; ++r)
        put_row("crit.h." + std::to_string(r) + ".", r < nu && r != hole ? &up[r] : nullptr);
    for (int j = 0; j < TSlots; ++j)
        put_row("crit.t." + std::to_string(j) + ".", j < nt ? &later[lo + j] : nullptr);
    {
        // WHY: the manifest's card stands around two rows; without a row its words need 40 px less
        const int end_dy = nl == 0 ? -40 : (std::min(nl, LaterRows) - 2) * 86 + NextAir;
        o_crit.I("crit.v5.tdy", here_dy + end_dy);
        fill("crit.v5.tf0", 176 + end_dy);
        fill("crit.v5.tf1", 183 + end_dy);
    }
    const auto mline = [&](const Row& row, const CritterInfo& info) {
        const bool next = !row.lead.empty() || !row.when.empty();
        return row_words(row, info, row.tail.empty() && !next && !row.any ? months(row.i) : row.tail, next && row.out ? BarX + bar_left - LineX - LineAir : 702);
    };
    bool under = false;
    for (int r = 0; r < HereRows; ++r) {
        const std::string p = "crit.h." + std::to_string(r) + ".";
        if (r >= nu || r == hole) {
            o_crit.T(p + "mline", "");
            o_crit.T(p + "msh", "");
            o_crit.I(p + "cpy", 0);
            continue;
        }
        const CritterInfo info = FindCritterInfo(*cat, k, all[up[r].i].item);
        const std::string line = mline(up[r], info);
        under |= up[r].out && LineX + wide(tw(line, 4)) + LineAir > BarX + bar_left;
        o_crit.T(p + "mline", line);
        o_crit.T(p + "msh", mshadow(info));
        o_crit.I(p + "cpy", mshadow(info).empty() ? 0 : -CpediaPriceLift);
        o_crit.I(p + "movx", Right - DrawnW(widths, mshadow(info), 26) - 12 - 60);
    }
    // WHY: patch_r1223fu30.py centres the bars in their rows; where a line runs on under one, all of the first list stand 16 px higher
    o_crit.I("crit.h.bdy", under ? -16 : 0);
    const int nlc = std::clamp(nl - lo, 0, LaterRowsC);
    o_crit.I("crit.l.n", nlc);
    // WHY: the hours above the bars stand only where a row below them has a bar: a creature of any day has none
    const auto barred = [](const std::vector<Row>& of, int from, int n) {
        return std::any_of(of.begin() + from, of.begin() + from + n, [](const Row& r) { return r.out != 0; });
    };
    o_crit.I("crit.l.ax", !one && barred(later, lo, nlc) ? 1 : 0);
    o_crit.I("crit.h.ax", barred(up, 0, nu) ? 1 : 0);
    {
        const int ldy = (std::max(nlc, 1) - 3) * 86 + (nlc ? NextAirC : 0);
        o_crit.I("crit.v5.ldy", here_dy + ldy);
        fill("crit.v5.lf0", 261 + ldy);
        fill("crit.v5.lf1", 260 + ldy);
        fill("crit.v5.lf2", 266 + ldy);
    }
    for (int r = 0; r < LSlots; ++r) {
        const std::string p = "crit.l." + std::to_string(r) + ".";
        if (r >= nlc) {
            for (const char* q : {"on", "sh.on", "bar.on", "now.on"})
                o_crit.I(p + q, 0);
            o_crit.I(p + "cpy", cpedia_dy);
            continue;
        }
        const Row& row = later[lo + r];
        const CritterInfo info = FindCritterInfo(*cat, k, all[row.i].item);
        o_crit.I(p + "on", 1);
        o_crit.T(p + "name", name(row.i));
        const std::string pr = price(row.i);
        o_crit.T(p + "price", pr);
        o_crit.I(p + "bellx5", Right - DrawnW(widths, pr, 34) - 10 - 30);
        o_crit.T(p + "pic", pic(row.i, info, 150, 56));
        o_crit.T(p + "mline", mline(row, info));
        const std::string word = mshadow(info);
        o_crit.T(p + "msh", word);
        o_crit.I(p + "sh.on", word.empty() ? 0 : 1);
        o_crit.I(p + "cpy", cpedia_dy - (word.empty() ? 0 : CpediaPriceLift));
        o_crit.I(p + "movx", Right - DrawnW(widths, word, 26) - 12 - 60);
        if (!word.empty()) {
            const int sh = info.shadow;
            o_crit.T(p + "oval", std::string{Key} + "ui/crit/oval?w=60&h=18&ew=" + std::to_string(Oval[sh][0]) +
                                     "&eh=" + std::to_string(Oval[sh][1]));
        }
        const bool marked = row.out && row.when.empty();
        o_crit.I(p + "bar.on", row.out ? 1 : 0);
        o_crit.I(p + "now.on", marked ? 1 : 0);
        const int now_at = 12 + static_cast<int>((s.h + s.mi / 60.0) * bar_step);
        char mask[8];
        std::snprintf(mask, sizeof mask, "%06x", static_cast<unsigned>(row.out & 0xffffff));
        o_crit.T(p + "bar", std::string{Key} + "ui/crit/hours?m=" + mask + "&w=" + std::to_string(BarW) + "&h=24&wrap=1" + (bar_left ? "&left=" + std::to_string(bar_left) : std::string{}) + (marked ? CoveredDots(row.out, now_at, BarW - bar_left) : std::string{}));
        o_crit.I(p + "now.x", bar_left + now_at - 5);
    }
    for (int r = 0; r < critday::Card::Rows; ++r)
        crit_card.rows[r] = r < HereRows ? (r < nu && r != hole ? up[r].i : -1) : r - HereRows < nt ? later[lo + r - HereRows].i : -1;
    crit_card.Listed();
    crit_card.Step(todo);
    const Row* cr = nullptr;
    for (const std::vector<Row>* rows : {&now, &later})
        for (const Row& row : *rows)
            cr = crit_card.at >= 0 && row.i == crit_card.at ? &row : cr;
    o_crit.I("crit.c.on", cr ? 1 : 0);
    if (!cr) {
        o_crit.I("crit.c.leave.on", 0);
        return;
    }
    const CritterInfo info = FindCritterInfo(*cat, k, all[cr->i].item);
    const std::string nm_ = name(cr->i);
    o_crit.T("crit.c.name", nm_);
    o_crit.T("crit.c.plate", std::string{Key} + "ui/nameplate?w=" + std::to_string(tw(nm_, TypeScale(34)) + 48) + "&h=56&c=2f7a5e");
    o_crit.I("crit.c.name.cx", 108 + (tw(nm_, TypeScale(34)) + 48) / 2);
    o_crit.I("crit.c.plate.w", tw(nm_, TypeScale(34)) + 48);
    o_crit.T("crit.c.pic", pic(cr->i, info, 360, 300));
    const std::string pr = price(cr->i);
    o_crit.T("crit.c.price", pr.empty() ? "" : de ? "Verkauf: " + pr : "Sells for " + pr);
    o_crit.T("crit.c.place", info.place[de]);
    const int sh = k == 0 ? -1 : info.shadow;
    std::string word;
    if (sh >= 0 && sh < 8)
        word = de ? std::string{"Schatten: "} + ShDe[sh] : std::string{ShEn[sh]} + " shadow";
    o_crit.T("crit.c.sh", word);
    const int facts = 3 + !word.empty() + s.donated_ok, down1 = facts == 5 ? 0 : facts == 4 ? 7 : 20, down2 = facts == 5 ? 0 : facts == 4 ? 23 : 62;
    o_crit.I("crit.c.sh.on", facts == 5);
    o_crit.I("crit.c.three", facts == 3);
    o_crit.I("crit.c.shd", !word.empty());
    o_crit.I("crit.c.y1", down1);
    o_crit.I("crit.c.y1i", down1);
    o_crit.I("crit.c.y2", down2);
    o_crit.I("crit.c.y2i", down2);
    o_crit.I("crit.c.y3", facts == 5 ? 0 : 39);
    o_crit.I("crit.c.y4", facts == 3 ? -13 : 0);
    if (!word.empty())
        o_crit.T("crit.c.oval", std::string{Key} + "ui/crit/oval?w=60&h=18&ew=" + std::to_string(Oval[sh][0]) +
                                    "&eh=" + std::to_string(Oval[sh][1]));
    const bool given = std::find(s.donated.begin(), s.donated.end(), all[cr->i].item) != s.donated.end();
    const std::string mus = !s.donated_ok ? std::string{}
                            : given ? std::string{museum::Given(MuseumDesk(), de).card}
                                    : std::string{museum::Say(MuseumDesk(s, static_cast<museum::Find>(k)), de).lack};
    o_crit.T("crit.c.mus", mus);
    o_crit.I("crit.c.mus.on", s.donated_ok);
    const std::string hrs = critday::HoursWord(cr->any ? 0xffffff : cr->hours, de);
    o_crit.T("crit.c.hours", hrs);
    const std::string soon = cr->lead + cr->when;
    const int room = 1132 - PillPad - 16 - (108 + tw(nm_, TypeScale(34)) + 48);
    const int days = cr->status.empty() ? -1 : static_cast<int>(cal::MonthDays(s.y, s.mo)) - s.d;
    const std::string last = critday::LastDays(days, de), dated = days > 0 && !last.empty() ? cr->status + ", " + last : last;
    const std::string pill = !last.empty() ? (tw(dated, 5) <= room ? dated : last) : !cr->status.empty() ? cr->status : tw(soon, 5) <= room || cr->brief.empty() ? soon : cr->brief;
    const int facts_w = std::max({DrawnW(widths, pr.empty() ? std::string{} : de ? "Verkauf: " + pr : "Sells for " + pr, 34),
                                  DrawnW(widths, info.place[de], 34), DrawnW(widths, word, 34), DrawnW(widths, mus, 34), DrawnW(widths, hrs, 34)});
    const bool box = s.clock_ok && cr->out && cr->stay && FactX + facts_w + FactPad <= FactBoxX - FactGap;
    {
        const int from = box ? 0 : std::max(0, FactX + DrawnW(widths, hrs, 34) + FactPad - FactBarX), wide_bar = (box ? FactBoxBarW : FactBarW) - from;
        const int at = 12 + static_cast<int>((s.h + s.mi / 60.0) * (wide_bar - 24) / 24.0);
        const bool bar_on = !box && cr->out && wide_bar >= FactBarMin && (cr->out & 0xffffff) != 0xffffff, marked = (box || bar_on) && cr->when.empty();
        char mask[8];
        std::snprintf(mask, sizeof mask, "%06x", static_cast<unsigned>(cr->out & 0xffffff));
        const std::string bar = std::string{Key} + "ui/crit/hours?m=" + mask + "&w=" + std::to_string(from + wide_bar) + "&h=24&wrap=1" +
                                (from ? "&left=" + std::to_string(from) : std::string{}) + (marked ? CoveredDots(cr->out, at, wide_bar) : std::string{});
        o_crit.T("crit.c.h.bar", box || !cr->out ? std::string{} : bar);
        o_crit.T("crit.c.bar", box ? bar : std::string{});
        o_crit.I("crit.c.bar.on", bar_on ? 1 : 0);
        o_crit.I("crit.c.now.on", marked ? 1 : 0);
        o_crit.I("crit.c.now.x", from + at - 5);
    }
    o_crit.T("crit.c.leave", pill);
    o_crit.I("crit.c.leave.on", pill.empty() ? 0 : 1);
    o_crit.I("crit.c.leave.hot", last.empty() ? 0 : 1);
    const int pw = tw(pill, 5) + PillPad, px = 1132 - pw;
    o_crit.I("crit.c.leave.x", px);
    o_crit.I("crit.c.leave.w", pill.empty() ? 0 : pw);
    o_crit.I("crit.c.leave.cx", px + pw / 2);
    {
        o_crit.I("crit.c.box.on", box ? 1 : 0);
        std::string st1, st2;
        if (const critday::Stay& c0 = cr->stay) {
            st1 = c0.from == s.h ? (de ? "Jetzt da" : "Out now") : (de ? "Ab " : "Out at ") + critday::ClockWord(c0.from, de);
            st2 = c0.all_day  ? c0.from == s.h ? (de ? "den ganzen Tag" : "all day long") : (de ? "dann den ganzen Tag" : "then all day long")
                  : c0.by_sky ? critday::WhileText(need(cr->i), de)
                              : (de ? "bis " : "until ") + critday::ClockWord(c0.to, de);
        }
        int e = s.mo, n = 0;
        while (n < 12 && CritterHours(*cat, k, all[cr->i].item, e % 12 + 1, s.hemi)) {
            e = e % 12 + 1;
            ++n;
        }
        const std::string st3 = n >= 11  ? (de ? "Das ganze Jahr" : "All year")
                                : n == 0 ? (de ? "Letzter Monat" : "Last month")
                                         : (de ? "Bis " : "Through ") + mon(e);
        o_crit.T("crit.c.st1", box ? st1 : "");
        o_crit.T("crit.c.st2", box ? st2 : "");
        o_crit.T("crit.c.st3", box ? st3 : "");
    }
    for (int mo = 1; mo <= 12; ++mo) {
        o_crit.I("crit.c.mo." + std::to_string(mo), cr->any || CritterHours(*cat, k, all[cr->i].item, mo, s.hemi) ? 1 : 0);
        static const char* const En3[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                            "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        static const char* const De3[12] = {"Jan", "Feb", "Mär", "Apr", "Mai", "Jun",
                                            "Jul", "Aug", "Sep", "Okt", "Nov", "Dez"};
        o_crit.T("crit.c.mn." + std::to_string(mo), (de ? De3 : En3)[mo - 1]);
    }
}

}
