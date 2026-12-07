// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing: the v5 Critterpedia page (pilot 3, context/mocks/p3/crit.png). The
// companion's own tab (crit_kind) picks the kind; the page lists what is not caught yet:
//   crit.v5.left               "41 fish still to catch"
//   crit.v5.hn / crit.v5.tn    the notes of "Here now" and "Tonight"
//   crit.h.<i>.*  (i < 4)      out now, at this hour: name, price, pic, line (where, hours, months),
//                              leave (the pill when it is gone next month) and its x / w, shadow word,
//                              oval key and x, hours bar key and the now marker's x
//   crit.t.<j>.*  (j < 3)      out later today: name, place, hours, price, pic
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

void Publisher::CritV5(const live::LiveSnapshot& s, int k, const std::vector<int>& todo) {
    Catalog* cat = services.catalog;
    const bool de = lang == static_cast<int>(Lang::EUde);
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const auto& all = cat->Critters(k);
    const auto tw = [&](const std::string& t, int scale) { return widths.Measure(t) * scale / 10; };
    static const char* const KindEn[] = {"insects", "fish", "sea creatures"};
    static const char* const KindDe[] = {"Insekten", "Fische", "Meerestiere"};
    const int left = static_cast<int>(todo.size());
    o_crit.T("crit.v5.left", de ? "Noch " + std::to_string(left) + " " + KindDe[k] + " zu fangen"
                                : std::to_string(left) + " " + KindEn[k] + " still to catch");
    // the "?" after the subtitle (FIX-crit 4): its centre, the label at x 393 plus its drawn width at scale 4 (tw is the
    // runtime's own MeasureText, so no factor: pages1r2 took out the 126/100 that made up for the Python table)
    o_crit.I("crit.v5.tipx", 393 + tw(de ? "Noch " + std::to_string(left) + " " + KindDe[k] + " zu fangen"
                                         : std::to_string(left) + " " + KindEn[k] + " still to catch", 4) + 12 + 23);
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
    int nm = 0;
    if (s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12)
        for (const int i : todo) {
            const uint32_t m = CritterHours(*cat, k, all[i].item, s.mo, s.hemi);
            if (!m)
                continue;
            ++nm;
            const bool leaving = !CritterHours(*cat, k, all[i].item, s.mo % 12 + 1, s.hemi);
            if ((m >> s.h) & 1)
                now.push_back({i, m, leaving});
            else
                later.push_back({i, m, leaving});
        }
    // the ones that leave after this month first, then the book's order
    std::stable_sort(now.begin(), now.end(), [](const Row& a, const Row& b) { return a.leaving > b.leaving; });
    // later today: the soonest first
    const auto wait = [&](uint32_t m) {
        for (int d = 1; d < 24; ++d)
            if ((m >> ((s.h + d) % 24)) & 1)
                return d;
        return 24;
    };
    std::stable_sort(later.begin(), later.end(),
                     [&](const Row& a, const Row& b) { return wait(a.hours) < wait(b.hours); });
    const int nh = static_cast<int>(now.size());
    o_crit.T("crit.v5.hn", !s.clock_ok ? ""
                           : de       ? std::to_string(nh) + " von " + std::to_string(nm) + " diesen Monat"
                                      : std::to_string(nh) + " of the " + std::to_string(nm) +
                                      " to catch this month");
    o_crit.T("crit.v5.tn", !s.clock_ok ? ""
                           : de       ? "die anderen " + std::to_string(nm - nh) + " von " + std::to_string(nm)
                                      : "the other " + std::to_string(nm - nh) + " of " + std::to_string(nm));
    o_crit.I("crit.h.n", std::min(nh, 4));
    // the cpedia moment's subtitle: "6 this month  ·  41 in all"
    o_crit.T("crit.v5.stc", !s.clock_ok ? ""
                            : de       ? std::to_string(nm) + " diesen Monat  ·  " + std::to_string(left) + " insgesamt"
                                       : std::to_string(nm) + " this month  ·  " + std::to_string(left) + " in all");
    o_crit.I("crit.t.n", std::min<int>(static_cast<int>(later.size()), 3));
    o_crit.T("crit.h.empty", nh ? ""
                             : !s.clock_ok ? (de ? "Die Uhrzeit ist noch nicht gelesen" : "The time is not read yet")
                             : de          ? "Gerade ist nichts Neues draußen"
                                           : "Nothing new is out right now");
    o_crit.T("crit.t.empty", !later.empty() ? ""
                             : de          ? "Heute kommt nichts mehr dazu"
                                           : "Nothing more comes out today");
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
        return GameCase(s, "LayoutMsg/Parts/PARTS_NameWindow", "001", cat->ItemName(l, all[i].item));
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
    int axis = 0;
    for (int r = 0; r < std::min(nh, 4); ++r)
        axis |= (now[r].hours & 0xffffff) != 0xffffff;
    o_crit.I("crit.ax.on", axis);
    o_crit.T("crit.ax.a", de ? "0 Uhr" : "12 AM");
    o_crit.T("crit.ax.n", de ? "12 Uhr" : "noon");
    o_crit.T("crit.ax.b", de ? "24 Uhr" : "12 AM");
    for (int r = 0; r < 4; ++r) {
        const std::string p = "crit.h." + std::to_string(r) + ".";
        if (r >= nh) {
            for (const char* q : {"on", "leave.on", "sh.on", "bar.on", "leave.w"})
                o_crit.I(p + q, 0);
            continue;
        }
        const Row& row = now[r];
        const CritterInfo info = FindCritterInfo(*cat, k, all[row.i].item);
        o_crit.I(p + "on", 1);
        o_crit.T(p + "name", name(row.i));
        const std::string pr = price(row.i);
        o_crit.T(p + "price", pr);
        o_crit.I(p + "bellx", Right - tw(pr, 4) - 24 - 15);
        o_crit.I(p + "bellx5", Right - tw(pr, 5) - 12 - 30); // the cpedia moment's 34 px price, its 34 px bag
        o_crit.I(p + "bellx6", Right - tw(pr, TypeScale(34)) - 12 - 34); // the row price at 34 px (FIX-crit 4; the type table scale)
        o_crit.T(p + "pic", pic(row.i, info, 150, 68));
        const std::string hrs = HoursText(row.hours, de);
        std::string line = std::string{info.place[de]} + sep + hrs;
        std::string pill;
        if (row.leaving) {
            const int last = cal::MonthDays(s.y, s.mo);
            pill = de ? "Bis " + std::to_string(last) + ". " + mon(s.mo) : "Until " + mon(s.mo) + " " + std::to_string(last);
        } else {
            line += sep + months(row.i);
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
        const int sh = k == 0 ? -1 : info.shadow;
        std::string word;
        if (sh >= 0 && sh < 8)
            word = de ? std::string{"Schatten: "} + ShDe[sh] : std::string{ShEn[sh]} + " shadow";
        o_crit.T(p + "sh", word);
        o_crit.I(p + "sh.on", word.empty() ? 0 : 1);
        if (!word.empty()) {
            const int ew = Oval[sh][0], eh = Oval[sh][1];
            o_crit.T(p + "oval", std::string{Key} + "ui/crit/oval?w=60&h=18&ew=" + std::to_string(ew) + "&eh=" + std::to_string(eh));
            // FIX-pages1-r2 2: the word right-aligned at the price's edge, its 60 px oval 12 px before it
            o_crit.I(p + "ovx", Right - tw(word, 4) - 12 - 60);
        }
        // the bar only for set hours: an all-day critter says "All day" alone
        const bool bar = (row.hours & 0xffffff) != 0xffffff;
        o_crit.I(p + "bar.on", bar ? 1 : 0);
        char mask[8];
        std::snprintf(mask, sizeof mask, "%06x", static_cast<unsigned>(row.hours & 0xffffff));
        // the bar ticks every 3 hours (the key's default), as the design p3/cpedia.png
        o_crit.T(p + "bar", std::string{Key} + "ui/crit/hours?m=" + mask + "&w=" + std::to_string(BarW) + "&h=24");
        const double step = (BarW - 24) / 24.0;
        o_crit.I(p + "now.x", BarX + 12 + static_cast<int>((s.h + s.mi / 60.0) * step) - 5);
    }
    for (int j = 0; j < 3; ++j) {
        const std::string p = "crit.t." + std::to_string(j) + ".";
        if (j >= static_cast<int>(later.size())) {
            o_crit.I(p + "on", 0);
            continue;
        }
        const Row& row = later[j];
        const CritterInfo info = FindCritterInfo(*cat, k, all[row.i].item);
        o_crit.I(p + "on", 1);
        o_crit.T(p + "name", name(row.i));
        o_crit.T(p + "place", info.place[de]);
        o_crit.T(p + "hours", HoursText(row.hours, de));
        o_crit.T(p + "price", price(row.i));
        o_crit.T(p + "pic", pic(row.i, info, 120, 114));
    }
    // the cpedia moment's rows (mocks/p3/cpedia.png): Here now and Later today the same, each line 2 "River ·
    // 9 AM - 4 PM · Dec. - Mar." with the design's short place ("River (clifftop)") and a leaving one's last day as
    // plain text ("leaves Dec. 31"), the shadow as its size word alone
    //   crit.h.<r>.mline / .msh             the Here now rows' line and word (r < 4)
    //   crit.l.<r>.* (r < 2), crit.l.n      Later today: on, name, price, bellx5, pic, mline, msh, sh.on, oval,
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
    const auto mline = [&](const Row& row, const CritterInfo& info) {
        std::string line = short_place(info) + sep + HoursText(row.hours, de) + sep;
        if (row.leaving) {
            const int last = cal::MonthDays(s.y, s.mo);
            line += de ? "bis " + std::to_string(last) + ". " + mon(s.mo) : "leaves " + mon(s.mo) + " " + std::to_string(last);
        } else {
            line += months(row.i);
        }
        return line;
    };
    const auto mshadow = [&](const CritterInfo& info) {
        const int sh = k == 0 ? -1 : info.shadow;
        return sh >= 0 && sh < 8 ? std::string{(de ? ShDe : ShEn)[sh]} : std::string{};
    };
    for (int r = 0; r < 4; ++r) {
        const std::string p = "crit.h." + std::to_string(r) + ".";
        if (r >= nh) {
            o_crit.T(p + "mline", "");
            o_crit.T(p + "msh", "");
            continue;
        }
        const CritterInfo info = FindCritterInfo(*cat, k, all[now[r].i].item);
        o_crit.T(p + "mline", mline(now[r], info));
        o_crit.T(p + "msh", mshadow(info));
    }
    const int nl = std::min<int>(static_cast<int>(later.size()), 2);
    o_crit.I("crit.l.n", nl);
    for (int r = 0; r < 2; ++r) {
        const std::string p = "crit.l." + std::to_string(r) + ".";
        if (r >= nl) {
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
        o_crit.I(p + "bellx5", Right - tw(pr, 5) - 12 - 30);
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
        o_crit.I(p + "now.x", BarX + 12 + static_cast<int>((s.h + s.mi / 60.0) * step) - 5);
    }
    // the card of a tapped row (mocks/p3/critter-card.png): price, where, shadow, museum, hours and the
    // months it is out, all from the same row facts as the list
    const int c = crit_card;
    const Row* cr = c >= 0 && c < 4 && c < nh                                    ? &now[c]
                    : c >= 4 && c - 4 < static_cast<int>(later.size()) && c < 7 ? &later[c - 4]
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
    const int pw = tw(pill, 4) + 28, px = 522 + tw(hrs, 4) + 16; // the 26 px rows
    o_crit.I("crit.c.leave.x", px);
    o_crit.I("crit.c.leave.w", pill.empty() ? 0 : pw);
    o_crit.I("crit.c.leave.cx", px + pw / 2);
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
