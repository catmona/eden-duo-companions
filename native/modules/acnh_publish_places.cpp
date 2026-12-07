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

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {

using namespace pub;

namespace {

constexpr int RowsA = 6, RowsB = 3;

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
        ta = "Not read yet";
        a = {{"module:acnh/ui/icon/island?s=44", "Your residents", "Their houses on the map", "", "", 0, 0, 1},
             {Face("slo", 44), "Visitors and shops", "Who is here, and until when", "", "", 0, 0, 1},
             {Menu("PlaneTicket"), "Nook Miles+", "Your tasks and their miles", "", "", 0, 0, 1}};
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
             {Menu("StarPiece"), "Rare island", "rare bugs and fish"},
             {Menu("OreStone"), "Other islands", "fruit or flowers"}};
        tb = "On every island";
        b = {{Menu("HaniwaPiece"), "Gyroid fragment", "buried, bring a shovel"},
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
    case 4:
        rib = "Harv's island";
        break;
    case 5:
        rib = "Paradise Planning";
        break;
    case 6:
        place_bar_lab = "Visiting";
        place_bar_ic = Menu("PlaneTicket", 48);
        break;
    case 7:
        place_bar_lab = "Visitors here";
        place_bar_ic = Menu("PlaneTicket", 48);
        break;
    default: break;
    }

    o_place.Clear();
    o_place.I("place.kind", kind);
    o_place.I("place.away", kind == 1 || kind == 3 || kind == 4 || kind == 5 || kind == 6 ? 1 : 0);
    o_place.T("place.rib", rib);
    const auto rows = [&](const char* card, const std::string& title, const std::vector<Row>& v, int max) {
        const std::string c = std::string{"place."} + card + ".";
        o_place.T(c + "title", title);
        o_place.I(c + "n", static_cast<int64_t>(v.size()));
        for (int i = 0; i < max; ++i) {
            const Row r = i < static_cast<int>(v.size()) ? v[static_cast<size_t>(i)] : Row{};
            const std::string p = c + std::to_string(i) + ".";
            o_place.T(p + "pic", r.pic);
            o_place.T(p + "name", r.name);
            o_place.T(p + "sub", r.sub);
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
