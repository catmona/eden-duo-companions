// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Map page, second panel: who is open now (hours in acnh_shops.h, game clock). Facts shop.<i>.*:
//   on / off              panel up and the shop open / closed
//   l0 / l1 / l2          its line's colour: open, an hour or less left, closed
//   name, line, icon, bar texts and pictures; shop.now.x = the bars' time marker
#include <algorithm>
#include <string>

#include "acnh_publish.h"
#include "acnh_publish_detail.h"
#include "acnh_shops.h"

namespace acnh {
using namespace pub;

/// Label of a special character in String/Npc/STR_SNpcName by its English name ("" = not there).
std::string Publisher::NpcLabel(const char* en) {
    if (const auto it = npc_labels.find(en); it != npc_labels.end())
        return it->second;
    const auto t = services.catalog ? services.catalog->Message(Lang::USen, "String/Npc/STR_SNpcName") : nullptr;
    if (!t)
        return {};
    std::string hit;
    for (const auto& [label, text] : t->All())
        if (t->Text(label) == en && (hit.empty() || label < hit)) // the table's order is not fixed
            hit = label;
    return npc_labels[en] = hit;
}

void Publisher::BuildShops(const live::LiveSnapshot& s) {
    const bool ok = s.clock_ok;
    const uint64_t key = (static_cast<uint64_t>(ok ? s.h * 60 + s.mi : 2000) << 16) |
                         (static_cast<uint64_t>(lang + 1) << 8) | (services.catalog ? 2u : 0u) | (map_shops ? 1u : 0u);
    if (o_shops.key == key)
        return;
    o_shops.Clear();
    o_shops.key = key;
    Out& o = o_shops;
    const bool de = lang == static_cast<int>(Lang::EUde);
    const bool up = map_shops;
    o.I("map.shops", up);
    o.I("shop.now.on", up && ok);
    o.I("shop.now.x", ok ? 920 + shops::DayMinute(s.h, s.mi) * 252 / 1440 - 2 : 920);
    const auto hour = [de](int h) {
        return de ? std::to_string(h) + " Uhr"
                  : std::to_string(h % 12 ? h % 12 : 12) + (h < 12 || h == 24 ? " AM" : " PM");
    };
    const auto name = [this](const char* en) {
        const std::string lab = NpcLabel(en);
        return lab.empty() ? std::string{en} : Msg("String/Npc/STR_SNpcName", lab, en);
    };
    static constexpr const char* Who[] = {"", "Mabel", "Kicks", "Saharah", "Cyrus", "Leif", "Tortimer", "Redd"};
    for (int i = 0; i < 8; ++i) {
        const shops::State st = shops::At(shops::HoursOf(i, shops::kOrdinance), s.h, s.mi);
        const bool open = ok && st.open;
        const std::string p = "shop." + std::to_string(i) + ".";
        const std::string label = i ? NpcLabel(Who[i]) : std::string{};
        o.T(p + "name", i == 0   ? std::string{de ? "Nooks Laden" : "Nook's Cranny"}
                        : i == 1 ? std::string{de ? "Schneiderei" : "Able Sisters"}
                        : i == 4 ? name("Cyrus") + (de ? " und " : " and ") + name("Reese")
                                 : name(Who[i]));
        o.T(p + "icon", i == 0          ? std::string{Key} + "ui/map/leaf?s=44"
                        : label.empty() ? std::string{}
                                        : std::string{Key} + "icon/npc/" + label + "?s=48");
        o.T(p + "line", !ok    ? std::string{}
                        : open ? (de ? "bis " : "until ") + hour(st.hour)
                               : (de ? "ab " : "opens ") + hour(st.hour));
        o.T(p + "bar", std::string{Key} + "ui/map/shopbar?w=252&h=10&a=" + std::to_string(st.a) +
                           "&b=" + std::to_string(st.b) + (open ? "&on=1" : ""));
        o.I(p + "on", up && open);
        o.I(p + "off", up && !open);
        o.I(p + "l0", up && open && st.left > 60);
        o.I(p + "l1", up && open && st.left <= 60);
        o.I(p + "l2", up && !open);
    }
}

} // namespace acnh
