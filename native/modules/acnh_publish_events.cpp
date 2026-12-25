// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_bar_time.h"
#include "acnh_fortune.h"
#include "acnh_event_card.h"
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cstdio>
#include <string_view>

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

#include "acnh_bcsv.h"
#include "acnh_calendar.h"
#include "acnh_catalog.h"
#include "acnh_facts.h"
#include "acnh_lang.h"
#include "acnh_visit.h"

namespace acnh {
using namespace pub;

namespace {
constexpr int kk_start_h = 18;

int WeekdayOf(int64_t day) { // WHY: 1970-01-01 was a Thursday
    return static_cast<int>(((day % 7) + 11) % 7);
}
int64_t NthWeekday(int y, int m, int wd, int n) {
    const int64_t first = DaysFromCivil(y, m, 1);
    const int off = (wd - WeekdayOf(first) + 7) % 7;
    return first + off + 7 * (n - 1);
}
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
    return 0;
}
constexpr const char* SeasonRow[] = {"", "XmasEve", "Countdown", "Halloween", "HarvestFestival", "MayDay"};
constexpr const char* TourneyRow[] = {"", "FishingConventionSpring", "InsectConvention1"};
const char* const WdDe[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
const char* const WdLongEn[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                "Thursday", "Friday", "Saturday"};
const char* const WdLongDe[] = {"Sonntag",    "Montag",  "Dienstag", "Mittwoch",
                                "Donnerstag", "Freitag", "Samstag"};
const char* const MonDe[] = {"Jan.", "Feb.", "März", "Apr.", "Mai",  "Juni",
                             "Juli", "Aug.", "Sep.", "Okt.", "Nov.", "Dez."};
std::string ShortDate(int64_t day, bool de) {
    const Ymd c = CivilFromDays(day);
    return de ? std::to_string(c.d) + ". " + MonDe[c.m - 1]
              : std::string{MonthShort[c.m - 1]} + (c.m == 5 ? " " : ". ") + std::to_string(c.d);
}
std::string DateTxt(int64_t day, int64_t gd, int h, int until, bool de) {
    const Ymd c = CivilFromDays(day);
    const int w = WeekdayOf(day);
    const std::string m = de ? std::string{MonDe[c.m - 1]} : std::string{MonthShort[c.m - 1]} + (c.m == 5 ? "" : ".");
    if (day == gd && h < 5) // WHY: the game's day: hours 0-4 belong to the day before
        return de ? std::string{WdDe[w]} + "., " + std::to_string(c.d) + ". " + m + ", bis " + std::to_string(until) + " Uhr"
                  : std::string{WdLongEn[w], 3} + "., " + m + " " + std::to_string(c.d) + ", until " + std::to_string(until) + " AM";
    return de ? std::string{WdLongDe[w]} + ", " + std::to_string(c.d) + ". " + m
              : std::string{WdLongEn[w]} + ", " + m + " " + std::to_string(c.d);
}
std::string ForYou(const std::string& v, bool de) {
    struct F {
        const char *lab, *en, *dt;
    };
    static const F Fs[] = {
        {"hgh", "Buy clothes she has today", "Kauf ihre Kleidung von heute"},
        {"skk", "Buy shoes, bags and hats", "Kauf Schuhe, Taschen und Hüte"},
        {"slo", "Buy shrub starts to plant", "Kauf Setzlinge zum Pflanzen"},
        {"cml", "Buy a mystery rug or wall", "Kauf Wunderteppich oder Tapete"},
        {"cmlB", "Buy a mystery rug or wall", "Kauf Wunderteppich oder Tapete"},
        {"hgc", "Dress to her theme for a gift", "Zieh ihr Thema an, für ein Geschenk"},
        {"bey", "Sell him fish for 1.5 times the price", "Fische bringen 1,5-mal so viel"},
        {"chy", "Sell him bugs for 1.5 times the price", "Insekten bringen 1,5-mal so viel"},
        {"boc", "Buy turnips to sell this week", "Kauf Rüben für diese Woche"},
        {"gul", "Dig up his 5 lost parts", "Grab seine 5 Teile aus"},
        {"gulB", "Dig up his 5 lost parts", "Grab seine 5 Teile aus"},
        {"gstA", "Catch his 5 pieces for a gift", "Fang seine 5 Teile, für ein Geschenk"},
        {"gstB", "Catch his 5 pieces for a gift", "Fang seine 5 Teile, für ein Geschenk"},
    };
    for (const auto& f : Fs)
        if (v == f.lab)
            return de ? f.dt : f.en;
    return {};
}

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
     "Walking around the island", "Läuft über die Insel"},
    {"cmlB", "Rugs, walls and floors", "Teppiche, Tapeten, Böden",
     "Walking around the island", "Läuft über die Insel"},
    {"hgc", "Fashion challenges", "Mode-Aufgaben", "Walking around the plaza",
     "Läuft beim Platz herum"},
    {"bey", "Buys fish for more", "Kauft Fische teurer", "Walking around the island",
     "Läuft über die Insel"},
    {"chy", "Buys bugs for more", "Kauft Insekten teurer", "Walking around the island",
     "Läuft über die Insel"},
    {"boc", "Selling turnips", "Verkauft Rüben", "Walking around the island",
     "Läuft über die Insel"},
    {"gul", "Washed ashore", "Am Strand angespült",
     "Wake him, then dig up his phone parts", "Weck ihn, grab seine Teile aus"},
    {"gulB", "Washed ashore", "Am Strand angespült",
     "Wake him, then dig up his parts", "Weck ihn, dann grab seine Teile aus"},
    {"gstA", "Lost his spirit pieces", "Sucht Geisterteile",
     "Out at night: catch 5 pieces", "Nachts unterwegs: fang 5 Teile"},
    {"gstB", "Lost his spirit pieces", "Sucht Geisterteile",
     "Out at night: catch 5 pieces", "Nachts unterwegs: fang 5 Teile"},
};
#if EDEN_ACNH_DIAGNOSTICS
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
}

const std::array<int8_t, Publisher::SeasonDays>& Publisher::SeasonsFrom(int64_t day, int hemi) {
    const Bcsv* t = services.catalog ? services.catalog->Table("CalendarEventParam") : nullptr;
    const std::tuple<const void*, int64_t, int> now{t, day, hemi};
    if (now != season_of) {
        season_of = now;
        for (int k = 0; k < SeasonDays; ++k) {
            const int v = SeasonOn(day + k);
            season_run[static_cast<size_t>(k)] = static_cast<int8_t>(v ? v : EventDay(SeasonRow[5], day + k, hemi) ? 5 : 0);
        }
    }
    return season_run;
}

void Publisher::BuildEvents(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    const bool de = lang == static_cast<int>(Lang::EUde);
    const auto L = [de](const char* en, const char* dt) { return std::string{de ? dt : en}; };
    const uint64_t now_ms = live::NowMs();
    const int64_t gd = s.clock_ok ? GameDay(s) : 0;
    const int gw = s.clock_ok ? WeekdayOf(gd) : -1;

    const Bcsv* race = cat ? cat->Table("NmlNpcRaceParam") : nullptr;
    struct Res {
        std::string label;
        int bm = 0, bd = 0;
    };
    std::vector<Res> res;
    std::vector<std::string> born;
    const Ymd gdate = CivilFromDays(gd);
    for (const auto& r : s.residents) {
        if (!r.present || !race || r.species >= race->Rows())
            continue;
        char label[24];
        std::snprintf(label, sizeof label, "%s%02d",
                      race->Str(r.species, Bcsv::Key("Label", "string8")).c_str(), r.variant);
        const auto* v = cat->FindVillager(label);
        if (!v)
            continue;
        Res e{label, v->birth_month, v->birth_day};
        if (s.clock_ok && e.bm == gdate.m && e.bd == gdate.d)
            born.push_back(e.label);
        res.push_back(std::move(e));
    }
    // WHY: the host is in the plaza 5 AM-8 PM (the event table's NpcBegin and NpcEnd), the rounds are inside those hours
    int tourney = s.clock_ok && s.hemi >= 0 && s.h >= 5 && s.h < 20 ? TourneyOn(gd, s.hemi) : 0;
    int tour_end = 18;
    const facts::Part rounds = EventPart(TourneyRow[tourney], s.h, &tour_end);
    int tour_state = !tourney ? 0 : rounds == facts::Part::Before ? 3 : rounds == facts::Part::On ? 1 : 2;
    const bool ows = xs.visitors_ok &&
                     std::find(xs.visitors.begin(), xs.visitors.end(), "ows") != xs.visitors.end();
    const bool celeste_soon = ows && s.clock_ok && evcard::CelesteSoon(s.h);
    bool celeste = ows && s.clock_ok && evcard::CelesteListed(s.h);
    const int kk = xs.online ? 0 : KkDay(s, xs);
    int kk_state = 0;
    if (s.clock_ok && kk > 0 && s.h >= 5)
        kk_state = s.h >= kk_start_h ? 3 : gw == 0 ? 4 : 2;
    else if (s.clock_ok && kk == 0 && gw >= 1 && gw <= 5)
        kk_state = 1;
    int season = 0, season_in = -1, season_end = 5, season_more = 0;
    if (s.clock_ok) {
        const auto& days = SeasonsFrom(gd, s.hemi);
        for (int k = 0; k <= 14 && !season; ++k)
            if ((season = days[static_cast<size_t>(k)]) != 0) {
                season_in = k;
                if (EventPart(SeasonRow[season], s.h, &season_end) == facts::Part::Over && k == 0)
                    season = 0, season_in = -1;
            }
        while (season && season_in + season_more + 1 < SeasonDays && days[static_cast<size_t>(season_in + season_more + 1)] == season)
            ++season_more;
    }
    const bool season_last = s.h < 5 && season_in == 0 && season && !season_more;
    UpdateMuseum(s);
    const bool away = (place_kind >= 2 && place_kind <= 7);
    bool museum = !mus_give.empty() && !away;
    const auto in_hours = [&](const std::string& v) {
        return s.clock_ok ? visit::Here(v, gw, s.h) : v.rfind("boc", 0) != 0;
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
        vis.clear();
    std::vector<std::string> vis_all;
    if (!vis.empty())
        vis_all.push_back(vis);
    if (xs.visitors_ok)
        for (const auto& v : xs.visitors)
            if (v != "ows" && v != "fox" && !(kk > 0 && v == "spn") && in_hours(v) &&
                std::find(vis_all.begin(), vis_all.end(), v) == vis_all.end())
                vis_all.push_back(v);
    vis_today = vis_all;
    const std::string kat = NpcLabel("Katrina");
    bool katrina = fortune::Here(kat, vis, talk.phase == TalkSession::Phase::Talk ? talk.who : std::string{});
    const bool kat_by_talk = katrina && vis != kat;
    bool airport = !xs.online && live::SceneStructure(s.stage_name) == 22;

    int force = 0;
#if EDEN_ACNH_DIAGNOSTICS
    if (const SheetFake f = ReadSheetFake(); f.sheet) {
        const auto on = [&f](int sh) { return f.sheet == 1 || f.sheet == sh; };
        if (f.sheet == 3)
            tourney = std::clamp(f.variant, 1, 2), tour_state = std::clamp(f.state, 1, 3);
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
        if (on(9) && born.empty() && !res.empty())
            born.push_back(res[static_cast<size_t>(std::clamp(f.variant, 0, static_cast<int>(res.size()) - 1))].label);
        if (on(2) && vis.empty())
            vis = "spn";
        if (f.sheet == 10)
            katrina = true;
        force = f.sheet == 1 ? 0 : f.sheet;
    }
#endif

    std::vector<int> live;
    if (!born.empty())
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
    std::vector<std::string> live_vis(live.size());
    for (const auto& v : vis_all)
        if (v != kat) {
            live.push_back(2);
            live_vis.push_back(v);
        }
    int wx_now = -1, wx_to = -1, wx_h = -1, wx_turn = -1, wx_turn_to = -1;
    facts::Held wx_held = facts::Held::Day;
    if (cat && s.clock_ok && s.weather_today >= 0) {
        const facts::Sky sky = facts::Read(WeatherDay(), s.h);
        wx_now = sky.now, wx_to = sky.next_type, wx_h = sky.next, wx_turn = sky.turn, wx_turn_to = sky.turn_type;
        wx_held = facts::HeldFor(WeatherDay(), s.h);
        if (wx_h >= 0 || facts::Wet(wx_now)) {
            live.push_back(11);
            live_vis.emplace_back();
        }
    }
    const int now_m = s.clock_ok ? s.h * 60 + s.mi + (s.h < 5 ? 1440 : 0) : 0;
    const int wx_m = wx_h >= 0 ? wx_h * 60 + (wx_h < 5 ? 1440 : 0) : 1440 + 5 * 60;
    const auto ends_v = [&](int sh, const std::string& who) -> int {
        switch (sh) {
        case 2: {
            const int until = visit::Of(who).until;
            return until < 0 ? 1 << 28 : until * 60 + (until <= 5 ? 1440 : 0);
        }
        case 11: return wx_m;
        case 3: return tour_state == 2 ? 20 * 60 : tour_end * 60;
        case 4: return 1440 + 4 * 60;
        case 5: return 1440;
        case 6: return (std::max(season_in, 0) + season_more + 1) * 1440 + season_end * 60;
        case 9: case 10: return 1440 + 5 * 60;
        default: return 1 << 28;
        }
    };
    const auto rank_v = [&](int sh, const std::string& who) {
        static constexpr int plan[] = {9, 9, 1, 4, 5, 0, 6, 8, 7, 3, 2, 9};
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
    if (!place_bar_lab.empty()) {
        if (place_kind == 1)
            live.clear(), live_vis.clear();
        for (size_t i = live.size(); i-- > 0;)
            if (live[i] == 2 && !place_bar_who.empty() && live_vis[i] == place_bar_who)
                live.erase(live.begin() + static_cast<std::ptrdiff_t>(i)),
                    live_vis.erase(live_vis.begin() + static_cast<std::ptrdiff_t>(i));
        live.insert(live.begin(), 12);
        live_vis.insert(live_vis.begin(), std::string{});
        if (place_kind == 6 && live.size() > 2)
            live.resize(2), live_vis.resize(2);
    }
    const auto ends = [&](size_t i) { return ends_v(live[i], live_vis[i]); };
    const auto who_of_v = [&](int sh, const std::string& who) -> std::string {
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
        case 9: return born[0];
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
    ev.born = born;
    ev.vis = vis, ev.kat = kat, ev.tourney = tourney, ev.tour_state = tour_state, ev.kk_state = kk_state;
    ev.season = season, ev.season_in = season_in, ev.season_more = season_more, ev.gd = gd;
    ev.season_end = season_last ? season_end : -1, ev.tour_end = tour_end;
    if (season)
        ev.host = who_of(6);
    ev.wish = s.wish;
    ev.kk_on = gd + (kk_state == 4 ? (7 - gw) % 7 : kk_state == 2 && s.h < 5 ? 1 : 0);
    if (force && !talk.Shown())
        for (size_t i = 0; i < live.size(); ++i)
            if (live[i] == force && !ev_live_who[i].empty())
                talk.Tap(ev_live_who[i], now_ms);

    uint64_t key = Mix(0xe7e7, static_cast<uint64_t>(lang + 1));
    key = Mix(key, cat != nullptr);
    for (const int v : live)
        key = Mix(key, static_cast<uint64_t>(v));
    key = MixStr(key, vis);
    for (const auto& v : live_vis)
        key = MixStr(key, v);
    key = Mix(key, (static_cast<uint64_t>(wx_now + 2) << 16) | (static_cast<uint64_t>(wx_to + 2) << 8) |
                       static_cast<uint64_t>(wx_h + 2));
    key = Mix(key, WeatherKey());
    key = Mix(key, static_cast<uint64_t>(kk_state));
    key = Mix(key, static_cast<uint64_t>(s.clock_ok));
    key = MixStr(key, kat);
    key = Mix(key, (static_cast<uint64_t>(tourney) << 8) | static_cast<uint64_t>(season));
    key = Mix(key, static_cast<uint64_t>(season_in + 1));
    key = Mix(key, (static_cast<uint64_t>(s.kabu_sun) << 20) | static_cast<uint64_t>(now_m));
    for (const auto& r : res)
        key = MixStr(key, r.label);
    for (const std::string& who : ev.born)
        key = MixStr(key, who);
    key = MixStr(MixStr(key, place_bar_lab), place_bar_ic);
    key = Mix(key, mus_give.size());
    const int64_t now_full = static_cast<int64_t>(live::NowMs());
    key = Mix(key, ev_new.Key(now_full));
    if (o_events.key == key)
        return;
    const Out was = o_events;
    o_events.Clear();
    o_events.key = key;
    Out& o = o_events;
    {
        std::vector<std::string> keys;
        for (size_t i = 0; i < live.size(); ++i)
            keys.push_back(ev_new::Key(live[i], live_vis[i], kat_by_talk));
        ev_new::Reads rd;
        rd.clock = s.clock_ok;
        rd.plaza = s.visitor_ok;
        rd.extra = xs.visitors_ok;
        rd.kk = xs.kk_ok;
        rd.online = xs.online;
        rd.away = away;
        rd.place = !place_bar_lab.empty();
        rd.residents = s.residents_ok;
        const bool real = whole_read && ev_new::Complete(rd);
        const int64_t at = ev_new.Step(keys, real, now_full);
        ev_bar_new.Step(keys, gd);
        o.I("ev.new.ms", at == ev_new::None ? at
                                            : chk_pop::Stamp(static_cast<uint64_t>(at), static_cast<uint64_t>(now_full),
                                                             motion::BreatheMs, ev_new::None));
    }
    ev_live_n = static_cast<int>(live.size());
    o.I("ev.live.n", static_cast<int64_t>(live.size()));
    {
        const size_t n = std::min<size_t>(live.size(), 3);
        int64_t mr = 0;
        for (size_t i = 0; i < n; ++i)
            if (live[i] == 7)
                mr = static_cast<int64_t>(n * 10 + i + 1);
        o.I("v5.musrow", mr);
    }
    if (!live.empty())
        ev_live_n_held = static_cast<int>(live.size());
    o.I("ev.live.n_held", ev_live_n_held);
    for (size_t i = 0; i < live.size(); ++i)
        o.I("ev.live." + std::to_string(i), live[i]);
    if (!live.empty() && live[0] == 12) {
        const std::string pl = place_kind == 1 ? L("Waiting for the game", "Warte auf das Spiel") : place_bar_lab;
        o.T("ev.live.0.label", pl);
        o.I("ev.live.0.label.w", widths.Measure(pl));
        o.T("ev.live.0.icon", place_bar_ic);
        o.T("ev.live.0.left", "");
        o.I("ev.live.0.left.w", 0);
        o.T("ev.live.0.timer", "");
        o.I("ev.live.0.urg", 0);
        o.I("ev.live.0.go", place_bar_who.empty() ? 0 : 1);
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
    static const char* const season_en[] = {"", "Toy Day", "Countdown", "Halloween", "Turkey Day",
                                            "May Day"};
    static const char* const season_de[] = {"", "Heiligabend", "Silvester", "Halloween",
                                            "Erntedankfest", "Maifeiertag"};
    const auto where = [&](const std::string& v) -> std::string {
        const std::string b = v.substr(0, 3);
        switch (visit::Of(v).where) {
        case visit::Where::Plaza: return L(": in the plaza", ": auf dem Platz");
        case visit::Where::Island: return L(": around the island", ": auf der Insel");
        case visit::Where::Beach: return L(": on the beach", ": am Strand");
        case visit::Where::Night:
            return s.clock_ok && (s.h >= 20 || s.h < 5) ? L(": out tonight", ": heute Nacht da")
                                                        : L(": from 8 PM", ": ab 20 Uhr");
        default: break;
        }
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
        bool no_left = false;
        switch (live[i]) {
        case 2: {
            const std::string& v = live_vis[i];
            lab = npc(v);
            ic = face(v, 48);
            if (v == "boc")
                lab += s.kabu_sun ? ": " + std::to_string(s.kabu_sun) + L(" a turnip", " pro Rü" "be")
                                  : L(": leaves at noon", ": bis 12 Uhr");
            else
                lab += where(v);
            if (v.rfind("gul", 0) == 0)
                right = L("until 5 AM", "bis 5 Uhr"), no_left = true;
            break;
        }
        case 3:
            lab = tourney == 1 ? L("Fishing Tourney", "Angelturnier") : L("Bug-Off", "Insektenturnier");
            if (tour_state == 3)
                lab += L(": from 9 AM", ": ab 9 Uhr"), no_left = true;
            else if (tour_state == 2)
                lab += L(": prizes until 8 PM", ": Preise bis 20 Uhr"), no_left = true;
            else
                lab += L(": in the plaza", ": auf dem Platz");
            ic = std::string{Key} + "icon/item/" + (tourney == 1 ? "2377" : "2376") + "?s=48";
            break;
        case 4:
            ic = face("ows", 48);
            if (celeste_soon) {
                lab = npc("ows") + L(": visiting tonight", ": heute Nacht zu Besuch");
                no_left = true;
                break;
            }
            lab = npc("ows") + L(": out tonight", ": heute Nacht da");
            no_left = true;
            break;
        case 5: {
            lab = npc("tkkA") + L(": in the plaza", ": auf dem Platz");
            ic = face("tkkA", 48);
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
            if (season_last)
                lab += L(": until ", ": bis ") + clock_text(season_end), no_left = true;
            else if (season_in == 0 && season_more) {
                lab += L(": until ", ": bis ") + ShortDate(gd + season_more, de);
            } else if (season_in == 0)
                lab += L(": today", ": heute");
            else if (season_in == 1)
                lab += L(": tomorrow", ": morgen");
            else if (season_in > 1)
                lab += de ? ": in " + std::to_string(season_in) + " Tagen" : ": in " + std::to_string(season_in) + " days";
            ic = season == 5 ? std::string{Key} + "icon/menu/PlaneTicket?s=48"
                             : face(season == 1 ? "rei" : season == 2 ? "rco" : season == 3 ? "pkn" : "tuk", 48);
            break;
        case 7: {
            const size_t n = mus_give.size();
            const std::string k = std::to_string(n);
            if (lang == static_cast<int>(Lang::JPja))
                lab = n ? "博物館: 寄贈できるもの" + k + "点" : "博物館";
            else if (lang == static_cast<int>(Lang::USfr) || lang == static_cast<int>(Lang::EUfr))
                lab = n ? "Musée : " + k + (n == 1 ? " objet à donner" : " objets à donner") : "Musée";
            else {
                lab = L("Museum", "Museum");
                if (n)
                    lab += de ? ": " + k + " zum Spenden" : ": " + k + (n == 1 ? " thing" : " things") + " to donate";
            }
            ic = face("owl", 48);
            break;
        }
        case 10:
            lab = (kat.empty() ? std::string{"Katrina"} : npc(kat)) + L(": in the plaza", ": auf dem Platz");
            ic = kat.empty() ? std::string{} : face(kat, 48);
            break;
        case 8: lab = L("Airport", "Flughafen"); ic = face("dod", 48); break;
        case 12:
            lab = place_kind == 1 ? L("Waiting for the game", "Warte auf das Spiel") : place_bar_lab;
            ic = place_bar_ic, no_left = true;
            break;
        case 9: {
            std::vector<std::string> names;
            for (const std::string& who : born)
                names.push_back(cat->VillagerName(l, who));
            const std::string today = born.size() > 1 ? L(": birthday today", ": heute Geburtstag") : L(": birthday today", ": hat heute Geburtstag");
            std::string pair = NameList(names, de);
            if (DrawnW(widths, pair + today, 26) > NameFits(LiveLabelW))
                pair = NameList(names, de, " & ");
            lab = pair + today;
            if (DrawnW(widths, lab, 26) > NameFits(LiveLabelW))
                lab = NameList(names, de) + L(": birthday", ": Geburtstag");
            ic = FacePic(born[0], 48, born.size() > 1 ? born[1] : std::string{});
            break;
        }
        case 11: {
            const bool now_wet = facts::Wet(wx_now);
            const int t = now_wet ? wx_now : wx_to;
            if (now_wet && wx_turn >= 0)
                lab = facts::Heavier(wx_turn_to, t) ? wx_word(t) + L(", heavy from ", ", stark ab ") + clock_text(wx_turn)
                                                     : wx_word(t) + (de ? ", ab " + clock_text(wx_turn) + " leichter" : " till " + clock_text(wx_turn) + ", then lighter");
            else
                lab = wx_word(t) + (wx_h < 0 ? cal::Lasts(de ? cal::Tongue::De : cal::Tongue::En, wx_held, true)
                                         : (now_wet ? L(" till ", " bis ") : L(" from ", " ab ")) + clock_text(wx_h));
            ic = std::string{Key} + "ui/today/wx/" + std::to_string(t) + "?s=48&sky=1" +
                 (facts::Dark(s.h) ? "&n=1" : "");
            no_left = true;
            break;
        }
        default: break;
        }
        const std::string p = "ev.live." + std::to_string(i) + ".";
        const int left = ends(i) - now_m;
        const bool timed = bar_time::Timed(s.clock_ok, no_left, left);
        if (timed)
            right = de ? "noch " + hm_text(left) : hm_text(left) + " left";
        {
            const size_t colon = lab.find(": ");
            if (DrawnW(widths, lab, 26) > NameFits(LiveLabelW) && colon != std::string::npos)
                lab.resize(colon);
        }
        o.T(p + "label", lab);
        o.I(p + "label.w", widths.Measure(lab));
        o.T(p + "icon", ic);
        o.I(p + "go", i < ev_live_who.size() && !ev_live_who[i].empty() ? 1 : 0);
        o.T(p + "left", right);
        o.I(p + "left.w", widths.Measure(right));
        o.T(p + "timer", timed ? std::string{Key} + "ui/icon/timer?s=28" : std::string{});
        o.I(p + "urg", bar_time::Urgent(s.clock_ok, no_left, left) ? 1 : 0);
    }
    for (size_t i = live.size(); i < 3; ++i)
        o.KeepRow(was, "ev.live." + std::to_string(i) + ".");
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
    if (s.stage_name == "Title") {
        mus_known = false;
        mus_key = 0;
        mus_give.clear();
        for (Wing& w : wings)
            w.got = 0;
        return;
    }
    if (!s.donated_ok || !s.pockets_ok)
        return;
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
    const auto date = [&lines](int64_t day, std::string t, std::string sub) {
        const Ymd c = CivilFromDays(day);
        lines.push_back({0, std::move(t), false, 1, std::move(sub), c.m, c.d});
    };
    const auto progress = [&lines](int icon, std::string t, int got, int all) {
        lines.push_back({icon, std::move(t), false, 2, {}, got, all});
    };
    const auto clock = [&lines](int hour, std::string t, std::string sub = {}) {
        lines.push_back({3, std::move(t), false, 3, std::move(sub), hour, 0});
    };
    Catalog* cat = services.catalog;
    if (who.empty())
        return false;
    if (std::find(ev.born.begin(), ev.born.end(), who) != ev.born.end()) {
        kick = L("Birthday today", "Hat heute Geburtstag");
        add(5, L("Party at home", "Feier zu Hause"));
        return true;
    }
    if (ev.tourney && who == (ev.tourney == 1 ? "bey" : "chy")) {
        kick = ev.tourney == 1 ? L("Fishing Tourney", "Angelturnier") : L("Bug-Off", "Insektenturnier");
        if (ev.tour_state == 3) {
            clock(9, L("Starts today", "Beginnt heute"));
            add(4, L("In the plaza", "Auf dem Platz"));
            add(11, L("Trophies 100 · 200 · 300", "Pokale 100 · 200 · 300"));
        } else if (ev.tour_state == 2) {
            add(7, L("The tourney is over", "Das Turnier ist vorbei"));
            add(21, L("Trade your points for prizes", "Tausch Punkte gegen Preise"));
            clock(20, L("In the plaza", "Auf dem Platz"), L("until 8 PM", "bis 20 Uhr"));
        } else {
            clock(ev.tour_end, L("Ends today", "Endet heute"));
            if (ev.tourney == 1)
                add(28, L("1 a fish, +2 for 3 or more", "1 je Fisch, +2 ab 3 Fischen"));
            add(11, L("Trophies 100 · 200 · 300", "Pokale 100 · 200 · 300"));
        }
        return true;
    }
    if (who == "ows") {
        kick = L("Tonight", "Heute Nacht");
        const bool soon = evcard::CelesteSoon(s.h);
        add(4, soon ? L("Comes to the island", "Kommt auf die Insel") : L("Walking around the island", "Läuft über die Insel"));
        // WHY: the flag's own remark in the game's table: a recipe or a material from her today
        if (const int gift = PlayerFlag(s, "OwsPresentTodayRecipe"); gift >= 0)
            add(21, gift > 0 ? L("You have her gift", "Du hast ihr Geschenk")
                    : soon   ? L("Brings you a gift", "Bringt dir ein Geschenk")
                             : L("Has a gift for you", "Hat ein Geschenk für dich"));
        if (ev.wish >= 0)
            progress(27, L("Wishes tonight", "Wünsche heute"), ev.wish, 20);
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
        const int64_t left = std::max<int64_t>(
            (ev.kk_on - ev.gd) * 1440 + ((on ? 24 : kk_start_h) - s.h - (s.h < 5 ? 24 : 0)) * 60 - s.mi, 1);
        clock(on ? 0 : kk_start_h, on ? L("Ends at midnight", "Endet um Mitternacht") : L("Starts", "Beginnt"),
              std::string{"in "} +
                  std::to_string(left >= 2880 ? left / 1440 : left >= 60 ? left / 60 : left) +
                  (left >= 2880 ? L(" days", " Tagen") : left >= 60 ? L(" h", " Std.") : " min"));
        add(4, L("In the plaza", "Auf dem Platz"));
        return true;
    }
    if (who == "dod" || who == "doc") {
        kick = L("Airport", "Flughafen");
        static int nmt = -1;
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
        static const char* const what_en[] = {"", "Hand out the gifts", "Countdown at midnight",
                                              "From 5 PM to midnight", "Cooking in the plaza", "Maze trip from the airport"};
        static const char* const what_de[] = {"", "Geschenke verteilen", "Countdown um Mitternacht",
                                              "Von 17 Uhr bis Mitternacht", "Kochen auf dem Platz",
                                              "Labyrinth-Ausflug vom Flughafen"};
        kick = L(name_en[ev.season], name_de[ev.season]);
        static const int what_icon[] = {0, 11, 3, 3, 4, 22};
        const bool diys = ev.season == 1 && ev.season_in == 0 && ev3_live && ev3_total > 0;
        if (ev.season_in > 0) {
            const int w = WeekdayOf(ev.gd + ev.season_in);
            date(ev.gd + ev.season_in,
                 ev.season_in == 1 ? L("Tomorrow", "Morgen")
                                   : (de ? "In " + std::to_string(ev.season_in) + " Tagen"
                                         : "In " + std::to_string(ev.season_in) + " days"),
                 de ? WdLongDe[w] : WdLongEn[w]);
        }
        if (ev.season_in == 0 && ev.season_more > 0)
            add(3, L("Until ", "Bis ") + ShortDate(ev.gd + ev.season_more, de));
        if (ev.season_end >= 0)
            add(3, DateTxt(ev.gd, ev.gd, s.h, ev.season_end, de));
        if (ev.season_end >= 0 && ev.season == 2)
            add(11, L("Happy New Year!", "Frohes neues Jahr!"));
        else
            add(what_icon[ev.season], L(what_en[ev.season], what_de[ev.season]));
        if (diys) {
            progress(20, L("Festive DIYs", "Festliche DIYs"), ev3_learned, ev3_total);
            if (ev3_craft > 0)
                add(11, std::to_string(ev3_craft) + L(" can be crafted now", " davon jetzt herstellbar"));
        }
        return true;
    }
    // WHY: Pascal: TalkSNpc seo, the save's SeoExchangeItemToday (Player flag 1074) or scallops (FtrDiveFishHotate), mermaid DIYs = recipes whose label holds "Mermaid"; Lottie and Wendell are VIP hotel guests (stages IdrHotelVipRoom0-7, String "VIP room" 2004); Lottie elsewhere is Paradise Planning ("FHA") with the five OtgTipsComplete*Build Player flags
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
        if (s.recipes_ok && cat) {
            int all = 0, got = 0;
            for (const auto& r : cat->Recipes())
                if (const auto* it = cat->FindItem(r.item); it && it->label.find("Mermaid") != std::string::npos) {
                    ++all;
                    got += r.uid < 2048 && (s.recipe_collect[r.uid >> 3] >> (r.uid & 7)) & 1;
                }
            if (all)
                progress(20, L("Mermaid DIYs", "Nixen-DIYs"), got, all);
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
            progress(2, L("Facilities built", "Einrichtungen gebaut"), n, 5);
        return true;
    }
    if (evcard::VisitorRows(who == ev.vis, std::find(vis_today.begin(), vis_today.end(), who) != vis_today.end(),
                            talk.phase == TalkSession::Phase::Tap)) {
        const Vis* v = nullptr;
        for (const auto& e : Visits)
            if (who == e.lab)
                v = &e;
        kick = v ? L(v->what_en, v->what_de) : L("Visiting today", "Heute zu Besuch");
        std::string mine = ForYou(who, de);
        if (who == "boc" && s.kabu_sun > 0) {
            kick = Num(s.kabu_sun) + L(" Bells a turnip", " Sternis pro Rübe");
            if (const int64_t cash = Cash(s); cash >= 0) {
                const int64_t buy = cash / (int64_t(s.kabu_sun) * 10) * 10;
                mine = L("Enough Bells for ", "Dein Geld reicht für ") + Num(buy) + L(" turnips", " Rüben");
            }
        }
        add(4, v ? L(v->where_en, v->where_de) : L("Look on the beach and in the plaza", "Schau am Strand und auf dem Platz"));
        if (who.rfind("gul", 0) == 0) {
            const int need_r = xs.place[live::ExtraSnapshot::JohnnyNeed];
            const int need = need_r > 0 && need_r <= 9 ? need_r : 5, got = PlayerFlag(s, "JohnnyPartsCount");
            if (got >= need)
                mine = L("You have every part: give them to him", "Du hast alle Teile: gib sie ihm");
            else if (got >= 0) {
                static int part = -1;
                if (part < 0 && cat)
                    for (const auto& it : cat->Items())
                        if (it.label == "JohnnyQuest1") {
                            part = it.id;
                            break;
                        }
                progress(part > 0 ? -part : 18, L("Parts found", "Teile gefunden"), got, need);
                mine.clear();
            }
        }
        constexpr int Turnip = 2632;
        add(who.rfind("gul", 0) == 0 ? 11 : who == "boc" ? -Turnip : 21, mine);
        if (const visit::Stay stay = visit::Of(who); stay.where == visit::Where::Night && stay.from >= 0 && s.h >= 5 && s.h < stay.from)
            clock(stay.from, L("Comes tonight", "Kommt heute Abend"));
        else if (stay.until > 5)
            clock(stay.until, stay.until == 12 ? L("Leaves today", "Geht heute") : L("Leaves tonight", "Geht heute Abend"));
        else if (stay.until >= 0)
            clock(stay.until, s.h < 5 ? L("Leaves today", "Geht heute") : L("Leaves tomorrow", "Geht morgen"));
        return true;
    }
    return false;
}

}
