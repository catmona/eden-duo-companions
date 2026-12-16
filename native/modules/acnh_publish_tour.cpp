// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"
#include "acnh_ui_theme.h"

#include "acnh_bcsv.h"
#include "acnh_catalog.h"

namespace acnh {
using namespace pub;

TourPreset pub::FindTourPreset(Catalog* cat, int tour_id) {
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
        if (static_cast<int>(t->U(r, uid)) == tour_id) {
            // WHY: the stage build (3.0.3 main 0x1221ef0) reads this row's MysteryTourFieldUniqueID for Preset%d_Field
            p.field = static_cast<int>(t->U(r, field));
            p.item = static_cast<int>(t->U(r, item));
            break;
        }
    return p;
}

void Publisher::BuildTour(const live::LiveSnapshot& s) {
    const int id = s.stage_name.starts_with("MysteryTour") ? s.tour_id : -1;
    const int look_now = theme::Active();
    const int look = look_now == 1 ? 2 : look_now == 2 ? 3 : (s.h >= 19 || s.h <= 4 || look_now == 3) ? 1 : 0;
    const uint64_t key = Mix(Mix(0x7041, static_cast<uint64_t>(id + 1)), static_cast<uint64_t>(look));
    if (o_tour.key == key)
        return;
    o_tour.Clear();
    o_tour.key = key;
    const TourPreset p = FindTourPreset(services.catalog, id);
    o_tour.I("mz.tour.id", id);
    o_tour.I("mz.tour.row", p.field >= 0 ? 1 : 0);
    o_tour.I("mz.tour.field", p.field);
    o_tour.I("mz.tour.item", p.item);
    o_tour.I("mz.map.on", p.field >= 0 ? 1 : 0);
    o_tour.T("mz.map", p.field >= 0 ? std::string{Key} + "map/tour/" + std::to_string(p.field) + "?w=752&h=928" +
                                          (look ? "&n=" + std::to_string(look) : std::string{})
                                    : std::string{Key} + "map/none");
}

}
