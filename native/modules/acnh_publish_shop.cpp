// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The Nook's Cranny moment (mocks/pilot3/shop.png): while the player is inside the shop (SceneStructure 19,
// a stage named IdrMarket*) the bottom screen shows what the pockets fetch at the counter. Its values:
//   shop.on                    1 inside the shop and not sent away with the Island button
//   shop.hours                 "Open until 10 PM" / "Closed · opens 8 AM" (the fixed table in acnh_shops.h)
//   shop.wallet                the pockets wallet, "" when it is not read
//   shop.sell / shop.after     fish, bugs and fruit in the pockets at Nook's price, and the wallet after selling
//   shop.drop                  the drop-off box: 80% of the counter price, paid the next day
//   shop.turn.on/.txt/.sub     the turnips with you at today's price (Monday to Saturday, a price known)
//   shop.b.n, shop.b.<i>.*     the six best sellers, grouped per item: on, icon, name, count ("x2"), txt
//   shop.look.*                the shelf item card: on 0, kind is the shelf line, the item values absent
// Nothing tells which shelf item the player looks at: the looking-at card keeps its labels, the item values absent.
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_field.h"
#include "acnh_lang.h"
#include "acnh_shops.h"

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {

using namespace pub;

namespace {

std::string Clock(int h) {
    const int c = h % 12 ? h % 12 : 12;
    return std::to_string(c) + (h < 12 || h == 24 ? " AM" : " PM");
}

// Diagnostics only: `adb shell setprop debug.acnh.shop 1` acts as if the player stood in the shop (shots while it is
// closed), "" ends it.
bool ForcedShop() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    return __system_property_get("debug.acnh.shop", b) > 0 && b[0] == '1';
#else
    return false;
#endif
}

} // namespace

// Diagnostics only: `adb shell setprop debug.acnh.stale 1` acts as if the pockets read failed (the stale shots).
bool Publisher::StaleForced() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    return __system_property_get("debug.acnh.stale", b) > 0 && b[0] == '1';
#else
    return false;
#endif
}

std::string Publisher::LastRead(int hm) {
    if (hm < 0)
        return "Last read earlier";
    const int h = hm / 60 % 24, m = hm % 60;
    char b[40];
    std::snprintf(b, sizeof b, "Last read at %d:%02d %s", h % 12 == 0 ? 12 : h % 12, m, h < 12 ? "AM" : "PM");
    return b;
}

bool Publisher::ShopInside(const live::LiveSnapshot& s) {
    return ForcedShop() || (live::SceneStructure(s.stage_name) == 19 && s.stage_name.rfind("IdrMarket", 0) == 0);
}

void Publisher::BuildShopMoment(const live::LiveSnapshot& s) {
    const int st = live::SceneStructure(s.stage_name);
    if (st != 19 && !ForcedShop())
        shop_dismissed = false; // a new visit opens it again
    shop_in = ShopInside(s);
    Catalog* cat = services.catalog;
    o_shop.Clear();
    o_shop.I("shop.on", shop_in && !shop_dismissed && cat && lang >= 0 ? 1 : 0);
    if (!shop_in || !cat || lang < 0) {
        shop_read_hm = -1;
        return;
    }
    const Lang l = static_cast<Lang>(lang);
    // stale: the pockets read failed after a good one this visit; the old values stay (faded), the header says when
    const bool good = s.pockets_ok && !StaleForced();
    if (good)
        shop_read_hm = s.clock_ok ? s.h * 60 + s.mi : -2;
    const bool stale = !good && shop_read_hm != -1;
    if (stale) {
        // the snapshot is cleared every tick: the last good read's values are sent again, faded, under the header
        const int64_t on = o_shop.ints.front().second;
        o_shop = o_shop_good;
        o_shop.SetI("shop.on", on);
        o_shop.SetI("shop.stale", 1);
        o_shop.SetT("shop.hours", LastRead(shop_read_hm));
        return;
    }
    o_shop.I("shop.stale", 0);

    // hours: the game day's clock against the fixed Nook's Cranny row
    if (s.clock_ok) {
        const auto at = shops::At(shops::HoursOf(0, shops::kOrdinance), s.h, s.mi);
        o_shop.T("shop.hours", at.open ? "Open until " + Clock(at.hour) : "Closed  \xC2\xB7  opens " + Clock(at.hour));
    } else {
        o_shop.T("shop.hours", "");
    }
    o_shop.T("shop.wallet", s.wallet >= 0 ? Num(s.wallet) : "");

    // what one of an item fetches at the counter, 0 = not fish, bug or fruit
    static const uint32_t kFruit = Crc32("Kind_Fruit");
    const auto kind_of = [&](uint16_t id) -> int { // 0 bug, 1 fish, 2 fruit, -1 other
        for (int k = 0; k < 2; ++k)
            for (const auto& c : cat->Critters(k))
                if (c.item == id)
                    return k;
        const auto* ci = cat->FindItem(id);
        return ci && ci->kind == kFruit ? 2 : -1;
    };
    const auto unit = [&](uint16_t id) -> int64_t {
        const auto* ci = cat->FindItem(id);
        if (!ci || ci->price <= 0)
            return 0;
        return id == s.fruit ? ci->price / 20 : ci->price / 4;
    };

    struct Group {
        uint16_t id;
        int count;
        int64_t each;
        uint32_t free;
    };
    std::vector<Group> groups;
    int64_t sell = 0;
    int turnips = 0;
    const int slots = std::clamp(s.pocket_slots, 0, static_cast<int>(s.pockets.size()));
    for (int i = 0; i < slots; ++i) {
        const live::Item& it = s.pockets[i];
        if (it.Empty())
            continue;
        turnips += field::Turnips(it.id);
        if (kind_of(it.id) < 0)
            continue;
        const int64_t each = unit(it.id);
        const int n = StackCount(*cat, it);
        if (each <= 0 || n <= 0)
            continue;
        sell += each * n;
        auto g = std::find_if(groups.begin(), groups.end(), [&](const Group& x) { return x.id == it.id; });
        if (g == groups.end())
            groups.push_back({it.id, n, each, it.free});
        else
            g->count += n;
    }
    const bool pockets = slots > 0;
    o_shop.T("shop.sell", pockets ? Num(sell) : "");
    o_shop.T("shop.after", pockets && s.wallet >= 0 ? "Wallet after " + Num(s.wallet + sell) : "");
    o_shop.T("shop.drop", pockets ? Num(sell * 4 / 5) : "");

    // turnips: this half-day's price, Monday to Saturday
    int64_t price = 0;
    if (s.clock_ok && s.kabu_ok && s.wday >= 1 && s.wday <= 6)
        price = s.kabu[2 + (s.wday - 1) * 2 + (s.h >= 12 ? 1 : 0)];
    if (price >= 10000)
        price = 0;
    o_shop.I("shop.turn.on", price > 0 ? 1 : 0);
    o_shop.I("shop.turn.off", price > 0 ? 0 : 1); // the two-tile layout
    o_shop.T("shop.turn.txt", price > 0 ? Num(price * turnips) : "");
    o_shop.T("shop.turn.sub", price > 0 ? (turnips > 0 ? Num(turnips) + " turnips at " + Num(price)
                                                       : "None with you \xC2\xB7 " + Num(price) + " each")
                                        : "");

    // the six best: all of each item together, highest total first
    std::stable_sort(groups.begin(), groups.end(),
                     [](const Group& a, const Group& b) { return a.each * a.count > b.each * b.count; });
    const int nb = std::min<int>(6, static_cast<int>(groups.size()));
    o_shop.I("shop.b.n", nb);
    o_shop.I("shop.b.none", pockets && nb == 0 ? 1 : 0); // not read: no line, never a guess
    for (int i = 0; i < 6; ++i) {
        const std::string p = "shop.b." + std::to_string(i) + ".";
        if (i >= nb) {
            o_shop.I(p + "on", 0);
            o_shop.T(p + "icon", "");
            o_shop.T(p + "name", "");
            o_shop.T(p + "count", "");
            o_shop.T(p + "txt", "");
            o_shop.I(p + "cx", 0);
            continue;
        }
        const Group& g = groups[static_cast<size_t>(i)];
        o_shop.I(p + "on", 1);
        o_shop.T(p + "icon", std::string{Key} + "icon/item/" + std::to_string(g.id) + "?s=96&trim=1");
        const std::string nm = ItemTitle(s, g.id, g.free, false);
        o_shop.T(p + "name", nm);
        // "x2" follows the name: its drawn width at the 26 px size + 10, capped to the slot. The design hides the count
        // of 1; an unmeasured name (width 0) leaves it out too, so it is never drawn over the name at the line start
        const int64_t nw = DrawnW(widths, nm, 26);
        const bool cnt = g.count > 1 && nw > 0;
        o_shop.I(p + "cx", cnt ? std::min<int64_t>(nw + 10, 230) : 0);
        o_shop.T(p + "count", cnt ? "x" + std::to_string(g.count) : "");
        o_shop.T(p + "txt", Num(g.each * g.count));
    }

    // looking at: the Cranny's shelf. Nothing reads which shelf item the player looks at, so the card shows the shelf's
    // own stock instead (the weekday's 22 records, Land.Shop 0x48EF48, shops7): one piece after another every 3 s, each
    // with its name and its buying price, under the kind line "On the Cranny's shelf". The wallet line stays beneath.
    // Without the save's stock the card keeps its labels with the item's values absent, as before (FIX-shop-stale 1).
    {
        const live::Item* pick = nullptr;
        size_t have = 0;
        if (s.cranny_ok && s.clock_ok) {
            const int wd = static_cast<int>(((GameDay(s) % 7) + 11) % 7); // 1970-01-01 was a Thursday; 0 = Sunday
            const auto& shelf = s.stock_cranny[static_cast<size_t>(std::clamp(wd, 0, 6))];
            std::array<const live::Item*, live::M::StockCrannyN> on{};
            for (const auto& it : shelf)
                if (!it.Empty())
                    on[have++] = &it;
            if (have)
                pick = on[static_cast<size_t>(live::NowMs() / 3000 % have)];
        }
        const auto* ci = pick ? cat->FindItem(pick->id) : nullptr;
        const int64_t price = ci && ci->price > 0 ? ci->price : 0;
        o_shop.I("shop.look.on", pick ? 1 : 0);
        o_shop.T("shop.look.icon", pick ? std::string{Key} + "icon/item/" + std::to_string(pick->id) + "?s=190&trim=1"
                                        : std::string{});
        o_shop.T("shop.look.kind", "On the Cranny's shelf");
        o_shop.T("shop.look.name", pick ? ItemTitle(s, pick->id, pick->free, false) : std::string{});
        o_shop.T("shop.look.price", price ? Num(price) : std::string{});
        o_shop.I("shop.look.sell", price ? 1 : 0); // no price: the wallet takes the price's line
    }
    // the Cranny's upgrade rule, as the game's rule (the save counts neither the days nor the Bells traded; Nookipedia,
    // Nook's Cranny): shown while no item is looked at, with no bar and no counter
    o_shop.T("shop.rule.1", "To upgrade Nook's Cranny: open 30 days,");
    o_shop.T("shop.rule.2", "about 200,000 Bells traded, Mabel visited once.");
    o_shop_good = o_shop;
}

} // namespace acnh
