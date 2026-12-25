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
#include "acnh_critters.h"
#include "acnh_goods.h"
#include "acnh_lang.h"

namespace acnh {

using namespace pub;

namespace {
constexpr int FactX = 548, FactPad = 20, FactGap = 12, FactBarX = 760, FactBarW = 360, FactBarMin = 200, FactBoxX = 882, FactBoxBarW = 220;

std::string CoveredDots(uint32_t hours, int x, int wide) {
    if ((hours & 0x800001) != 0x800001 || (hours & 0xffffff) == 0xffffff)
        return "";
    const unsigned under = critday::UnderNow(x, wide, 24);
    return under ? "&skip=" + std::to_string(under) : "";
}

std::string Clock(int h, bool de) {
    h %= 24;
    if (de)
        return std::to_string(h) + " Uhr";
    return std::to_string(h % 12 ? h % 12 : 12) + (h < 12 ? " AM" : " PM");
}

std::string HoursText(uint32_t m, bool de) {
    m &= 0xffffff;
    if (m == 0xffffff)
        return de ? "Ganztägig" : "All day";
    int start = 0;
    while ((m >> start) & 1)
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
}

int Publisher::CritCaughtPhase() const {
    return crit_caught::Phase(crit_caught_ms, live::NowMs());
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
    std::vector<std::pair<int, uint32_t>> tmr;
    if (s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12) {
        const auto hours = [&](int i, int mo) { return CritterHours(*cat, k, all[i].item, mo, s.hemi); };
        const critday::Split sp = critday::Classify(todo, s.mo, s.h, s.d >= cal::MonthDays(s.y, s.mo), hours);
        const auto leaving = [&](int i) { return !hours(i, s.mo % 12 + 1); };
        for (const auto& [i, m] : sp.now)
            now.push_back({i, m, leaving(i)});
        for (const auto& [i, m] : sp.later)
            later.push_back({i, m, leaving(i)});
        tmr = sp.tomorrow;
        nm = sp.this_month;
        nt = static_cast<int>(tmr.size());
    }
    std::stable_sort(now.begin(), now.end(), [](const Row& a, const Row& b) { return a.leaving > b.leaving; });
    const auto wait = [&](uint32_t m) {
        for (int d = 1; s.h + d < 24; ++d)
            if ((m >> (s.h + d)) & 1)
                return d;
        return 24;
    };
    std::stable_sort(later.begin(), later.end(),
                     [&](const Row& a, const Row& b) { return wait(a.hours) < wait(b.hours); });
    const int nh = static_cast<int>(now.size()), nl = static_cast<int>(later.size());
    constexpr int HereRows = 5, LaterRows = 2, LaterRowsC = 3;
    const auto N = [](int n) { return std::to_string(n); };
    const std::string shown = nh > HereRows ? N(HereRows) + (de ? " von " : " of ") + N(nh) : N(nh);
    o_crit.T("crit.v5.hn", !s.clock_ok ? ""
                           : nm == 0   ? (de ? "Diesen Monat keine mehr" : "None to catch this month")
                           : de        ? shown + " jetzt da  ·  " + N(nm) + " diesen Monat"
                                       : shown + " here now  ·  " + N(nm) + " this month");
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
    const auto later_note = [&](int rows) {
        std::string t;
        if (nl > 0 && (nl > rows || nt == 0))
            t = nl <= rows ? (de ? N(nl) + " noch heute" : N(nl) + " more today") +
                                 (nl < rows && nn > 0 ? (de ? "  ·  neu ab " : "  ·  new in ") + mon(nmo) : std::string{})
                           : (de ? N(rows) + " von " + N(nl) + " vor Mitternacht" : N(rows) + " of " + N(nl) + " before midnight");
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
    // WHY: critic 12-20 (D17): the Critterpedia's two headers said one count two ways; both say crit.v5.left's line
    o_crit.T("crit.v5.stc", !s.clock_ok ? "" : sub);
    o_crit.I("crit.t.n", std::min(nl, LaterRows));
    o_crit.T("crit.h.empty", nh ? ""
                             : !s.clock_ok ? (de ? "Die Inselzeit ist nicht zu sehen" : "The island's time can't be seen")
                             : de          ? "Gerade ist nichts Neues draußen"
                                           : "Nothing new is out right now");
    o_crit.I("crit.clk", s.clock_ok ? 1 : 0);
    o_crit.T("crit.h.empty2", s.clock_ok ? (de ? "Schau in der nächsten Stunde wieder" : "Check again next hour")
                                         : (de ? "Die Liste kommt mit der Inselzeit" : "The list comes back with the island's time"));
    o_crit.T("crit.t.empty", !later.empty() ? ""
                             : !s.clock_ok ? (de ? "Später heute: auch mit der Inselzeit" : "Later today shows with it too")
                             : nn > 0      ? (de ? "Heute nichts mehr. Als Nächstes kommen:" : "Nothing more today. Coming next:")
                             : de          ? "Vor Mitternacht kommt nichts mehr dazu"
                                           : "Nothing more comes out before midnight");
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
    constexpr int TextX = 262, Right = 1180, BarX = 564, BarW = 436, PriceLift = 13, CpediaPriceLift = 19;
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
    int hole = -1;
    if (phase && crit_gone_r >= 0 && crit_gone_r < HereRows) {
        const int r = std::min(crit_gone_r, static_cast<int>(now.size()));
        now.insert(now.begin() + r, Row{crit_gone_i, crit_gone_hours, crit_gone_leaving});
        if (phase == 2)
            hole = r;
    }
    const int nd = static_cast<int>(now.size());
    o_crit.I("crit.h.n", std::min(nd, HereRows));
    // WHY: the empty tile (pe.crit) is 136 px tall, one row is 86 px: the card holds the tile when nothing is out
    const int here_dy = -(HereRows - std::clamp(nd, 1, HereRows)) * 86 + (nd == 0 ? 50 : 0);
    o_crit.I("crit.v5.dy", here_dy);
    o_crit.I("crit.v5.hf0", 399 + here_dy);
    o_crit.I("crit.v5.hf1", 402 + here_dy);
    o_crit.I("crit.v5.hf2", 412 + here_dy);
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
    for (int r = 0; r < std::min(nl, LaterRowsC); ++r)
        longest = std::max(longest, pub::LineW(widths, name(later[r].i), 34));
    const int bar_left = std::clamp(NameX + longest + NameAir - BarX, 0, BarW / 2);
    const double bar_step = (BarW - bar_left - 24) / 24.0;
    for (int q = 0; q < 5; ++q)
        o_crit.I("crit.ax.x" + std::to_string(q), std::lround(bar_left + q * 6 * (bar_step - (BarW - 24) / 24.0)));
    // WHY: "12 AM" is about 62 px wide; closer than that the hours between leave
    const bool all_hours = 6 * bar_step >= 78;
    int axis = 0;
    for (int r = 0; r < std::min(nd, HereRows); ++r)
        axis |= r != hole && (now[r].hours & 0xffffff) != 0xffffff;
    o_crit.I("crit.ax.on", axis);
    o_crit.T("crit.ax.a", de ? "0 Uhr" : "12 AM");
    o_crit.T("crit.ax.m", !all_hours ? "" : de ? "6 Uhr" : "6 AM");
    o_crit.T("crit.ax.n", de ? "12 Uhr" : "noon");
    o_crit.T("crit.ax.e", !all_hours ? "" : de ? "18 Uhr" : "6 PM");
    o_crit.T("crit.ax.b", de ? "24 Uhr" : "12 AM");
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
    const std::string& sep0 = sep;
    const auto put_row = [&](const std::string& p, const Row* row) {
        const int row_dy = p.starts_with("crit.t.") ? here_dy : 0;
        if (!row) {
            for (const char* q : {"on", "leave.on", "sh.on", "bar.on", "leave.w"})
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
        const std::string hrs = HoursText(row->hours, de);
        const bool tight = tw(short_place(info) + sep + hrs + (row->leaving ? std::string{} : sep + months(row->i)), 4) > 918;
        const std::string sep = tight ? std::string{" · "} : sep0;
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
        const std::string word = mshadow(info);
        o_crit.T(p + "sh", word);
        o_crit.I(p + "sh.on", word.empty() ? 0 : 1);
        o_crit.I(p + "pry", row_dy - (word.empty() ? 0 : PriceLift));
        if (!word.empty()) {
            const int sh = info.shadow;
            o_crit.T(p + "oval", std::string{Key} + "ui/crit/oval?w=60&h=18&ew=" + std::to_string(Oval[sh][0]) + "&eh=" + std::to_string(Oval[sh][1]));
            o_crit.I(p + "ovx", Right - tw(word, 4) - 12 - 60);
        }
        const bool bar = (row->hours & 0xffffff) != 0xffffff;
        o_crit.I(p + "bar.on", bar ? 1 : 0);
        const int now_at = 12 + static_cast<int>((s.h + s.mi / 60.0) * bar_step);
        char mask[8];
        std::snprintf(mask, sizeof mask, "%06x", static_cast<unsigned>(row->hours & 0xffffff));
        o_crit.T(p + "bar", std::string{Key} + "ui/crit/hours?m=" + mask + "&w=" + std::to_string(BarW) + "&h=24&wrap=1" + (bar_left ? "&left=" + std::to_string(bar_left) : std::string{}) + CoveredDots(row->hours, now_at, BarW - bar_left));
        o_crit.I(p + "now.x", bar_left + now_at - 5);
    };
    for (int r = 0; r < HereRows; ++r)
        put_row("crit.h." + std::to_string(r) + ".", r < nd && r != hole ? &now[r] : nullptr);
    for (int j = 0; j < LaterRows; ++j)
        put_row("crit.t." + std::to_string(j) + ".", j < nl ? &later[j] : nullptr);
    o_crit.I("crit.nx.on", nn > 0 && nl < LaterRows ? 1 : 0);
    o_crit.I("crit.nx.onc", nn > 0 && nl < LaterRowsC ? 1 : 0);
    {
        constexpr int NextWrap = 900;
        std::string names = nn ? name(nx[0]) : std::string{};
        const std::string both = nn > 1 ? names + sep + name(nx[1]) : names;
        const int told = nn > 1 && DrawnW(widths, both, 34) > NameFits(NextWrap) ? 1 : std::min(nn, 2);
        names = told > 1 ? both : names;
        std::string when = nn ? (de ? "Neu ab " : "New in ") + mon(nmo) : "";
        if (nn > told)
            when += sep + "+" + N(nn - told) + (de ? " weitere" : " more");
        o_crit.T("crit.nx.head", names);
        o_crit.T("crit.nx.names", when);
        o_crit.T("crit.nx.pic", nn ? pic(nx[0], FindCritterInfo(*cat, k, all[nx[0]].item), 150, 56) : "");
    }
    const auto tag = [&](const std::string& p, const std::string& t) {
        const int w = DrawnW(widths, t, 26) + 32;
        o_crit.T(p, t);
        o_crit.I(p + ".w", w);
        o_crit.I(p + ".x", Right - w);
        o_crit.I(p + ".cx", Right - w / 2);
    };
    tag("crit.nx.tag", de ? "Kommt als N\xc3\xa4" "chstes" : "Coming next");
    {
        const bool slot1 = nl >= LaterRows || nn > 0;
        const bool tm = here_dy <= -86 && nt > 0 && slot1;
        o_crit.I("crit.tm.on", tm ? 1 : 0);
        // WHY: the manifest's card (patch_r1221fu22.py LATER_CUT) drops two of its 20 px tiles when it holds one line only
        const int end_dy = tm ? 86 : nl == 0 && nn == 0 ? -40 : 0;
        o_crit.I("crit.v5.tdy", here_dy + end_dy);
        o_crit.I("crit.v5.tf0", 176 + end_dy);
        o_crit.I("crit.v5.tf1", 183 + end_dy);
        tag("crit.tm.tag", de ? "Morgen" : "Tomorrow");
        if (tm) {
            const int i = tmr[0].first;
            const CritterInfo info = FindCritterInfo(*cat, k, all[i].item);
            o_crit.T("crit.tm.head", name(i));
            o_crit.T("crit.tm.pic", pic(i, info, 150, 56));
            const std::string hrs = HoursText(tmr[0].second, de), place = short_place(info), one = " · ";
            const std::string day = de ? "Morgen" : "Tomorrow";
            const int room = Right - 24 - 228;
            const auto fits = [&](const std::string& t) { return DrawnW(widths, t, 26) <= room; };
            std::string line = day + sep + hrs + sep + place;
            if (!fits(line))
                line = day + one + hrs + one + place;
            const size_t comma = place.find(',');
            if (!fits(line) && comma != std::string::npos)
                line = day + one + hrs + one + place.substr(0, comma);
            if (!fits(line))
                line = day + one + hrs;
            o_crit.T("crit.tm.names", line);
            o_crit.T("crit.v5.tn", nl <= 0           ? (de ? "Heute nichts mehr · dann morgen" : "None more tonight · then tomorrow")
                                   : nl <= LaterRows ? (de ? N(nl) + " noch heute · dann morgen" : N(nl) + " more tonight · then tomorrow")
                                   : de ? N(LaterRows) + " von " + N(nl) + " heute · dann morgen"
                                        : N(LaterRows) + " of " + N(nl) + " tonight · then tomorrow");
        } else {
            o_crit.T("crit.tm.head", "");
            o_crit.T("crit.tm.pic", "");
            o_crit.T("crit.tm.names", "");
        }
    }
    // WHY: the runtime font draws about 6% wider than the width table
    const auto mline = [&](const Row& row, const CritterInfo& info) {
        std::string tail;
        if (row.leaving) {
            const int last = cal::MonthDays(s.y, s.mo);
            tail = de ? "bis " + std::to_string(last) + ". " + mon(s.mo) : "leaves " + mon(s.mo) + " " + std::to_string(last);
        } else {
            tail = months(row.i);
        }
        const std::string place = short_place(info), hrs = HoursText(row.hours, de);
        const auto fits = [&](const std::string& t) { return tw(t, 4) * 106 / 100 <= 702; };
        std::string line = place + sep + hrs + sep + tail;
        const size_t comma = place.find(',');
        if (!fits(line) && comma != std::string::npos)
            line = place.substr(0, comma) + sep + hrs + sep + tail;
        return line;
    };
    for (int r = 0; r < HereRows; ++r) {
        const std::string p = "crit.h." + std::to_string(r) + ".";
        if (r >= nd || r == hole) {
            o_crit.T(p + "mline", "");
            o_crit.T(p + "msh", "");
            o_crit.I(p + "cpy", 0);
            continue;
        }
        const CritterInfo info = FindCritterInfo(*cat, k, all[now[r].i].item);
        o_crit.T(p + "mline", mline(now[r], info));
        o_crit.T(p + "msh", mshadow(info));
        o_crit.I(p + "cpy", mshadow(info).empty() ? 0 : -CpediaPriceLift);
        o_crit.I(p + "movx", Right - DrawnW(widths, mshadow(info), 26) - 12 - 60);
    }
    const int nlc = std::min(nl, LaterRowsC);
    o_crit.I("crit.l.n", nlc);
    {
        const int onc = nn > 0 && nlc < LaterRowsC ? 1 : 0;
        const int slots = std::min(std::max(nlc, 1) + onc, LaterRowsC);
        const int ldy = -(LaterRowsC - slots) * 86;
        o_crit.I("crit.v5.nxdy", here_dy + (nlc <= 1 ? -86 : 0));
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
            o_crit.I(p + "cpy", here_dy);
            continue;
        }
        const Row& row = later[r];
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
        o_crit.I(p + "cpy", here_dy - (word.empty() ? 0 : CpediaPriceLift));
        o_crit.I(p + "movx", Right - DrawnW(widths, word, 26) - 12 - 60);
        if (!word.empty()) {
            const int sh = info.shadow;
            o_crit.T(p + "oval", std::string{Key} + "ui/crit/oval?w=60&h=18&ew=" + std::to_string(Oval[sh][0]) +
                                     "&eh=" + std::to_string(Oval[sh][1]));
        }
        o_crit.I(p + "bar.on", 1);
        const int now_at = 12 + static_cast<int>((s.h + s.mi / 60.0) * bar_step);
        char mask[8];
        std::snprintf(mask, sizeof mask, "%06x", static_cast<unsigned>(row.hours & 0xffffff));
        o_crit.T(p + "bar", std::string{Key} + "ui/crit/hours?m=" + mask + "&w=" + std::to_string(BarW) + "&h=24&wrap=1" + (bar_left ? "&left=" + std::to_string(bar_left) : std::string{}) + CoveredDots(row.hours, now_at, BarW - bar_left));
        o_crit.I(p + "now.x", bar_left + now_at - 5);
    }
    for (int r = 0; r < critday::Card::Rows; ++r)
        crit_card.rows[r] = r < HereRows ? (r < nd && r != hole ? now[r].i : -1)
                                         : r - HereRows < std::min(nl, LaterRows) ? later[r - HereRows].i : -1;
    crit_card.Listed();
    crit_card.Step(todo);
    Row own{crit_card.at, 0, false};
    if (own.i >= 0 && s.clock_ok && s.hemi >= 0) {
        own.hours = CritterHours(*cat, k, all[own.i].item, s.mo, s.hemi);
        own.leaving = own.hours && !CritterHours(*cat, k, all[own.i].item, s.mo % 12 + 1, s.hemi);
        if (!own.hours)
            own.hours = CritterHours(*cat, k, all[own.i].item, s.mo % 12 + 1, s.hemi);
    }
    const Row* cr = own.hours ? &own : nullptr;
    o_crit.I("crit.c.on", cr ? 1 : 0);
    if (!cr)
        return;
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
    o_crit.I("crit.c.sh.on", word.empty() ? 0 : 1);
    o_crit.I("crit.c.y1", word.empty() ? 7 : 0);
    o_crit.I("crit.c.y1i", word.empty() ? 7 : 0);
    o_crit.I("crit.c.y2", word.empty() ? 23 : 0);
    o_crit.I("crit.c.y2i", word.empty() ? 23 : 0);
    if (!word.empty())
        o_crit.T("crit.c.oval", std::string{Key} + "ui/crit/oval?w=60&h=18&ew=" + std::to_string(Oval[sh][0]) +
                                    "&eh=" + std::to_string(Oval[sh][1]));
    const bool given = std::find(s.donated.begin(), s.donated.end(), all[cr->i].item) != s.donated.end();
    const std::string mus = !s.donated_ok ? (de ? "Spende unbekannt" : "Not known if donated")
                            : given ? (de ? "Schon im Museum" : "In the museum")
                                    : std::string{museum::Say(MuseumDesk(s, static_cast<museum::Find>(k)), de).lack};
    o_crit.T("crit.c.mus", mus);
    const std::string hrs = HoursText(cr->hours, de);
    o_crit.T("crit.c.hours", hrs);
    const int facts_w = std::max({DrawnW(widths, pr.empty() ? std::string{} : de ? "Verkauf: " + pr : "Sells for " + pr, 34),
                                  DrawnW(widths, info.place[de], 34), DrawnW(widths, word, 34), DrawnW(widths, mus, 34), DrawnW(widths, hrs, 34)});
    const bool box = s.clock_ok && FactX + facts_w + FactPad <= FactBoxX - FactGap;
    {
        const int from = box ? 0 : std::max(0, FactX + DrawnW(widths, hrs, 34) + FactPad - FactBarX), wide = (box ? FactBoxBarW : FactBarW) - from;
        const int at = 12 + static_cast<int>((s.h + s.mi / 60.0) * (wide - 24) / 24.0);
        char mask[8];
        std::snprintf(mask, sizeof mask, "%06x", static_cast<unsigned>(cr->hours & 0xffffff));
        const std::string bar = std::string{Key} + "ui/crit/hours?m=" + mask + "&w=" + std::to_string(from + wide) + "&h=24&wrap=1" +
                                (from ? "&left=" + std::to_string(from) : std::string{}) + CoveredDots(cr->hours, at, wide);
        o_crit.T("crit.c.h.bar", box ? std::string{} : bar);
        o_crit.T("crit.c.bar", box ? bar : std::string{});
        o_crit.I("crit.c.bar.on", !box && wide >= FactBarMin && (cr->hours & 0xffffff) != 0xffffff);
        o_crit.I("crit.c.now.x", from + at - 5);
    }
    std::string pill;
    if (cr->leaving) {
        const int last = cal::MonthDays(s.y, s.mo);
        pill = de ? "Bis " + std::to_string(last) + ". " + mon(s.mo) : "Until " + mon(s.mo) + " " + std::to_string(last);
    }
    o_crit.T("crit.c.leave", pill);
    o_crit.I("crit.c.leave.on", pill.empty() ? 0 : 1);
    const int pw = tw(pill, 5) + 44, px = 1132 - pw;
    o_crit.I("crit.c.leave.x", px);
    o_crit.I("crit.c.leave.w", pill.empty() ? 0 : pw);
    o_crit.I("crit.c.leave.cx", px + pw / 2);
    {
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
            while (h0 < s.h + 24 && !((m >> (h0 % 24)) & 1))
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
    }
    for (int mo = 1; mo <= 12; ++mo) {
        o_crit.I("crit.c.mo." + std::to_string(mo), CritterHours(*cat, k, all[cr->i].item, mo, s.hemi) ? 1 : 0);
        static const char* const En3[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                            "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        static const char* const De3[12] = {"Jan", "Feb", "Mär", "Apr", "Mai", "Jun",
                                            "Jul", "Aug", "Sep", "Okt", "Nov", "Dez"};
        o_crit.T("crit.c.mn." + std::to_string(mo), (de ? De3 : En3)[mo - 1]);
    }
}

}
