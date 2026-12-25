// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <cstdlib>
#include <string>
#include <vector>

#include "acnh_catalog.h"
#include "acnh_live.h"
#include "acnh_shops.h"

#include <algorithm>
#include <unordered_map>

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {

using namespace pub;

namespace {

constexpr int RowsA = 6, RowsB = 3, Ring = 6;

std::string Resized(std::string k, int px) {
    const size_t q = k.find("s=");
    if (q == std::string::npos || q == 0 || (k[q - 1] != '?' && k[q - 1] != '&'))
        return k;
    size_t e = q + 2;
    while (e < k.size() && k[e] >= '0' && k[e] <= '9')
        ++e;
    return k.replace(q + 2, e - q - 2, std::to_string(px));
}

int ForcedPlace() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.place", b) > 0 && b[0] >= '0' && b[0] <= '9')
        return std::atoi(b);
#endif
    return -1;
}

struct Row {
    std::string pic, name, sub, v, vpic;
    int bar = 0, frac = 0, dim = 0, face = 0, bell = 0, off = 0;
};

std::string Menu(const char* name, int px = 44) {
    return std::string{"module:acnh/icon/menu/"} + name + "?s=" + std::to_string(px);
}
std::string Face(const std::string& lab, int px = 48) {
    return "module:acnh/icon/npc/" + lab + "?s=" + std::to_string(px);
}

bool StartsWith(const std::string& s, const char* p) {
    return s.rfind(p, 0) == 0;
}

std::string HourWord(int h) {
    if (h == 24 || h == 0)
        return "midnight";
    if (h == 12)
        return "noon";
    return std::to_string(h % 12 ? h % 12 : 12) + (h < 12 ? " AM" : " PM");
}

std::string ShopLine(const shops::State& st) {
    if (!st.open)
        return "opens at " + HourWord(st.hour);
    if (st.left > 180)
        return "open until " + HourWord(st.hour);
    const int h = st.left / 60, m = st.left % 60;
    std::string t = h ? std::to_string(h) + " h" : std::string{};
    if (m || !h)
        t += (h ? " " : "") + std::to_string(m) + " min";
    return t + " left";
}

}

void Publisher::BuildPlace(const live::LiveSnapshot& s) {
    const std::string& st = s.stage_name;
    int kind = 0;
    if (!s.save_ok || s.island_name.empty())
        kind = 1;
    else if (stage::BoatTour(st))
        kind = 3;
    else if (st.find("PhotoStudio") != std::string::npos)
        kind = 4;
    else if (StartsWith(st, "IdrHotel") || StartsWith(st, "Hotel") || st.find("Paradise") != std::string::npos)
        kind = 5;
    else if (xs.online)
        kind = 7;
    // WHY: the one-fact sheet lies over Home's own page (owner A97), so a visit at the hotel keeps Home under it
    // (rs_up: acnh_publish_rdplaces.cpp, set the frame before, BuildPlacesRd runs after this)
    if (rs_up && kind >= 2)
        kind = xs.online ? 7 : 0;
    if (const int f = ForcedPlace(); f >= 0 && f <= 7)
        kind = f;
    place_kind = kind;

    std::string rib, ta, tb;
    std::vector<Row> a, b;
    std::array<std::pair<std::string, int>, Ring> ring{};
    place_bar_lab.clear(), place_bar_ic.clear(), place_bar_who.clear();
    switch (kind) {
    case 1:
        rib = "Your island";
        ta = "On this page";
        a = {{"module:acnh/ui/icon/island?s=44", "Your residents", "Houses on the map", "", "", 0, 0, 1},
             {Face("slo", 44), "Visitors and shops", "Who is here today", "", "", 0, 0, 1},
             {Menu("PlaneTicket"), "Nook Miles+", "Tasks and miles", "", "", 0, 0, 1}};
        place_bar_lab = "Waiting for the game";
        place_bar_ic = "module:acnh/icon/menu/Timer?s=48";
        break;
    case 3: {
        const bool de = lang == static_cast<int>(Lang::EUde);
        rib = de ? "Bootstour-Insel" : "Boat tour island";
        // WHY: the pipeline's patch_v5typesize.py sizes the title's plate from the first plain string given to ta here, so the English one comes first and alone
        ta = "Worth doing here";
        if (de)
            ta = "Lohnt sich hier";
        // WHY: some of Kapp'n's islands have a season of their own, for bugs and fish too (KappeiTourInfoParam)
        const bool known = wild.ok, same = known && (!wild.tour || wild.mo == s.mo);
        const auto season = [&](const char* here) {
            return !known ? std::string{de ? "Saison unbekannt" : "season not known"} : same ? std::string{here} : (de ? "wie im " : "as in ") + MonthName(wild.mo);
        };
        a = {{Menu("Haniwa"), de ? "Gyroiden" : "Gyroids", de ? "Risse aufgraben" : "dig up the cracks"},
             {Menu("HaniwaPiece"), de ? "Gyroid-Fragment" : "Gyroid fragment", de ? "im Boden vergraben" : "buried in the ground"},
             {Menu("OreStone"), de ? "Felsen" : "Rocks", de ? "Stein, Lehm, Eisen" : "stone, clay and iron"},
             {Menu("Net"), de ? "Insekten fangen" : "Bugs to catch", season(de ? "Arten dieses Monats" : "this month's bugs")},
             {Menu("Fishingrod"), de ? "Meeresfische angeln" : "Sea fish to catch", season(de ? "Arten dieses Monats" : "this month's sea fish")}};
        break;
    }
    case 4: {
        rib = "Harv's island";
        ta = "Plaza stalls";
        struct Stall {
            int shop;
            const char* who;
            const char* sub;
            int place, ring;
        };
        using Xs = live::ExtraSnapshot;
        // WHY: no game table read here has the plaza's layout, so each stand has one place of the ring for itself
        static constexpr Stall kStall[] = {{6, "Tortimer", "home storage", Xs::StandTtl, 0},     {2, "Kicks", "shoes and bags", Xs::StandSkk, 2},
                                           {3, "Saharah", "rugs and wallpaper", Xs::StandCml, 3}, {4, "Cyrus", "remakes, with Reese", Xs::StandAlp, 4},
                                           {7, "Redd", "4,980", Xs::StandFox, 5}, {5, "Leif", "plants and shrubs", Xs::StandSlo, 1}};
        int stands = 0;
        struct Sorted {
            Row r;
            int order;
        };
        std::vector<Sorted> rows;
        for (const Stall& k : kStall) {
            const std::string lab = NpcLabel(k.who);
            Row r{lab.empty() ? std::string{} : Face(lab), Msg("String/Npc/STR_SNpcName", lab, k.who), k.sub};
            if (k.shop == 7)
                r.name += "'s art";
            r.face = 1;
            int order = 0;
            stands += xs.There(k.place);
            if (!xs.There(k.place)) {
                r.name = Msg("String/Npc/STR_SNpcName", lab, k.who);
                r.sub = xs.place[static_cast<size_t>(k.place)] < 0 ? "not read yet" : "not here yet", r.v = "closed", r.dim = 1, r.off = 1;
                order = 200000;
            } else if (s.visitor_ok && s.visitor_today > 0 && !lab.empty() && s.visitor_label == lab) {
                r.sub = "on your plaza today", r.v = "closed", r.dim = 1, order = 100000;
            } else if (s.clock_ok) {
                const auto st = shops::At(shops::kHours[static_cast<size_t>(k.shop)], s.h, s.mi);
                if (st.open)
                    r.v = HourWord(st.hour), r.sub = k.shop == 7 ? std::string{k.sub} : "until " + HourWord(st.hour),
                    r.bell = k.shop == 7 ? 1 : 0, order = st.left;
                else
                    r.sub = "opens at " + HourWord(st.hour), r.v = "closed", r.dim = 1, order = 50000;
            } else {
                order = shops::kHours[static_cast<size_t>(k.shop)].close;
            }
            if (!r.off && !lab.empty())
                ring[static_cast<size_t>(k.ring)] = {std::string{Key} + "ui/map/marker?c=96&s=50&npc=" + lab, r.dim ? 2 : 1};
            rows.push_back({std::move(r), order});
        }
        std::stable_sort(rows.begin(), rows.end(), [](const Sorted& x, const Sorted& y) { return x.order < y.order; });
        for (auto& r : rows)
            a.push_back(std::move(r.r));
        // WHY: Katrina's and Harriet's hours are in no game table this module reads
        {
            const auto who = [&](const char* en, std::string sub) {
                const std::string lab = NpcLabel(en);
                Row r{lab.empty() ? std::string{} : Face(lab), Msg("String/Npc/STR_SNpcName", lab, en), std::move(sub)};
                r.face = 1;
                return r;
            };
            const bool plaza = xs.There(Xs::Plaza) || stands > 0;
            tb = plaza ? "Also on the plaza" : "Also here";
            if (xs.There(Xs::Katrina))
                b.push_back(who("Katrina", "here today"));
            b.push_back(plaza ? who("Harriet", "here today") : who("Harvey", "at his photo studio"));
        }
        break;
    }
    case 5: {
        rib = "Hotel";
        // WHY: the hotel's tourists and rooms done are not read; souvenirs cost ItemParam price / 100 tickets
        rib = "Hotel";
        int64_t have = -1;
        uint16_t tid = 0;
        uint16_t gift[3] = {};
        static const char* const kGift[3] = {"FtrHotelSnowglobe", "FtrHotelMug", "FtrHotelClockW"};
        Catalog* cat = services.catalog;
        if (cat) {
            for (const auto& it : cat->Items()) {
                if (it.label == "HotelTicket")
                    tid = it.id;
                for (int k = 0; k < 3; ++k)
                    if (it.label == kGift[k])
                        gift[k] = it.id;
            }
            if (tid && s.pockets_ok) {
                have = 0;
                const int slots = std::clamp(s.pocket_slots, 0, static_cast<int>(s.pockets.size()));
                for (int i = 0; i < slots; ++i)
                    if (!s.pockets[static_cast<size_t>(i)].Empty() && s.pockets[static_cast<size_t>(i)].id == tid)
                        have += StackCount(*cat, s.pockets[static_cast<size_t>(i)]);
            }
        }
        ta = "Souvenir shop";
        for (int k = 0; k < 3; ++k) {
            const auto* ci = gift[k] && cat ? cat->FindItem(gift[k]) : nullptr;
            if (!ci || ci->price <= 0)
                continue;
            const int64_t t = ci->price / 100;
            Row r{std::string{Key} + "icon/item/" + std::to_string(gift[k]) + "?s=44&trim=1",
                  ItemTitle(s, gift[k], 0, false), Num(t) + " Hotel Tickets"};
            r.dim = have >= 0 && have < t ? 1 : 0;
            a.push_back(std::move(r));
        }
        if (a.empty())
            ta.clear();
        // WHY: 200 Hotel Tickets per room designed is the game's constant; no table read holds it
        static constexpr int kTicketsPerDesign = 200;
        tb = "Room designs";
        place_bar_lab = have >= 0 ? "Hotel Tickets in your pockets: " + Num(have) : "At the hotel";
        place_bar_ic = std::string{Key} + "ui/icon/ticket?s=48";
        b = {{std::string{Key} + "ui/icon/ticket?s=44", "Hotel tickets",
              std::to_string(kTicketsPerDesign) + " per room design", have >= 0 ? Num(have) : ""}};
        break;
    }
    case 6: {
        // WHY: a friend's island name and host or guest are not read
        rib = "A friend's island";
        ta = "Their shops";
        // WHY: Nook's Cranny's icon is Layout_MenuIcon_Leaf, Able Sisters' LMapIconTailor
        const std::string kLeaf = Menu("Leaf"), kTailor = std::string{Key} + "map/icon/tailor?s=44";
        const struct {
            int shop;
            const std::string& pic;
            const char* name;
        } kShop[] = {{0, kLeaf, "Nook's Cranny"}, {1, kTailor, "Able Sisters"}};
        for (const auto& k : kShop)
            if (const auto st = s.clock_ok ? shops::Now(k.shop, Ordinance(), s.h, s.mi) : std::nullopt) {
                Row r{k.pic, k.name};
                r.sub = ShopLine(*st);
                if (!st->open)
                    r.v = "closed", r.dim = 1;
                a.push_back(std::move(r));
            }
        if (const bool german = lang == static_cast<int>(Lang::EUde); a.empty()) {
            a.push_back({kLeaf, kShop[0].name, german ? "Zeiten an der Tür" : "hours: on the door"});
            a.push_back({kTailor, kShop[1].name, german ? "hier auch" : "here too"});
        }
        a.push_back({std::string{Key} + "ui/icon/bellc?s=44", "Your wallet", "bells to spend here",
                     s.wallet >= 0 ? Num(s.wallet) : ""});
        if (s.pockets_ok) {
            const int slots = std::clamp(s.pocket_slots, 0, static_cast<int>(s.pockets.size()));
            int free = 0;
            for (int i = 0; i < slots; ++i)
                free += s.pockets[static_cast<size_t>(i)].Empty() ? 1 : 0;
            tb = "Your pockets";
            b = {{std::string{Key} + "ui/icon/pocket?s=44", "Spaces free", "for what you buy here", Num(free)}};
        }
        place_bar_lab = "Visiting a friend's island";
        place_bar_ic = Menu("PlaneTicket", 48);
        break;
    }
    case 7:
        // WHY: the session's player count (xs.online_players) includes the host; names are not in the save
        if (xs.online_players == 1)
            place_bar_lab = "No visitors on your island yet";
        else if (xs.online_players > 1)
            place_bar_lab = std::to_string(xs.online_players - 1) +
                            (xs.online_players == 2 ? " visitor on your island" : " visitors on your island");
        else
            place_bar_lab = "Visitors on your island";
        place_bar_ic = Menu("PlaneTicket", 48);
        break;
    default: break;
    }

    o_place.Clear();
    o_place.I("place.kind", kind);
    o_place.I("place.away", kind == 1 || kind == 3 || kind == 4 || kind == 5 || kind == 6 ? 1 : 0);
    o_place.T("place.rib", rib);
    if (kind == 1) {
        const bool de = lang == static_cast<int>(Lang::EUde);
        o_place.T("place.none.t", de ? "Deine Inselkarte" : "Your island map");
        o_place.T("place.none.s", de ? "Sie öffnet sich hier, sobald das Spiel deine Insel geladen hat: Häuser, Läden, Besuch"
                                     : "It opens here once the game has loaded your island: houses, shops and visitors");
    }
    const auto rows = [&](const char* card, const std::string& title, const std::vector<Row>& v, int max) {
        const std::string c = std::string{"place."} + card + ".";
        o_place.T(c + "title", title);
        o_place.I(c + "n", static_cast<int64_t>(v.size()));
        for (int i = 0; i < max; ++i) {
            const Row r = i < static_cast<int>(v.size()) ? v[static_cast<size_t>(i)] : Row{};
            const std::string p = c + std::to_string(i) + ".";
            o_place.T(p + "pic", r.pic);
            o_place.T(p + "big", Resized(r.pic, 64));
            o_place.T(p + "name", r.name);
            o_place.T(p + "sub", r.sub);
            o_place.I(p + "sw", DrawnW(widths, r.sub, 26) > 302 ? 1 : 0);
            const bool lone = r.v.empty() && r.vpic.empty(), live = i < static_cast<int>(v.size());
            o_place.I(p + "nw", live && lone ? 1 : 0);
            o_place.I(p + "nn", live && !lone ? 1 : 0);
            o_place.T(p + "v", r.v);
            o_place.I(p + "v.w", widths.Measure(r.v));
            o_place.T(p + "vpic", r.vpic);
            o_place.I(p + "vpic.on", r.vpic.empty() ? 0 : 1);
            o_place.I(p + "bar", r.bar);
            o_place.I(p + "frac", r.frac);
            o_place.I(p + "dim", r.dim);
            o_place.I(p + "off", r.off);
            o_place.I(p + "face", r.face);
            o_place.I(p + "bell", r.bell);
            o_place.I(p + "bx", r.bell ? -DrawnW(widths, r.sub, 26) : 0);
            o_place.I(p + "bx20", r.bell ? -DrawnW(widths, r.sub, 20) : 0);
        }
    };
    rows("a", ta, a, RowsA);
    rows("b", tb, b, RowsB);
    for (size_t i = 0; i < ring.size(); ++i) {
        const std::string p = "place.ring." + std::to_string(i) + ".";
        o_place.T(p + "mk", ring[i].first);
        o_place.I(p + "on", ring[i].second);
    }
    o_place.key = Mix(0x9ace, static_cast<uint64_t>(kind));
}

}
