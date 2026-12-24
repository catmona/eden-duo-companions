// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: nothing in the game tells which shelf item the player looks at, so the card shows the whole shelf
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
#include "acnh_goods.h"
#include "acnh_lang.h"
#include "acnh_shops.h"

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {

using namespace pub;

namespace {

constexpr int kShelfN = 4;

std::string Clock(int h) {
    const int c = h % 12 ? h % 12 : 12;
    return std::to_string(c) + (h < 12 || h == 24 ? " AM" : " PM");
}

bool ForcedShop() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    return __system_property_get("debug.acnh.shop", b) > 0 && b[0] == '1';
#else
    return false;
#endif
}

}

bool Publisher::ShopInside(const live::LiveSnapshot& s) {
    return ForcedShop() || (live::SceneStructure(s.stage_name) == 19 && s.stage_name.rfind("IdrMarket", 0) == 0);
}

void Publisher::BuildShopMoment(const live::LiveSnapshot& s) {
    const int st = live::SceneStructure(s.stage_name);
    if (st != 19 && !ForcedShop())
        shop_dismissed = false;
    shop_in = ShopInside(s) && page_read::Cranny(s);
    Catalog* cat = services.catalog;
    o_shop.Clear();
    o_shop.I("shop.on", shop_in && !shop_dismissed && cat && lang >= 0 ? 1 : 0);
    if (!shop_in || !cat || lang < 0)
        return;
    const Lang l = static_cast<Lang>(lang);

    if (s.clock_ok) {
        const auto at = shops::At(shops::HoursOf(0, shops::kOrdinance), s.h, s.mi);
        // WHY: an ordinance keeps the shop open past the fixed table's close, so inside it the line only says it is open now
        o_shop.T("shop.hours", at.open ? "Open until " + Clock(at.hour) : std::string{"Open now"});
    } else {
        o_shop.T("shop.hours", "");
    }
    o_shop.T("shop.wallet", s.wallet >= 0 ? Num(s.wallet) : "");
    {
        const int64_t ww = s.wallet >= 0 ? DrawnW(widths, Num(s.wallet), 26) : 0;
        o_shop.I("shop.hdx", ww > 0 ? std::max<int64_t>(0, 1198 - 1041 - ww) : 0);
    }

    // WHY: ItemParam.ItemKind is the CRC32 of the bare word ("Fruit"); the fish table's art-less rows (uid 136 "Stone") are junk, not a catch
    static const uint32_t kFruit = Crc32("Fruit");
    const auto kind_of = [&](uint16_t id) -> int {
        for (int k = 0; k < 2; ++k)
            for (const auto& c : cat->Critters(k))
                if (c.item == id && !c.res.empty())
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
    o_shop.I("shop.rd.pk", pockets ? 1 : 0);
    o_shop.I("shop.rd.wl", s.wallet >= 0 ? 1 : 0);
    o_shop.I("shop.rd.lk", s.cranny_ok || pockets ? 1 : 0);
    o_shop.T("shop.sell", pockets ? Num(sell) : "");
    o_shop.T("shop.after", pockets && s.wallet >= 0 ? "Wallet after " + Num(s.wallet + sell) : "");
    o_shop.T("shop.after.n", pockets && s.wallet >= 0 ? Num(s.wallet + sell) : "");
    o_shop.T("shop.after.s", pockets && s.wallet >= 0 ? "you have " + Num(s.wallet) + " now" : std::string{});
    o_shop.T("shop.sell.s", pockets ? std::string{"paid at once"} : std::string{});
    o_shop.T("shop.drop", pockets ? Num(sell * 4 / 5) : "");
    o_shop.T("shop.drop.s", pockets ? "paid tomorrow" : "");

    // WHY: turnips sell at this half-day's price, Monday to Saturday
    int64_t price = 0;
    if (s.clock_ok && s.kabu_ok && s.wday >= 1 && s.wday <= 6)
        price = s.kabu[2 + (s.wday - 1) * 2 + (s.h >= 12 ? 1 : 0)];
    if (price >= 10000)
        price = 0;
    o_shop.I("shop.turn.on", price > 0 ? 1 : 0);
    o_shop.I("shop.turn.off", price > 0 ? 0 : 1);
    o_shop.T("shop.turn.txt", price > 0 ? Num(price * turnips) : "");
    o_shop.T("shop.turn.sub", price > 0 ? (turnips > 0 ? Num(turnips) + " turnips at " + Num(price)
                                                       : "None with you \xC2\xB7 " + Num(price) + " each")
                                        : "");

    std::stable_sort(groups.begin(), groups.end(),
                     [](const Group& a, const Group& b) { return a.each * a.count > b.each * b.count; });
    const int nb = std::min<int>(6, static_cast<int>(groups.size()));
    o_shop.I("shop.b.none", pockets && nb == 0 ? 1 : 0);
    std::vector<pub::Good> best;
    for (int i = 0; i < nb; ++i) {
        const Group& g = groups[static_cast<size_t>(i)];
        best.push_back({std::string{Key} + "icon/item/" + std::to_string(g.id) + "?s=96&trim=1", ItemTitle(s, g.id, g.free, false) + (g.count > 1 ? " x" + std::to_string(g.count) : std::string{}),
                        Num(g.each * g.count), {}});
    }
    pub::GoodsTiles(o_shop, widths, "shop.b", {pub::GoodsLow3, pub::GoodsRow2}, pub::GoodsPick(widths, best, pub::GoodsLow3, pub::GoodsRow2), pub::BellW, best);

    // WHY: no cursor or showcase state names the shelf item looked at; the weekday's shelf is the first four of its 22 records at Land.Shop 0x48EF48
    {
        std::array<const live::Item*, kShelfN> on{};
        int have = 0;
        if (s.cranny_ok && s.clock_ok) {
            const int wd = static_cast<int>(((GameDay(s) % 7) + 11) % 7); // WHY: 1970-01-01 was a Thursday; 0 = Sunday
            const auto& shelf = s.stock_cranny[static_cast<size_t>(std::clamp(wd, 0, 6))];
            for (size_t r = 0; r < kShelfN && r < shelf.size(); ++r) // WHY: records 0-3 are the furniture
                if (!shelf[r].Empty())
                    on[static_cast<size_t>(have++)] = &shelf[r];
        }
        const bool shelf_on = have > 0;
        o_shop.I("shop.shelf.on", shelf_on ? 1 : 0);
        o_shop.T("shop.shelf.t", shelf_on ? "On the shelf today" : "");
        std::vector<pub::Good> shelf;
        for (int k = 0; k < have; ++k) {
            const live::Item* it = on[static_cast<size_t>(k)];
            const auto* ci = cat->FindItem(it->id);
            shelf.push_back({std::string{Key} + "icon/item/" + std::to_string(it->id) + "?s=96&trim=1", ItemTitle(s, it->id, it->free, false),
                             ci && ci->price > 0 ? Num(ci->price) : std::string{}, {}});
        }
        pub::GoodsTiles(o_shop, widths, "shop.s", {pub::GoodsShelf4}, pub::GoodsShelf4, pub::BellW, shelf);
        // WHY: with the shelf unread the card keeps what is still true (the shop's stage), under Timmy and Tommy's own photo
        o_shop.I("shop.look.on", shelf_on ? 0 : 1);
        o_shop.T("shop.look.icon", shelf_on ? std::string{} : std::string{Key} + "ui/npcphoto?who=rcm&s=190");
        o_shop.T("shop.look.kind", shelf_on ? "On the Cranny's shelf" : "");
        o_shop.T("shop.look.name", "");
        o_shop.T("shop.look.price", "");
        o_shop.I("shop.look.sell", 0);
        const bool under = shelf_on && pockets && nb <= 3;
        o_shop.I("shop.rule.bot", under ? 1 : 0);
        o_shop.I("shop.rule.head", shelf_on && !under ? 1 : 0);
        o_shop.I("shop.c3y", shelf_on ? 11 : 0);
    }
    // WHY: the save counts neither the days nor the Bells traded for the Cranny's upgrade; Land.Shop level (xs.shop_level_map) is 2 for the first Cranny, 3 the upgraded one
    const int stage = xs.shop_level_map;
    // WHY: the game's words: SP_PublicAnnouncement_10_Rco_Once 132
    if (stage >= 3) {
        o_shop.T("shop.rule.1", "Nook's Cranny is upgraded: a bigger shop,");
        o_shop.T("shop.rule.2", "the most a shop on this island grows to.");
        o_shop.I("shop.rule.dy", 0);
    } else if (stage == 2 && xs.market_construction2 > 0) {
        // WHY: the game shuts the shop the day after the upgrade starts and opens it bigger the day after that
        o_shop.T("shop.rule.1", "Nook's Cranny closes tomorrow for its upgrade");
        o_shop.T("shop.rule.2", "");
        o_shop.I("shop.rule.dy", 15);
    } else {
        o_shop.T("shop.rule.1", "To upgrade Nook's Cranny: open 30 days,");
        o_shop.T("shop.rule.2", "about 200,000 Bells traded, Mabel visited once.");
        o_shop.I("shop.rule.dy", 0);
    }
}

}
