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
    // WHY: the pockets, wallet and shelf are read on every page every tick, so a read that fails for longer than hold::SaveGapMs is absent, never an earlier copy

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
    o_shop.I("shop.rd.lk", s.cranny_ok ? 1 : 0);
    o_shop.T("shop.sell", pockets ? Num(sell) : "");
    o_shop.T("shop.after", pockets && s.wallet >= 0 ? "Wallet after " + Num(s.wallet + sell) : "");
    o_shop.T("shop.after.n", pockets && s.wallet >= 0 ? Num(s.wallet + sell) : "");
    o_shop.T("shop.after.s", pockets && s.wallet >= 0 ? "you have " + Num(s.wallet) + " now" : std::string{});
    o_shop.T("shop.sell.s", pockets ? std::string{"paid at once"} : std::string{});
    o_shop.T("shop.drop", pockets ? Num(sell * 4 / 5) : "");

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
    o_shop.I("shop.b.n", nb);
    o_shop.I("shop.b.none", pockets && nb == 0 ? 1 : 0);
    for (int i = 0; i < 6; ++i) {
        const std::string p = "shop.b." + std::to_string(i) + ".";
        if (i >= nb) {
            o_shop.I(p + "on", 0);
            o_shop.T(p + "icon", "");
            o_shop.T(p + "name", "");
            o_shop.T(p + "count", "");
            o_shop.T(p + "txt", "");
            o_shop.I(p + "cx", 0);
            o_shop.I(p + "cx2", 0);
            o_shop.I(p + "l2", 0);
            continue;
        }
        const Group& g = groups[static_cast<size_t>(i)];
        o_shop.I(p + "on", 1);
        o_shop.T(p + "icon", std::string{Key} + "icon/item/" + std::to_string(g.id) + "?s=96&trim=1");
        const std::string nm = ItemTitle(s, g.id, g.free, false);
        o_shop.T(p + "name", nm);
        const std::string tx = Num(g.each * g.count), ct = "x" + std::to_string(g.count);
        const int64_t nw = DrawnW(widths, nm, 26), cw = DrawnW(widths, ct, 26), tw = DrawnW(widths, tx, 34);
        const bool cnt = g.count > 1 && nw > 0, two = nw > NameFits(GridNameW),
                   low = cnt && (two || nw + 10 + cw > NameFits(GridNameW));
        o_shop.I(p + "cx", cnt && !low ? nw + 10 : 0);
        o_shop.I(p + "cx2", low && tw > 0 ? tw + 10 : 0);
        o_shop.I(p + "l2", two ? 1 : 0);
        o_shop.T(p + "count", cnt ? ct : "");
        o_shop.T(p + "txt", tx);
    }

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
        constexpr int kC0 = 186, kDx = 289, kGap = 24, kL = 45, kR = 1195;
        std::array<std::string, kShelfN> nm{};
        std::array<int, kShelfN> nw{}; // WHY: the device draws text up to 6% wider than measured (NameFits)
        for (int k = 0; k < have; ++k) {
            nm[static_cast<size_t>(k)] = ItemTitle(s, on[static_cast<size_t>(k)]->id, on[static_cast<size_t>(k)]->free, false);
            nw[static_cast<size_t>(k)] = DrawnW(widths, nm[static_cast<size_t>(k)], 26) * 100 / 94;
        }
        std::array<bool, kShelfN> two{};
        bool row2 = false;
        for (int k = 0; k < have; ++k) {
            const int w = nw[static_cast<size_t>(k)], c = kC0 + k * kDx;
            const auto side = [&](int j) { return j < 0 || j >= have ? 0 : std::min(nw[static_cast<size_t>(j)], 270) / 2; };
            const int lb = k == 0 ? kL : c - kDx + side(k - 1) + kGap, rb = k == kShelfN - 1 ? kR : c + kDx - side(k + 1) - kGap;
            const bool one = w <= 270 || (w <= 340 && c - w / 2 >= lb && c + w / 2 <= rb);
            two[static_cast<size_t>(k)] = !one;
            row2 = row2 || !one;
        }
        o_shop.I("shop.s.yr", row2 ? -16 : 0);
        o_shop.I("shop.s.yp", row2 ? 22 : 0);
        for (int k = 0; k < kShelfN; ++k) {
            const std::string p = "shop.s." + std::to_string(k) + ".";
            const live::Item* it = k < have ? on[static_cast<size_t>(k)] : nullptr;
            const bool two_k = it && two[static_cast<size_t>(k)];
            o_shop.I(p + "yn", !row2 ? 0 : two_k ? -8 : 8);
            const auto* ci = it ? cat->FindItem(it->id) : nullptr;
            const int64_t pr = ci && ci->price > 0 ? ci->price : 0;
            const std::string tx = pr ? Num(pr) : std::string{};
            o_shop.I(p + "on", it ? 1 : 0);
            o_shop.T(p + "icon", it ? std::string{Key} + "icon/item/" + std::to_string(it->id) + "?s=96&trim=1"
                                    : std::string{});
            std::string name = it ? nm[static_cast<size_t>(k)] : std::string{};
            if (two_k) {
                for (size_t sp = name.rfind(' '); sp != std::string::npos && sp > 0; sp = name.rfind(' ', sp - 1))
                    if (DrawnW(widths, name.substr(0, sp), 26) * 100 / 94 <= 270) { name[sp] = '\n'; break; }
            }
            o_shop.T(p + "name", name);
            o_shop.T(p + "txt", tx);
            o_shop.I(p + "px", pr ? -(31 + DrawnW(widths, tx, 34)) / 2 : 0);
        }
        // WHY: with the shelf unread the card keeps what is still true (the shop's stage), under Timmy and Tommy's own photo
        o_shop.I("shop.look.on", shelf_on ? 0 : 1);
        o_shop.T("shop.look.icon", shelf_on ? std::string{} : std::string{Key} + "ui/npcphoto?who=rcm&s=190");
        o_shop.T("shop.look.kind", shelf_on ? "On the Cranny's shelf" : "");
        o_shop.T("shop.look.name", "");
        o_shop.T("shop.look.price", "");
        o_shop.I("shop.look.sell", 0);
        o_shop.I("shop.rule.bot", shelf_on && nb <= 3 ? 1 : 0);
    }
    // WHY: the save counts neither the days nor the Bells traded for the Cranny's upgrade; Land.Shop level (xs.shop_level_map) is 2 for the first Cranny, 3 the upgraded one
    const int stage = xs.shop_level_map;
    // WHY: the game's words: SP_PublicAnnouncement_10_Rco_Once 132
    if (stage >= 3) {
        o_shop.T("shop.rule.1", "Nook's Cranny is upgraded: a bigger shop,");
        o_shop.T("shop.rule.2", "the most a shop on this island grows to.");
    } else if (stage == 2 && xs.market_construction2 > 0) {
        // WHY: the game shuts the shop the day after the upgrade starts and opens it bigger the day after that
        o_shop.T("shop.rule.1", "Nook's Cranny closes tomorrow for its upgrade");
        o_shop.T("shop.rule.2", "");
    } else {
        o_shop.T("shop.rule.1", "To upgrade Nook's Cranny: open 30 days,");
        o_shop.T("shop.rule.2", "about 200,000 Bells traded, Mabel visited once.");
    }
}

}
