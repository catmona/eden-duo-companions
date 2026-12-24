// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <string>
#include <vector>

#include "acnh_calendar.h"
#include "acnh_catalog.h"
#include "acnh_crit_caught.h"
#include "acnh_crit_day.h"
#include "acnh_crit_sky.h"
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
    static const char* const OneEn[] = {"insect", "fish", "sea creature"};
    static const char* const OneDe[] = {"Insekt", "Fisch", "Meerestier"};
    const std::string sub = de ? "Noch " + std::to_string(left) + " " + (left == 1 ? OneDe : KindDe)[k] + " zu fangen"
                               : std::to_string(left) + " " + (left == 1 ? OneEn : KindEn)[k] + " still to catch";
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
        uint32_t hours, out;
        bool leaving;
        std::string status, tail;
    };
    const std::vector<int> sky = WeatherDay(s);
    const auto need = [&](int i) { return CritterWeather(*cat, k, all[i].item); };
    const auto make_row = [&](int i, bool here) {
        const uint32_t month = CritterHours(*cat, k, all[i].item, s.mo, s.hemi);
        // WHY: the game day turns at 5 AM, so the 1st keeps the old month's creatures until then
        const bool turning = s.d == 1 && s.h < 5;
        const uint32_t old = turning ? CritterHours(*cat, k, all[i].item, (s.mo + 10) % 12 + 1, s.hemi) : month;
        const critday::Outlook look = critday::Look(CritterToday(*cat, k, all[i].item, s), need(i), sky, s.h);
        Row r{i, old ? old : month, look.out, !CritterHours(*cat, k, all[i].item, s.mo % 12 + 1, s.hemi), {}, {}};
        const auto say = [&](const std::string& pill, const std::string& tail) { r.status = pill, r.tail = tail; };
        if (turning && !month)
            de ? say("Ab 5 Uhr weg", "ab 5 Uhr weg") : say("Gone at 5 AM", "gone at 5 AM");
        else if (!here && look.wait == critday::Wait::RainEnds)
            de ? say("Nach dem Regen", "nach dem Regen") : say("After the rain", "after the rain");
        else if (!here && look.wait == critday::Wait::Snow)
            de ? say("Bei Schnee vielleicht", "bei Schnee vielleicht") : say("Maybe in snow", "maybe in snow");
        else if (!here && look.wait == critday::Wait::Rain)
            de ? say("Wenn es regnet", "wenn es regnet") : say("When it rains", "when it rains");
        else if (!here && turning && !old)
            de ? say("Neu ab 5 Uhr", "neu ab 5 Uhr") : say("New at 5 AM", "new at 5 AM");
        else if (r.leaving) {
            const std::string d = std::to_string(cal::MonthDays(s.y, s.mo));
            const std::string last = de ? d + ". " + mon(s.mo) : mon(s.mo) + " " + d;
            de ? say("Bis " + last, "bis " + last) : say("Until " + last, "leaves " + last);
        }
        return r;
    };
    std::vector<Row> now, later;
    int nm = 0, nt = 0;
    std::vector<std::pair<int, uint32_t>> tmr;
    critday::Waits waits;
    const bool known = s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12 && CritterHoursRead(*cat, k);
    if (known) {
        const bool last_day = s.d >= cal::MonthDays(s.y, s.mo);
        const auto hours = [&](int i, int mo) {
            return mo == s.mo ? CritterToday(*cat, k, all[i].item, s)
                              : critday::OverFirst(CritterHours(*cat, k, all[i].item, s.mo, s.hemi),
                                                   CritterHours(*cat, k, all[i].item, mo, s.hemi));
        };
        critday::Split sp = critday::Classify(todo, s.mo, s.h, last_day, hours);
        waits = critday::UnderSky(sp, sky, s.h, need);
        for (const auto& [i, m] : sp.now)
            now.push_back(make_row(i, true));
        for (const auto& [i, m] : sp.later)
            later.push_back(make_row(i, false));
        tmr = std::move(sp.tomorrow);
        // WHY: before 5 AM on the 1st today's hours still hold the old month's night; the next night is the new month's
        if (s.d == 1 && s.h < 5) {
            for (auto& [i, m] : tmr)
                m = CritterHours(*cat, k, all[i].item, s.mo, s.hemi);
            std::erase_if(tmr, [](const auto& c) { return c.second == 0; });
        }
        std::stable_sort(tmr.begin(), tmr.end(), [](const auto& a, const auto& b) {
            return std::countr_zero(a.second) < std::countr_zero(b.second);
        });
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
                     [&](const Row& a, const Row& b) { return wait(a.out) < wait(b.out); });
    const int nh = static_cast<int>(now.size()), nl = static_cast<int>(later.size());
    constexpr int HereRows = 5, LaterRowsC = 3;
    const auto N = [](int n) { return std::to_string(n); };
    // WHY: a caught row fades out as the game's Post_ListOut (400 ms)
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
    // WHY: patch_r1223fu30.py draws a third later row over the Tomorrow strip's place, on a card that has moved up by a row
    const int LaterRows = nd < HereRows && nl > 2 && nt == 0 ? 3 : 2;
    const int waiting = nh ? waits.All() : 0;
    const bool sky_read = sky.size() == 24;
    o_crit.T("crit.v5.hn", (!known          ? std::string{}
                           : nm == 0        ? std::string{de ? "Diesen Monat nichts zu fangen" : "Nothing to catch this month"}
                           : nh <= HereRows ? (de ? N(nh) + " von " + N(nm) + " diesen Monat"
                                                  : N(nh) + " of the " + N(nm) + " to catch this month")
                           : de             ? N(HereRows) + " von " + N(nh) + " jetzt da  ·  " + N(nm) + " diesen Monat"
                                            : N(HereRows) + " of " + N(nh) + " here now  ·  " + N(nm) + " this month") +
                                (nl > 0 && waiting > 0 ? "  ·  " + N(waiting) + (de ? " je nach Wetter" : " wait for the weather") : ""));
    // WHY: the game day turns at 5 AM: a creature whose month ends today has only the night's hours left
    const auto tonight = [](uint32_t m) { return !(m & 0xffffe0u); };
    const auto later_note = [&](int rows) {
        std::string t;
        if (nl > 0 && (nl > rows || nt == 0))
            t = nl <= rows ? (de ? N(nl) + " noch vor Mitternacht" : N(nl) + " more before midnight")
                           : (de ? N(rows) + " von " + N(nl) + " vor Mitternacht" : N(rows) + " of " + N(nl) + " before midnight");
        if (nt > 0) {
            const int h0 = std::countr_zero(tmr[0].second);
            const bool night = tonight(tmr[0].second);
            const std::string at = de ? std::to_string(h0) + " Uhr"
                                      : std::to_string(h0 % 12 == 0 ? 12 : h0 % 12) + (h0 < 12 ? " AM" : " PM");
            const std::string who = ItemTitle(s, all[tmr[0].first].item);
            t += (t.empty() ? "" : "  ·  ") +
                 (nt == 1 ? (de ? who + (night ? " nach Mitternacht, ab " : " morgen ab ") + at
                                : who + (night ? " after midnight, from " : " tomorrow from ") + at)
                          : (de ? N(nt) + (night ? " nach Mitternacht, zuerst " : " ab morgen, zuerst ") + who + " um " + at
                                : N(nt) + (night ? " after midnight, first " : " from tomorrow, first ") + who + " at " + at));
        }
        return t;
    };
    o_crit.T("crit.v5.tn", !known ? "" : later_note(LaterRows));
    // WHY: critic 12-20 (D17): the Critterpedia's two headers said one count two ways; both say crit.v5.left's line
    o_crit.T("crit.v5.stc", !s.clock_ok ? "" : sub);
    o_crit.I("crit.t.n", std::min(nl, LaterRows));
    o_crit.T("crit.h.empty", nh ? ""
                             : !known       ? CrittersUnread(s, de)
                             : waits.unsure && !sky_read ? (de ? "Was da ist, hängt vom Wetter ab" : "What is out depends on the weather")
                             : waits.unsure ? (de ? "Bei Schnee unsicher, was da ist" : "Not sure what is out in the snow")
                             : waits.dry    ? (de ? "Der Rest wartet auf trockenes Wetter" : "The rest wait for dry weather")
                             : de          ? "Gerade ist nichts Neues draußen"
                                           : "Nothing new is out right now");
    o_crit.I("crit.clk", known ? 1 : 0);
    const int dry_at = facts::Read(sky, s.h).next;
    o_crit.T("crit.h.empty2", known && nh == 0 && sky_read && (waits.dry || waits.unsure)
                                  ? (dry_at < 0 ? std::string{waits.unsure ? (de ? "Es schneit gerade" : "It is snowing right now")
                                                                           : (de ? "Es regnet gerade" : "It is raining right now")}
                                                : (waits.unsure ? (de ? "Es schneit bis " : "It snows till ") : (de ? "Es regnet bis " : "It rains till ")) +
                                                      Clock(dry_at, de))
                              : s.clock_ok && !known ? std::string{}
                              : s.clock_ok ? (de ? "Schau in der nächsten Stunde wieder" : "Check again next hour")
                                         : (de ? "Die Liste kommt mit der Inselzeit" : "The list comes back with the island's time"));
    o_crit.T("crit.t.empty", !later.empty() ? ""
                             : !known      ? std::string{}
                             : waiting > 0 ? (de ? N(waiting) + MoreDe(waiting, k) + (waiting == 1 ? " hängt" : " hängen") + " vom Wetter ab"
                                                 : N(waiting) + (waiting == 1 ? " more waits" : " more wait") + " for other weather")
                             : waits.unsure || waits.open ? (de ? "Je nach Wetter kommt noch etwas dazu" : "More may come, depending on the weather")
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
    constexpr int LineX = 232, Right = 1180, BarX = 564, BarW = 436, PriceLift = 13, CpediaPriceLift = 19, TipW = 44;
    o_crit.I("crit.h.n", std::min(nd, HereRows));
    // WHY: the empty tile (pe.crit) is 136 px tall, one row is 86 px: the card holds the tile when nothing is out
    const int here_dy = -(HereRows - std::clamp(nd, 1, HereRows)) * 86 + (nd == 0 ? 50 : 0);
    o_crit.I("crit.v5.dy", here_dy);
    // WHY: the runtime cuts height x value / max to whole pixels, so the value is in tenths of a pixel, half a pixel up (max: patch_r1223fu30.py)
    const auto fill = [&](const char* key, int px) { o_crit.I(key, px * 10 + 5); };
    fill("crit.v5.hf0", 399 + here_dy);
    fill("crit.v5.hf1", 402 + here_dy);
    fill("crit.v5.hf2", 412 + here_dy);
    o_crit.I("crit.gone.r", phase ? hole >= 0 ? hole : std::min(crit_gone_r, nd - 1) : -1);
    o_crit.I("crit.caught.ms", phase ? chk_pop::Stamp(crit_caught_ms, live::NowMs(), motion::ListOutMs + motion::CaughtBandMs, 0) : 0);
    o_crit.I("crit.band.on", hole >= 0 ? 1 : 0);
    o_crit.I("crit.band.y", std::max(hole, 0) * 86);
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
        axis |= r != hole && (now[r].out & 0xffffff) != 0xffffff;
    o_crit.I("crit.ax.on", axis);
    o_crit.T("crit.ax.a", de ? "0 Uhr" : "12 AM");
    o_crit.T("crit.ax.m", de ? "6 Uhr" : "6 AM");
    o_crit.T("crit.ax.n", de ? "12 Uhr" : "noon");
    o_crit.T("crit.ax.e", de ? "18 Uhr" : "6 PM");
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
    const auto row_line = [&](const Row& row) {
        const std::string place = short_place(FindCritterInfo(*cat, k, all[row.i].item)), hrs = HoursText(row.hours, de);
        const std::string tail = row.status.empty() ? months(row.i) : std::string{};
        const bool tight = tw(place + sep + hrs + (tail.empty() ? tail : sep + tail), 4) > 918;
        const std::string dot = tight ? std::string{" · "} : sep;
        return place + dot + hrs + (tail.empty() ? tail : dot + tail);
    };
    const auto pill_w = [&](const Row& row) { return tw(row.status, 4) + 28; };
    const auto pill_end = [&](const Row& row) {
        const std::string pr = price(row.i), word = mshadow(FindCritterInfo(*cat, k, all[row.i].item));
        const int bell = Right - tw(pr, TypeScale(34)) - 10 - 34, oval = word.empty() ? Right : Right - tw(word, 4) - 12 - 60;
        return std::min(bell, oval) - TipW - 8;
    };
    const auto line_x = [&](const std::string& line) { return LineX + tw(line, 3) + 20; };
    int pill_x = 0, pill_cap = Right;
    const auto pill_line = [&](const Row& row) {
        const std::string line = row_line(row);
        return row.status.empty() || line_x(line) <= pill_cap ? line : HoursText(row.hours, de);
    };
    const auto pill_column = [&](const std::vector<Row>& rows, int n) {
        pill_x = 0;
        pill_cap = Right;
        for (int r = 0; r < n; ++r)
            if (!rows[r].status.empty() && !(&rows == &now && r == hole))
                pill_cap = std::min(pill_cap, pill_end(rows[r]) - pill_w(rows[r]));
        for (int r = 0; r < n; ++r)
            if (!rows[r].status.empty() && !(&rows == &now && r == hole))
                pill_x = std::max(pill_x, line_x(pill_line(rows[r])));
    };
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
        const std::string& pill = row->status;
        o_crit.T(p + "line", pill_line(*row));
        o_crit.T(p + "leave", pill);
        o_crit.I(p + "leave.on", pill.empty() ? 0 : 1);
        const int pw = pill_w(*row);
        o_crit.I(p + "leave.x", pill_x);
        o_crit.I(p + "leave.w", pill.empty() ? 0 : pw);
        o_crit.I(p + "leave.cx", pill_x + pw / 2);
        o_crit.I(p + "tip.x", pill_x + pw + TipW - 16);
        const std::string word = mshadow(info);
        o_crit.T(p + "sh", word);
        o_crit.I(p + "sh.on", word.empty() ? 0 : 1);
        o_crit.I(p + "pry", row_dy - (word.empty() ? 0 : PriceLift));
        if (!word.empty()) {
            const int sh = info.shadow;
            o_crit.T(p + "oval", std::string{Key} + "ui/crit/oval?w=60&h=18&ew=" + std::to_string(Oval[sh][0]) + "&eh=" + std::to_string(Oval[sh][1]));
            o_crit.I(p + "ovx", Right - tw(word, 4) - 12 - 60);
        }
        const bool bar = (row->out & 0xffffff) != 0xffffff;
        o_crit.I(p + "bar.on", bar ? 1 : 0);
        char mask[8];
        std::snprintf(mask, sizeof mask, "%06x", static_cast<unsigned>(row->out & 0xffffff));
        o_crit.T(p + "bar", std::string{Key} + "ui/crit/hours?m=" + mask + "&w=" + std::to_string(BarW) + "&h=24&wrap=1");
        const double step = (BarW - 24) / 24.0;
        o_crit.I(p + "now.x", 12 + static_cast<int>((s.h + s.mi / 60.0) * step) - 5);
    };
    pill_column(now, std::min(nd, HereRows));
    for (int r = 0; r < HereRows; ++r)
        put_row("crit.h." + std::to_string(r) + ".", r < nd && r != hole ? &now[r] : nullptr);
    pill_column(later, std::min(nl, LaterRows));
    for (int j = 0; j < 3; ++j)
        put_row("crit.t." + std::to_string(j) + ".", j < std::min(nl, LaterRows) ? &later[j] : nullptr);
    std::vector<int> nx;
    int nmo = 0;
    if (known)
        for (int d = 1; d < 12 && nx.empty(); ++d) {
            nmo = (s.mo - 1 + d) % 12 + 1;
            for (const int i : todo)
                if (!CritterToday(*cat, k, all[i].item, s) &&
                    CritterHours(*cat, k, all[i].item, nmo, s.hemi))
                    nx.push_back(i);
        }
    const int nn = static_cast<int>(nx.size());
    o_crit.I("crit.nx.on", nn > 0 && nl < LaterRows ? 1 : 0);
    o_crit.I("crit.nx.onc", nn > 0 && nl < LaterRowsC ? 1 : 0);
    {
        std::string names;
        for (int j = 0; j < std::min(nn, 2); ++j)
            names += (j ? sep : std::string{}) + name(nx[j]);
        std::string when = nn ? (de ? "Nicht heute: neu ab " : "Not today: new in ") + mon(nmo) : "";
        if (nn > 2)
            when += sep + "+" + N(nn - 2) + (de ? MoreDe(nn - 2, k) : " more");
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
        const auto shown = nx.begin() + (nl < LaterRows ? std::min(nn, 2) : 0);
        const auto next = std::find_if(tmr.begin(), tmr.end(), [&](const auto& c) { return std::find(nx.begin(), shown, c.first) == shown; });
        const bool tm = here_dy <= -86 && slot1 && next != tmr.end();
        o_crit.I("crit.tm.on", tm ? 1 : 0);
        // WHY: the manifest's card (patch_r1221fu22.py LATER_CUT) drops two of its 20 px tiles when it holds one line only
        const int end_dy = tm || LaterRows == 3 ? 86 : nl == 0 && nn == 0 ? -40 : 0;
        o_crit.I("crit.v5.tdy", here_dy + end_dy);
        fill("crit.v5.tf0", 176 + end_dy);
        fill("crit.v5.tf1", 183 + end_dy);
        tag("crit.tm.tag", de ? "Morgen" : "Tomorrow");
        if (tm) {
            const int i = next->first;
            const uint32_t all_day = CritterHours(*cat, k, all[i].item, s.d >= cal::MonthDays(s.y, s.mo) ? s.mo % 12 + 1 : s.mo, s.hemi);
            const bool night = tonight(next->second);
            const CritterInfo info = FindCritterInfo(*cat, k, all[i].item);
            o_crit.T("crit.tm.head", name(i));
            o_crit.T("crit.tm.pic", pic(i, info, 150, 56));
            const std::string hrs = HoursText(all_day ? all_day : next->second, de), place = short_place(info), one = " · ";
            const std::string day = night ? (de ? "Nach Mitternacht" : "After midnight") : de ? "Morgen" : "Tomorrow";
            const std::string first_at = Clock(std::countr_zero(next->second), de);
            const std::string then = night ? (de ? "dann um " : "then at ") + first_at : de ? "dann morgen" : "then tomorrow";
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
            o_crit.T("crit.v5.tn", nl <= 0 && night ? (de ? "Weiter um " : "Next: ") + first_at
                                  : (nl <= 0           ? std::string{de ? "Heute nichts mehr · " : "None more today · "}
                                    : nl <= LaterRows ? N(nl) + (de ? " noch heute · " : " more today · ")
                                    : de              ? N(LaterRows) + " von " + N(nl) + " heute · "
                                                      : N(LaterRows) + " of " + N(nl) + " today · ") + then);
        } else {
            o_crit.T("crit.tm.head", "");
            o_crit.T("crit.tm.pic", "");
            o_crit.T("crit.tm.names", "");
        }
    }
    // WHY: the runtime font draws about 6% wider than the width table
    const auto mline = [&](const Row& row, const CritterInfo& info) {
        const std::string tail = row.tail.empty() ? months(row.i) : row.tail;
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
        fill("crit.v5.lf0", 261 + ldy);
        fill("crit.v5.lf1", 260 + ldy);
        fill("crit.v5.lf2", 266 + ldy);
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
        char mask[8];
        std::snprintf(mask, sizeof mask, "%06x", static_cast<unsigned>(row.out & 0xffffff));
        o_crit.T(p + "bar", std::string{Key} + "ui/crit/hours?m=" + mask + "&w=" + std::to_string(BarW) + "&h=24&wrap=1");
        const double step = (BarW - 24) / 24.0;
        o_crit.I(p + "now.x", 12 + static_cast<int>((s.h + s.mi / 60.0) * step) - 5);
    }
    const int c = crit_card;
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
    // WHY: patch_r1223fu30.py _card_bar: the hours start at x 542, their bar at 784
    constexpr int CardBarW = 336, CardBarX = 784;
    {
        char mask[8];
        std::snprintf(mask, sizeof mask, "%06x", static_cast<unsigned>(cr->out & 0xffffff));
        o_crit.T("crit.c.h.bar", std::string{Key} + "ui/crit/hours?m=" + mask + "&w=" + std::to_string(CardBarW) + "&h=24&wrap=1");
    }
    std::string pill = cr->status;
    // WHY: the card's red label ends at x 1120 at the latest (patch_r1223fu30.py _card_bar leaves the row to it)
    if (de && cr->tail == "bei Schnee vielleicht" && 542 + tw(hrs, 5) + 16 + tw(pill, 5) + 28 > 1120)
        pill = "Evtl. bei Schnee";
    o_crit.T("crit.c.leave", pill);
    o_crit.I("crit.c.leave.on", pill.empty() ? 0 : 1);
    const int pw = tw(pill, 5) + 28, px = 542 + tw(hrs, 5) + 16;
    o_crit.I("crit.c.leave.x", px);
    o_crit.I("crit.c.leave.w", pill.empty() ? 0 : pw);
    o_crit.I("crit.c.leave.cx", px + pw / 2);
    {
        int end = std::max({DrawnW(widths, pr.empty() ? std::string{} : de ? "Verkauf: " + pr : "Sells for " + pr, 34),
                            DrawnW(widths, info.place[de], 34), DrawnW(widths, word, 34),
                            DrawnW(widths, de ? "Eugen braucht es noch" : "Blathers still needs it", 34),
                            DrawnW(widths, hrs, 34) + (pill.empty() ? 0 : 16 + DrawnW(widths, pill, 34) + 28)});
        end += 522;
        const bool box = end <= 870 && s.clock_ok;
        o_crit.I("crit.c.box.on", box ? 1 : 0);
        const bool bar = !box && cr->status.empty() && 542 + tw(hrs, 5) + 12 <= CardBarX;
        o_crit.I("crit.c.bar.on", bar && (cr->out & 0xffffff) != 0xffffff ? 1 : 0);
        o_crit.I("crit.c.bar.sh", bar && !word.empty() ? 1 : 0);
        o_crit.I("crit.c.now.x", 12 + static_cast<int>((s.h + s.mi / 60.0) * ((box ? 220 : CardBarW) - 24) / 24.0) - 5);
        const uint32_t m = cr->out & 0xffffff;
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
        const uint32_t morrow = CritterTomorrow(*cat, k, all[cr->i].item, s);
        if (critday::AllDay(m, morrow)) {
            st1 = de ? "Jetzt da" : "Out now";
            st2 = de ? "den ganzen Tag" : "all day long";
        } else {
            const int wx_need = need(cr->i), h1 = critday::OutTill(CritterToday(*cat, k, all[cr->i].item, s), m, wx_need, h0, morrow);
            st1 = here ? (de ? "Jetzt da" : "Out now") : (de ? "Ab " : "Out at ") + at(h0);
            st2 = h1 < 0 ? critday::WhileText(wx_need, de) : (de ? "bis " : "until ") + at(h1);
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
        o_crit.T("crit.c.bar", std::string{Key} + "ui/crit/hours?m=" + mk + "&w=220&h=24&wrap=1");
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
