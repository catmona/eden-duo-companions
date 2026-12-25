// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"
#include "acnh_ui_theme.h"

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_map.h"

#include <cctype>
#include <cmath>
#include <string>

namespace acnh {
using namespace pub;

TourPreset pub::FindTourPreset(Catalog* cat, int tour_id, bool boat) {
    TourPreset p;
    const Bcsv* t = cat && tour_id >= 0 ? cat->Table("MysteryTourParam") : nullptr;
    if (!t)
        return p;
    const uint32_t uid = Bcsv::Key("UniqueID", "u16");
    const uint32_t field = Bcsv::Key("MysteryTourFieldUniqueID", "u16");
    const uint32_t item = Bcsv::Key("MysteryTourItemUniqueID", "u16");
    if (!t->Has(uid) || !t->Has(field) || !t->Has(item))
        return p;
    for (size_t r = 0; r < t->Rows(); ++r)
        if (static_cast<int>(t->U(r, uid)) == tour_id && tourwild::TourFits(*t, r, boat)) {
            // WHY: the stage build (3.0.3 main 0x1221ef0) reads this row's MysteryTourFieldUniqueID for Preset%d_Field
            p.field = static_cast<int>(t->U(r, field));
            p.item = static_cast<int>(t->U(r, item));
            break;
        }
    return p;
}

void Publisher::BuildTour(const live::LiveSnapshot& s) {
    const int id = stage::OnTour(s.stage_name) ? s.tour_id : -1;
    const int look = theme::MapLook(s.h >= 19 || s.h <= 4);
    const TourPreset p = FindTourPreset(services.catalog, id, stage::BoatTour(s.stage_name));
    // WHY: the map image is 724 x 928 at the mystery page's sea panel (20, 128), 224 less over a guest's card: patch_r1223fu30.py, _tour, _guest and _land
    constexpr int MapW = 724, PanelX = 20, PanelY = 128;
    const int MapH = mz_guest ? 704 : 928;
    float me_x = 0, me_y = 0, vil_x = 0, vil_y = 0;
    const bool me = p.field >= 0 && s.pos_ok && TourMapPx(s.px, s.pz, MapW, MapH, me_x, me_y);
    std::string vil;
    // WHY: a tour island's villager is the one NNpc on the field; their label is the species and a number (cat02), the special characters' are three letters
    for (const auto& v : s.villagers) {
        const std::string_view l{v.label};
        if (p.field >= 0 && l.size() == 5 && std::isdigit(static_cast<unsigned char>(l[3])) &&
            std::isdigit(static_cast<unsigned char>(l[4])) && TourMapPx(v.x, v.z, MapW, MapH, vil_x, vil_y)) {
            vil = l;
            break;
        }
    }
    uint64_t key = Mix(Mix(0x7041, static_cast<uint64_t>(id + 1)), static_cast<uint64_t>(look * 2 + (mz_guest ? 1 : 0)));
    key = Mix(key, me ? (uint64_t(std::lround(me_x)) << 32 | uint64_t(std::lround(me_y))) + 1 : 0);
    key = Mix(MixStr(key, vil), vil.empty() ? 0 : (uint64_t(std::lround(vil_x)) << 32 | uint64_t(std::lround(vil_y))));
    key = Mix(Mix(key, static_cast<uint64_t>(lang + 2)), static_cast<uint64_t>(p.field + 1) << 32 | static_cast<uint32_t>(p.item + 1));
    if (o_tour.key == key)
        return;
    o_tour.Clear();
    o_tour.key = key;
    o_tour.I("mz.tour.on", p.field >= 0 ? 1 : 0);
    o_tour.I("mz.me.on", me ? 1 : 0);
    o_tour.I("mz.me.x", me ? PanelX + std::lround(me_x) : 0);
    o_tour.I("mz.me.y", me ? PanelY + std::lround(me_y) : 0);
    o_tour.I("mz.vil.on", vil.empty() ? 0 : 1);
    o_tour.I("mz.vil.x", vil.empty() ? 0 : PanelX + std::lround(vil_x));
    o_tour.I("mz.vil.y", vil.empty() ? 0 : PanelY + std::lround(vil_y));
    o_tour.T("mz.vil.mk", vil.empty() ? std::string{Key} + "map/none" : std::string{Key} + "ui/map/marker?c=96&s=50&npc=" + vil);
    o_tour.I("mz.tour.id", id);
    o_tour.I("mz.tour.row", p.field >= 0 ? 1 : 0);
    o_tour.I("mz.tour.field", p.field);
    o_tour.I("mz.tour.item", p.item);
    o_tour.I("mz.map.on", p.field >= 0 ? 1 : 0);
    o_tour.T("mz.map", p.field >= 0 ? std::string{Key} + "map/tour/" + std::to_string(p.field) + (mz_guest ? "?w=724&h=704&cx=24&cy=14" : "?w=724&h=928&cx=16&cy=116") +
                                          (look ? "&n=" + std::to_string(look) : std::string{})
                                    : std::string{Key} + "map/none");
    o_tour.T("mz.sea", p.field >= 0 ? "" : lang == static_cast<int>(Lang::EUde) ? "Die Karte dieser Insel ist nicht bekannt" : "This island's map isn't known");
}

}
