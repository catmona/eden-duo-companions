// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing: the v5 Critterpedia page (pilot 3, context/mocks/p3/crit.png). The
// companion's own tab (crit_kind) picks the kind; the page lists what is not caught yet:
//   crit.v5.left               "41 fish still to catch"
//   crit.v5.hn / crit.v5.tn    the notes of "Here now" and "Tonight"
//   crit.h.<i>.*  (i < 5)      out now, at this hour: name, price, pic, line (where, hours, months),
//                              leave (the pill when it is gone next month) and its x / w, shadow word,
//                              oval key and x, hours bar key and the now marker's x
//   crit.t.<j>.*  (j < 2)      out later today, before midnight: the same fields as a Here now row
// "Later today" ends at midnight: a critter whose next hour is after midnight is counted "from tomorrow", never
// listed as today (FIX b05 2).
// Every fact comes from the game's tables (appear params, StatusParam, ItemParam price, the game's
// own month names); none is typed in.

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "acnh_calendar.h"
#include "acnh_catalog.h"
#include "acnh_critters.h"
#include "acnh_lang.h"

namespace acnh {

using namespace pub;

namespace {
std::string Clock(int h, bool de) {
    h %= 24;
    if (de)
        return std::to_string(h) + " Uhr";
    return std::to_string(h % 12 ? h % 12 : 12) + (h < 12 ? " AM" : " PM");
}

/// "All day", "4 PM - 9 AM", "4 - 9 AM, 4 - 9 PM": the runs of the mask, a run over midnight as one
std::string HoursText(uint32_t m, bool de) {
    m &= 0xffffff;
    if (m == 0xffffff)
        return de ? "Ganztägig" : "All day";
    int start = 0;
    while ((m >> start) & 1) // begin at an hour it is not out
        ++start;
    std::string out;
    for (int i = 0; i < 24;) {
        const int a = (start + i) % 24;
        if (!((m >> a) & 1)) {
            ++i;
            continue;
        }
        int n = 0;
        while (n < 24 && ((m >> ((a + n) % 24)) & 1))
            ++n;
        if (!out.empty())
            out += ", ";
        out += Clock(a, de) + " - " + Clock(a + n, de);
        i += n;
    }
    return out;
}
} // namespace

int Publisher::CritCaughtPhase() const {
    if (!crit_caught_ms)
        return 0;
    const uint64_t age = live::NowMs() - crit_caught_ms;
    return age < motion::ListOutMs ? 1 : age < motion::ListOutMs + motion::CaughtBandMs ? 2 : 0;
}

void Publisher::CritV5(const live::LiveSnapshot& s, int k, const std::vector<int>& todo) {
    Catalog* cat = services.catalog;
    const bool de = lang == static_cast<int>(Lang::EUde);
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const auto& all = cat->Critters(k);
    const auto tw = [&](const std::string& t, int scale) { return widths.Measure(t) * scale / 10; };
    static const char* const KindEn[] = {"insects", "fish", "sea creatures"};
    static const char* const KindDe[] = {"Insekten", "Fische", "Meerestiere"};
    const int left = static_cast<int>(todo.size());
    const std::string sub = de ? "Noch " + std::to_string(left) + " " + KindDe[k] + " zu fangen"
                               : std::to_string(left) + " " + KindEn[k] + " still to catch";
    o_crit.T("crit.v5.left", sub);
    // the "?" after the subtitle (FIX-crit 4, FIX-mofix4 1): the 46 px disc's centre 10 px after the subtitle's drawn
    // ink (the label at x 430, 26 px; it moved from 393 and the disc covered "catch", r5 M11); an empty or unmeasured subtitle puts it where the subtitle starts, never at x 0
    const int subw = sub.empty() ? 0 : DrawnW(widths, sub, 26);
    o_crit.I("crit.v5.tipx", 430 + (subw > 0 ? subw + 10 : 0) + 23);
    o_crit.I("crit.v5.ok", s.clock_ok && s.hemi >= 0 ? 1 : 0);
    static const char* const MoEn[] = {"Jan.", "Feb.", "Mar.", "Apr.", "May", "June",
                                       "July", "Aug.", "Sept.", "Oct.", "Nov.", "Dec."};
    const auto mon = [&](int mo) {
        char lab[8];
        std::snprintf(lab, sizeof lab, "%04d", 200 + mo);
        return Msg("LayoutMsg/MenuBookDetail", lab, MoEn[mo - 1]);
    };
    struct Row {
        int i;
        uint32_t hours;
        bool leaving;
    };
    std::vector<Row> now, later;
    int nm = 0, nt = 0;
    std::vector<std::pair<int, uint32_t>> tmr; // collect12: the ones from tomorrow, so the note can name them
    if (s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12)
        for (const int i : todo) {
            const uint32_t m = CritterHours(*cat, k, all[i].item, s.mo, s.hemi);
            if (!m)
                continue;
            ++nm;
            const bool leaving = !CritterHours(*cat, k, all[i].item, s.mo % 12 + 1, s.hemi);
            if ((m >> s.h) & 1)
                now.push_back({i, m, leaving});
            else if ((m & 0xffffff) >> (s.h + 1))       // an hour still to come today, before midnight
                later.push_back({i, m, leaving});
            else {
                ++nt;                                       // its next hour is after midnight: tomorrow
                tmr.push_back({i, m});
            }
        }
    // the ones that leave after this month first, then the book's order
    std::stable_sort(now.begin(), now.end(), [](const Row& a, const Row& b) { return a.leaving > b.leaving; });
    // later today: the soonest first
    const auto wait = [&](uint32_t m) {
        for (int d = 1; s.h + d < 24; ++d)
            if ((m >> (s.h + d)) & 1)
                return d;
        return 24;
    };
    std::stable_sort(later.begin(), later.end(),
                     [&](const Row& a, const Row& b) { return wait(a.hours) < wait(b.hours); });
    const int nh = static_cast<int>(now.size()), nl = static_cast<int>(later.size());
    constexpr int HereRows = 5, LaterRows = 2, LaterRowsC = 3; // the crit page's rows; the cpedia moment's Later rows
    const auto N = [](int n) { return std::to_string(n); };
    // every count says what the rows under it show (FIX b05 1, b02): "5 of 7 here now" when rows are left out
    o_crit.T("crit.v5.hn", !s.clock_ok      ? ""
                           : nh <= HereRows ? (de ? N(nh) + " von " + N(nm) + " diesen Monat"
                                                  : N(nh) + " of the " + N(nm) + " to catch this month")
                           : de             ? N(HereRows) + " von " + N(nh) + " jetzt da  ·  " + N(nm) + " diesen Monat"
                                            : N(HereRows) + " of " + N(nh) + " here now  ·  " + N(nm) + " this month");
    const auto later_note = [&](int rows) {
        std::string t;
        // collect12: when every Later row is shown the rows are the count, so the note keeps its room for tomorrow
        if (nl > 0 && (nl > rows || nt == 0))
            t = nl <= rows ? (de ? N(nl) + " noch vor Mitternacht" : N(nl) + " more before midnight")
                           : (de ? N(rows) + " von " + N(nl) + " vor Mitternacht" : N(rows) + " of " + N(nl) + " before midnight");
        // collect12 (Fable: "1 from tomorrow" with no row for it): the note names the first one and its hour,
        // "Tarantula tomorrow from 7 PM" or "2 from tomorrow, first Tarantula at 7 PM"
        if (nt > 0) {
            const uint32_t m = tmr[0].second & 0xffffff;
            int h0 = 0;
            while (h0 < 24 && !((m >> h0) & 1))
                ++h0;
            const std::string at = de ? std::to_string(h0) + " Uhr"
                                      : std::to_string(h0 % 12 == 0 ? 12 : h0 % 12) + (h0 < 12 ? " AM" : " PM");
            const std::string who = ItemTitle(s, all[tmr[0].first].item);
            t += (t.empty() ? "" : "  ·  ") +
                 (nt == 1 ? (de ? who + " morgen ab " + at : who + " tomorrow from " + at)
                          : (de ? N(nt) + " ab morgen, zuerst " + who + " um " + at
                                : N(nt) + " from tomorrow, first " + who + " at " + at));
        }
        return t;
    };
    o_crit.T("crit.v5.tn", !s.clock_ok ? "" : later_note(LaterRows));
    // the cpedia moment's subtitle: "5 of 7 out now  ·  41 insects" (collect11b: names the kind; collect12: the title
    // above already says "Still to catch", so the line gives the numbers only)
    const std::string out_now = nh <= HereRows ? (de ? N(nh) + " jetzt da" : N(nh) + " out now")
                                               : (de ? N(HereRows) + " von " + N(nh) + " jetzt da" : N(HereRows) + " of " + N(nh) + " out now");
    o_crit.T("crit.v5.stc", !s.clock_ok ? ""
                            : de       ? out_now + "  ·  " + N(left) + " " + KindDe[k]
                                       : out_now + "  ·  " + N(left) + " " + KindEn[k]);
    o_crit.I("crit.t.n", std::min(nl, LaterRows));
    o_crit.T("crit.h.empty", nh ? ""
                             : !s.clock_ok ? (de ? "Die Uhrzeit ist noch nicht gelesen" : "The time is not read yet")
                             : de          ? "Gerade ist nichts Neues draußen"
                                           : "Nothing new is out right now");
    o_crit.T("crit.t.empty", !later.empty() ? ""
                             : de          ? "Vor Mitternacht kommt nichts mehr dazu"
                                           : "Nothing more comes out before midnight");
    // water under the silhouette: 0 river, 1 pond, 2 sea, 3 land (insects)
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
    // row geometry of the manifest (patch_v5pagesB.py): name x 228, line 2 text x 262, right edge 1180
    constexpr int TextX = 262, Right = 1180, BarX = 564, BarW = 436;
    // the hour axis over the bars (mocks/p3/cpedia.png): shown when any row draws a bar
    // motion12c, the caught row (KEEP; MOTION-SPEC Post_ListOut 400): a Here row whose critter left the list
    // because it was caught (one fewer to catch, same kind and list) stays in its slot while it fades out
    // (crit.gone.r, the manifest's crit_lv<r> groups), then the caught band fades into that slot (267) for
    // CaughtBandMs, then the rows close up
    {
        int gone = -1;
        if (s.clock_ok && crit_shown_k == k && crit_shown_list == crit_list &&
            crit_shown_n == static_cast<int>(todo.size()) + 1)
            for (int r = 0; r < static_cast<int>(crit_shown.size()); ++r)
                if (std::find(todo.begin(), todo.end(), crit_shown[r]) == todo.end())
                    gone = gone == -1 ? r : -2;
        if (gone >= 0) {
            crit_gone_i = crit_shown[gone];
            crit_gone_r = gone;
            crit_gone_h = s.h;
            crit_gone_mi = s.mi;
            crit_gone_hours = CritterHours(*cat, k, all[crit_gone_i].item, s.mo, s.hemi);
            crit_gone_leaving = !CritterHours(*cat, k, all[crit_gone_i].item, s.mo % 12 + 1, s.hemi);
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
    int hole = -1; // the band's slot: no row there
    if (phase && crit_gone_r >= 0 && crit_gone_r < HereRows) {
        const int r = std::min(crit_gone_r, static_cast<int>(now.size()));
        now.insert(now.begin() + r, Row{crit_gone_i, crit_gone_hours, crit_gone_leaving});
        if (phase == 2)
            hole = r;
    }
    const int nd = static_cast<int>(now.size()); // the Here rows drawn (with the leaving row or the band's hole)
    o_crit.I("crit.h.n", std::min(nd, HereRows));
    // collect12b (lead, Dec 8: the "Here now" card sizes to its rows, no empty band; the Later group moves up with it):
    // the card's three mid strips (shadow, border, face: 399, 402, 412 px for 5 rows) show h+dy px of their rect
    // (fill_bind, max = h, the rect moved by y_bind dy), the bottom bands and everything under the card move by dy.
    // One row's height is kept when nothing is here ("Nothing new is out right now" sits in it). patch_v5collect12b.py
    const int here_dy = -(HereRows - std::clamp(nd, 1, HereRows)) * 86;
    o_crit.I("crit.v5.dy", here_dy);
    o_crit.I("crit.v5.hf0", 399 + here_dy);
    o_crit.I("crit.v5.hf1", 402 + here_dy);
    o_crit.I("crit.v5.hf2", 412 + here_dy);
    o_crit.I("crit.gone.r", phase ? hole >= 0 ? hole : std::min(crit_gone_r, nd - 1) : -1);
    o_crit.I("crit.caught.ms", phase ? static_cast<int64_t>(crit_caught_ms % 100000000) : 0);
    o_crit.I("crit.band.on", hole >= 0 ? 1 : 0);
    o_crit.I("crit.band.y", std::max(hole, 0) * 86); // the rows' pitch (patch_v5pagesB.py)
    if (hole >= 0) {
        char at[24];
        const int h12 = crit_gone_h % 12 == 0 ? 12 : crit_gone_h % 12;
        if (de)
            std::snprintf(at, sizeof at, "%d:%02d", crit_gone_h, crit_gone_mi);
        else
            std::snprintf(at, sizeof at, "%d:%02d %s", h12, crit_gone_mi, crit_gone_h < 12 ? "AM" : "PM");
        o_crit.T("crit.band.t1", de ? name(crit_gone_i) + " um " + at + " Uhr gefangen" : name(crit_gone_i) + " caught at " + at);
        o_crit.T("crit.band.t2", de ? "Bring es Eugen ins Museum" : "Bring it to Blathers to donate");
    } else {
        o_crit.T("crit.band.t1", "");
        o_crit.T("crit.band.t2", "");
    }
    int axis = 0;
    for (int r = 0; r < std::min(nd, HereRows); ++r)
        axis |= r != hole && (now[r].hours & 0xffffff) != 0xffffff;
    o_crit.I("crit.ax.on", axis);
    o_crit.T("crit.ax.a", de ? "0 Uhr" : "12 AM");
    o_crit.T("crit.ax.n", de ? "12 Uhr" : "noon");
    o_crit.T("crit.ax.b", de ? "24 Uhr" : "12 AM");
    // the cpedia moment's rows (mocks/p3/cpedia.png): Here now and Later today the same, each line 2 "River ·
    // 9 AM - 4 PM · Dec. - Mar." with the design's short place ("River (clifftop)") and a leaving one's last day as
    // plain text ("leaves Dec. 31"), the shadow as its size word alone
    //   crit.h.<r>.mline / .msh             the Here now rows' line and word (r < 5)
    //   crit.l.<r>.* (r < 3), crit.l.n      Later today: on, name, price, bellx5, pic, mline, msh, sh.on, oval,
    //                                        bar, now.x
    const auto short_place = [&](const CritterInfo& info) {
        std::string p = info.place[de];
        for (const char* cut : {", on the ", ", auf der "}) {
            const size_t at = p.find(cut);
            if (at != std::string::npos)
                p = p.substr(0, at) + " (" + p.substr(at + std::string{cut}.size()) + ")";
        }
        return p;
    };
    const auto mshadow = [&](const CritterInfo& info) {
        const int sh = k == 0 ? -1 : info.shadow;
        return sh >= 0 && sh < 8 ? std::string{(de ? ShDe : ShEn)[sh]} : std::string{};
    };
    // one row of the crit page (Here now and Later today alike, FIX b05 2 / 4): line 1 name and price, line 2
    // "River (clifftop)  ·  4 PM - 9 AM  ·  Dec. - Mar." (or the leaving pill), the shadow's size word at the right
    const std::string& sep0 = sep;
    const auto put_row = [&](const std::string& p, const Row* row) {
        if (!row) {
            for (const char* q : {"on", "leave.on", "sh.on", "bar.on", "leave.w"})
                o_crit.I(p + q, 0);
            return;
        }
        const CritterInfo info = FindCritterInfo(*cat, k, all[row->i].item);
        o_crit.I(p + "on", 1);
        o_crit.T(p + "name", name(row->i));
        const std::string pr = price(row->i);
        o_crit.T(p + "price", pr);
        o_crit.I(p + "bellx", Right - tw(pr, 4) - 24 - 15);
        o_crit.I(p + "bellx5", Right - DrawnW(widths, pr, 34) - 10 - 30); // the price at 34 px, the bell 10 px before it (the anchor rule)
        o_crit.I(p + "bellx6", Right - tw(pr, TypeScale(34)) - 10 - 34); // the row price at 34 px (FIX-crit 4; the type table scale)
        o_crit.T(p + "pic", pic(row->i, info, 150, 68));
        const std::string hrs = HoursText(row->hours, de);
        // collect12 (Fable: the Mole cricket's line shrank): a line too wide for its 918 px at 26 px closes its gaps
        // to one space first, so "Underground, dig where it chirps  ·  All day  ·  Nov. - May" keeps its size
        const bool tight = tw(short_place(info) + sep + hrs + (row->leaving ? std::string{} : sep + months(row->i)), 4) > 918;
        const std::string sep = tight ? std::string{" · "} : sep0; // pages14: was double-encoded
        std::string line = short_place(info) + sep + hrs;
        std::string pill;
        if (row->leaving) {
            const int last = cal::MonthDays(s.y, s.mo);
            pill = de ? "Bis " + std::to_string(last) + ". " + mon(s.mo) : "Until " + mon(s.mo) + " " + std::to_string(last);
        } else {
            line += sep + months(row->i);
        }
        o_crit.T(p + "line", line);
        const int lx = TextX + tw(line, 4);
        o_crit.T(p + "leave", pill);
        o_crit.I(p + "leave.on", pill.empty() ? 0 : 1);
        const int pw = tw(pill, 4) + 28;
        o_crit.I(p + "leave.x", lx + 16);
        o_crit.I(p + "leave.w", pill.empty() ? 0 : pw);
        o_crit.I(p + "leave.cx", lx + 16 + pw / 2);
        o_crit.I(p + "tip.x", lx + 16 + pw + 28);
        // the size word alone beside its oval (as the cpedia moment), so line 2 keeps one line
        const std::string word = mshadow(info);
        o_crit.T(p + "sh", word);
        o_crit.I(p + "sh.on", word.empty() ? 0 : 1);
        if (!word.empty()) {
            const int sh = info.shadow;
            o_crit.T(p + "oval", std::string{Key} + "ui/crit/oval?w=60&h=18&ew=" + std::to_string(Oval[sh][0]) + "&eh=" + std::to_string(Oval[sh][1]));
            // FIX-pages1-r2 2: the word right-aligned at the price's edge, its 60 px oval 12 px before it
            o_crit.I(p + "ovx", Right - tw(word, 4) - 12 - 60);
        }
        // the bar only for set hours: an all-day critter says "All day" alone
        const bool bar = (row->hours & 0xffffff) != 0xffffff;
        o_crit.I(p + "bar.on", bar ? 1 : 0);
        char mask[8];
        std::snprintf(mask, sizeof mask, "%06x", static_cast<unsigned>(row->hours & 0xffffff));
        // the bar ticks every 3 hours (the key's default), as the design p3/cpedia.png
        o_crit.T(p + "bar", std::string{Key} + "ui/crit/hours?m=" + mask + "&w=" + std::to_string(BarW) + "&h=24");
        const double step = (BarW - 24) / 24.0;
        o_crit.I(p + "now.x", 12 + static_cast<int>((s.h + s.mi / 60.0) * step) - 5);
    };
    for (int r = 0; r < HereRows; ++r)
        put_row("crit.h." + std::to_string(r) + ".", r < nd && r != hole ? &now[r] : nullptr);
    for (int j = 0; j < LaterRows; ++j)
        put_row("crit.t." + std::to_string(j) + ".", j < nl ? &later[j] : nullptr);
    // collect11c (FIX b05 crit, b02 cpedia: the empty band under Later today): the freed last Later slot names what
    // arrives next month and is not caught yet - "New in Jan." and "Tarantula  ·  Snowflake  ·  +2 more"
    // the first month ahead that brings one (a northern December brings no insect in January, so March is named)
    std::vector<int> nx;
    int nmo = 0;
    if (s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12)
        for (int d = 1; d < 12 && nx.empty(); ++d) {
            nmo = (s.mo - 1 + d) % 12 + 1;
            for (const int i : todo)
                if (!CritterHours(*cat, k, all[i].item, s.mo, s.hemi) &&
                    CritterHours(*cat, k, all[i].item, nmo, s.hemi))
                    nx.push_back(i);
        }
    const int nn = static_cast<int>(nx.size());
    o_crit.I("crit.nx.on", nn > 0 && nl < LaterRows ? 1 : 0);
    o_crit.I("crit.nx.onc", nn > 0 && nl < LaterRowsC ? 1 : 0);
    {
        // collect12 (Fable: "New in Mar." sat at the row's name size, the critters at the small line size): the row
        // reads like the rows above it - the critters at name size beside the first one's picture, and the line
        // under them says when: "Honeybee" / "New in Mar., not out before then"
        std::string names;
        for (int j = 0; j < std::min(nn, 2); ++j)
            names += (j ? sep : std::string{}) + name(nx[j]);
        // pages13b (r4 cpedia: Honeybee read as due later today): the line opens with "Not today", so the row under
        // the Later today rows says it is next month's, "Not today: new in Mar."
        std::string when = nn ? (de ? "Nicht heute: neu ab " : "Not today: new in ") + mon(nmo) : "";
        if (nn > 2)
            when += sep + "+" + N(nn - 2) + (de ? " weitere" : " more");
        o_crit.T("crit.nx.head", names);
        o_crit.T("crit.nx.names", when);
        o_crit.T("crit.nx.pic", nn ? pic(nx[0], FindCritterInfo(*cat, k, all[nx[0]].item), 150, 68) : "");
    }
    // pages14b (r5 M12: Honeybee "Not today: new in Mar." read as one of the Later today rows, 600 px empty right of
    // it): the row wears a "Coming next" pill at the card's right edge, as the leaving rows wear "Until Dec. 31"
    const auto tag = [&](const std::string& p, const std::string& t) {
        const int w = DrawnW(widths, t, 26) + 32;
        o_crit.T(p, t);
        o_crit.I(p + ".w", w);
        o_crit.I(p + ".x", Right - w);
        o_crit.I(p + ".cx", Right - w / 2);
    };
    tag("crit.nx.tag", de ? "Kommt als N\xc3\xa4" "chstes" : "Coming next");
    // pages14b (r5 M12 / page foot: crit at night 130 px empty under the Later card, y955-1080): with fewer than
    // five Here rows the Later card keeps its height and its third slot shows the first critter of tomorrow, the
    // one the note names - "Common butterfly" / "Flying about  ·  4 AM - 7 PM  ·  Sept. - June", pill "Tomorrow"
    {
        const bool slot1 = nl >= LaterRows || nn > 0;
        const bool tm = here_dy <= -86 && nt > 0 && slot1;
        o_crit.I("crit.tm.on", tm ? 1 : 0);
        o_crit.I("crit.v5.tdy", here_dy + (tm ? 86 : 0));
        o_crit.I("crit.v5.tf0", 176 + (tm ? 86 : 0));
        o_crit.I("crit.v5.tf1", 183 + (tm ? 86 : 0));
        tag("crit.tm.tag", de ? "Morgen" : "Tomorrow");
        if (tm) {
            const int i = tmr[0].first;
            const CritterInfo info = FindCritterInfo(*cat, k, all[i].item);
            o_crit.T("crit.tm.head", name(i));
            o_crit.T("crit.tm.pic", pic(i, info, 150, 68));
            const std::string hrs = HoursText(tmr[0].second, de), place = short_place(info), one = " · ";
            const int room = Right - (DrawnW(widths, de ? "Morgen" : "Tomorrow", 26) + 32) - 24 - 228;
            const auto fits = [&](const std::string& t) { return DrawnW(widths, t, 26) <= room; };
            std::string line = place + sep + hrs + sep + months(i);
            if (!fits(line))
                line = place + one + hrs + one + months(i);
            if (!fits(line))
                line = place + sep + hrs;
            const size_t comma = place.find(',');
            if (!fits(line) && comma != std::string::npos)
                line = place.substr(0, comma) + sep + hrs;
            o_crit.T("crit.tm.names", line);
            // the row names tomorrow's first one, so the note keeps the count of tonight's
            o_crit.T("crit.v5.tn", nl <= 0           ? ""
                                   : nl <= LaterRows ? (de ? N(nl) + " noch vor Mitternacht" : N(nl) + " more before midnight")
                                   : de ? N(LaterRows) + " von " + N(nl) + " vor Mitternacht"
                                        : N(LaterRows) + " of " + N(nl) + " before midnight");
        } else {
            o_crit.T("crit.tm.head", "");
            o_crit.T("crit.tm.pic", "");
            o_crit.T("crit.tm.names", "");
        }
    }
    // pages14 (r5 M12: the Mole cricket's where-line drew at 20 px, the others at 26): a line too wide for the
    // 702 px column closes its gaps to one space, then keeps the place's first words ("Underground"), so fit_text
    // never shrinks it (the runtime font is about 6% wider than the table)
    const auto mline = [&](const Row& row, const CritterInfo& info) {
        std::string tail;
        if (row.leaving) {
            const int last = cal::MonthDays(s.y, s.mo);
            tail = de ? "bis " + std::to_string(last) + ". " + mon(s.mo) : "leaves " + mon(s.mo) + " " + std::to_string(last);
        } else {
            tail = months(row.i);
        }
        const std::string place = short_place(info), hrs = HoursText(row.hours, de), one = " · ";
        const auto fits = [&](const std::string& t) { return tw(t, 4) * 106 / 100 <= 702; };
        std::string line = place + sep + hrs + sep + tail;
        if (!fits(line))
            line = place + one + hrs + one + tail;
        const size_t comma = place.find(',');
        if (!fits(line) && comma != std::string::npos)
            line = place.substr(0, comma) + one + hrs + one + tail;
        return line;
    };
    for (int r = 0; r < HereRows; ++r) {
        const std::string p = "crit.h." + std::to_string(r) + ".";
        if (r >= nd || r == hole) {
            o_crit.T(p + "mline", "");
            o_crit.T(p + "msh", "");
            continue;
        }
        const CritterInfo info = FindCritterInfo(*cat, k, all[now[r].i].item);
        o_crit.T(p + "mline", mline(now[r], info));
        o_crit.T(p + "msh", mshadow(info));
    }
    const int nlc = std::min(nl, LaterRowsC);
    o_crit.I("crit.l.n", nlc);
    {
        // collect12b (Fable: a row's gap between "Pill bug" and the New-in row on the cpedia moment): the New-in row
        // follows the last Later row (it sat in the third slot), and the Later card ends under its last slot
        // (261, 260, 266 px mid strips for 3 slots). With no Later row the empty line keeps the second slot.
        const int onc = nn > 0 && nlc < LaterRowsC ? 1 : 0;
        const int slots = nlc ? std::min(nlc + onc, LaterRowsC) : 2 + onc;
        const int ldy = -(LaterRowsC - slots) * 86;
        o_crit.I("crit.v5.nxdy", here_dy + (nlc == 1 ? -86 : 0));
        o_crit.I("crit.v5.ldy", here_dy + ldy);
        o_crit.I("crit.v5.lf0", 261 + ldy);
        o_crit.I("crit.v5.lf1", 260 + ldy);
        o_crit.I("crit.v5.lf2", 266 + ldy);
    }
    for (int r = 0; r < LaterRowsC; ++r) {
        const std::string p = "crit.l." + std::to_string(r) + ".";
        if (r >= nlc) {
            for (const char* q : {"on", "sh.on", "bar.on"})
                o_crit.I(p + q, 0);
            continue;
        }
        const Row& row = later[r];
        const CritterInfo info = FindCritterInfo(*cat, k, all[row.i].item);
        o_crit.I(p + "on", 1);
        o_crit.T(p + "name", name(row.i));
        const std::string pr = price(row.i);
        o_crit.T(p + "price", pr);
        o_crit.I(p + "bellx5", Right - DrawnW(widths, pr, 34) - 10 - 30);
        o_crit.T(p + "pic", pic(row.i, info, 150, 68));
        o_crit.T(p + "mline", mline(row, info));
        const std::string word = mshadow(info);
        o_crit.T(p + "msh", word);
        o_crit.I(p + "sh.on", word.empty() ? 0 : 1);
        if (!word.empty()) {
            const int sh = info.shadow;
            o_crit.T(p + "oval", std::string{Key} + "ui/crit/oval?w=60&h=18&ew=" + std::to_string(Oval[sh][0]) +
                                     "&eh=" + std::to_string(Oval[sh][1]));
        }
        o_crit.I(p + "bar.on", 1);
        char mask[8];
        std::snprintf(mask, sizeof mask, "%06x", static_cast<unsigned>(row.hours & 0xffffff));
        // the bar ticks every 3 hours (the key's default), as the design p3/cpedia.png
        o_crit.T(p + "bar", std::string{Key} + "ui/crit/hours?m=" + mask + "&w=" + std::to_string(BarW) + "&h=24");
        const double step = (BarW - 24) / 24.0;
        o_crit.I(p + "now.x", 12 + static_cast<int>((s.h + s.mi / 60.0) * step) - 5);
    }
    // the card of a tapped row (mocks/p3/critter-card.png): price, where, shadow, museum, hours and the
    // months it is out, all from the same row facts as the list
    const int c = crit_card;
    // 0..4 the Here now rows, 5..6 the Later today rows (the crit page's taps crit.card.<n>)
    const Row* cr = c >= 0 && c < HereRows && c < nd && c != hole                    ? &now[c]
                    : c >= HereRows && c - HereRows < std::min(nl, LaterRows)        ? &later[c - HereRows]
                                                                                     : nullptr;
    o_crit.I("crit.c.on", cr ? 1 : 0);
    if (!cr)
        return;
    const CritterInfo info = FindCritterInfo(*cat, k, all[cr->i].item);
    const std::string nm_ = name(cr->i);
    o_crit.T("crit.c.name", nm_);
    o_crit.T("crit.c.plate", std::string{Key} + "ui/nameplate?w=" + std::to_string(tw(nm_, TypeScale(34)) + 48) + "&h=56&c=2f7a5e");
    o_crit.I("crit.c.name.cx", 98 + (tw(nm_, TypeScale(34)) + 48) / 2);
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
    o_crit.I("crit.c.sh.on", word.empty() ? 0 : 1);
    // y_bind is an offset from the rect (price 359, place 422): the price and place rows sit on an even pitch beside the 300-high picture: 60 for five fish rows, 72 for four
    o_crit.I("crit.c.y1", word.empty() ? 3 : -3);
    o_crit.I("crit.c.y1i", word.empty() ? 3 : -3);
    o_crit.I("crit.c.y2", word.empty() ? 12 : -6);
    o_crit.I("crit.c.y2i", word.empty() ? 12 : -6);
    if (!word.empty())
        o_crit.T("crit.c.oval", std::string{Key} + "ui/crit/oval?w=60&h=18&ew=" + std::to_string(Oval[sh][0]) +
                                    "&eh=" + std::to_string(Oval[sh][1]));
    const bool given = std::find(s.donated.begin(), s.donated.end(), all[cr->i].item) != s.donated.end();
    o_crit.T("crit.c.mus", given ? (de ? "Schon im Museum" : "In the museum")
                                 : (de ? "Eugen braucht es noch" : "Blathers still needs it"));
    const std::string hrs = HoursText(cr->hours, de);
    o_crit.T("crit.c.hours", hrs);
    std::string pill;
    if (cr->leaving) {
        const int last = cal::MonthDays(s.y, s.mo);
        pill = de ? "Bis " + std::to_string(last) + ". " + mon(s.mo) : "Until " + mon(s.mo) + " " + std::to_string(last);
    }
    o_crit.T("crit.c.leave", pill);
    o_crit.I("crit.c.leave.on", pill.empty() ? 0 : 1);
    const int pw = tw(pill, 5) + 28, px = 522 + tw(hrs, 5) + 16; // the 34 px rows (collect11c: the facts fill the right third)
    o_crit.I("crit.c.leave.x", px);
    o_crit.I("crit.c.leave.w", pill.empty() ? 0 : pw);
    o_crit.I("crit.c.leave.cx", px + pw / 2);
    // pages14b (r5 M8 critter-card: the right third x880-1140, y340-640 blank): a box beside the facts, as tall as
    // the picture, says when to catch it - "Out now" / "until 7 PM", the day's hours bar with the now mark, and the
    // season's end "Through June" - when every fact line ends before it (a long place such as "Underground, dig
    // where it chirps" keeps the whole width and no box)
    {
        int end = std::max({DrawnW(widths, pr.empty() ? std::string{} : de ? "Verkauf: " + pr : "Sells for " + pr, 34),
                            DrawnW(widths, info.place[de], 34), DrawnW(widths, word, 34),
                            DrawnW(widths, de ? "Eugen braucht es noch" : "Blathers still needs it", 34),
                            DrawnW(widths, hrs, 34) + (pill.empty() ? 0 : 16 + DrawnW(widths, pill, 34) + 28)});
        end += 522;
        const bool box = end <= 870 && s.clock_ok;
        o_crit.I("crit.c.box.on", box ? 1 : 0);
        const uint32_t m = cr->hours & 0xffffff;
        const auto at = [&](int h) {
            h %= 24;
            return de ? std::to_string(h) + " Uhr" : std::to_string(h % 12 == 0 ? 12 : h % 12) + (h < 12 ? " AM" : " PM");
        };
        std::string st1, st2;
        const bool here = (m >> s.h) & 1;
        int h0 = s.h;
        if (!here)
            while (h0 < 24 && !((m >> h0) & 1))
                ++h0;
        if (m == 0xffffff) {
            st1 = de ? "Jetzt da" : "Out now";
            st2 = de ? "den ganzen Tag" : "all day long";
        } else {
            int h1 = h0;
            while (h1 < h0 + 24 && ((m >> (h1 % 24)) & 1))
                ++h1;
            st1 = here ? (de ? "Jetzt da" : "Out now") : (de ? "Ab " : "Out at ") + at(h0);
            st2 = (de ? "bis " : "until ") + at(h1);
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
        char mk[8];
        std::snprintf(mk, sizeof mk, "%06x", static_cast<unsigned>(m));
        o_crit.T("crit.c.bar", std::string{Key} + "ui/crit/hours?m=" + mk + "&w=220&h=24");
        o_crit.I("crit.c.now.x", 12 + static_cast<int>((s.h + s.mi / 60.0) * (220 - 24) / 24.0) - 5);
    }
    for (int mo = 1; mo <= 12; ++mo) {
        o_crit.I("crit.c.mo." + std::to_string(mo), CritterHours(*cat, k, all[cr->i].item, mo, s.hemi) ? 1 : 0);
        static const char* const En3[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                            "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        static const char* const De3[12] = {"Jan", "Feb", "Mär", "Apr", "Mai", "Jun",
                                            "Jul", "Aug", "Sep", "Okt", "Nov", "Dez"};
        o_crit.T("crit.c.mn." + std::to_string(mo), (de ? De3 : En3)[mo - 1]); // the mock's three letters
    }
}

} // namespace acnh
