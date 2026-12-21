// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: the reminders live in flags cal.r0..15: the page's enforce list hands them over once after a start (cal_load_<n>) and writes a changed one back (cal.r.<n>)

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <string_view>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_close_mark.h"
#include "acnh_slide.h"
#include "acnh_lang.h"

namespace acnh {

using namespace pub;

bool Publisher::CalAction(std::string_view action, int64_t a) {
    if (cal_today == 0 && action.substr(0, 9) != "cal_load_")
        return false;
    const bool was = cal_view.open;
    const bool ok = cal_view.Do(action, a, cal_today, static_cast<int64_t>(live::NowMs()));
    if (cal_view.open && !was)
        cal_chooser = a == 1;
    if (cal_view.open != was) {
        ++ui_nav;
        ui_back = cal_chooser ? ui_nav : 0;
    }
    if (was && !cal_view.open)
        cal_close_ms = live::NowMs();
    return ok;
}

void Publisher::CalStatus(Out& o) {
    const bool leaving = close_mark::Leaving(cal_view.closed, live::NowMs(), cal_close_ms);
    o.I("ui.cal", cal_view.open ? 1 : leaving ? 2 : 0);
    o.I("ui.calp", cal_chooser);
    o.I("cal.loaded", cal_view.Loaded() ? 1 : 0);
    o.I("cal.wait", cal_view.Loaded() ? 0 : 1);
    for (int i = 0; i < cal::Slots; ++i)
        o.I("cal.r." + std::to_string(i), cal_view.slot[static_cast<size_t>(i)]);
    const int64_t now = static_cast<int64_t>(live::NowMs());
    if (cal_view.month_ms && !cal_view.slide_ms && cal_swap_ms >= cal_view.month_ms &&
        slide::Go(static_cast<uint64_t>(now - cal_swap_ms), pics_busy, pics_act, cal_act0, static_cast<uint64_t>(now)))
        cal_view.slide_ms = now;
    const bool held = cal_view.month_ms && !cal_view.slide_ms;
    o.I("cal.in", held ? 0 : 1);
    const cal::Motion m = cal::MotionOf(cal_view, now);
    o.I("cal.slide", m.slide);
    o.I("cal.pop", m.pop);
    o.I("cal.plate", m.plate);
    o.I("cal.press", m.press);
    o.I("cal.pick", m.pick);
    const bool landing = cal_view.open && cal_view.slide_ms && now - cal_view.slide_ms < motion::MapLandMs;
    const cal::Legend k = cal_legend.Step(cal_view.k_gone, cal_view.k_n, now,
                                          cal_view.open && held ? 0 : landing ? cal_view.slide_ms : -1);
    o.I("cal.k.ey", k.ey);
    o.I("cal.k.gd", k.gd);
    o.I("cal.k.en", k.en);
}

void Publisher::BuildCalendar(const live::LiveSnapshot& s) {
    if (!s.clock_ok || !services.catalog)
        return;
    const int64_t today = GameDay(s);
    cal_today = today;
    const cal::Date tg = cal::DateOf(today);
    const int today_ym = tg.y * 12 + tg.m - 1;
    if ((cal_view.ym == 0 || today_ym != cal_today_ym) && cal_view.ym != today_ym) {
        cal_view.ym = today_ym;
        cal_view.sel = tg.d;
        ++cal_view.change;
    }
    cal_today_ym = today_ym;

    uint64_t key = Mix(cal_view.change, static_cast<uint64_t>(today));
    for (const int v : {int(s.h), int(s.mi), int(s.d), int(lang), int(s.hemi), int(s.weather_today), int(s.birth_m), int(s.birth_d)})
        key = Mix(key, static_cast<uint64_t>(v));
    key = MixStr(key, Utf16ToUtf8(s.player_name));
    for (const auto& r : s.residents)
        key = Mix(key, r.present ? static_cast<uint64_t>(r.species) * 256 + r.variant + 1 : 0);
    key = Mix(key, xs.kk_ok && !xs.online);
    key = MixBytes(key, xs.kk_land.data(), xs.kk_land.size() * 2);
    key = MixBytes(key, xs.kk_temp.data(), xs.kk_temp.size() * 2);
    if (key == o_cal.key)
        return;
    const int64_t now = static_cast<int64_t>(live::NowMs());
    if (cal_view.month_ms && now - cal_view.month_ms < motion::SectionMs)
        return;
    if (cal_view.month_ms && cal_swap_ms < cal_view.month_ms)
        cal_swap_ms = now, cal_act0 = pics_act;
    o_cal.Clear();
    o_cal.key = key;

    auto* cat = services.catalog;
    cal::Input in;
    in.y = cal_view.ym / 12;
    in.m = cal_view.ym % 12 + 1;
    in.hemi = s.hemi;
    in.events = cat->Table("CalendarEventParam");
    in.season = cat->Table("SeasonCalendar");
    in.reminders = cal_view.slot;
    if (s.personal_ok && s.birth_m >= 1 && s.birth_m <= 12 && s.birth_d >= 1 && s.birth_d <= 31)
        in.birthdays.push_back({s.birth_m, s.birth_d, {}});
    if (const Bcsv* race = cat->Table("NmlNpcRaceParam"))
        for (const auto& r : s.residents) {
            if (!r.present || r.species >= race->Rows())
                continue;
            char label[24];
            std::snprintf(label, sizeof label, "%s%02d",
                          std::string{race->Str(r.species, Bcsv::Key("Label", "string8"))}.c_str(),
                          static_cast<int>(r.variant));
            if (const auto* v = cat->FindVillager(label); v && v->birth_month >= 1 && v->birth_month <= 12)
                in.birthdays.push_back({v->birth_month, v->birth_day, label});
        }

    // WHY: K.K. plays only once his first concert is over (KkDay has the rules)
    if (const Bcsv* t = in.events; t && xs.kk_ok && !xs.online) {
        const auto land = [this](int uid) {
            return uid >= 0 && uid < static_cast<int>(xs.kk_land.size()) ? int{xs.kk_land[uid]} : -1;
        };
        const int first = FlagUid("EventFlagsLandParam", "TkkFirstLive");
        const int stop = FlagUid("EventFlagsLandTempParam", "CalendarEventStop");
        if (first >= 0 && stop >= 0 && stop < static_cast<int>(xs.kk_temp.size())) {
            const bool running = xs.kk_temp[stop] == 0;
            in.gate = [t, land, running](size_t r) {
                const int f = t->S(r, 0xa75689ff); // WHY: FlagLand1
                return running && (f < 0 || land(f) != 0);
            };
            for (size_t r = 0; r < t->Rows(); ++r)
                if (t->Str(r, Bcsv::Key("LabelLong", "string64")) == "NormalLive")
                    in.kk = land(first) > 0 && in.gate(r);
        }
    }

    cal::Weather wx;
    wx.now = WeatherNow(s);
    wx.hour = s.h;
    wx.night = s.h < 6 || s.h >= 19;
    // WHY: after dark the game's sunny and clear read alike ("Clear")
    const auto same = [](int t, int h) { return (h < 6 || h >= 19) && t == 1 ? 0 : t; };
    if (wx.now >= 0) {
        const auto hours = cat->WeatherHours(s.weather_today);
        const bool snow = SeasonColumn(s, "Snow") >= 1;
        const int end = s.h <= 4 ? 5 : 24; // WHY: the weather pattern changes with the game day at 5 AM
        for (int h = s.h + 1; h < end && h < static_cast<int>(hours.size()); ++h) {
            int t = hours[static_cast<size_t>(h)];
            if (snow && (t == 4 || t == 5))
                t += 2;
            if (same(t, h) != same(wx.now, s.h)) {
                wx.next = t;
                wx.hour = h;
                break;
            }
        }
    }

    static const char* const Full[] = {"January", "February", "March",     "April",   "May",      "June",
                                       "July",    "August",   "September", "October", "November", "December"};
    static const char* const Week[2][7] = {
        {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"},
        {"Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag"}};
    static const char* const WeekEn[] = {"Sun.", "Mon.", "Tue.", "Wed.", "Thu.", "Fri.", "Sat."};
    static const std::pair<const char*, const char*> Npc[] = {
        {"pkn", "Jack"},   {"rei", "Jingle"}, {"tuk", "Franklin"},    {"rco", "Tom Nook"},
        {"pyn", "Zipper"}, {"slo", "Leif"},   {"tkk", "K.K. Slider"}, {"boc", "Daisy Mae"},
        {"fox", "Redd"}};
    cal::Names n;
    const Lang l = static_cast<Lang>(lang);
    n.de = l == Lang::EUde;
    n.year = cal::DateOf(today).y;
    n.villager = [cat, l](const std::string& label) { return cat->VillagerName(l, label); };
    n.npc = [this](const std::string& label) {
        const char* en = "";
        for (const auto& [k, v] : Npc)
            if (label.substr(0, 3) == k)
                en = v;
        std::string name = Msg("String/Npc/STR_SNpcName", label);
        return name.empty() ? Msg("String/Npc/STR_SNpcName", label.substr(0, 3), en) : name;
    };
    n.month = [this](int m) {
        char lab[16];
        std::snprintf(lab, sizeof lab, "%03d", m);
        return Msg("String/STR_Month", lab, Full[m - 1]);
    };
    n.weekday = [this, l](int d) -> std::string {
        if (l == Lang::USen || l == Lang::EUen || l == Lang::EUde)
            return Week[l == Lang::EUde][d];
        char lab[16];
        std::snprintf(lab, sizeof lab, "%03d", (d + 6) % 7 + 1);
        return Msg("String/STR_Week", lab, WeekEn[d]);
    };
    n.date = [this, l](int m, int d) -> std::string {
        char lab[16];
        std::snprintf(lab, sizeof lab, "%04d", 200 + m);
        const std::string mon = Msg("LayoutMsg/MenuBookDetail", lab, std::string{MonthShort[m - 1]} + ".");
        return l == Lang::EUde ? std::to_string(d) + ". " + mon : mon + " " + std::to_string(d);
    };
    n.me = [&s] { return Utf16ToUtf8(s.player_name); };
    n.width = [this](const std::string& t) { return widths.Measure(t) * 4 / 10; };

    cal::Facts f;
    const cal::Month mo = cal::Compute(in);
    cal::BuildFacts(cal_view, mo, today, wx, n, f);
    cal::Input after = in;
    after.m = in.m % 12 + 1;
    after.y = in.y + (in.m == 12);
    after.reminders = {};
    const cal::Month later = cal::Compute(after);
    if (const int64_t nd = cal_view.ym == today_ym ? cal::NextMarkDay(mo, later, today) : -1; nd > today) {
        const cal::Date g = cal::DateOf(nd);
        const int64_t k = nd - today;
        const std::string when = n.de ? (k == 1 ? "morgen" : "in " + std::to_string(k) + " Tagen")
                                    : (k == 1 ? "tomorrow" : "in " + std::to_string(k) + " days");
        std::string what = cal::NextMark(mo, later, today, n);
        const size_t at = what.rfind(", ");
        what = at == std::string::npos ? (n.de ? "Als Nächstes: " : "Next: ") + n.date(g.m, g.d) : what.substr(0, at);
        f.T("cal.v.now", what + ", " + when);
    } else {
        f.T("cal.v.now", "");
    }
    if (s.mo >= 1 && s.mo <= 12) {
        const int h12 = s.h % 12 == 0 ? 12 : s.h % 12;
        char t[16];
        if (n.de)
            std::snprintf(t, sizeof t, "%d:%02d Uhr", s.h, s.mi);
        else
            std::snprintf(t, sizeof t, "%d:%02d %s", h12, s.mi, s.h < 12 ? "AM" : "PM");
        f.T("cal.v.next", n.weekday(((s.wday % 7) + 7) % 7) + ", " + n.date(s.mo, s.d) + ", " + t);
    } else {
        f.T("cal.v.next", "");
    }
    for (const auto& [k, v] : f.texts)
        if (k == "cal.sh.date") {
            const int w = std::min(300, widths.Measure(v) * 4 / 10 + 80);
            f.I("cal.sh.date.w", w);
            f.I("cal.sh.date.x", 342);
            f.I("cal.sh.date.c", 342 + w / 2);
            break;
        }
    for (const auto& [k, v] : f.texts)
        if (k.size() > 8 && k.compare(0, 6, "cal.k.") == 0 && k.compare(k.size() - 2, 2, ".t") == 0)
            f.I(k.substr(0, k.size() - 1) + "qx", widths.Measure(v) * 4 / 10 + 28);
    o_cal.ints = std::move(f.ints);
    o_cal.texts = std::move(f.texts);
}

}
