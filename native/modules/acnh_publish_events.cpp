// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing: what is on today. BuildEvents detects it and publishes the Today chips
// (ev.live.*); EventCard gives the lines a speaker's talk card shows for it; UpdateMuseum counts the
// museum for Blathers' card. Read-only: only values the snapshot already reads.

#include "acnh_bar_time.h"
#include "acnh_fortune.h"
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string_view>

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_lang.h"

namespace acnh {
using namespace pub;

namespace {
// K.K. plays 6 PM to midnight (owner: show 6 PM, not KkDay's 20:00 internal start)
constexpr int kk_start_h = 18;

// Ymd and CivilFromDays: acnh_publish_detail.h (one home for the game date)
int WeekdayOf(int64_t day) { // 0 = Sunday (1970-01-01 was a Thursday)
    return static_cast<int>(((day % 7) + 11) % 7);
}
// the n-th (1-based) weekday `wd` of y/m as a day number
int64_t NthWeekday(int y, int m, int wd, int n) {
    const int64_t first = DaysFromCivil(y, m, 1);
    const int off = (wd - WeekdayOf(first) + 7) % 7;
    return first + off + 7 * (n - 1);
}
// 1 Fishing Tourney, 2 Bug-Off, 0 none (calendar rules; the game's tourney rows are not read)
int TourneyOn(int64_t day, int hemi) {
    const Ymd c = CivilFromDays(day);
    if ((c.m == 1 || c.m == 4 || c.m == 7 || c.m == 10) && NthWeekday(c.y, c.m, 6, 2) == day)
        return 1;
    if (hemi == 0 && c.m >= 6 && c.m <= 9 && NthWeekday(c.y, c.m, 6, 4) == day)
        return 2;
    if (hemi == 1 && (c.m >= 11 || c.m <= 2) && NthWeekday(c.y, c.m, 6, 3) == day)
        return 2;
    return 0;
}
// season events with a fixed calendar rule: 0 none, 1 Toy Day, 2 Countdown, 3 Halloween,
// 4 Turkey Day, 5 May Day
int SeasonOn(int64_t day) {
    const Ymd c = CivilFromDays(day);
    if (c.m == 12 && c.d == 24)
        return 1;
    if (c.m == 12 && c.d == 31)
        return 2;
    if (c.m == 10 && c.d == 31)
        return 3;
    if (c.m == 11 && NthWeekday(c.y, 11, 4, 4) == day)
        return 4;
    if (c.m == 5 && c.d == 1)
        return 5;
    return 0;
}
const char* const WdDe[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
const char* const WdLongEn[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                "Thursday", "Friday", "Saturday"};
const char* const WdLongDe[] = {"Sonntag",    "Montag",  "Dienstag", "Mittwoch",
                                "Donnerstag", "Freitag", "Samstag"};
const char* const MonDe[] = {"Jan.", "Feb.", "März", "Apr.", "Mai",  "Juni",
                             "Juli", "Aug.", "Sep.", "Okt.", "Nov.", "Dez."};
std::string DateTxt(int64_t day, int64_t gd, int h, bool de) { // "Thursday, Nov. 26" / "Donnerstag, 26. Nov."
    const Ymd c = CivilFromDays(day);
    const int w = WeekdayOf(day);
    const std::string m = de ? std::string{MonDe[c.m - 1]} : std::string{MonthShort[c.m - 1]} + (c.m == 5 ? "" : ".");
    if (day == gd && h < 5) // hours 0-4 belong to the day before: say how long it lasts
        return de ? std::string{WdDe[w]} + "., " + std::to_string(c.d) + ". " + m + ", bis 5 Uhr"
                  : std::string{WdLongEn[w], 3} + "., " + m + " " + std::to_string(c.d) + ", until 5 AM";
    return de ? std::string{WdLongDe[w]} + ", " + std::to_string(c.d) + ". " + m
              : std::string{WdLongEn[w]} + ", " + m + " " + std::to_string(c.d);
}
// today's visitor: what they do, where they stand (owner, Dec 1: per visitor, no generic line)
struct Vis {
    const char *lab, *what_en, *what_de, *where_en, *where_de;
};
constexpr Vis Visits[] = {
    {"hgh", "Selling clothes", "Verkauft Kleidung", "At her stall in the plaza",
     "An ihrem Stand auf dem Platz"},
    {"skk", "Selling shoes and bags", "Verkauft Schuhe und Taschen",
     "At his stall in the plaza", "An seinem Stand auf dem Platz"},
    {"slo", "Selling plants", "Verkauft Pflanzen",
     "At his stall in the plaza", "An seinem Stand auf dem Platz"},
    {"cml", "Rugs, walls and floors", "Teppiche, Tapeten, Böden",
     "Walking around the plaza", "Läuft beim Platz herum"},
    {"cmlB", "Rugs, walls and floors", "Teppiche, Tapeten, Böden",
     "Walking around the plaza", "Läuft beim Platz herum"},
    {"hgc", "Fashion challenges", "Mode-Aufgaben", "Walking around the plaza",
     "Läuft beim Platz herum"},
    {"bey", "Buys fish for more", "Kauft Fische teurer", "Walking around the island",
     "Läuft über die Insel"},
    {"chy", "Buys bugs for more", "Kauft Insekten teurer", "Walking around the island",
     "Läuft über die Insel"},
    {"boc", "Selling turnips", "Verkauft Rüben", "Walking around the island, until noon",
     "Läuft über die Insel, bis 12 Uhr"},
    {"gul", "Washed ashore", "Am Strand angespült",
     "Wake him, then dig up his phone parts", "Weck ihn, dann grab seine Handyteile aus"},
    {"gulB", "Washed ashore", "Am Strand angespült",
     "Wake him, then dig up his parts", "Weck ihn, dann grab seine Teile aus"},
    {"gstA", "Lost his spirit pieces", "Sucht Geisterteile",
     "Out at night: catch 5 pieces", "Nachts unterwegs: fang 5 Teile"},
    {"gstB", "Lost his spirit pieces", "Sucht Geisterteile",
     "Out at night: catch 5 pieces", "Nachts unterwegs: fang 5 Teile"},
};
#if EDEN_ACNH_DIAGNOSTICS
/// Diagnostics: `adb shell setprop debug.acnh.sheet <sheet>[,variant[,state]]` raises an event sheet
/// without its event (a chip's tap, held) until the property is "" again: 3 tourney (variant 1-2, state 1 on / 2 over),
/// 4 Celeste, 5 K.K. (2 today, 3 live, 4 Sunday), 6 season (1-5, state = days to go), 7 museum,
/// 8 airport, 9 birthday (variant = resident index), 10 Katrina. 1 = every event live at once, no sheet: the
/// full Today line.
struct SheetFake {
    int sheet = 0, variant = 0, state = 0;
};
SheetFake ReadSheetFake() {
    SheetFake f;
#ifdef __ANDROID__
    char v[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.sheet", v) > 0)
        std::sscanf(v, "%d,%d,%d", &f.sheet, &f.variant, &f.state);
#endif
    if (f.sheet < 1 || f.sheet > 10)
        f = {};
    return f;
}
#endif
} // namespace

void Publisher::BuildEvents(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    const bool de = lang == static_cast<int>(Lang::EUde);
    const auto L = [de](const char* en, const char* dt) { return std::string{de ? dt : en}; };
    const uint64_t now_ms = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
    const int64_t gd = s.clock_ok ? GameDay(s) : 0;
    const int gw = s.clock_ok ? WeekdayOf(gd) : -1;

    // ---- detection (read-only; each state from values the snapshot already holds) ---------------
    // e-8 villager: a resident's birthday on the game day (MoveType is not read: no move-out)
    const Bcsv* race = cat ? cat->Table("NmlNpcRaceParam") : nullptr;
    struct Res {
        std::string label;
        int bm = 0, bd = 0;
    };
    std::vector<Res> res;
    int bday = -1;
    const Ymd gdate = CivilFromDays(gd);
    for (const auto& r : s.residents) {
        if (!r.present || !race || r.species >= race->Rows())
            continue;
        char label[24];
        std::snprintf(label, sizeof label, "%s%02d",
                      race->Str(r.species, Bcsv::Key("Label", "string8")).c_str(), r.variant);
        const auto* v = cat->FindVillager(label);
        if (!v)
            continue; // an empty slot (every slot reads present: the catalog join decides, as Map)
        Res e{label, v->birth_month, v->birth_day};
        if (s.clock_ok && bday < 0 && e.bm == gdate.m && e.bd == gdate.d)
            bday = static_cast<int>(res.size());
        res.push_back(std::move(e));
    }
    // e-2 tourney: the calendar day, 5 AM-8 PM (score not read: date only); after 6 PM the round
    // has ended and the host stays in the plaza till 8 PM (state 2)
    int tourney = s.clock_ok && s.hemi >= 0 && s.h >= 5 && s.h < 20 ? TourneyOn(gd, s.hemi) : 0;
    int tour_state = tourney ? (s.h >= 18 ? 2 : 1) : 0;
    // e-3 Celeste: the special-visitor list has "ows"; she is out 8 PM-4 AM (celeste_h). home14b (lab14 bar-t6 at
    // 3:10 PM: the island had her listed and the bar said nothing): from 5 AM her line says when she comes,
    // "Celeste: tonight at 8 PM", so the day and the night bar both say something
    constexpr int celeste_h = 20;
    const bool ows = xs.visitors_ok &&
                     std::find(xs.visitors.begin(), xs.visitors.end(), "ows") != xs.visitors.end();
    const bool celeste_soon = ows && s.clock_ok && s.h >= 5 && s.h < celeste_h;
    bool celeste = ows && s.clock_ok && (s.h >= celeste_h || s.h < 4 || celeste_soon);
    // e-4 K.K.: 1 countdown (pick only), 2 today, 3 live (6 PM-midnight), 4 moved to Sunday
    const int kk = xs.online ? 0 : KkDay(s, xs);
    int kk_state = 0;
    if (s.clock_ok && kk > 0 && s.h >= 5)
        kk_state = s.h >= kk_start_h ? 3 : gw == 0 ? 4 : 2;
    else if (s.clock_ok && kk == 0 && gw >= 1 && gw <= 5)
        kk_state = 1;
    // e-5 season: a fixed-date event on the game day or within 14 days (date only: no host,
    // no counts; the CalendarEventParam flag cross-check is not made)
    int season = 0, season_in = -1;
    if (s.clock_ok)
        for (int k = 0; k <= 14 && !season; ++k)
            if ((season = SeasonOn(gd + k)) != 0)
                season_in = k;
    // e-6 museum: something in the pockets can be donated
    UpdateMuseum(s);
    // map13 (judge c09-c11: the museum said twice): the bar's museum line is said where nothing else says it. A tool
    // screen (rod, net, shovel, axe, can) ends in its "In pockets, not donated" card, the museum's own list; away from
    // the island (a boat-tour island, Harv's, the hotel, a friend's) there is no museum to walk to. map14 (r5 M16):
    // at Kapp'n's dock (2) the bar is the boat tour, in an online session (7) it is who is here: the pockets are
    // the museum card's to say, not a line between the boat and the guests
    const bool away = (place_kind >= 2 && place_kind <= 7);
    // a91 (owner): a tool in hand no longer opens its screen over Home (patch_v5a91.py), so no card says the museum line
    // for it: the bar says it as with no tool
    bool museum = !mus_give.empty() && !away;
    // e-1 visitors: today's visitor as read (TodayVisitor) or a special visitor
    // map12 (judge: Daisy Mae on a Monday at 9:30 PM): a visitor with set hours is on the island only in them;
    // Daisy Mae comes Sunday 5 AM-noon (the list keeps her name past noon, the game sends her away)
    const auto in_hours = [&](const std::string& v) {
        if (v.rfind("boc", 0) == 0)
            return s.clock_ok && gw == 0 && s.h >= 5 && s.h < 12;
        return true;
    };
    std::string vis;
    if (s.visitor_ok && s.visitor_today > 0 && !s.visitor_label.empty() && in_hours(s.visitor_label))
        vis = s.visitor_label;
    else if (xs.visitors_ok)
        for (const auto& v : xs.visitors)
            if (v != "ows" && !(kk > 0 && v == "spn") && in_hours(v)) {
                vis = v;
                break;
            }
    if (vis == "fox")
        vis.clear(); // owner: no Redd
    // v5 bar (map2): every visitor on the island today gets its own line (mock pilot3 BAR: Daisy Mae and
    // Leif on a Sunday), the read visitor first, then the special-visitor list in its order
    std::vector<std::string> vis_all;
    if (!vis.empty())
        vis_all.push_back(vis);
    if (xs.visitors_ok)
        for (const auto& v : xs.visitors)
            if (v != "ows" && v != "fox" && !(kk > 0 && v == "spn") && in_hours(v) &&
                std::find(vis_all.begin(), vis_all.end(), v) == vis_all.end())
                vis_all.push_back(v);
    vis_today = vis_all; // map-visitors (map3): the same list, in the bar's order
    // Katrina's fortune guide: she is today's visitor, or the player talks to her (Harv's plaza)
    const std::string kat = NpcLabel("Katrina");
    bool katrina = fortune::Here(kat, vis, talk.phase == TalkSession::Phase::Talk ? talk.who : std::string{});
    // e-7 arrival: only the airport card, from the stage name already read (IdrAirPort*, H). The
    // generic "away" card needs the home stage (read 1): off. No mystery-island list ever.
    bool airport = !xs.online && live::SceneStructure(s.stage_name) == 22;

    int force = 0; // diagnostics: the sheet debug.acnh.sheet raises
#if EDEN_ACNH_DIAGNOSTICS
    if (const SheetFake f = ReadSheetFake(); f.sheet) {
        const auto on = [&f](int sh) { return f.sheet == 1 || f.sheet == sh; };
        // map13 (judge bar: the Fishing Tourney and K.K. "in the plaza" on a Monday): "every sheet" (1) keeps the two
        // dated ones to their own day (the lines above read it); only their own sheet number forces them
        if (f.sheet == 3)
            tourney = std::clamp(f.variant, 1, 2), tour_state = std::clamp(f.state, 1, 2);
        if (on(4))
            celeste = true;
        if (f.sheet == 5)
            kk_state = std::clamp(f.sheet == 5 ? f.variant : 2, 2, 4);
        if (on(6))
            season = std::clamp(f.variant, 1, 5), season_in = std::max(f.state, 0);
        if (on(7))
            museum = true;
        if (on(8))
            airport = true;
        if (on(9) && bday < 0 && !res.empty())
            bday = std::clamp(f.variant, 0, static_cast<int>(res.size()) - 1);
        if (on(2) && vis.empty())
            vis = "spn";
        if (f.sheet == 10)
            katrina = true;
        force = f.sheet == 1 ? 0 : f.sheet;
    }
#endif

    // priority e-8 > e-7 > e-2 > e-3 > e-4 > e-5 > e-6 > e-1: every live sheet, in order
    std::vector<int> live;
    if (bday >= 0)
        live.push_back(9);
    if (airport)
        live.push_back(8);
    if (tourney)
        live.push_back(3);
    if (celeste)
        live.push_back(4);
    if (kk_state >= 2)
        live.push_back(5);
    if (season)
        live.push_back(6);
    if (museum)
        live.push_back(7);
    if (katrina)
        live.push_back(10);
    // visitors: sheet 2 per visitor (live_vis[i] names which), weather: sheet 11 (bar only, no card)
    std::vector<std::string> live_vis(live.size());
    for (const auto& v : vis_all)
        if (v != kat) {
            live.push_back(2);
            live_vis.push_back(v);
        }
    // the weather line (mock pilot3 BAR "Rain from 3 PM"): rain or snow coming later this game day, or
    // falling now with a clear spell to come (WeatherHours, as the Calendar's plate reads it)
    int wx_now = -1, wx_to = -1, wx_h = -1;
    if (cat && s.clock_ok && s.weather_today >= 0) {
        wx_now = WeatherNow(s);
        const auto hours = cat->WeatherHours(s.weather_today);
        const bool snow = SeasonColumn(s, "Snow") >= 1;
        const auto wet = [](int t) { return t >= 4; };
        const int end = s.h <= 4 ? 5 : 24;
        if (wx_now >= 0)
            for (int h = s.h + 1; h < end && h < static_cast<int>(hours.size()); ++h) {
                int t = hours[static_cast<size_t>(h)];
                if (snow && (t == 4 || t == 5))
                    t += 2;
                if (wet(t) != wet(wx_now)) {
                    wx_to = t, wx_h = h;
                    break;
                }
            }
        if (wx_h >= 0 || wet(wx_now)) {
            live.push_back(11);
            live_vis.emplace_back();
        }
    }
    // v5 Home's bar (PLAN section 2): the soonest to end first. Each line's end in minutes of the game day
    // (5 AM = 0 h is the day's start, so after midnight is still today): Daisy Mae leaves at noon, the
    // tourney at 6 PM (its host at 8 PM), K.K., the visitor, a birthday and Katrina at the day's end,
    // Celeste at 4 AM, a coming season event at its day's end; the museum and the airport have no end.
    // Ties keep the plan's order: K.K., visitor, Katrina, birthday, tourney, Celeste, season, airport, museum.
    const int now_m = s.clock_ok ? s.h * 60 + s.mi + (s.h < 5 ? 1440 : 0) : 0;
    // the weather line ranks at its change (rain from 3 PM: 3 PM); rain all day at the day's end
    const int wx_m = wx_h >= 0 ? wx_h * 60 + (wx_h < 5 ? 1440 : 0) : 1440 + 5 * 60;
    const auto ends_v = [&](int sh, const std::string& who) -> int {
        switch (sh) {
        case 2: return who == "boc" ? 12 * 60 : 1440 + 5 * 60;
        case 11: return wx_m;
        case 3: return tour_state == 2 ? 20 * 60 : 18 * 60;
        case 4: return 1440 + 4 * 60;
        case 5: return 1440;
        case 6: return (std::max(season_in, 0) + 1) * 1440 + 5 * 60;
        case 9: case 10: return 1440 + 5 * 60;
        default: return 1 << 28; // museum, airport: no end
        }
    };
    const auto rank_v = [&](int sh, const std::string& who) {
        static constexpr int plan[] = {9, 9, 1, 4, 5, 0, 6, 8, 7, 3, 2, 9}; // by sheet id 0..11
        return sh == 2 && who == "boc" ? -1 : sh >= 0 && sh <= 11 ? plan[sh] : 9;
    };
    {
        std::vector<size_t> ord(live.size());
        for (size_t i = 0; i < ord.size(); ++i)
            ord[i] = i;
        std::stable_sort(ord.begin(), ord.end(), [&](size_t a, size_t b) {
            const int ea = ends_v(live[a], live_vis[a]), eb = ends_v(live[b], live_vis[b]);
            return ea != eb ? ea < eb : rank_v(live[a], live_vis[a]) < rank_v(live[b], live_vis[b]);
        });
        std::vector<int> l2;
        std::vector<std::string> v2;
        for (const size_t i : ord)
            l2.push_back(live[i]), v2.push_back(live_vis[i]);
        live.swap(l2);
        live_vis.swap(v2);
    }
    // v5 places (acnh_publish_places.cpp): where the player is leads the bar ("Kapp'n: at the dock"); while
    // nothing is read it is the only line ("Waiting for the game")
    if (!place_bar_lab.empty()) {
        if (place_kind == 1)
            live.clear(), live_vis.clear();
        for (size_t i = live.size(); i-- > 0;)
            if (live[i] == 2 && !place_bar_who.empty() && live_vis[i] == place_bar_who)
                live.erase(live.begin() + static_cast<std::ptrdiff_t>(i)),
                    live_vis.erase(live_vis.begin() + static_cast<std::ptrdiff_t>(i));
        live.insert(live.begin(), 12);
        live_vis.insert(live_vis.begin(), std::string{});
        // on a friend's island the bar is two lines, as in the mock (p3/online): Visiting, then the island's next
        if (place_kind == 6 && live.size() > 2)
            live.resize(2), live_vis.resize(2);
    }
    const auto ends = [&](size_t i) { return ends_v(live[i], live_vis[i]); };
    const auto who_of_v = [&](int sh, const std::string& who) -> std::string { // whose card tells about event `sh`
        switch (sh) {
        case 2: return who;
        case 3: return tourney == 1 ? "bey" : "chy";
        case 4: return "ows";
        case 5: return "tkkA";
        case 6: {
            static const char* const host[] = {"", "Jingle", "Tom Nook", "Jack", "Franklin", "Rover"};
            const std::string h = NpcLabel(host[season]);
            return h.empty() ? "sza" : h;
        }
        case 7: return "owl";
        case 8: return "dod";
        case 9: return res[static_cast<size_t>(bday)].label;
        case 10: return kat;
        case 12: return place_bar_who;
        default: return {};
        }
    };
    const auto who_of = [&](int sh) { return who_of_v(sh, vis); };
    ev_live_list = live;
    ev_live_who.clear();
    for (size_t i = 0; i < live.size(); ++i)
        ev_live_who.push_back(who_of_v(live[i], live_vis[i]));
    ev = {};
    if (bday >= 0)
        ev.bday = who_of(9);
    ev.vis = vis, ev.kat = kat, ev.tourney = tourney, ev.tour_state = tour_state, ev.kk_state = kk_state;
    ev.season = season, ev.season_in = season_in, ev.gd = gd;
    if (season)
        ev.host = who_of(6);
    ev.wish = s.wish;
    // the day K.K. plays (after midnight, in the preview only, "tonight" is the new date)
    ev.kk_on = gd + (kk_state == 4 ? (7 - gw) % 7 : kk_state == 2 && s.h < 5 ? 1 : 0);
    if (force && !talk.Shown()) // diagnostics: holds that chip's card up
        for (size_t i = 0; i < live.size(); ++i)
            if (live[i] == force && !ev_live_who[i].empty())
                talk.Tap(ev_live_who[i], now_ms);

    uint64_t key = Mix(0xe7e7, static_cast<uint64_t>(lang + 1));
    key = Mix(key, cat != nullptr); // the texts below need it
    for (const int v : live)
        key = Mix(key, static_cast<uint64_t>(v));
    key = MixStr(key, vis);
    for (const auto& v : live_vis)
        key = MixStr(key, v);
    key = Mix(key, (static_cast<uint64_t>(wx_now + 2) << 16) | (static_cast<uint64_t>(wx_to + 2) << 8) |
                       static_cast<uint64_t>(wx_h + 2));
    key = Mix(key, static_cast<uint64_t>(kk_state));
    key = Mix(key, static_cast<uint64_t>(s.clock_ok));
    key = MixStr(key, kat);
    key = Mix(key, (static_cast<uint64_t>(tourney) << 8) | static_cast<uint64_t>(season)); // Today line labels
    key = Mix(key, static_cast<uint64_t>(season_in + 1)); // "Toy Day: in 17 days" (home14b)
    key = Mix(key, (static_cast<uint64_t>(s.kabu_sun) << 20) | static_cast<uint64_t>(now_m)); // the bar's time left
    for (const auto& r : res)
        key = MixStr(key, r.label);
    key = MixStr(key, ev.bday);
    key = MixStr(MixStr(key, place_bar_lab), place_bar_ic);
    if (o_events.key == key)
        return;
    o_events.Clear();
    o_events.key = key;
    Out& o = o_events;
    o.I("ev.live.n", static_cast<int64_t>(live.size())); // Today line: ev.live.<i> = sheet id
    { // map-fishing: the Museum row of Home's bar opens Wanted now (n * 10 + row + 1 of the n-row card)
        const size_t n = std::min<size_t>(live.size(), 3);
        int64_t mr = 0;
        for (size_t i = 0; i < n; ++i)
            if (live[i] == 7)
                mr = static_cast<int64_t>(n * 10 + i + 1);
        o.I("v5.musrow", mr);
    }
    { // map-visitors (map3): a visitor row of Home's bar opens For you today (n * 10 + row + 1, per row)
        const size_t n = std::min<size_t>(live.size(), 3);
        for (size_t i = 0; i < 3; ++i)
            o.I("v5.visrow." + std::to_string(i), i < n && live[i] == 2 ? static_cast<int64_t>(n * 10 + i + 1) : 0);
    }
    if (!live.empty())
        ev_live_n_held = static_cast<int>(live.size());
    o.I("ev.live.n_held", ev_live_n_held); // the chips' hide_bind (ev.live.n is their anim gate)
    for (size_t i = 0; i < live.size(); ++i)
        o.I("ev.live." + std::to_string(i), live[i]);
    if (!live.empty() && live[0] == 12) { // the place line needs no catalog (nothing read yet)
        // the places file's line is English only: the bar says the waiting line in the game's language
        const std::string pl = place_kind == 1 ? L("Waiting for the game", "Warte auf das Spiel") : place_bar_lab;
        o.T("ev.live.0.label", pl);
        o.I("ev.live.0.label.w", widths.Measure(pl));
        o.T("ev.live.0.icon", place_bar_ic);
        o.T("ev.live.0.left", "");
        o.I("ev.live.0.left.w", 0);
        o.T("ev.live.0.timer", "");
        o.I("ev.live.0.urg", 0);
        o.I("ev.live.0.go", place_bar_who.empty() ? 0 : 1); // "Waiting for the game" opens nothing: no chevron
    }
    if (!cat)
        return;
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const auto npc = [&](const std::string& lab) {
        return Msg("String/Npc/STR_SNpcName", lab, lab);
    };
    const auto face = [](const std::string& lab, int px) {
        return std::string{Key} + "icon/npc/" + lab + "?s=" + std::to_string(px);
    };
    // Today line: a short label and a 48 px icon (par3 64 px chip) per live sheet (ev.live.<i>.label / .icon)
    static const char* const season_en[] = {"", "Toy Day", "Countdown", "Halloween", "Turkey Day",
                                            "May Day"};
    static const char* const season_de[] = {"", "Heiligabend", "Silvester", "Halloween",
                                            "Erntedankfest", "Maifeiertag"};
    // where a visitor stands, short, for the bar's one fact a line (mock pilot3 BAR "Leif: by the shops")
    const auto where = [&](const std::string& v) -> std::string {
        const std::string b = v.substr(0, 3);
        if (b == "slo") return L(": by the shops", ": bei den Läden");
        if (b == "hgh" || b == "skk" || b == "cml" || b == "hgc") return L(": in the plaza", ": auf dem Platz");
        if (b == "bey" || b == "chy") return L(": around the island", ": auf der Insel");
        if (b == "gul") return L(": on the beach", ": am Strand");
        if (b == "gst") return s.clock_ok && (s.h >= 19 || s.h < 5) ? L(": out tonight", ": heute Nacht da")
                                                                    : L(": from 7 PM", ": ab 19 Uhr");
        if (b == "kpp" || b == "spn") return L(": in the plaza", ": auf dem Platz");
        return {};
    };
    const auto hm_text = [&](int m) {
        const int hh = m / 60, mm = m % 60;
        return de ? (hh ? std::to_string(hh) + " Std. " : std::string{}) + std::to_string(mm) + " Min."
                  : (hh ? std::to_string(hh) + " h " : std::string{}) + std::to_string(mm) + " min";
    };
    const auto clock_text = [&](int h) {
        h %= 24;
        return de ? std::to_string(h) + " Uhr"
                  : std::to_string(h % 12 == 0 ? 12 : h % 12) + (h < 12 ? " AM" : " PM");
    };
    static constexpr const char* wx_en[] = {"Clear", "Sunny", "Cloudy", "Overcast", "Rain", "Heavy rain", "Snow",
                                            "Heavy snow"};
    static constexpr const char* wx_de[] = {"Klar", "Sonnig", "Wolkig", "Bedeckt", "Regen", "Starkregen", "Schnee",
                                            "Starker Schnee"};
    const auto wx_word = [&](int t) { return L(wx_en[std::clamp(t, 0, 7)], wx_de[std::clamp(t, 0, 7)]); };
    for (size_t i = 0; i < live.size(); ++i) {
        std::string lab, ic, right;
        bool no_left = false; // the label already says when (weather), or "until" is said (Gulliver)
        switch (live[i]) {
        case 2: {
            const std::string& v = live_vis[i];
            lab = npc(v);
            ic = face(v, 48);
            if (v == "boc") // Daisy Mae: her price today (the module's kabu_sun read), else when she leaves
                lab += s.kabu_sun ? ": " + std::to_string(s.kabu_sun) + L(" a turnip", " pro Rü" "be")
                                  : L(": leaves at noon", ": bis 12 Uhr");
            else
                lab += where(v);
            if (v.rfind("gul", 0) == 0)
                right = L("until 5 AM", "bis 5 Uhr"), no_left = true;
            break;
        }
        case 3:
            // the game's own names and where it is held (critique maphome: a bare "Tourney" said neither)
            lab = tourney == 1 ? L("Fishing Tourney: in the plaza", "Angelturnier: auf dem Platz")
                               : L("Bug-Off: in the plaza", "Insektenturnier: auf dem Platz");
            ic = std::string{Key} + "icon/item/" + (tourney == 1 ? "2377" : "2376") + "?s=48";
            break;
        case 4: // Celeste is out at night only (critique maphome: a bare name said nothing)
            ic = face("ows", 48);
            if (celeste_soon) { // by day: when she comes, no countdown (nothing ends yet)
                lab = npc("ows") + L(": tonight at ", ": heute ab ") + clock_text(celeste_h);
                no_left = true;
                break;
            }
            lab = npc("ows") + L(": out tonight", ": heute Nacht da");
            // home14b (r5 bar-t6: "5 h 30 min left" at 10:30 PM, nothing at 9:10 PM): before the last 6 h the line
            // says when she leaves, as Gulliver's "until 5 AM", so every night shot says a time
            if (s.clock_ok && ends(i) - now_m > bar_time::ShowMin)
                right = L("until 4 AM", "bis 4 Uhr"), no_left = true;
            break;
        case 5: {
            lab = npc("tkkA") + L(": in the plaza", ": auf dem Platz");
            ic = face("tkkA", 48);
            // judge 1.2: a show that has not started is "in 1 h 50 min", never "left"
            const int to = kk_start_h * 60 - now_m;
            if (kk_state == 2) {
                no_left = true;
                if (s.clock_ok && to > 0 && to <= 6 * 60)
                    right = L("in ", "in ") + hm_text(to);
            }
            break;
        }
        case 6:
            lab = !de ? season_en[season] : season == 4 ? "Erntedank" : season_de[season];
            // home14b (r5 bar: row 3 read only "Toy Day"): the line says when, as its card's date row does
            if (season_in == 0)
                lab += L(": today", ": heute");
            else if (season_in == 1)
                lab += L(": tomorrow", ": morgen");
            else if (season_in > 1)
                lab += de ? ": in " + std::to_string(season_in) + " Tagen" : ": in " + std::to_string(season_in) + " days";
            ic = season == 5 ? std::string{Key} + "icon/menu/PlaneTicket?s=48" // the pictures the calendar uses
                             : face(season == 1 ? "rei" : season == 2 ? "rco" : season == 3 ? "pkn" : "tuk", 48);
            break;
        case 7: {
            // focus mock: "Museum: 4 things in pockets to donate" (the same pockets as map-museum)
            const size_t n = mus_give.size();
            lab = L("Museum", "Museum");
            if (n)
                lab += de ? ": " + std::to_string(n) + " zum Spenden"
                          : ": " + std::to_string(n) + (n == 1 ? " thing" : " things") + " to donate";
            ic = face("owl", 48);
            break;
        }
        case 10: // Katrina sits in the plaza (critique maphome: name only, no where)
            lab = (kat.empty() ? std::string{"Katrina"} : npc(kat)) + L(": in the plaza", ": auf dem Platz");
            ic = kat.empty() ? std::string{} : face(kat, 48);
            break;
        case 8: lab = L("Airport", "Flughafen"); ic = face("dod", 48); break;
        case 12:
            lab = place_kind == 1 ? L("Waiting for the game", "Warte auf das Spiel") : place_bar_lab;
            ic = place_bar_ic, no_left = true;
            break;
        case 9:
            lab = cat->VillagerName(l, res[bday].label) + L(": birthday today", ": hat heute Geburtstag");
            ic = face(res[bday].label, 48);
            break;
        case 11: {
            // "Rain from 3 PM" (coming), "Rain till 5 PM" (falling now, clears), "Rain all day"
            const bool now_wet = wx_now >= 4;
            const int t = now_wet ? wx_now : wx_to;
            lab = wx_word(t) + (wx_h < 0 ? L(" all day", " den ganzen Tag")
                                         : (now_wet ? L(" till ", " bis ") : L(" from ", " ab ")) + clock_text(wx_h));
            ic = std::string{Key} + "ui/today/wx/" + std::to_string(t) + "?s=48&sky=1" +
                 (s.h < 6 || s.h >= 19 ? "&n=1" : "");
            no_left = true;
            break;
        }
        default: break;
        }
        const std::string p = "ev.live." + std::to_string(i) + ".";
        // the time left, on a line that ends within 6 h (mock pilot3 home.py BAR: "2 h 50 min left");
        // "left" only for things ending (map-BRIEF)
        const int left = ends(i) - now_m;
        const bool timed = bar_time::Timed(s.clock_ok, no_left, left);
        if (timed)
            right = de ? "noch " + hm_text(left) : hm_text(left) + " left";
        // one line, never two (critique maphome): the fact (26, text_scale 4, x 122) stops 16 before the time
        // (20, text_scale 3, right edge 712) and its stopwatch (28 + 8); widths are at text_scale 10. Too long:
        // the part after the colon goes (the name stays), as the owner's "shortened to 1 line"
        {
            const int room = 712 - 122 - 16 - (right.empty() ? 0 : widths.Measure(right) * 3 / 10 + (timed ? 36 : 0));
            const size_t colon = lab.find(": ");
            if (widths.Measure(lab) * 4 / 10 > room && colon != std::string::npos)
                lab.resize(colon);
        }
        o.T(p + "label", lab);
        o.I(p + "label.w", widths.Measure(lab));
        o.T(p + "icon", ic);
        // a line whose tap opens a card shows the chevron (the weather and "waiting" lines open nothing)
        o.I(p + "go", i < ev_live_who.size() && !ev_live_who[i].empty() ? 1 : 0);
        o.T(p + "left", right);
        // a countdown has the game's stopwatch just before it (mock bar_line4 TIMER, FIX-online-r2)
        o.I(p + "left.w", widths.Measure(right));
        o.T(p + "timer", timed ? std::string{Key} + "ui/icon/timer?s=28" : std::string{});
        // the last hour: the time is orange (critique maphome row 11); the stopwatch stays, so not colour alone
        o.I(p + "urg", bar_time::Urgent(s.clock_ok, no_left, left) ? 1 : 0);
    }
}

void Publisher::UpdateMuseum(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    if (!cat)
        return;
    if (wings[0].items.empty()) {
        LoadBook();
        for (int k = 0; k < 5; ++k) {
            auto& items = wings[k].items;
            if (k < 3 && !cat->Critters(k).empty())
                items = book_items[k];
            if (k < 3) {
                if (items.empty())
                    for (const auto& c : cat->Critters(k))
                        items.push_back(static_cast<uint16_t>(c.item));
                continue;
            }
            for (const auto& it : cat->Items())
                if (k == 3 ? it.kind == Crc32("Fossil") : it.kind == Crc32("Picture") || it.kind == Crc32("Sculpture"))
                    items.push_back(static_cast<uint16_t>(it.id));
        }
    }
    if (s.stage_name == "Title") { // the next save has its own museum
        mus_known = false;
        mus_key = 0;
        mus_give.clear();
        for (Wing& w : wings)
            w.got = 0;
        return;
    }
    if (!s.donated_ok || !s.pockets_ok)
        return; // not read in this sample: the last counts stay (an empty list that was read is a fresh museum)
    mus_known = true;
    const int slots = std::min<int>(s.pocket_slots, 40);
    uint64_t key = MixBytes(wings[0].items.size() + 1, s.donated.data(), s.donated.size() * 2);
    for (int i = 0; i < slots; ++i)
        key = Mix(key, s.pockets[i].Empty() ? 0 : s.pockets[i].id + 1);
    if (key == mus_key)
        return;
    mus_key = key;
    mus_give.clear();
    const auto donated = [&s](uint16_t id) { return std::find(s.donated.begin(), s.donated.end(), id) != s.donated.end(); };
    for (Wing& w : wings)
        w.got = static_cast<int>(std::count_if(w.items.begin(), w.items.end(), donated));
    for (int i = 0; i < slots; ++i) {
        const uint16_t id = s.pockets[i].id;
        if (s.pockets[i].Empty() || donated(id) || std::find(mus_give.begin(), mus_give.end(), id) != mus_give.end())
            continue;
        for (const Wing& w : wings)
            if (std::find(w.items.begin(), w.items.end(), id) != w.items.end()) {
                mus_give.push_back(id);
                break;
            }
    }
}

std::string Publisher::VisitWhere(const std::string& who, bool de) {
    for (const auto& e : Visits)
        if (who == e.lab)
            return de ? e.where_de : e.where_en;
    return {};
}

std::string Publisher::VisitWhat(const std::string& who, bool de) {
    for (const auto& e : Visits)
        if (who == e.lab)
            return de ? e.what_de : e.what_en;
    return {};
}

bool Publisher::EventCard(const live::LiveSnapshot& s, const std::string& who, std::string& kick,
                          std::vector<CardLine>& lines) {
    const bool de = lang == static_cast<int>(Lang::EUde);
    const auto L = [de](const char* en, const char* dt) { return std::string{de ? dt : en}; };
    const auto add = [&lines](int icon, std::string t, bool pair = false) { lines.push_back({icon, std::move(t), pair}); };
    Catalog* cat = services.catalog;
    if (who.empty())
        return false;
    if (who == ev.bday) { // the birthday row (with its "Today!") is the resident's own
        kick = L("Has a birthday today", "Hat heute Geburtstag");
        return true;
    }
    if (ev.tourney && who == (ev.tourney == 1 ? "bey" : "chy")) {
        kick = ev.tourney == 1 ? L("Fishing Tourney", "Angelturnier") : L("Bug-Off", "Insektenturnier");
        if (ev.tour_state == 2) {
            add(7, L("The tourney is over", "Das Turnier ist vorbei"));
            add(21, L("Trade your points for prizes", "Tausch Punkte gegen Preise"));
            add(4, L("In the plaza until 8 PM", "Bis 20 Uhr auf dem Platz"));
        } else {
            add(3, L("Today until 6 PM", "Heute bis 18 Uhr"));
            if (ev.tourney == 1)
                add(28, L("1 a fish, +2 for 3 or more", "1 je Fisch, +2 ab 3 Fischen"));
            add(11, L("Trophies 100 · 200 · 300", "Pokale 100 · 200 · 300"));
        }
        return true;
    }
    if (who == "ows") {
        kick = L("Tonight", "Heute Nacht");
        add(3, L("Visiting until 4 AM", "Zu Besuch bis 4 Uhr"));
        add(4, L("Walking around the island", "Läuft über die Insel"));
        if (ev.wish >= 0)
            add(27, L("Wishes tonight ", "Wünsche heute ") + std::to_string(ev.wish) + " / 20", true);
        return true;
    }
    if (who.rfind("tkk", 0) == 0 && ev.kk_state >= 2) {
        const int day = WeekdayOf(ev.kk_on);
        const bool on = ev.kk_state == 3;
        kick = ev.kk_state == 4 ? L("Moved to Sunday", "Auf Sonntag verlegt") : L("Concert", "Konzert");
        add(15, on                                        ? L("Playing now", "Spielt gerade")
                : ev.kk_state == 4 && ev.kk_on != ev.gd ? (de ? std::string{"Spielt am "} + WdLongDe[day]
                                                              : std::string{"Plays on "} + WdLongEn[day])
                                                        : L("Plays tonight", "Spielt heute Abend"));
        add(3, L("6 PM to midnight", "18 Uhr bis Mitternacht"));
        // to his start, while he plays to midnight; always rounded down, as a clock does
        const int64_t left = std::max<int64_t>(
            (ev.kk_on - ev.gd) * 1440 + ((on ? 24 : kk_start_h) - s.h - (s.h < 5 ? 24 : 0)) * 60 - s.mi, 1);
        add(3, (on ? L("Ends in ", "Endet in ") : L("Starts in ", "Beginnt in ")) +
                   std::to_string(left >= 2880 ? left / 1440 : left >= 60 ? left / 60 : left) +
                   (left >= 2880 ? L(" days", " Tagen") : left >= 60 ? L(" h", " Std.") : " min"));
        add(4, L("In the plaza", "Auf dem Platz"));
        return true;
    }
    if (who == "dod" || who == "doc") {
        kick = L("Airport", "Flughafen");
        static int nmt = -1; // the ticket item, found by its game name once
        if (nmt < 0 && cat)
            for (const auto& it : cat->Items())
                if (cat->ItemName(Lang::USen, it.id) == "Nook Miles Ticket") {
                    nmt = it.id;
                    break;
                }
        if (!s.pockets_ok || !cat)
            return true;
        int n = 0;
        for (int i = 0; i < std::min<int>(s.pocket_slots, 40); ++i)
            if (nmt >= 0 && s.pockets[i].id == nmt)
                n += StackCount(*cat, s.pockets[i]);
        add(30, n == 0 ? L("No tickets in your pockets", "Keine Tickets in den Taschen")
                      : std::to_string(n) + " " +
                            cat->ItemName(static_cast<Lang>(std::max(lang, 0)), static_cast<uint16_t>(nmt), n != 1));
        return true;
    }
    if (ev.season && who == ev.host && (ev.season_in == 0 || talk.phase == TalkSession::Phase::Tap)) {
        static const char* const name_en[] = {"", "Toy Day", "Countdown", "Halloween", "Turkey Day", "May Day"};
        static const char* const name_de[] = {"", "Heiligabend", "Silvester", "Halloween", "Erntedankfest", "Maifeiertag"};
        static const char* const what_en[] = {"", "Help hand out the gifts", "Countdown at midnight",
                                              "From 5 PM to midnight", "Cooking in the plaza", "Maze trip from the airport"};
        static const char* const what_de[] = {"", "Hilf beim Geschenkeverteilen", "Countdown um Mitternacht",
                                              "Von 17 Uhr bis Mitternacht", "Kochen auf dem Platz",
                                              "Labyrinth-Ausflug vom Flughafen"};
        kick = L(name_en[ev.season], name_de[ev.season]);
        if (ev.season_in > 0) // on the day the date row says it
            add(7, ev.season_in == 1 ? L("Tomorrow", "Morgen")
                                     : (de ? "In " + std::to_string(ev.season_in) + " Tagen"
                                           : "In " + std::to_string(ev.season_in) + " days"));
        add(29, DateTxt(ev.gd + ev.season_in, ev.gd, s.h, de));
        add(4, L(what_en[ev.season], what_de[ev.season]));
        return true;
    }
    // visits14c (T13): Pascal, Lottie, Wendell. Pascal (TalkSNpc seo/SP_seo 002 "about that scallop of yours, can I have
    // it?", 006 "I left you something ... and I put a pearl in there too"): the save's SeoExchangeItemToday (Player
    // flag 1074) or the scallops in the pockets (ItemParam FtrDiveFishHotate), and the mermaid DIYs learned (recipes
    // whose ItemParam label holds "Mermaid", recipe_collect). Lottie and Wendell stay at the hotel as VIP guests
    // (TalkSNpc <lab>/SP_<lab>_HotelGuest, String "VIP room" 2004; stages IdrHotelVipRoom0-7); Lottie elsewhere is
    // Paradise Planning ("FHA", STR_OutfitGroupName_Tops 1417) with the five OtgTipsComplete*Build Player flags.
    const std::string& st = s.stage_name;
    if (who == "seo") {
        kick = L("Asks for a scallop", "Möchte eine Kammmuschel");
        static int sc = -1;
        if (sc < 0 && cat)
            for (const auto& it : cat->Items())
                if (it.label == "FtrDiveFishHotate") {
                    sc = it.id;
                    break;
                }
        if (PlayerFlag(s, "SeoExchangeItemToday") > 0) {
            add(11, L("Traded a scallop with you today", "Hat heute eine Kammmuschel getauscht"));
        } else if (s.pockets_ok && cat && sc >= 0) {
            int n = 0;
            for (int i = 0; i < std::min<int>(s.pocket_slots, 40); ++i)
                if (s.pockets[i].id == sc)
                    n += StackCount(*cat, s.pockets[i]);
            const std::string nm = cat->ItemName(static_cast<Lang>(std::max(lang, 0)), static_cast<uint16_t>(sc), n != 1);
            if (!nm.empty())
                add(18, n == 0 ? L("No scallop in your pockets", "Keine Kammmuschel in den Taschen")
                               : std::to_string(n) + " " + nm + L(" in your pockets", " in den Taschen"));
        }
        add(21, L("For it: a gift and a pearl", "Dafür: ein Geschenk und eine Perle"));
        if (s.save_ok && cat) {
            int all = 0, got = 0;
            for (const auto& r : cat->Recipes())
                if (const auto* it = cat->FindItem(r.item); it && it->label.find("Mermaid") != std::string::npos) {
                    ++all;
                    got += r.uid < 2048 && (s.recipe_collect[r.uid >> 3] >> (r.uid & 7)) & 1;
                }
            if (all)
                add(20, L("Mermaid DIYs learned ", "Nixen-DIYs gelernt: ") + std::to_string(got) + L(" of ", " von ") + std::to_string(all));
        }
        return true;
    }
    const bool otg = who == "otg" || who == "otgB";
    if ((otg || who == "wrl") && (st.rfind("IdrHotel", 0) == 0 || st.rfind("Hotel", 0) == 0)) {
        kick = L("VIP guest", "VIP-Gast");
        add(5, st.rfind("IdrHotelVipRoom", 0) == 0 ? L("Staying in this VIP room", "Wohnt in diesem VIP-Zimmer")
                                                  : L("Staying in a VIP room at the hotel", "Wohnt im VIP-Zimmer des Hotels"));
        return true;
    }
    if (otg) {
        kick = L("Paradise Planning", "FHA");
        int n = 0;
        for (const char* f : {"OtgTipsCompleteSchoolBuild", "OtgTipsCompleteCafeBuild", "OtgTipsCompleteRestaulantBuild",
                              "OtgTipsCompleteHospitalBuild", "OtgTipsCompleteBoutiqueBuild"}) {
            const int v = PlayerFlag(s, f);
            n = n < 0 || v < 0 ? -1 : n + (v > 0);
        }
        if (n >= 0)
            add(2, L("Facilities built: ", "Einrichtungen gebaut: ") + std::to_string(n) + L(" of 5", " von 5"));
        return true;
    }
    if (who == ev.vis) {
        const Vis* v = nullptr;
        for (const auto& e : Visits)
            if (who == e.lab)
                v = &e;
        kick = v ? L(v->what_en, v->what_de) : L("Visiting today", "Heute zu Besuch");
        add(4, v ? L(v->where_en, v->where_de) : L("Look on the beach and in the plaza", "Schau am Strand und auf dem Platz"));
        add(3, who == "boc" ? L("Gone at noon", "Um 12 Uhr weg") : L("Gone by 5 AM tomorrow", "Morgen um 5 Uhr weg"), true);
        return true;
    }
    return false;
}

} // namespace acnh
