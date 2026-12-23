// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_lang.h"
#include "acnh_msbt.h"
#include "acnh_ui_art.h"

namespace acnh {

using namespace pub;

namespace {

constexpr int ListSlots = 36;
// WHY: the gyroid tile's layout is the pipeline's patch_v5new1.py slots(); a change there must change these
constexpr int GyroTileW = 268, GyroInset = 18, GyroPic = 56, GyroGap = 10, GyroCols = 4;
constexpr int GyroTextW = GyroTileW - GyroInset - GyroPic - GyroGap - 12;
constexpr int KkPerPage = 18;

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

/// a game menu picture for a kind of show (my pairing: the shows themselves are 3D models with no
/// 2D picture); the weather report gets the game's weather mark
std::string ShowPic(const std::string& w) {
    static const std::pair<const char*, const char*> Pic[] = {
        {"News", "icon/menu/Magazine"},      {"Exercise", "icon/menu/Dumbbell"},
        {"Cooking", "icon/menu/Dishes"},     {"Talk show", "icon/menu/Megaphone"},
        {"Variety", "icon/menu/Tambourine"}, {"Quiz", "icon/menu/Book"},
        {"Kids' show", "icon/menu/Candy"},   {"Cartoons", "icon/menu/Lollipop"},
        {"Movie", "icon/menu/Hanabi"},       {"Drama", "icon/menu/Rose1"},
        {"Documentary", "icon/menu/Fossil"}, {"Sports", "icon/menu/Tire"},
        {"Music", "icon/menu/Ocarina"},      {"Secret show", "icon/menu/LostQuestMemo"},
        {"Color bars", "icon/menu/FeatherRainbow"}, {"Static", "icon/menu/Transceiver"}};
    if (w == "Weather report")
        return std::string{Key} + "ui/today/wx/2?s=56&sky=1";
    for (const auto& [n, k] : Pic)
        if (w == n)
            return std::string{Key} + k + "?s=56&trim=1";
    return {};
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
    o.I("nx.page", scr >= 1 ? 1 : 0);
    for (int k = 1; k <= 4; ++k)
        o.I("nx.s" + std::to_string(k), scr == k ? 1 : 0);
    const std::string ui = std::string{Key} + "ui/";
    const auto w34 = [&](const std::string& t) { return DrawnW(widths, t, 34); };
    const auto title = [&](const std::string& t, const std::string& sub) {
        const int pw = std::clamp(w34(t) + 124, 160, 880);
        o.T("nx.title", t);
        o.T("nx.plate", ui + "nameplate?w=" + std::to_string(pw) + "&h=88&c=2f7a5e&cw=900");
        o.I("nx.subx", 24 + pw + 24);
        o.T("nx.sub", sub);
    };
    // WHY: a collection slot: cream tile when you have it, the page's own pale ground when not (the
    // Art grid's idiom)
    const auto slot = [&](int j, const std::string& text, int own, const std::string& sub = {},
                          const std::string& pic = {}) {
        const std::string p = "nx.l." + std::to_string(j) + ".";
        o.I(p + "on", 1);
        o.T(p + "i", pic);
        o.T(p + "t", text);
        o.T(p + "n", sub);
        o.I(p + "own", own);
        o.I(p + "miss", own ? 0 : 1);
    };
    const auto clear_from = [&](int from) {
        for (int j = from; j < ListSlots; ++j) {
            const std::string p = "nx.l." + std::to_string(j) + ".";
            o.I(p + "on", 0);
            o.T(p + "i", "");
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
        std::vector<std::tuple<std::string, bool, uint16_t>> rows, missing;
        for (const auto& [nm, it] : named) {
            const bool got = own_ok && xs.Collected(it->id);
            have += got;
            rows.emplace_back(nm, got, it->id);
            if (!got)
                missing.emplace_back(nm, false, it->id);
        }
        const int all = static_cast<int>(rows.size());
        title("K.K. songs", "");
        o.T("nx.count",
            own_ok ? Num(have) + " of " + Num(all) + " in your music" : Num(all) + " songs");
        o.I("nx.kk.bar", all ? have * 1000 / all : 0);
        o.T("nx.kk.have", own_ok ? Num(have) : "");
        o.T("nx.kk.of", own_ok ? "of " + Num(all) + " songs in your music" : Num(all) + " songs");
        o.T("nx.kk.left", own_ok ? Num(all - have) + " still to ask for" : "");
        const auto& show = nx_v2 ? rows : missing;
        const int per = KkPerPage;
        const int pages = std::max(1, (static_cast<int>(show.size()) + per - 1) / per);
        nx_page = std::min(nx_page, pages - 1);
        for (int j = 0; j < per && nx_page * per + j < static_cast<int>(show.size()); ++j) {
            const auto& r = show[static_cast<size_t>(nx_page * per + j)];
            // WHY: a song's picture is its album cover (Layout_Audio_mjk_<Name>, the item icon
            // chain), else the music mark
            slot(j, std::get<0>(r), std::get<1>(r) ? 1 : 0, {},
                 std::string{Key} + "icon/item/" + std::to_string(std::get<2>(r)) + "?s=56&trim=1");
            used = j + 1;
        }
        o.I("nx.pg.on", pages > 1 ? 1 : 0);
        o.T("nx.pg.t", std::to_string(nx_page + 1) + " / " + std::to_string(pages));
        o.I("nx.pg.prev", nx_page > 0 ? 1 : 0);
        o.I("nx.pg.next", nx_page + 1 < pages ? 1 : 0);
        o.T("nx.list", nx_v2 ? "Every K.K. song" : "Songs to ask for");
    } else if (scr == 2) {
        // WHY: the game's three gyroid sound tables (romfs Bcsv/SoundHaniwaOf<Melody|Drum|Drums>,
        // column 0x3637ebb9 = the item) list all 36 gyroids; the two drum tables make one group
        static const char* const Groups[][3] = {
            {"SoundHaniwaOfMelody", "", "Melody"},
            {"SoundHaniwaOfDrum", "SoundHaniwaOfDrums", "Drums"}};
        const bool own_ok = xs.collect_ok;
        int have = 0, total = 0;
        std::vector<std::tuple<std::string, bool, uint16_t>> flat;
        const auto icon = [](uint16_t id) {
            return std::string{Key} + "icon/item/" + std::to_string(id) + "?s=56&trim=1";
        };
        for (int g = 0; g < 2; ++g) {
            std::vector<std::tuple<std::string, bool, uint16_t>> rows;
            for (int tb = 0; tb < 2; ++tb) {
                const Bcsv* t = *Groups[g][tb] ? cat->Table(Groups[g][tb]) : nullptr;
                for (size_t r = 0; t && r < t->Rows(); ++r) {
                    const uint16_t id = static_cast<uint16_t>(t->U(r, 0x3637ebb9));
                    std::string nm = ItemTitle(s, id, 0, false);
                    if (nm.empty())
                        continue;
                    const bool got = own_ok && xs.Collected(id);
                    rows.emplace_back(std::move(nm), got, id);
                }
            }
            std::sort(rows.begin(), rows.end());
            flat.insert(flat.end(), rows.begin(), rows.end());
            const int g_have = static_cast<int>(std::count_if(
                rows.begin(), rows.end(), [](const auto& r) { return std::get<1>(r); }));
            const std::string gp = "nx.g." + std::to_string(g) + ".";
            o.T(gp + "t", Groups[g][2]);
            o.T(gp + "n", own_ok ? Num(g_have) + " of " + Num(static_cast<int64_t>(rows.size()))
                                 : Num(static_cast<int64_t>(rows.size())));
            for (size_t k = 0; k < rows.size(); ++k) {
                const auto& [nm, got, id] = rows[k];
                const std::string q = "nx.g" + std::to_string(g) + "." + std::to_string(k) + ".";
                o.T(q + "t", nm);
                o.T(q + "i", icon(id));
                o.I(q + "own", got ? 1 : 0);
                o.I(q + "miss", got ? 0 : 1);
            }
            have += g_have;
            total += static_cast<int>(rows.size());
        }
        std::sort(flat.begin(), flat.end());
        int widest[GyroCols] = {};
        for (size_t k = 0; k < flat.size() && k < static_cast<size_t>(ListSlots); ++k)
            widest[k % GyroCols] = std::max(widest[k % GyroCols], std::min(DrawnW(widths, std::get<0>(flat[k]), 26), GyroTextW));
        for (const auto& [nm, got, id] : flat)
            if (used < ListSlots) {
                o.I("nx.l." + std::to_string(used) + ".gx",
                    std::max(0, (GyroTileW - GyroPic - GyroGap - widest[used % GyroCols]) / 2 - GyroInset));
                slot(used++, nm, got ? 1 : 0, {}, icon(id));
            }
        // WHY: critic 12-20 (D15): the count sat alone in a band under the grid; it is the header's subtitle
        title("Gyroids", own_ok ? Num(have) + " of " + Num(total) + " found" : Num(total) + " gyroids");
        o.T("nx.count", "");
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
        title("TV", "");
        o.T("nx.tv.now", cur >= 0 ? shows[static_cast<size_t>(cur)].w : "Commercials");
        o.T("nx.tv.now.i", cur >= 0 ? ShowPic(shows[static_cast<size_t>(cur)].w) : std::string{});
        {
            int wx_at = -1;
            for (int k = cur + 1; k < static_cast<int>(shows.size()); ++k)
                if (shows[static_cast<size_t>(k)].w == "Weather report") {
                    wx_at = k;
                    break;
                }
            o.I("nx.tv.wx.on", wx_at >= 0 ? 1 : 0);
            o.T("nx.tv.wx", wx_at >= 0 ? Clock(shows[static_cast<size_t>(wx_at)].h,
                                               shows[static_cast<size_t>(wx_at)].mi)
                                       : "");
            o.T("nx.tv.wx.i", std::string{Key} + "ui/today/wx/2?s=96&sky=1");
        }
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
        for (int k = from; k < static_cast<int>(shows.size()) && used < 12; ++k) {
            const auto& sh = shows[static_cast<size_t>(k)];
            if (sh.w == "Weather report")
                continue;
            slot(used++, Clock(sh.h, sh.mi), 1, sh.w, ShowPic(sh.w));
        }
        o.I("nx.tv.rows", (used + 2) / 3);
        o.T("nx.tv.later", now >= 18 * 60 ? "Tonight" : "Later today");
        const auto short_clock = [](int h, int mi) {
            h %= 12;
            char b[8];
            std::snprintf(b, sizeof b, "%d:%02d", h == 0 ? 12 : h, mi);
            return std::string{b};
        };
        std::vector<std::pair<std::string, std::string>> kinds;
        std::map<std::string, int> counts;
        for (int k = from; k < static_cast<int>(shows.size()); ++k) {
            const auto& sh = shows[static_cast<size_t>(k)];
            if (sh.w == "Color bars" || sh.w == "Static" || sh.w == "Weather report")
                continue;
            auto it = std::find_if(kinds.begin(), kinds.end(),
                                   [&](const auto& x) { return x.first == sh.w; });
            if (it == kinds.end()) {
                kinds.emplace_back(sh.w, std::string{});
                it = kinds.end() - 1;
            }
            if (++counts[sh.w] <= 1)
                it->second += (it->second.empty() ? "" : ", ") + Clock(sh.h, sh.mi);
        }
        for (auto& [w, times] : kinds)
            if (counts[w] > 1)
                times += " (+" + std::to_string(counts[w] - 1) + ")";
        for (int k = 0; k < 12; ++k) {
            const std::string q = "nx.tv.k." + std::to_string(k) + ".";
            const bool on = k < static_cast<int>(kinds.size());
            o.I(q + "on", on ? 1 : 0);
            o.T(q + "t", on ? kinds[static_cast<size_t>(k)].first : "");
            o.T(q + "n", on ? kinds[static_cast<size_t>(k)].second : "");
            o.T(q + "i", on ? ShowPic(kinds[static_cast<size_t>(k)].first) : "");
        }
        o.I("nx.tv.krows", (std::min<int>(static_cast<int>(kinds.size()), 12) + 2) / 3);
        o.I("nx.tv.krows4", (std::min<int>(static_cast<int>(kinds.size()), 12) + 3) / 4);
        static const char* const Parts[] = {"Morning", "Daytime", "Evening", "Night"};
        static const int Edge[] = {5, 11, 17, 22, 29};
        for (int p = 0; p < 4; ++p) {
            const std::string pp = "nx.tv.p." + std::to_string(p) + ".";
            int j = 0;
            for (const auto& sh : shows) {
                if (sh.h < Edge[p] || sh.h >= Edge[p + 1] || j >= 11)
                    continue;
                const std::string q = pp + std::to_string(j++) + ".";
                o.I(q + "on", 1);
                o.T(q + "t", short_clock(sh.h, sh.mi));
                o.T(q + "n", sh.w == "Weather report" ? std::string{"Weather"} : sh.w);
            }
            for (; j < 11; ++j) {
                const std::string q = pp + std::to_string(j) + ".";
                o.I(q + "on", 0);
                o.T(q + "t", "");
                o.T(q + "n", "");
            }
            o.T(pp + "t", Parts[p]);
            o.T(pp + "h", ClockHour(Edge[p]) + " to " + ClockHour(Edge[p + 1]));
            const bool on = now >= Edge[p] * 60 && now < Edge[p + 1] * 60;
            o.I(pp + "now", on ? 1 : 0);
            o.I(pp + "off", on ? 0 : 1);
        }
    } else if (scr == 4) {
        const Bcsv* race = cat->Table("NmlNpcRaceParam");
        int n = 0, bless = 0;
        bool known = false;
        static const char* const Tier[] = {"New friends", "Friends", "Good friends",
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
        for (const auto& rr : res) {
            const bool helps = rr.f >= 0 && rr.f < 150;
            bless += helps;
            known = known || rr.f >= 0;
        }
        std::erase_if(res, [](const Res& r) { return r.f < 0 || r.f >= 150; });
        std::stable_sort(res.begin(), res.end(),
                         [](const Res& a, const Res& b) { return a.f < b.f; });
        if (res.size() > 3)
            res.resize(3);
        for (const auto& rr : res) {
            const std::string& label = rr.label;
            const int f = rr.f;
            const std::string p = "nx.r." + std::to_string(n) + ".";
            const int tier = f < 0 ? -1 : f < 30 ? 0 : f < 100 ? 1 : f < 150 ? 2 : 3;
            // WHY: her blessing (10,000 Bells) is offered for levels 1-4 only, i.e. under 150
            // points (acnh-friendship-levels note)
            const bool helps = f >= 0 && f < 150;
            o.I(p + "on", 1);
            o.T(p + "face", std::string{Key} + "icon/npc/" + label + "?s=84");
            o.T(p + "name", cat->VillagerName(static_cast<Lang>(lang), label));
            o.T(p + "lvl", tier < 0 ? "" : Tier[tier]);
            o.I(p + "bless", helps ? 1 : 0);
            o.I(p + "tier", tier + 1);
            o.I(p + "big", res.size() <= 5 ? 1 : 0);
            o.I(p + "small", res.size() > 5 ? 1 : 0);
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
            o.I(p + "big", 0);
            o.I(p + "small", 0);
        }
        o.I("nx.r.on", n > 0 ? 1 : 0);
        o.I("nx.r.dx", (646 - std::min(n, 3) * 220) / 2);
        o.I("nx.r.n", n);
        o.I("nx.r.rows", (n + 1) / 2);
        o.I("nx.r.one", n > 0 && n <= 5 ? 1 : 0);
        o.I("nx.r.two", n > 5 ? 1 : 0);
        o.I("nx.f.dy", n <= 5 ? 0 : 122);
        title(Msg("String/Npc/STR_SNpcName", NpcLabel("Katrina"), "Katrina"), "");
        o.T("nx.count", bless ? std::string{"A blessing still helps "} + Num(bless) +
                                    (bless == 1 ? " resident" : " residents")
                        : known ? std::string{"Every resident is a best friend"}
                                : std::string{});
        // WHY: what each reading does, in her own lines (Message TalkSNpc bpt/SP_bpt_02_Commune:
        // one vision per kind for "will improve" and one for "will diminish")
        const std::string her = "TalkSNpc/bpt/SP_bpt_02_Commune";
        // WHY: her lines put a pause tag (0x0E ...) between phrases with no space, so the plain
        // text is rebuilt with one
        const auto plain = [&](const char* label) {
            const auto msbt = services.catalog->Message(static_cast<Lang>(lang), her);
            const std::u16string* raw = msbt ? msbt->Raw(label) : nullptr;
            std::u16string out;
            for (size_t i = 0; raw && i < raw->size();) {
                const char16_t c = (*raw)[i];
                if (c == 0x0E && i + 3 < raw->size()) {
                    i += 4 + (size_t{(*raw)[i + 3]} + 1) / 2;
                    while (!out.empty() && out.back() == u' ')
                        out.pop_back();
                    if (!out.empty())
                        out += std::u16string_view{u".,!?…"}.find(out.back()) ==
                                       std::u16string_view::npos
                                   ? u"… "
                                   : u" ";
                    continue;
                }
                if (c == 0x0F) {
                    i += 3;
                    continue;
                }
                out += c == u'\n' ? u' ' : c;
                ++i;
            }
            std::string s8 = Utf16ToUtf8(out);
            for (size_t at; (at = s8.find("  ")) != std::string::npos;)
                s8.erase(at, 1);
            while (!s8.empty() && s8.back() == ' ')
                s8.pop_back();
            return s8;
        };
        // WHY: a vision is shown whole when it fits three lines, else up to its last phrase end
        // that fits
        // WHY: each vision gets at most three lines at 26 px in its tile (the game font's widths,
        // the runtime's 6% wider ink): shown whole, else cut at its last sentence or pause end that
        // fits
        const int space = DrawnW(widths, " ", 26);
        const auto lines_of = [&](const std::string& s) {
            int n = 1, run = 0;
            for (size_t a0 = 0; a0 < s.size();) {
                size_t a1 = s.find(' ', a0);
                if (a1 == std::string::npos)
                    a1 = s.size();
                const int w = DrawnW(widths, s.substr(a0, a1 - a0), 26);
                if (run > 0 && run + space + w > 470)
                    ++n, run = w;
                else
                    run += (run > 0 ? space : 0) + w;
                a0 = a1 + 1;
            }
            return n;
        };
        const auto vision = [&](const char* label, const std::string& lead) {
            const std::string v = plain(label);
            std::vector<size_t> ends;
            for (size_t k = 20; k < v.size(); ++k)
                if (v[k] == '.' || v[k] == '!' || v[k] == '?')
                    ends.push_back(k + 1);
                else if (v.compare(k, 3, "…") == 0)
                    ends.push_back(k + 3);
            if (lines_of(lead + v) <= 3 || ends.empty())
                return lead + v;
            for (auto it = ends.rbegin(); it != ends.rend(); ++it)
                if (lines_of(lead + v.substr(0, *it)) <= 3)
                    return lead + v.substr(0, *it);
            return lead + v.substr(0, ends.front());
        };
        static const char* const Menu[] = {"Coin", "Coffee", "Axe", "Medicine"};
        static const char* const Kind[] = {"Money", "Friendship", "Belongings", "Health"};
        static const char* const Good[] = {"111_03", "131_01", "151_01", "171_02"};
        static const char* const Bad[] = {"121_03", "141_02", "161_03", "181_03"};
        for (int k = 0; k < 4; ++k) {
            const std::string p = "nx.f." + std::to_string(k) + ".";
            o.T(p + "i", std::string{Key} + "icon/menu/" + Menu[k] + "?s=64&trim=1");
            o.T(p + "n", Kind[k]);
            const std::string up = vision(Good[k], "Luck up: ");
            o.T(p + "g", up);
            o.T(p + "b", vision(Bad[k], "Luck down: "));
            // WHY: the luck-down lines follow the luck-up lines (one to three, 35 px apart: h/patch_r1220sys.py line_gap 15)
            o.I(p + "dy", (std::min(lines_of(up), 3) - 3) * 35);
        }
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
            const int shown = t <= 1 ? (night ? 0 : 1) : t;
            // WHY: clear (0) and sunny (1) are one weather; the game draws sunny as the moon after
            // 7 PM, which is nightfall, not a change
            const auto kind = [](int w) { return w <= 1 ? 1 : w; };
            if (seg.empty() || kind(seg.back().second) != kind(shown))
                seg.emplace_back(h, shown);
        }
    }
    static constexpr const char* Wx[] = {"Clear", "Sunny",      "Cloudy", "Overcast",
                                         "Rain",  "Heavy rain", "Snow",   "Heavy snow"};
    const cal::Tongue tongue = cal::TongueOf(static_cast<Lang>(lang));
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
        o.T(p + "t", on ? (k == 0 ? cal::NowWord(tongue) : cal::HourWord(h, tongue)) : "");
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
    std::string line;
    for (size_t k = 0; k < seg.size() && k < 3; ++k) {
        const int t = std::clamp(seg[k].second, 0, 7);
        const std::string w = Wx[t];
        if (k == 0)
            line = w + " now";
        else
            line += ", " + std::string{1, static_cast<char>(std::tolower(w[0]))} + w.substr(1) +
                    " at " + ClockHour(seg[k].first);
    }
    o.T("nx.wx.line", line);

    const int mp = static_cast<int>(
        std::count_if(xs.others.begin(), xs.others.end(), [](const auto& p) { return p.look_ok; }));
    o.I("mp.n", mp);
}

} // namespace acnh
