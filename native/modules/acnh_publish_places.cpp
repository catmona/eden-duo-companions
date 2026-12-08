// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Map places (v5 slice places, mocks/p3/home-empty, kappn, kappn-island, online, online-visitors, harv, hotel-island):
// where the player is, read from the game, and what Home's right column says there.
//
//   place.kind        0 home, 1 nothing read yet (no save or no island name), 2 Kapp'n at the dock (he talks or stands
//                     in reach), 3 a boat-tour island (stage KappeiIsland), 4 Harv's island (PhotoStudioIsland),
//                     5 the hotel (Happy Home Paradise stages Idr*Hotel* / Hotel*), 6 visiting a friend (shots only:
//                     host or guest is not read), 7 an online session on the island (xs.online)
//   place.away        1 where the island map is not the player's island now (kinds 1, 3, 4, 5, 6): Home covers it
//   place.rib         the ribbon's words away from the island ("Your island" while nothing is read)
//   place.a.*         the right column's first card: title, n, <i>.pic / name / sub / v / vpic / bar / frac / dim / face
//   place.b.*         the second card, the same rows
//   place_bar_*       the bar's first line (BuildEvents sheet 12): "Waiting for the game", "Kapp'n: at the dock"
// Not read (absent, listed in places-REPORT.md): the boat-tour odds, the island type, the gyroids, rocks and critters on
// a boat-tour island, Redd's art, the hotel's guests and rooms, the friend's island and the visitors' islands.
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

constexpr int RowsA = 6, RowsB = 3;

// map13: a row's picture key at `px` (its s=N); the islet on the map column draws the place's pictures larger
std::string Resized(std::string k, int px) {
    const size_t q = k.find("s=");
    if (q == std::string::npos || q == 0 || (k[q - 1] != '?' && k[q - 1] != '&'))
        return k;
    size_t e = q + 2;
    while (e < k.size() && k[e] >= '0' && k[e] <= '9')
        ++e;
    return k.replace(q + 2, e - q - 2, std::to_string(px));
}

// Diagnostics only: `adb shell setprop debug.acnh.place <kind>` shows that place's page (shots); -1 or unset: the game's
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
    int bar = 0, frac = 0, dim = 0, face = 0;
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

// a clock hour 1..24 as the mock writes it: "11 PM", "midnight", "1 AM"
std::string HourWord(int h) {
    if (h == 24 || h == 0)
        return "midnight";
    if (h == 12)
        return "noon";
    return std::to_string(h % 12 ? h % 12 : 12) + (h < 12 ? " AM" : " PM");
}

// a shop's line at the clock (mocks/p3 online): "open until 10 PM", "N min left" / "N h M min left" in its last 3 h,
// "opens at 8 AM" when shut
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

} // namespace

void Publisher::BuildPlace(const live::LiveSnapshot& s) {
    const std::string& st = s.stage_name;
    int kind = 0;
    if (!s.save_ok || s.island_name.empty())
        kind = 1;
    else if (st.find("KappeiIsland") != std::string::npos)
        kind = 3;
    else if (st.find("PhotoStudio") != std::string::npos)
        kind = 4;
    else if (StartsWith(st, "IdrHotel") || StartsWith(st, "Hotel") || st.find("Paradise") != std::string::npos)
        kind = 5;
    else if (s.talk_label == "kpp" || StartsWith(s.talk_near, "kpp"))
        kind = 2;
    else if (xs.online)
        kind = 7;
    if (const int f = ForcedPlace(); f >= 0 && f <= 7)
        kind = f;
    place_kind = kind;

    std::string rib, ta, tb;
    std::vector<Row> a, b;
    place_bar_lab.clear(), place_bar_ic.clear(), place_bar_who.clear();
    const std::string miles = s.miles >= 0 ? Num(s.miles) : std::string{};
    switch (kind) {
    case 1:
        rib = "Your island";
        // home13b: each line fits its tile on one line (three-line text ran out of the tile on the device)
        ta = "On this page"; // places12: the bar says "Waiting for the game"; the list is what Home shows then
        a = {{"module:acnh/ui/icon/island?s=44", "Your residents", "Houses on the map", "", "", 0, 0, 1},
             {Face("slo", 44), "Visitors and shops", "Who is here today", "", "", 0, 0, 1},
             {Menu("PlaneTicket"), "Nook Miles+", "Tasks and miles", "", "", 0, 0, 1}};
        place_bar_lab = "Waiting for the game";
        place_bar_ic = "module:acnh/icon/menu/Timer?s=48";
        break;
    case 2:
        // the fare is Kapp'n's own price (1,000 Nook Miles); the odds of each island are not in the save: absent
        ta = "Boat tour";
        a = {{"module:acnh/ui/icon/milepict?s=44", "A trip", miles.empty() ? "" : "you have " + miles, "1,000",
              "module:acnh/ui/icon/miles?s=30"},
             {Menu("Haniwa"), "Gyroid island", "gyroids to dig up"},
             {Menu("BottleRecipe"), "Produce island", "a recipe in a bottle"},
             {Menu("PltVine"), "Vine island", "vines and moss"},
             {Menu("Fishingrod"), "Rare island", "rare bugs and fish"},
             {Menu("Pear"), "Other islands", "fruit or flowers"}};
        // map14 (r5 kappn): "Money tree / on some islands" sat under "On every island", and the gyroid was said
        // twice ("gyroids to dig up", "dig them up"): the heading says what both rows are, the fragment says what
        // it is for (plant it, water it: a gyroid grows). Icons: a rod for the rare fish, a fruit for fruit islands
        tb = "Also to find";
        b = {{Menu("HaniwaPiece"), "Gyroid fragment", "plant it, water it"},
             {Menu("MoneyBag010"), "Money tree", "on some islands"}};
        place_bar_lab = "Kapp'n: at the dock";
        place_bar_ic = Face("kpp");
        place_bar_who = "kpp";
        break;
    case 3:
        rib = "Boat tour island";
        ta = "Worth doing here";
        a = {{Menu("Haniwa"), "Gyroids", "dig up the cracks"},
             {Menu("HaniwaPiece"), "Gyroid fragment", "buried on every island"},
             {Menu("OreStone"), "Rocks", "stone, clay and iron"},
             {Menu("Net"), "Bugs to catch", "this month's bugs"},
             {Menu("Fishingrod"), "Sea fish to catch", "this month's sea fish"}};
        break;
    case 4: {
        // Harv's plaza (PhotoStudioIsland): the stalls by closing time (acnh_shops.h, the game day's hours), a stall
        // closed while its keeper is today's visitor on the player's island (the save's visitor of the day)
        rib = "Harv's island";
        ta = "Open until";
        struct Stall {
            int shop;
            const char* who;
            const char* sub;
        };
        static constexpr Stall kStall[] = {{6, "Tortimer", "home storage"},     {2, "Kicks", "shoes and bags"},
                                           {3, "Saharah", "rugs and wallpaper"}, {4, "Cyrus", "remakes, with Reese"},
                                           {7, "Redd", "art, 4,980 Bells"}, {5, "Leif", "plants and shrubs"}};
        struct Sorted {
            Row r;
            int order;
        };
        std::vector<Sorted> rows;
        for (const Stall& k : kStall) {
            const std::string lab = NpcLabel(k.who);
            Row r{lab.empty() ? std::string{} : Face(lab), Msg("String/Npc/STR_SNpcName", lab, k.who), k.sub};
            r.face = 1;
            int order = 0;
            if (s.visitor_ok && s.visitor_today > 0 && !lab.empty() && s.visitor_label == lab) {
                r.sub = "on your plaza today", r.v = "closed", r.dim = 1, order = 100000;
            } else if (s.clock_ok) {
                const auto st = shops::At(shops::HoursOf(k.shop, shops::kOrdinance), s.h, s.mi);
                if (st.open)
                    r.v = HourWord(st.hour), order = st.left;
                else
                    r.sub = "opens at " + HourWord(st.hour), r.v = "closed", r.dim = 1, order = 50000;
            } else {
                order = shops::kHours[static_cast<size_t>(k.shop)].close; // no clock: the closing order only
            }
            rows.push_back({std::move(r), order});
        }
        std::stable_sort(rows.begin(), rows.end(), [](const Sorted& x, const Sorted& y) { return x.order < y.order; });
        int open = 0;
        for (auto& r : rows)
            open += r.r.dim ? 0 : 1, a.push_back(std::move(r.r));
        // map13 (judge c11: the bar said the museum on Harv's island): the bar's line is the plaza, as at the dock
        if (s.clock_ok)
            place_bar_lab = open ? std::to_string(open) + (open == 1 ? " stall open at Harv's" : " stalls open at Harv's")
                                 : "Harv's stalls are closed";
        else
            place_bar_lab = "Harv's island";
        place_bar_ic = std::string{Key} + "ui/icon/island?s=48"; // Harv's face is not in the game's face table (device)
        // map13b (FIX13-LEFT harv): Katrina and Harriet sit on the plaza too. Their hours are in no game table this
        // module reads (acnh_shops.h), so their rows give no time (absent, never typed); Katrina's row says whether
        // she has moved in (Land.EventFlag). Redd's art price is on his own row above (one Redd, not three).
        tb = "Also on the plaza";
        {
            const std::string kat = NpcLabel("Katrina"), har = NpcLabel("Harriet");
            const int in = xs.place[live::ExtraSnapshot::Katrina];
            Row k{kat.empty() ? std::string{} : Face(kat, 44), Msg("String/Npc/STR_SNpcName", kat, "Katrina"),
                  in == 0 ? "not on the plaza yet" : "fortunes"};
            k.face = 1, k.dim = in == 0 ? 1 : 0;
            Row h{har.empty() ? std::string{} : Face(har, 44), Msg("String/Npc/STR_SNpcName", har, "Harriet"),
                  "hairstyles"};
            h.face = 1;
            b = {std::move(k), std::move(h)};
        }
        break;
    }
    case 5: {
        // the hotel island: the tourists and the room designs are not read (gap); the Hotel Tickets in the pockets are
        rib = "Hotel";
        // the hotel island: the tourists and the rooms done are not read, so the page is what the player's Hotel
        // Tickets buy here: the souvenir shop (ItemParam price / 100 = tickets) and the room designs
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
            // the name has the whole row, the price under it; a souvenir the player's tickets do not cover is dim
            Row r{std::string{Key} + "icon/item/" + std::to_string(gift[k]) + "?s=44&trim=1",
                  ItemTitle(s, gift[k], 0, false), Num(t) + " Hotel Tickets"};
            r.dim = have >= 0 && have < t ? 1 : 0;
            a.push_back(std::move(r));
        }
        if (a.empty())
            ta.clear();
        // 200 Hotel Tickets for each room designed: the game's constant, no table read holds it (research wave2-web-facts,
        // slice1-places-npcs; mocks/p3/NOTES-mo.md 3.1). places12: designing earns them, so the line says earned, not
        // "enough for N designs" (which read as a price)
        static constexpr int kTicketsPerDesign = 200;
        tb = "Room designs";
        // map13 (judge c11: the bar said the museum at the hotel): the bar's line is the player's tickets here
        place_bar_lab = have >= 0 ? "Hotel Tickets in your pockets: " + Num(have) : "At the hotel";
        place_bar_ic = std::string{Key} + "ui/icon/ticket?s=48";
        b = {{std::string{Key} + "ui/icon/ticket?s=44", "Hotel tickets",
              std::to_string(kTicketsPerDesign) + " earned for each room you design", have >= 0 ? Num(have) : ""}};
        break;
    }
    case 6: {
        // visiting a friend (host or guest is not read: diagnostics only). Their shops keep the game's fixed hours at
        // the clock the game shows; the friend's island name is not read (gap): the ribbon says whose it is
        rib = "A friend's island";
        ta = "Their shops";
        // the shops' own icons as in the mock: Nook's Cranny's leaf (Layout_MenuIcon_Leaf) and Able Sisters' map pin
        // (LMapIconTailor, acnh_map_icons.cpp)
        const std::string kLeaf = Menu("Leaf"), kTailor = std::string{Key} + "map/icon/tailor?s=44";
        const struct {
            int shop;
            const std::string& pic;
            const char* name;
        } kShop[] = {{0, kLeaf, "Nook's Cranny"}, {1, kTailor, "Able Sisters"}};
        for (const auto& k : kShop) {
            Row r{k.pic, k.name};
            if (s.clock_ok) {
                const auto st = shops::At(shops::HoursOf(k.shop, shops::kOrdinance), s.h, s.mi);
                r.sub = ShopLine(st);
                if (!st.open)
                    r.v = "closed", r.dim = 1;
            }
            a.push_back(std::move(r));
        }
        a.push_back({std::string{Key} + "ui/icon/bellc?s=44", "Your wallet", "bells to spend here",
                     s.wallet >= 0 ? Num(s.wallet) : ""});
        // the second card: the pocket spaces free for what the player buys or picks up here (the Checklist line it
        // replaced only said the Checklist is away)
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
        // visitors on the player's island (xs.online): Home stays. How many: the session's players less the host
        // (xs.online_players, the game's own count); unread (-1) adds no number (A85). Names are not in the save.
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
    // home14d (r5 bar-states / home-empty): nothing read yet, so the sea sheet covers the map; its card says what
    // opens there once the game has loaded the island (main: v5h14d_none, need_bind v5.pl.k1)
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
            // the sub (26 px, wrap 302: card x 890 to 1192) takes a second line when its drawn width passes the wrap
            o_place.I(p + "sw", DrawnW(widths, r.sub, 26) > 302 ? 1 : 0);
            // the name is 302 px wide (card x 890 to 1192) when the row has no value or icon on its right, 182 when it has one
            // (patch_v5dayfix2.py: two name labels, one shown by nw, the other by nn)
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
            o_place.I(p + "face", r.face);
        }
    };
    rows("a", ta, a, RowsA);
    rows("b", tb, b, RowsB);
    o_place.key = Mix(0x9ace, static_cast<uint64_t>(kind));
}

} // namespace acnh
