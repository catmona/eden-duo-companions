// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_lang.h"
#include "acnh_lang_grammar.h"
#include "acnh_map.h"
#include "acnh_msbt.h"
#include "acnh_romfs.h"

namespace acnh {
using namespace pub;

// WHY: the game's home grid list is seq +0x230; without it the builder's rule (0x2e5d6dc / IsAppInstalled 0x2e5a0e0) is replayed: an unlock flag per app, Nook Miles (6) only while Nook Miles+ (7) is locked, DIY Recipes (3) only while DIY Recipes+ (4) is locked and a recipe is known (LEAD)
std::vector<int> Publisher::InstalledApps(const live::LiveSnapshot& s, bool& from_game) {
    from_game = false;
    std::vector<int> out;
    if (s.phone_ui.ok && s.phone_ui.count > 0) {
        from_game = true;
        return s.phone_ui.ids;
    }
    if (s.app_defs.size() != 18 || !s.flags_ok || !services.catalog)
        return out;
    if (!services.catalog->Table("EventFlagsPlayerParam"))
        return out;
    const auto flag = [&](const std::string& name) -> int {
        const int uid = FlagUid("EventFlagsPlayerParam", name);
        return uid >= 0 && uid <= 0x7ff ? s.event_flags[uid] : 0;
    };
    const auto def = [&](int id) -> const live::LiveSnapshot::AppDef* {
        for (const auto& d : s.app_defs)
            if (d.id == id)
                return &d;
        return nullptr;
    };
    const auto installed = [&](int id) {
        const auto* d = def(id);
        if (!d)
            return false;
        if (d->flag.empty())
            return true;
        if (!flag(d->flag))
            return false;
        if (id == 6 || id == 3) {
            const auto* n = def(id == 6 ? 7 : 4);
            if (!n || n->flag.empty() || flag(n->flag))
                return false;
            if (id == 3)
                return std::any_of(s.recipe_collect.begin(), s.recipe_collect.end(),
                                   [](uint8_t b) { return b != 0; });
        }
        return true;
    };
    for (const auto& d : s.app_defs)
        if (installed(d.id))
            out.push_back(d.id);
    return out;
}

void Publisher::BuildPhone(const live::LiveSnapshot& s) {
    bool from_game = false;
    apps = InstalledApps(s, from_game);
    const int sel = s.phone_open && s.phone_ui.ok ? s.phone_ui.cursor : -1;
    uint64_t key = Mix(0x9605e, static_cast<uint64_t>(lang + 1));
    for (const int id : apps)
        key = Mix(key, static_cast<uint64_t>(id));
    key = Mix(key, (uint64_t(sel + 1) << 8) | from_game);
    if (o_phone.key == key)
        return;
    o_phone.Clear();
    o_phone.key = key;
    o_phone.I("app.n", static_cast<int64_t>(apps.size()));
    for (size_t i = 0; i < apps.size(); ++i) {
        const live::LiveSnapshot::AppDef* d = nullptr;
        for (const auto& x : s.app_defs)
            if (x.id == apps[i])
                d = &x;
        if (!d)
            continue;
        const std::string p = "app." + std::to_string(i) + ".";
        o_phone.T(p + "icon", std::string{Key} + "icon/app/" + std::to_string(d->frame) + "?s=176");
        o_phone.T(p + "name", Msg("LayoutMsg/MenuDevice", d->label));
    }
    app_sel = sel >= 0 && sel < static_cast<int>(apps.size()) ? sel : -1;
    o_phone.I("app.sel", app_sel);
}

void Publisher::DrivePhone(const live::Now& s, Out& o) {
    if (!phone_available)
        pdrv.Drop();
    const std::string press = pdrv.Step(s, s.MayPressPhone(phone_available), live::NowMs());
    o.I("pdrv.pending", press.empty() ? 0 : 1);
    o.I("pdrv.idle", pdrv.Busy() ? 0 : 1);
    for (const char* b : {"a", "b", "x", "zl", "up", "down", "left", "right", "l", "r"})
        o.I(std::string{"pdrv."} + b, press == b ? 1 : 0);
}

}
