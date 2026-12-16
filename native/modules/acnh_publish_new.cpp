// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_fortune.h"
#include "acnh_lang.h"
#include "acnh_ui_art.h"

namespace acnh {

using namespace pub;

namespace {

constexpr int ListSlots = 36;
constexpr int KkPerPage = 27;

struct Program {
    uint32_t id = 0;
    int h = 0, mi = 0;
};

std::string Clock(int h, int mi) {
    h = (h % 24 + 24) % 24;
    char b[16];
    std::snprintf(b, sizeof b, "%d:%02d %s", h % 12 == 0 ? 12 : h % 12, mi, h < 12 ? "AM" : "PM");
    return b;
}

std::string ClockHour(int h) {
    h = (h % 24 + 24) % 24;
    return std::to_string(h % 12 == 0 ? 12 : h % 12) + (h < 12 ? " AM" : " PM");
}

/// the program's model label (TVProgram.bcsv first model, "FtrTVProgram<Name>") -> the word the
/// guide shows; commercials and the test card are empty (the guide skips them)
std::string ProgramWord(const std::string& model) {
    const std::string p = "FtrTVProgram";
    std::string n = model.rfind(p, 0) == 0 ? model.substr(p.size()) : model;
    if (n.rfind("CM", 0) == 0)
        return {};
    if (n.rfind("News", 0) == 0)
        return "News";
    if (n.rfind("Weather", 0) == 0)
        return "Weather report";
    if (n.rfind("Colorbars", 0) == 0)
        return "Color bars";
    if (n == "Sandstorm")
        return "Static";
    if (n == "Talk")
        return "Talk show";
    if (n == "Anime")
        return "Cartoons";
    if (n == "Kids")
        return "Kids' show";
    if (n == "Secret")
        return "Secret show";
    if (n.empty() || n.rfind("tv_program", 0) == 0)
        return {};
    return n;
}

const char* const WeekTables[] = {"TVProgramSunday",    "TVProgramMonday",   "TVProgramTuesday",
                                  "TVProgramWednesday", "TVProgramThursday", "TVProgramFriday",
                                  "TVProgramSaturday"};
const char* const WeekWords[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                 "Thursday", "Friday", "Saturday"};

} // namespace

bool Publisher::NewAction(std::string_view n, int64_t v) {
    if (n == "nx_open") {
        nx_scr = static_cast<int>(std::clamp<int64_t>(v, 0, 4));
        nx_page = 0;
        ++ui_nav;
        return true;
    }
    if (n == "nx_close") {
        nx_scr = 0;
        ++ui_nav;
        return true;
    }
    if (n == "nx_page") {
        nx_page = std::max(0, nx_page + (v > 0 ? 1 : v < 0 ? -1 : 0));
        return true;
    }
    return false;
}

void Publisher::BuildNew(const live::LiveSnapshot& s) {
    Out& o = o_nx;
    o.Clear();
    Catalog* cat = services.catalog;
    const int scr = cat && lang >= 0 ? nx_scr : 0;
    o.I("nx.on", scr);
    for (int k = 1; k <= 4; ++k)
        o.I("nx.s" + std::to_string(k), scr == k ? 1 : 0);
    const std::string ui = std::string{Key} + "ui/";
    const auto w44 = [&](const std::string& t) { return DrawnW(widths, t, 44); };
    const auto title = [&](const std::string& t, const std::string& sub) {
        const int pw = std::clamp(w44(t) + 64, 160, 880);
        o.T("nx.title", t);
        o.T("nx.plate", ui + "nameplate?w=" + std::to_string(pw) + "&h=88&c=2f7a5e&cw=900");
        o.I("nx.subx", 24 + pw + 24);
        o.T("nx.sub", sub);
    };
    // WHY: a collection slot: cream tile when you have it, the page's own pale ground when not (the
    // Art grid's idiom)
    const auto slot = [&](int j, const std::string& text, int own, const std::string& sub = {}) {
        const std::string p = "nx.l." + std::to_string(j) + ".";
        o.I(p + "on", 1);
        o.T(p + "t", text);
        o.T(p + "n", sub);
        o.I(p + "own", own);
        o.I(p + "miss", own ? 0 : 1);
    };
    const auto clear_from = [&](int from) {
        for (int j = from; j < ListSlots; ++j) {
            const std::string p = "nx.l." + std::to_string(j) + ".";
            o.I(p + "on", 0);
            o.T(p + "t", "");
            o.T(p + "n", "");
            o.I(p + "own", 0);
            o.I(p + "miss", 0);
        }
    };
    int used = 0;
    o.I("nx.pg.on", 0);

    if (scr == 1) {
        static const uint32_t kMusic = Crc32("Music");
        std::vector<const Catalog::Item*> kk;
        for (const auto& it : cat->Items())
            if (it.kind == kMusic)
                kk.push_back(&it);
        std::vector<std::pair<std::string, const Catalog::Item*>> named;
        for (const auto* it : kk) {
            std::string nm = ItemTitle(s, it->id, 0, false);
            if (!nm.empty())
                named.emplace_back(std::move(nm), it);
        }
        std::sort(named.begin(), named.end(),
                  [](const auto& a, const auto& b) { return a.first < b.first; });
        const bool own_ok = xs.collect_ok;
        int have = 0;
        std::vector<std::pair<std::string, bool>> rows, missing;
        for (const auto& [nm, it] : named) {
            const bool got = own_ok && xs.Collected(it->id);
            have += got;
            rows.emplace_back(nm, got);
            if (!got)
                missing.emplace_back(nm, false);
        }
        const int all = static_cast<int>(rows.size());
        title("K.K. songs",
              own_ok ? Num(have) + " of " + Num(all) + " in your music" : Num(all) + " songs");
        o.I("nx.kk.bar", all ? have * 1000 / all : 0);
        o.T("nx.kk.line", own_ok ? Num(have) + " of " + Num(all) : "");
        o.T("nx.kk.left", own_ok ? Num(all - have) + " still to ask for" : "");
        o.T("nx.kk.face", std::string{Key} + "icon/npc/tkkA?s=150");
        const auto& show = nx_v2 ? rows : missing;
        const int per = KkPerPage;
        const int pages = std::max(1, (static_cast<int>(show.size()) + per - 1) / per);
        nx_page = std::min(nx_page, pages - 1);
        for (int j = 0; j < per && nx_page * per + j < static_cast<int>(show.size()); ++j) {
            const auto& r = show[static_cast<size_t>(nx_page * per + j)];
            slot(j, r.first, nx_v2 && r.second ? 1 : 0);
            used = j + 1;
        }
        o.I("nx.pg.on", pages > 1 ? 1 : 0);
        o.T("nx.pg.t", std::to_string(nx_page + 1) + " / " + std::to_string(pages));
        o.I("nx.pg.prev", nx_page > 0 ? 1 : 0);
        o.I("nx.pg.next", nx_page + 1 < pages ? 1 : 0);
        o.T("nx.list", nx_v2 ? "Every K.K. song" : "Songs to ask for");
    } else if (scr == 2) {
        // WHY: the game's three gyroid sound tables (romfs Bcsv/SoundHaniwaOf<Melody|Drum|Drums>,
        // column 0x3637ebb9 = the item) list all 36 gyroids
        static const char* const Groups[][2] = {{"SoundHaniwaOfMelody", "Melody"},
                                                {"SoundHaniwaOfDrum", "Beat"},
                                                {"SoundHaniwaOfDrums", "Drum set"}};
        const bool own_ok = xs.collect_ok;
        int have = 0, total = 0;
        for (int g = 0; g < 3; ++g) {
            const Bcsv* t = cat->Table(Groups[g][0]);
            std::vector<std::pair<std::string, bool>> rows;
            for (size_t r = 0; t && r < t->Rows(); ++r) {
                const uint16_t id = static_cast<uint16_t>(t->U(r, 0x3637ebb9));
                std::string nm = ItemTitle(s, id, 0, false);
                if (nm.empty())
                    continue;
                const bool got = own_ok && xs.Collected(id);
                rows.emplace_back(std::move(nm), got);
            }
            std::sort(rows.begin(), rows.end());
            const int g_have = static_cast<int>(
                std::count_if(rows.begin(), rows.end(), [](const auto& r) { return r.second; }));
            const std::string gp = "nx.g." + std::to_string(g) + ".";
            o.T(gp + "t", Groups[g][1]);
            o.T(gp + "n", own_ok ? Num(g_have) + " of " + Num(static_cast<int64_t>(rows.size()))
                                 : Num(static_cast<int64_t>(rows.size())));
            o.I(gp + "first", used);
            for (size_t k = 0; k < rows.size(); ++k) {
                const std::string q = "nx.g" + std::to_string(g) + "." + std::to_string(k) + ".";
                o.T(q + "t", rows[k].first);
                o.I(q + "own", rows[k].second ? 1 : 0);
                o.I(q + "miss", rows[k].second ? 0 : 1);
                if (used < ListSlots)
                    slot(used++, rows[k].first, rows[k].second ? 1 : 0);
            }
            have += g_have;
            total += static_cast<int>(rows.size());
        }
        title("Gyroids",
              own_ok ? Num(have) + " of " + Num(total) + " found" : Num(total) + " gyroids");
        o.I("nx.gy.bar", total ? have * 1000 / total : 0);
    } else if (scr == 3) {
        const int wd = s.clock_ok ? std::clamp(s.wday, 0, 6) : 1;
        const Bcsv* prog = cat->Table("TVProgram");
        const Bcsv* day = cat->Table(WeekTables[wd]);
        const auto word_of = [&](uint32_t id) {
            for (size_t r = 0; prog && r < prog->Rows(); ++r)
                if (prog->U(r, 0xa988063c) == id)
                    return ProgramWord(prog->Str(r, 0xa88f23cf));
            return std::string{};
        };
        std::vector<Program> list;
        // WHY: the game day runs to 5 AM, so the guide goes on into the next weekday's table
        // (hours 24..28)
        const Bcsv* next = cat->Table(WeekTables[(wd + 1) % 7]);
        for (const auto& [tab, add] : {std::pair{day, 0}, std::pair{next, 24}})
            for (size_t r = 0; tab && r < tab->Rows(); ++r) {
                Program p;
                p.id = tab->U(r, 0xa988063c);
                p.h = static_cast<int>(tab->U(r, Bcsv::Key("StartHour", "u8"))) + add;
                p.mi = static_cast<int>(tab->U(r, 0x3835a9dd) & 0xFF);
                if (p.h < 29)
                    list.push_back(p);
            }
        // WHY: the guide lists shows, not the one-minute commercials between them
        struct Show {
            std::string w;
            int h, mi, end;
        };
        std::vector<Show> shows;
        for (size_t k = 0; k < list.size(); ++k) {
            const std::string w = word_of(list[k].id);
            const int at = list[k].h * 60 + list[k].mi;
            if (w.empty() || (!shows.empty() && shows.back().w == w))
                continue;
            if (!shows.empty())
                shows.back().end = at;
            shows.push_back({w, list[k].h, list[k].mi, -1});
        }
        if (!shows.empty() && shows.back().end < 0)
            shows.back().end = 29 * 60;
        const int now = s.clock_ok ? (s.h < 5 ? s.h + 24 : s.h) * 60 + s.mi : 10 * 60;
        int cur = -1;
        for (size_t k = 0; k < shows.size(); ++k)
            if (shows[k].h * 60 + shows[k].mi <= now && now < shows[k].end)
                cur = static_cast<int>(k);
        title("TV", WeekWords[wd]);
        o.T("nx.tv.now", cur >= 0 ? shows[static_cast<size_t>(cur)].w : "Commercials");
        o.T("nx.tv.till", cur >= 0 ? "until " + Clock(shows[static_cast<size_t>(cur)].end / 60,
                                                      shows[static_cast<size_t>(cur)].end % 60)
                                   : "");
        o.T("nx.tv.since", cur >= 0 ? "since " + Clock(shows[static_cast<size_t>(cur)].h,
                                                       shows[static_cast<size_t>(cur)].mi)
                                    : "");
        int from = cur >= 0 ? cur + 1 : 0;
        if (cur < 0)
            while (from < static_cast<int>(shows.size()) &&
                   shows[static_cast<size_t>(from)].h * 60 + shows[static_cast<size_t>(from)].mi <
                       now)
                ++from;
        int weather_at = -1;
        for (size_t k = static_cast<size_t>(std::max(from, 0)); k < shows.size(); ++k)
            if (shows[k].w == "Weather report") {
                weather_at = static_cast<int>(k);
                break;
            }
        o.I("nx.tv.wx.on", weather_at >= 0 ? 1 : 0);
        o.T("nx.tv.wx", weather_at >= 0 ? "Next weather report " +
                                              Clock(shows[static_cast<size_t>(weather_at)].h,
                                                    shows[static_cast<size_t>(weather_at)].mi)
                                        : "");
        int right = 0;
        for (int k = from; k < static_cast<int>(shows.size()) && used + right < 18; ++k) {
            const auto& sh = shows[static_cast<size_t>(k)];
            if (used < 9) {
                slot(used++, Clock(sh.h, sh.mi), 1, sh.w);
                continue;
            }
            const std::string p = "nx.m." + std::to_string(right++) + ".";
            o.I(p + "on", 1);
            o.T(p + "t", Clock(sh.h, sh.mi));
            o.T(p + "n", sh.w);
        }
        o.I("nx.tv.rows", std::max(used, right));
        for (int k = right; k < 9; ++k) {
            const std::string p = "nx.m." + std::to_string(k) + ".";
            o.I(p + "on", 0);
            o.T(p + "t", "");
            o.T(p + "n", "");
        }
        static const char* const Parts[] = {"Morning", "Daytime", "Evening", "Night"};
        static const int Edge[] = {5, 11, 17, 22, 29};
        for (int p = 0; p < 4; ++p) {
            std::string line;
            int last = -1;
            for (const auto& sh : shows) {
                const int h = sh.h;
                if (h < Edge[p] || h >= Edge[p + 1] || sh.w == "Color bars" || sh.w == "Static")
                    continue;
                if (last >= 0 && line.size() > 0)
                    line += " \xC2\xB7 ";
                line += sh.w;
                last = h;
            }
            o.T("nx.tv.p." + std::to_string(p) + ".t", Parts[p]);
            o.T("nx.tv.p." + std::to_string(p) + ".n", line);
            o.T("nx.tv.p." + std::to_string(p) + ".h",
                ClockHour(Edge[p]) + " to " + ClockHour(Edge[p + 1]));
            o.I("nx.tv.p." + std::to_string(p) + ".now",
                now / 60 + (now / 60 < 5 ? 24 : 0) >= Edge[p] &&
                        now / 60 + (now / 60 < 5 ? 24 : 0) < Edge[p + 1]
                    ? 1
                    : 0);
        }
    } else if (scr == 4) {
        const Bcsv* race = cat->Table("NmlNpcRaceParam");
        int n = 0, bless = 0;
        bool known = false;
        static const char* const Tier[] = {"Getting to know you", "Friends", "Good friends",
                                           "Best friends"};
        struct Res {
            std::string label;
            int f;
        };
        std::vector<Res> res;
        for (size_t v = 0; v < s.residents.size() && res.size() < 10; ++v) {
            const auto& r = s.residents[v];
            if (!r.present || !race || r.species >= race->Rows())
                continue;
            char label[24];
            std::snprintf(label, sizeof label, "%s%02d",
                          race->Str(r.species, Bcsv::Key("Label", "string8")).c_str(), r.variant);
            if (!cat->FindVillager(label))
                continue;
            res.push_back({label, v < xs.friendship.size() ? xs.friendship[v] : -1});
        }
        if (nx_v2)
            std::stable_sort(res.begin(), res.end(),
                             [](const Res& a, const Res& b) { return a.f < b.f; });
        for (const auto& rr : res) {
            const std::string& label = rr.label;
            const int f = rr.f;
            const std::string p = "nx.r." + std::to_string(n) + ".";
            const int tier = f < 0 ? -1 : f < 30 ? 0 : f < 100 ? 1 : f < 150 ? 2 : 3;
            // WHY: her blessing (10,000 Bells) is offered for levels 1-4 only, i.e. under 150
            // points (acnh-friendship-levels note)
            const bool helps = f >= 0 && f < 150;
            bless += helps;
            known = known || f >= 0;
            o.I(p + "on", 1);
            o.T(p + "face", std::string{Key} + "icon/npc/" + label + "?s=84");
            o.T(p + "name", cat->VillagerName(static_cast<Lang>(lang), label));
            o.T(p + "lvl", tier < 0 ? "" : Tier[tier]);
            o.I(p + "bless", helps ? 1 : 0);
            o.I(p + "tier", tier + 1);
            ++n;
        }
        for (int k = n; k < 10; ++k) {
            const std::string p = "nx.r." + std::to_string(k) + ".";
            o.I(p + "on", 0);
            o.T(p + "face", "");
            o.T(p + "name", "");
            o.T(p + "lvl", "");
            o.I(p + "bless", 0);
            o.I(p + "tier", 0);
        }
        o.I("nx.r.n", n);
        o.I("nx.r.rows", (n + 1) / 2);
        o.I("nx.r.one", n <= 5 ? 1 : 0);
        o.I("nx.r.two", n > 5 ? 1 : 0);
        o.I("nx.f.dy", n <= 5 ? 0 : 200);
        title(Msg("String/Npc/STR_SNpcName", NpcLabel("Katrina"), "Katrina"),
              bless ? std::string{"A blessing still helps "} + Num(bless) +
                          (bless == 1 ? " resident" : " residents")
              : known ? std::string{"Every resident is a best friend"}
                      : std::string{});
        static const char* const Menu[] = {"Axe", "MoneyBag010", "Pear", "Present"};
        for (int k = 0; k < 4; ++k) {
            const std::string p = "nx.f." + std::to_string(k) + ".";
            const auto word = [&](const char* part) {
                for (const auto& w : fortune::Words)
                    if (std::string{w.key} == "kat." + std::to_string(k) + part)
                        return std::string{w.en};
                return std::string{};
            };
            o.T(p + "i", std::string{Key} + "icon/menu/" + Menu[k] + "?s=72&trim=1");
            o.T(p + "n", word(".n"));
            o.T(p + "g", "Lucky: " + word(".g"));
            o.T(p + "b", "Unlucky: " + word(".b"));
        }
        o.T("nx.f.price", "Fortune 1,000 Bells  \xC2\xB7  Blessing 10,000 Bells");
    }
    if (scr == 0 || scr == 4)
        used = 0;
    clear_from(used);

    // WHY: the save holds only the game day's pattern (Land.Weather TodayWeatherPattern); the days
    // ahead come from the island's weather seed through code the module does not have
    std::vector<std::pair<int, int>> seg;
    if (cat && s.clock_ok && s.weather_today >= 0) {
        const auto hours = cat->WeatherHours(s.weather_today);
        const bool snow = SeasonColumn(s, "Snow") >= 1;
        const int end = s.h <= 4 ? 5 : 29;
        for (int h = s.h; h < end && hours.size() == 24; ++h) {
            int t = hours[static_cast<size_t>(h % 24)];
            if (snow && (t == 4 || t == 5))
                t += 2;
            const bool night = h % 24 < 6 || h % 24 >= 19;
            const int shown = night && t == 1 ? 0 : t;
            if (seg.empty() || seg.back().second != shown)
                seg.emplace_back(h, shown);
        }
    }
    static constexpr const char* Wx[] = {"Clear", "Sunny",      "Cloudy", "Overcast",
                                         "Rain",  "Heavy rain", "Snow",   "Heavy snow"};
    for (int k = 0; k < 6; ++k) {
        const std::string p = "nx.wx." + std::to_string(k) + ".";
        const bool on = k < static_cast<int>(seg.size());
        const int h = on ? seg[static_cast<size_t>(k)].first : 0,
                  t = on ? std::clamp(seg[static_cast<size_t>(k)].second, 0, 7) : 0;
        const bool night = h % 24 < 6 || h % 24 >= 19;
        o.I(p + "on", on ? 1 : 0);
        o.T(p + "pic", on ? std::string{Key} + "ui/today/wx/" + std::to_string(t) + "?s=72&sky=1" +
                                (night ? "&n=1" : "")
                          : "");
        o.T(p + "t", on ? (k == 0 ? std::string{"Now"} : ClockHour(h)) : "");
        o.T(p + "n", on ? Wx[t] : "");
    }
    o.I("nx.wx.n", static_cast<int64_t>(std::min<size_t>(seg.size(), 6)));
    bool wx_top = false;
    for (const auto& [k, v] : o_cal.texts)
        if (k == "cal.t.pic")
            wx_top = v.find("ui/today/wx/") != std::string::npos;
    const bool strip = wx_top && seg.size() > 1;
    o.I("nx.wx.strip", strip ? 1 : 0);
    o.I("nx.wx.keep", strip ? 0 : 1);
    o.T("nx.wx.until", seg.empty() ? "" : "Until 5 AM, when the day's weather changes");

    int mp = 0;
    for (const auto& pl : xs.others) {
        if (mp >= 7)
            break;
        const std::string face =
            pl.look_ok ? PlayerFaceKey(pl.look.data(), pl.look.size()) : std::string{};
        const std::string hex =
            face.rfind("icon/player/", 0) == 0 ? face.substr(12) : std::string{};
        if (hex.empty())
            continue;
        const std::string p = "mp." + std::to_string(mp) + ".";
        static const char* const Rim[] = {"6fb5e6", "f39ab9", "8cc56a", "f7c948",
                                          "b495e0", "f08a5d", "6ccfc1"};
        const std::string look =
            std::string{"&rim="} + (nx_v2 ? "2f7a5e" : Rim[mp]) + "&fill=ffffff";
        o.T(p + "key", std::string{Key} + "ui/map/marker?c=96&s=50&player=" + hex + look);
        o.T(p + "zkey", std::string{Key} + "ui/map/marker?c=128&s=70&player=" + hex + look);
        o.T(p + "face", std::string{Key} + face + "?s=64");
        o.T(p + "name", Utf16ToUtf8(pl.name));
        o.I(p + "x", std::lround(pl.x));
        o.I(p + "z", std::lround(pl.z));
        o.I(p + "on", 1);
        ++mp;
    }
    for (int k = mp; k < 7; ++k) {
        const std::string p = "mp." + std::to_string(k) + ".";
        o.T(p + "key", "");
        o.T(p + "zkey", "");
        o.T(p + "face", "");
        o.T(p + "name", "");
        o.I(p + "x", -9999);
        o.I(p + "z", -9999);
        o.I(p + "on", 0);
    }
    o.I("mp.n", mp);
}

} // namespace acnh
