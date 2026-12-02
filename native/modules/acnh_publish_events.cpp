// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing: the 8 event sheets (t10 spec e-1..e-8, scene.sheet 2-9). BuildEvents
// publishes every ev.* bind and caches the sheet the live state picks; EventSheet gates it on the
// scene (phone, pockets, loading, title, online) and on the tab-tap dismissal epoch. Read-only:
// only values the snapshot already reads (detection-code.md "readable now"); no new offsets.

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
// the museum sheet stays up this long after a donation rise
constexpr uint64_t MuseumHoldMs = 5 * 60 * 1000;

struct Ymd {
    int y, m, d;
};
Ymd CivilFromDays(int64_t z) { // days since 1970-01-01 -> date (H. Hinnant)
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t y = static_cast<int64_t>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;
    return {static_cast<int>(y + (m <= 2)), static_cast<int>(m), static_cast<int>(d)};
}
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
const char* const WdEn[] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
const char* const WdDe[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
const char* const WdLongEn[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                "Thursday", "Friday", "Saturday"};
const char* const WdLongDe[] = {"Sonntag",    "Montag",  "Dienstag", "Mittwoch",
                                "Donnerstag", "Freitag", "Samstag"};
const char* const MonDe[] = {"Jan.", "Feb.", "März", "Apr.", "Mai",  "Juni",
                             "Juli", "Aug.", "Sep.", "Okt.", "Nov.", "Dez."};
#if EDEN_ACNH_DIAGNOSTICS
/// Diagnostics: `adb shell setprop debug.acnh.sheet <sheet>[,variant[,state]]` raises an event sheet
/// without its event until the property is "" again: 3 tourney (variant 1-2, state 1 on / 2 over),
/// 4 Celeste, 5 K.K. (2 today, 3 live, 4 Sunday), 6 season (1-5, state = days to go), 7 museum,
/// 8 airport, 9 birthday (variant = resident index). 1 = every event live at once, no sheet: the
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
    if (f.sheet < 1 || f.sheet > 9)
        f = {};
    return f;
}
#endif
} // namespace

int Publisher::EventSheet(const live::LiveSnapshot& s) const {
    (void)s;
    return ev_gate.Shown() ? ev_show : 0; // BuildEvents steps ev_gate every sample
}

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
    // e-3 Celeste: the special-visitor list has "ows" and it is 8 PM-4 AM
    const bool ows = xs.visitors_ok &&
                     std::find(xs.visitors.begin(), xs.visitors.end(), "ows") != xs.visitors.end();
    bool celeste = ows && s.clock_ok && (s.h >= 20 || s.h < 4);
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
    // e-6 museum: the donation count rose (the cafe flag Land 463 is not read)
    if (s.stage_name == "Title")
        ev_don_n = -1; // another save may follow
    else if (!s.donated.empty()) {
        const int64_t n = static_cast<int64_t>(s.donated.size());
        if (ev_don_n >= 0 && n > ev_don_n) {
            ev_don_ms = now_ms ? now_ms : 1;
            ev_don_add = static_cast<int>(n - ev_don_n);
        }
        ev_don_n = n;
    }
    bool museum = ev_don_ms && now_ms - ev_don_ms < MuseumHoldMs;
    // e-1 visitors: today's visitor as read (TodayVisitor) or a special visitor
    std::string vis;
    if (s.visitor_ok && s.visitor_today > 0 && !s.visitor_label.empty())
        vis = s.visitor_label;
    else if (xs.visitors_ok)
        for (const auto& v : xs.visitors)
            if (v != "ows" && !(kk > 0 && v == "spn")) {
                vis = v;
                break;
            }
    // e-7 arrival: only the airport card, from the stage name already read (IdrAirPort*, H). The
    // generic "away" card needs the home stage (read 1): off. No mystery-island list ever.
    bool airport = !xs.online && live::SceneStructure(s.stage_name) == 22;

    int force = 0; // diagnostics: the sheet debug.acnh.sheet raises
#if EDEN_ACNH_DIAGNOSTICS
    if (const SheetFake f = ReadSheetFake(); f.sheet) {
        const auto on = [&f](int sh) { return f.sheet == 1 || f.sheet == sh; };
        if (on(3))
            tourney = std::clamp(f.variant, 1, 2), tour_state = std::clamp(f.state, 1, 2);
        if (on(4))
            celeste = true;
        if (on(5))
            kk_state = std::clamp(f.sheet == 5 ? f.variant : 2, 2, 4);
        if (on(6))
            season = std::clamp(f.variant, 1, 5), season_in = std::max(f.state, 0);
        if (on(7))
            museum = true, ev_don_add = std::max(ev_don_add, 1);
        if (on(8))
            airport = true;
        if (on(9) && bday < 0 && !res.empty())
            bday = std::clamp(f.variant, 0, static_cast<int>(res.size()) - 1);
        if (on(2) && vis.empty())
            vis = "spn";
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
    if (!vis.empty())
        live.push_back(2);
    // owner rule (Nov 30, 10:30 PM): a sheet rises ONLY on its Today chip tap (ev_open, shown for
    // EvShowMs) or while the player talks to that event's NPC (TalkPartner, not read yet: none).
    // No auto-rise. ev_gate debounces it like the conversation (acnh_sheet_gate.h).
    const bool scene_free = !(s.phone_open || s.bag_open || s.loading ||
                              s.stage_name == "Title" || xs.online);
    auto in_live = [&live](int sh) { return std::find(live.begin(), live.end(), sh) != live.end(); };
    int want = 0;
    ev_talk = 0;
    if (scene_free) {
        const std::string who = TalkPartner(s);
        if (!who.empty()) {
            const auto npc_of = [&](int sh) -> bool {
                switch (sh) {
                case 2: return who == vis;
                case 3: return who == "bey" || who == "chy";
                case 4: return who == "ows";
                case 5: return who.rfind("tkk", 0) == 0;
                case 7: return who == "owl";
                case 8: return who == "dod";
                case 9: return bday >= 0 && who == res[static_cast<size_t>(bday)].label;
                default: return false;
                }
            };
            for (const int sh : live)
                if (npc_of(sh)) {
                    want = ev_talk = sh;
                    break;
                }
        }
        if (!want && ev_tap && in_live(ev_tap) && now_ms - ev_tap_ms < EvShowMs)
            want = ev_tap;
    }
    if (force && in_live(force))
        want = force;
    if (ev_tap && (now_ms - ev_tap_ms >= EvShowMs || !in_live(ev_tap)))
        ev_tap = 0;
    if (want)
        ev_show = want; // held while the gate closes, so the fade-out keeps its content
    ev_gate.Step(want != 0, now_ms);
    if (!ev_gate.open)
        ev_show = 0;
    // a sheet that closes keeps its content until it has faded out, whatever closed it; from its
    // first off sample on, as its event's data may be gone by then
    if (want && ev_gate.Shown())
        ev_up_ms = now_ms;
    else if (ev_up_ms && now_ms - ev_up_ms < 1000)
        return;
    if (!want) // tapped open, but the event is over or the scene is not free: never shown
        ev_gate.Dismiss();
    ev_live_list = live; // with the chips published below, so a chip tap opens what it shows
    // content: the risen sheet, else the first live one (its Today line reopens it)
    const int sheet = ev_show && in_live(ev_show) ? ev_show : live.empty() ? 0 : live.front();
    const int state = sheet == 5 ? kk_state : sheet == 3 ? tourney * 4 + tour_state : sheet == 6 ? season : 0;
    const uint64_t skey = Mix(Mix(0xe7e7, static_cast<uint64_t>(sheet)),
                              (static_cast<uint64_t>(gd) << 8) | static_cast<uint64_t>(state));
    ev_key = skey;
    ev_live = sheet;

    uint64_t key = Mix(skey, static_cast<uint64_t>(lang + 1));
    key = Mix(key, cat != nullptr); // the texts below need it
    key = Mix(key, (static_cast<uint64_t>(s.h) << 32) | static_cast<uint64_t>(ev_don_add));
    key = Mix(key, static_cast<uint64_t>(ev_gate.epoch));
    for (const int v : live)
        key = Mix(key, static_cast<uint64_t>(v));
    key = MixStr(key, vis);
    key = Mix(key, (static_cast<uint64_t>(tourney) << 8) | static_cast<uint64_t>(season)); // Today line labels
    for (const auto& r : res)
        key = MixStr(key, r.label);
    key = Mix(key, static_cast<uint64_t>(ev_don_n + 2));
    key = Mix(key, (static_cast<uint64_t>(s.flags_ok) << 20) | s.event_flags[430]);
    if (sheet == 5) // K.K.'s countdown
        key = Mix(key, static_cast<uint64_t>(s.mi));
    if (museum || airport) { // "in your pockets", tickets, free slots
        key = Mix(key, (static_cast<uint64_t>(s.personal_ok) << 8) | static_cast<uint64_t>(s.pocket_slots));
        for (const auto& it : s.pockets)
            key = Mix(key, (static_cast<uint64_t>(it.id) << 32) | it.free);
    }
    if (o_events.key == key)
        return;
    o_events.Clear();
    o_events.key = key;
    Out& o = o_events;
    o.I("ev.epoch", ev_gate.epoch);
    o.I("ev.live", sheet);
    o.I("ev.live.n", static_cast<int64_t>(live.size())); // Today line: ev.live.<i> = sheet id
    if (!live.empty())
        ev_live_n_held = static_cast<int>(live.size());
    o.I("ev.live.n_held", ev_live_n_held); // the chips' hide_bind (ev.live.n is their anim gate)
    for (size_t i = 0; i < live.size(); ++i)
        o.I("ev.live." + std::to_string(i), live[i]);
    if (!cat)
        return;
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const auto npc = [&](const std::string& lab) {
        return Msg("String/Npc/STR_SNpcName", lab, lab);
    };
    const auto face = [](const std::string& lab, int px) {
        return std::string{Key} + "icon/npc/" + lab + "?s=" + std::to_string(px);
    };
    const auto mon = [&](int m) {
        return de ? std::string{MonDe[m - 1]} : std::string{MonthShort[m - 1]} + (m == 5 ? "" : "."); // "May" is whole
    };
    const auto date_txt = [&](int64_t day) { // "Thursday, Nov. 26" / "Donnerstag, 26. Nov."
        const Ymd c = CivilFromDays(day);
        const int w = WeekdayOf(day);
        if (day == gd && s.h < 5) // hours 0-4 belong to the day before: say how long it lasts
            return de ? std::string{WdDe[w]} + "., " + std::to_string(c.d) + ". " + mon(c.m) + ", bis 5 Uhr"
                      : std::string{WdLongEn[w], 3} + "., " + mon(c.m) + " " + std::to_string(c.d) + ", until 5 AM";
        return de ? std::string{WdLongDe[w]} + ", " + std::to_string(c.d) + ". " + mon(c.m)
                  : std::string{WdLongEn[w]} + ", " + mon(c.m) + " " + std::to_string(c.d);
    };
    const auto hour_txt = [de](int h) { // "6 PM" / "18 Uhr"
        if (de)
            return std::to_string(h) + " Uhr";
        return std::to_string(h % 12 == 0 ? 12 : h % 12) + (h < 12 || h == 24 ? " AM" : " PM");
    };
    // Today line: a short label and a 48 px icon (par3 64 px chip) per live sheet (ev.live.<i>.label / .icon)
    static const char* const season_en[] = {"", "Toy Day", "Countdown", "Halloween", "Turkey Day",
                                            "May Day"};
    static const char* const season_de[] = {"", "Heiligabend", "Silvester", "Halloween",
                                            "Erntedankfest", "Maifeiertag"};
    for (size_t i = 0; i < live.size(); ++i) {
        std::string lab, ic;
        switch (live[i]) {
        case 2: lab = npc(vis); ic = face(vis, 48); break;
        case 3:
            lab = tourney == 1 ? L("Tourney", "Turnier") : L("Bug-Off", "Turnier");
            ic = std::string{Key} + "icon/item/" + (tourney == 1 ? "2377" : "2376") + "?s=48";
            break;
        case 4: lab = npc("ows"); ic = face("ows", 48); break;
        case 5: lab = npc("tkkA"); ic = face("tkkA", 48); break;
        case 6:
            lab = !de ? season_en[season] : season == 4 ? "Erntedank" : season_de[season];
            ic = std::string{Key} + "ui/diy/star?d=48&on=1";
            break;
        case 7: lab = L("Museum", "Museum"); ic = std::string{Key} + "ui/icon/owl?s=48"; break;
        case 8: lab = L("Airport", "Flughafen"); ic = face("dod", 48); break;
        case 9:
            lab = cat->VillagerName(l, res[bday].label);
            ic = face(res[bday].label, 48);
            break;
        default: break;
        }
        const std::string p = "ev.live." + std::to_string(i) + ".";
        o.T(p + "label", lab);
        o.I(p + "label.w", widths.Measure(lab));
        o.T(p + "icon", ic);
    }
    // ---- the sheets: per live sheet the board (its whole card) and the event's picture, so the page
    // can fetch both before the sheet rises; then the texts of `sheet`
    const int wish = s.flags_ok && s.event_flags[430] <= 20 ? s.event_flags[430] : -1; // wishes today
    // K.K.: the day he plays (after midnight, in the preview only, "tonight" is the new date)
    const int64_t kk_on = gd + (kk_state == 4 ? (7 - gw) % 7 : kk_state == 2 && s.h < 5 ? 1 : 0);
    struct Wing { // a museum row: everything that can be donated
        std::string name, icon;
        std::vector<uint16_t> items;
        int got = 0;
    };
    std::vector<Wing> wings;
    std::vector<uint16_t> give; // in the pockets, not donated yet
    if (museum) {
        static const char* const en[] = {"Bugs", "Fish", "Sea creatures", "Fossils", "Art"};
        static const char* const dt[] = {"Insekten", "Fische", "Meerestiere", "Fossilien", "Kunst"};
        const auto donated = [&s](uint16_t id) {
            return std::find(s.donated.begin(), s.donated.end(), id) != s.donated.end();
        };
        for (int k = 0; k < 5; ++k) {
            Wing w{L(en[k], dt[k]), "", {}, 0};
            if (k < 3) {
                for (const auto& c : cat->Critters(k))
                    w.items.push_back(static_cast<uint16_t>(c.item));
                if (!w.items.empty())
                    w.icon = std::string{Key} + "icon/crit/" + std::to_string(k) + "/" +
                             std::to_string(cat->Critters(k).front().uid) + "?s=44";
            } else {
                for (const auto& it : cat->Items())
                    if (k == 3 ? it.kind == Crc32("Fossil")
                               : it.kind == Crc32("Picture") || it.kind == Crc32("Sculpture"))
                        w.items.push_back(static_cast<uint16_t>(it.id));
                if (!w.items.empty())
                    w.icon = std::string{Key} + "icon/item/" + std::to_string(w.items.front()) + "?s=44";
            }
            for (const uint16_t id : w.items)
                w.got += donated(id);
            wings.push_back(std::move(w));
        }
        for (int i = 0; s.personal_ok && i < std::min(s.pocket_slots, 40); ++i) {
            const uint16_t id = s.pockets[i].id;
            if (s.pockets[i].Empty() || donated(id) || std::find(give.begin(), give.end(), id) != give.end())
                continue;
            for (const Wing& w : wings)
                if (std::find(w.items.begin(), w.items.end(), id) != w.items.end()) {
                    give.push_back(id);
                    break;
                }
        }
    }
    const int mus_facts = (ev_don_add > 0 ? 1 : 0) + (give.empty() ? 0 : 1);
    const auto hero_of = [&](int sh) -> std::string {
        switch (sh) {
        case 3: return std::string{Key} + "icon/item/" + (tourney == 1 ? "2377" : "2376") + "?s=260";
        case 4: return face("ows", 260);
        case 5: return face("tkkA", 260);
        case 7: return std::string{Key} + "ui/icon/owl?s=260";
        case 8: return face("dod", 260);
        case 9: return face(res[bday].label, 260);
        default: return "";
        }
    };
    struct Look { // accent (white text on it reads), panel, symbols of the two lines (acnh_ui_sheets.cpp)
        const char *acc, *light;
        int g1, g2;
    };
    static constexpr Look looks[] = {
        {"", "", 0, 0},
        {"", "", 0, 0},
        {"", "", 0, 0},
        {"3c68a4", "cfe0f2", 4, 2}, // tourney
        {"4a4c8c", "d6d6f0", 3, 2}, // Celeste
        {"9a6a2c", "f2e0bc", 1, 2}, // K.K.
        {"a85a1e", "fadcb8", 5, 1}, // season
        {"2d8260", "cdeadb", 0, 0}, // museum
        {"3c68a4", "cfe6f4", 6, 7}, // airport
        {"b8473a", "fad8cc", 8, 5}, // birthday
    };
    const auto high = [&](int sh) { // the card has a bottom row
        return sh == 3 || sh == 5 || (sh == 4 && wish >= 0) || (sh == 7 && mus_facts > 0);
    };
    const std::string hint = L("Tap to close", "Zum Schließen tippen");
    const auto board_of = [&](int sh) -> std::string {
        if (sh < 3 || sh > 9)
            return "";
        const Look& k = looks[sh];
        const auto n = [](const std::string& param, int v) { return param + std::to_string(v); };
        std::string q = std::string{Key} + "ui/sheet/board?h=" + (high(sh) ? "644" : "480") + "&c=" + k.acc +
                        "&l=" + k.light + n("&t=", widths.Measure(hint) * 53 / 100 + 64);
        if (sh == 7) {
            q += n("&m=1&b=", mus_facts);
            for (size_t i = 0; i < wings.size(); ++i)
                if (wings[i].got)
                    q += n("&p", static_cast<int>(i)) +
                         n("=", std::max(100 * wings[i].got / static_cast<int>(wings[i].items.size()), 1));
            return q;
        }
        q += n("&r=", sh == 8 && !s.personal_ok ? 0 : 2) + n("&i=", sh == 3 && tour_state == 2 ? 8 : k.g1) +
             n("&j=", sh != 6 ? k.g2 : season == 1 ? 8 : season >= 4 ? 2 : 1);
        switch (sh) {
        case 3: q += "&b=1"; break;
        case 4: q += wish >= 0 ? n("&b=4&w=", wish) : std::string{}; break;
        case 5: q += n("&b=3&d=", WeekdayOf(kk_on)); break;
        case 6: q += "&s=1"; break;
        default: break;
        }
        return q;
    };
    for (size_t i = 0; i < live.size(); ++i) {
        const std::string p = "ev.live." + std::to_string(i) + ".";
        o.T(p + "hero", hero_of(live[i]));
        o.T(p + "board", board_of(live[i]));
    }
    std::string kicker, l0, l1, l2, name;
    struct Fact {
        std::string icon, label, value, sub;
    } f[2];
    switch (sheet) {
    case 2: { // e-1 visitors (the talk card, tc.*, shows them: no plate here, ev_vis_* feed it)
        // what they do and where they stand, per visitor (owner, Dec 1: the generic "beach and
        // plaza" line looked wrong); the name is on the plate, so the headline is the errand
        struct Vis {
            const char *lab, *what_en, *what_de, *where_en, *where_de;
        };
        static constexpr Vis vt[] = {
            {"hgh", "Selling clothes", "Verkauft Kleidung", "At her stall in the plaza",
             "An ihrem Stand auf dem Platz"},
            {"skk", "Selling shoes and bags", "Verkauft Schuhe und Taschen",
             "At his stall in the plaza", "An seinem Stand auf dem Platz"},
            {"slo", "Selling plants and seeds", "Verkauft Pflanzen und Samen",
             "At his stall in the plaza", "An seinem Stand auf dem Platz"},
            {"cml", "Rugs, walls and floors", "Teppiche, Tapeten, Böden",
             "Walking around the plaza", "Läuft beim Platz herum"},
            {"cmlB", "Rugs, walls and floors", "Teppiche, Tapeten, Böden",
             "Walking around the plaza", "Läuft beim Platz herum"},
            {"hgc", "Fashion challenges", "Mode-Aufgaben", "Walking around the plaza",
             "Läuft beim Platz herum"},
            {"fox", "Selling art and furniture", "Verkauft Kunst und Möbel",
             "On his boat at the back beach", "Auf seinem Boot am hinteren Strand"},
            {"bey", "Buys fish for more", "Kauft Fische teurer", "Walking around the island",
             "Läuft über die Insel"},
            {"chy", "Buys bugs for more", "Kauft Insekten teurer", "Walking around the island",
             "Läuft über die Insel"},
            {"boc", "Selling turnips", "Verkauft Rüben", "Walking around the island, until noon",
             "Läuft über die Insel, bis 12 Uhr"},
            {"gul", "Washed up on the beach", "Am Strand angespült",
             "Wake him, then dig up his phone parts", "Weck ihn, dann grab seine Handyteile aus"},
            {"gulB", "Washed up on the beach", "Am Strand angespült",
             "Wake him, then dig up his parts", "Weck ihn, dann grab seine Teile aus"},
            {"gstA", "Lost his spirit pieces", "Hat Geisterteile verloren",
             "Out at night: catch 5 pieces", "Nachts unterwegs: fang 5 Teile"},
            {"gstB", "Lost his spirit pieces", "Hat Geisterteile verloren",
             "Out at night: catch 5 pieces", "Nachts unterwegs: fang 5 Teile"},
        };
        const Vis* v = nullptr;
        for (const auto& e : vt)
            if (vis == e.lab)
                v = &e;
        l0 = v ? L(v->what_en, v->what_de) : L("Visiting today", "Heute zu Besuch");
        l1 = v ? L(v->where_en, v->where_de)
               : L("Look on the beach and in the plaza", "Schau am Strand und auf dem Platz");
        l2 = vis == "boc" ? L("Gone at noon", "Um 12 Uhr weg")
                          : L("Gone by 5 AM tomorrow", "Morgen um 5 Uhr weg");
        ev_vis_lab = vis;
        ev_vis_what = l0;
        ev_vis_where = l1;
        ev_vis_gone = l2;
        break;
    }
    case 3: { // e-2 tourney (date only: the score is not read)
        kicker = tourney == 1 ? L("FISHING TOURNEY", "ANGELTURNIER") : L("BUG-OFF", "INSEKTENTURNIER");
        // host C.J. (bey) / Flick (chy); never the Fishing Tourney start hour; points rule
        // 1 a fish, +2 at 3 or more; trophies at 100 / 200 / 300 points (detection-web.md)
        name = npc(tourney == 1 ? "bey" : "chy");
        const bool ended = tour_state == 2;
        if (ended) {
            l0 = L("The tourney is over", "Das Turnier ist vorbei");
            l1 = L("Trade your points for prizes", "Tausch Punkte gegen Preise");
        } else {
            l0 = L("Today until 6 PM", "Heute bis 18 Uhr");
            l1 = tourney == 1 ? (de ? "Fang Fische, zeig sie " + name : "Catch fish, show " + name)
                              : (de ? "Fang Insekten, zeig sie " + name : "Catch bugs, show " + name);
        }
        l2 = L("In the plaza until 8 PM", "Bis 20 Uhr auf dem Platz");
        if (tourney == 1 && !ended)
            f[0] = {std::string{Key} + "icon/item/2377?s=76", L("Scoring", "Punkte"),
                    L("1 a fish, +2 for 3 or more", "1 je Fisch, +2 ab 3 Fischen"),
                    L("in one 3-minute round", "in einer 3-Minuten-Runde")};
        else
            f[0] = {std::string{Key} + "ui/diy/star?d=76&on=1", L("Trophies", "Pokale"), "100 · 200 · 300",
                    L("points in total", "Punkte insgesamt")};
        break;
    }
    case 4: { // e-3 Celeste
        name = npc("ows");
        kicker = L("TONIGHT", "HEUTE NACHT");
        l0 = L("Visiting until 4 AM", "Zu Besuch bis 4 Uhr");
        l1 = L("Wish on shooting stars", "Wünsch dir etwas");
        l2 = L("Walking around the island", "Läuft über die Insel");
        if (wish >= 0) // player flag 430, read with the phone page only
            f[0] = {"", L("Wishes tonight", "Wünsche heute"), std::to_string(wish) + " / 20", ""};
        break;
    }
    case 5: { // e-4 K.K. Slider
        name = npc("tkkA");
        kicker = kk_state == 4 ? L("MOVED TO SUNDAY", "AUF SONNTAG VERLEGT") : L("CONCERT", "KONZERT");
        const int day = WeekdayOf(kk_on);
        l0 = kk_state == 3                  ? L("Playing now", "Spielt gerade")
             : kk_state == 4 && kk_on != gd ? (de ? std::string{"Spielt am "} + WdLongDe[day]
                                                  : std::string{"Plays on "} + WdLongEn[day])
                                            : L("Plays tonight", "Spielt heute Abend");
        l1 = hour_txt(kk_start_h) + L(" to midnight", " bis Mitternacht");
        l2 = L("In the plaza", "Auf dem Platz");
        // to his start, while he plays to midnight; always rounded down, as a clock does
        const bool on = kk_state == 3;
        const int64_t left = std::max<int64_t>(
            (kk_on - gd) * 1440 + ((on ? 24 : kk_start_h) - s.h - (s.h < 5 ? 24 : 0)) * 60 - s.mi, 1);
        const std::string n = std::to_string(left >= 2880 ? left / 1440 : left >= 60 ? left / 60 : left);
        f[0] = {"", on ? L("Ends in", "Endet in") : L("Starts in", "Beginnt in"),
                n + (left >= 2880 ? L(" days", " Tagen") : left >= 60 ? L(" h", " Std.") : " min"),
                on ? L("at midnight", "um Mitternacht") : std::string{}};
        for (int i = 0; i < 7; ++i) { // the week (Sun..Sat) he plays in, his day lit on the board
            const auto lit = [&](const std::string& t) { return i == day ? "{c:#FFFFFFFF}" + t + "{/c}" : t; };
            const std::string p = "ev.wk." + std::to_string(i) + ".";
            o.T(p + "l", lit(de ? WdDe[i] : WdEn[i]));
            o.T(p + "date", lit(std::to_string(CivilFromDays(kk_on - day + i).d)));
        }
        break;
    }
    case 6: { // e-5 season (date only: no host, the calendar flag cross-check is not made)
        const int64_t day = gd + season_in;
        const Ymd c = CivilFromDays(day);
        name = de ? season_de[season] : season_en[season];
        kicker = L("EVENT", "EVENT"); // the line below says when
        l0 = season_in == 0   ? L("Today on your island", "Heute auf deiner Insel")
             : season_in == 1 ? L("Tomorrow", "Morgen")
                              : (de ? "In " + std::to_string(season_in) + " Tagen"
                                    : "In " + std::to_string(season_in) + " days");
        l1 = date_txt(day);
        static const char* const what_en[] = {"", "Help hand out the gifts", "Countdown at midnight",
                                              "From 5 PM to midnight", "Cooking in the plaza",
                                              "Maze trip from the airport"};
        static const char* const what_de[] = {"", "Hilf beim Geschenkeverteilen", "Countdown um Mitternacht",
                                              "Von 17 Uhr bis Mitternacht", "Kochen auf dem Platz",
                                              "Labyrinth-Ausflug vom Flughafen"};
        l2 = L(what_en[season], what_de[season]);
        o.T("ev.cal.mon", de ? MonDe[c.m - 1] : std::string{MonthShort[c.m - 1]});
        o.T("ev.cal.day", std::to_string(c.d));
        o.T("ev.cal.wd", de ? WdLongDe[WeekdayOf(day)] : WdLongEn[WeekdayOf(day)]);
        break;
    }
    case 7: { // e-6 museum
        name = L("Museum", "Museum");
        int total = 0;
        for (size_t k = 0; k < wings.size(); ++k) {
            const std::string p = "ev.wing." + std::to_string(k) + ".";
            o.T(p + "name", wings[k].name);
            o.T(p + "n", std::to_string(wings[k].got) + " / " + std::to_string(wings[k].items.size()));
            o.T(p + "icon", wings[k].icon);
            total += wings[k].got;
        }
        kicker = Num(total) + L(" donated", " gespendet");
        int n = 0;
        if (ev_don_add > 0)
            f[n++] = {std::string{Key} + "ui/check?d=76", L("Just donated", "Gerade gespendet"),
                      "+" + std::to_string(ev_don_add), L("this visit", "bei diesem Besuch")};
        if (!give.empty())
            f[n++] = {std::string{Key} + "icon/item/" + std::to_string(give.front()) + "?s=76",
                      L("In your pockets", "In deinen Taschen"), cat->ItemName(l, give.front()),
                      give.size() == 1 ? L("not donated yet", "noch nicht gespendet")
                      : de             ? "und " + std::to_string(give.size() - 1) + " weitere"
                                       : "and " + std::to_string(give.size() - 1) + " more"};
        break;
    }
    case 8: { // e-7 arrival: the airport card only (IdrAirPort*)
        name = npc("dod");
        kicker = L("AIRPORT", "FLUGHAFEN");
        l0 = L("Ask for a flight", "Frag nach einem Flug");
        // Nook Miles Tickets in the pockets: the item found by its game name (cached once)
        static int nmt = -1;
        if (nmt < 0) {
            for (const auto& it : cat->Items())
                if (cat->ItemName(Lang::USen, it.id) == "Nook Miles Ticket") {
                    nmt = it.id;
                    break;
                }
        }
        if (!s.personal_ok)
            break;
        int n = 0, free_n = 0;
        for (int i = 0; i < std::min(s.pocket_slots, 40); ++i) {
            free_n += s.pockets[i].Empty();
            if (nmt >= 0 && s.pockets[i].id == nmt)
                n += StackCount(*cat, s.pockets[i]);
        }
        l1 = n == 0 ? L("No tickets in your pockets", "Keine Tickets in den Taschen")
                    : std::to_string(n) + " " + cat->ItemName(l, static_cast<uint16_t>(nmt), n != 1);
        l2 = std::to_string(free_n) + (free_n == 1 ? L(" free pocket slot", " freier Taschenplatz")
                                                   : L(" free pocket slots", " freie Taschenplätze"));
        break;
    }
    case 9: { // e-8 villager birthday (friendship hidden, gift never shown)
        name = cat->VillagerName(l, res[bday].label);
        kicker = L("BIRTHDAY", "GEBURTSTAG");
        l0 = L("Has a birthday today", "Hat heute Geburtstag");
        l1 = L("Stop by and say hi", "Schau vorbei und gratulier");
        l2 = date_txt(gd);
        break;
    }
    default:
        break;
    }
    o.T("ev.kicker", kicker);
    o.T("ev.l0", l0);
    o.T("ev.l1", l1);
    o.T("ev.l2", l2);
    o.T("ev.name", name);
    o.T("ev.hero", hero_of(sheet));
    o.T("ev.board", board_of(sheet));
    const int top = high(sheet) ? 122 : 204; // the card and its closing line, centred above the tabs
    o.I("ev.tall", high(sheet));
    o.I("ev.top", top);
    o.I("ev.kk.top", top + (f[0].sub.empty() ? 18 : 0)); // two lines sit in the middle of the box
    // the name plate hugs its text: 32 px each side, 6 % for a wider font on the device
    const int plate_w = std::min(widths.Measure(name) * 848 / 1000 + 64, 900);
    o.T("ev.plate", name.empty() || sheet < 3
                        ? std::string{}
                        : std::string{Key} + "ui/day/plate?cw=900&h=72&c=" + looks[sheet].acc + "&w=" +
                              std::to_string(plate_w));
    o.I("ev.name.x", plate_w / 2); // its middle
    o.T("ev.hint", hint);
    // no filler (owner, Nov 30): facts only where no line says the same
    const int nf = (f[0].value.empty() ? 0 : 1) + (f[1].value.empty() ? 0 : 1);
    o.I("ev.f.one", nf == 1 && (sheet == 3 || sheet == 7));
    o.I("ev.f.two", nf == 2);
    o.I("ev.wish.ok", wish >= 0);
    for (int j = 0; j < 2; ++j) {
        const std::string p = "ev.f" + std::to_string(j) + ".";
        o.T(p + "icon", f[j].icon);
        o.T(p + "label", f[j].label);
        o.T(p + "value", f[j].value);
        o.T(p + "sub", f[j].sub);
    }
}

} // namespace acnh
