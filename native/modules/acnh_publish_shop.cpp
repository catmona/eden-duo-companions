// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The Nook's Cranny moment (mocks/pilot3/shop.png): while the player is inside the shop (SceneStructure 19,
// a stage named IdrMarket*) the bottom screen shows what the pockets fetch at the counter. Its values:
//   shop.on                    1 inside the shop and not sent away with the Island button
//   shop.hours                 "Open until 10 PM" / "Open now" past the fixed table's close (acnh_shops.h)
//   shop.wallet                the pockets wallet, "" when it is not read
//   shop.sell / shop.after     fish, bugs and fruit in the pockets at Nook's price, and the wallet after selling
//   shop.drop                  the drop-off box: 80% of the counter price, paid the next day
//   shop.turn.on/.txt/.sub     the turnips with you at today's price (Monday to Saturday, a price known)
//   shop.b.n, shop.b.<i>.*     the six best sellers, grouped per item: on, icon, name, count ("x2"), txt
//   shop.b.<i>.cx2/l2          a count after the price (it does not fit after the name), a name on two lines
//   shop.shelf.on/.t, shop.s.<k>.{on,icon,name,txt,px}  today's shelf: four pieces of furniture with buying prices
//   shop.look.*, shop.rule.*   the old shelf card (on 0, kind and the upgrade rule) while the shelf is not read;
//                              shop.rule.bot puts the rule in the best sellers' free second row beside the shelf
// Nothing tells which shelf item the player looks at: the card shows the whole shelf, still, never one item at a time.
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

constexpr int kShelfN = 4; // the shelf card's pieces (patch_v5shop9 SHELF_N)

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
    // shops10 (lab3: the stale shot drew nothing): the forced stale with no earlier good read this visit used to fall
    // through to a fresh page; with pockets read it now builds the page and marks it stale at the end (shot only)
    const bool force_stale = StaleForced() && s.pockets_ok && shop_read_hm == -1;
    const bool good = s.pockets_ok && (!StaleForced() || force_stale);
    if (good)
        shop_read_hm = s.clock_ok ? s.h * 60 + s.mi : -2;
    const bool stale = !good && shop_read_hm != -1;
    if (stale) {
        // the snapshot is cleared every tick: the last good read's values are sent again, faded, under the header
        const int64_t on = o_shop.ints.front().second;
        o_shop = o_shop_good;
        o_shop.SetI("shop.on", on);
        o_shop.SetI("shop.stale", 1);
        o_shop.SetT("shop.hours", "Old figures, l" + LastRead(shop_read_hm).substr(1));  // shops10: alert ink in the manifest
        return;
    }
    o_shop.I("shop.stale", 0);

    // hours: the game day's clock against the fixed Nook's Cranny row
    if (s.clock_ok) {
        const auto at = shops::At(shops::HoursOf(0, shops::kOrdinance), s.h, s.mi);
        // the player stands inside, so the shop is open: an ordinance keeps it open past the fixed row's close (owner
        // 12-07 shot 015 read "Closed" inside at 10:43 PM), so past the row the line only says it is open now
        o_shop.T("shop.hours", at.open ? "Open until " + Clock(at.hour) : std::string{"Open now"});
    } else {
        o_shop.T("shop.hours", "");
    }
    o_shop.T("shop.wallet", s.wallet >= 0 ? Num(s.wallet) : "");

    // what one of an item fetches at the counter, 0 = not fish, bug or fruit
    // shops10: ItemParam.ItemKind is the CRC32 of the bare word ("Fruit", acnh_publish_moments2); "Kind_Fruit" matched
    // nothing, so fruit was never counted. The fish table's extra rows without art (uid 136 "Stone", the junk a rod
    // pulls up) are no catch: Stone x24 was summed as fish under "tools and materials kept" (judge b03)
    static const uint32_t kFruit = Crc32("Fruit");
    const auto kind_of = [&](uint16_t id) -> int { // 0 bug, 1 fish, 2 fruit, -1 other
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
            o_shop.I(p + "cx2", 0);
            o_shop.I(p + "l2", 0);
            continue;
        }
        const Group& g = groups[static_cast<size_t>(i)];
        o_shop.I(p + "on", 1);
        o_shop.T(p + "icon", std::string{Key} + "icon/item/" + std::to_string(g.id) + "?s=96&trim=1");
        const std::string nm = ItemTitle(s, g.id, g.free, false);
        o_shop.T(p + "name", nm);
        // "x2" follows the name: its drawn width at the 26 px size + 10. The design hides the count of 1; an unmeasured
        // name (width 0) leaves it out too, so it is never drawn over the name at the line start. shop9 (owner 12-07):
        // a name wider than GridNameW takes two lines (l2) and its price line moves under them; a count that does not
        // fit after the name goes after the price (cx2 = the price's drawn width + 10), never over the next column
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

    // looking at: the Cranny's shelf. Nothing reads which shelf item the player looks at (no cursor pin; the showcase
    // states carry no item, states.log 12-07 22:43), so the card shows today's shelf itself: the weekday's four pieces of
    // furniture (the first four of its 22 records, Land.Shop 0x48EF48, shops7), side by side with their names and
    // buying prices, all at once and still (owner 12-07: no cycling). Without the save's stock the old card stays: its
    // labels with the item's values absent and the upgrade rule (FIX-shop-stale 1).
    {
        std::array<const live::Item*, kShelfN> on{};
        int have = 0;
        if (s.cranny_ok && s.clock_ok) {
            const int wd = static_cast<int>(((GameDay(s) % 7) + 11) % 7); // 1970-01-01 was a Thursday; 0 = Sunday
            const auto& shelf = s.stock_cranny[static_cast<size_t>(std::clamp(wd, 0, 6))];
            for (size_t r = 0; r < kShelfN && r < shelf.size(); ++r) // records 0-3: the furniture
                if (!shelf[r].Empty())
                    on[static_cast<size_t>(have++)] = &shelf[r];
        }
        const bool shelf_on = have > 0;
        o_shop.I("shop.shelf.on", shelf_on ? 1 : 0);
        o_shop.T("shop.shelf.t", shelf_on ? "On the shelf today" : "");
        // shops10 (judge b03: "First-anniversary cake" was set smaller to fit one line): a name wider than its cell
        // (270) takes two lines at the one name size. Then the whole row makes room: the pictures move up 10, every
        // price moves down 20, a one-line name sits in the middle of the two-line space (+5), a two-line one at -10
        bool row2 = false;
        for (int k = 0; k < have; ++k)
            row2 = row2 || DrawnW(widths, ItemTitle(s, on[static_cast<size_t>(k)]->id, on[static_cast<size_t>(k)]->free,
                                                    false), 26) > NameFits(270);
        o_shop.I("shop.s.yr", row2 ? -10 : 0);
        o_shop.I("shop.s.yp", row2 ? 20 : 0);
        for (int k = 0; k < kShelfN; ++k) {
            const std::string p = "shop.s." + std::to_string(k) + ".";
            const live::Item* it = k < have ? on[static_cast<size_t>(k)] : nullptr;
            const bool two = it && DrawnW(widths, ItemTitle(s, it->id, it->free, false), 26) > NameFits(270);
            o_shop.I(p + "yn", !row2 ? 0 : two ? -10 : 5);
            const auto* ci = it ? cat->FindItem(it->id) : nullptr;
            const int64_t pr = ci && ci->price > 0 ? ci->price : 0;
            const std::string tx = pr ? Num(pr) : std::string{};
            o_shop.I(p + "on", it ? 1 : 0);
            o_shop.T(p + "icon", it ? std::string{Key} + "icon/item/" + std::to_string(it->id) + "?s=96&trim=1"
                                    : std::string{});
            o_shop.T(p + "name", it ? ItemTitle(s, it->id, it->free, false) : std::string{});
            o_shop.T(p + "txt", tx);
            // the price line (bell 23 + 8 + the price at 34 px) centred under the picture: its left edge from the centre
            o_shop.I(p + "px", pr ? -(31 + DrawnW(widths, tx, 34)) / 2 : 0);
        }
        // the old single-item card: only while the shelf is not read (look.on 0 keeps its values absent)
        o_shop.I("shop.look.on", 0);
        o_shop.T("shop.look.icon", "");
        o_shop.T("shop.look.kind", "On the Cranny's shelf");
        o_shop.T("shop.look.name", "");
        o_shop.T("shop.look.price", "");
        o_shop.I("shop.look.sell", 0);
        // the upgrade rule: in the old card's place without the shelf; with it, in the best sellers' card when its
        // second row is free (three groups or fewer), so the card has no empty band (owner shot 015)
        o_shop.I("shop.rule.bot", shelf_on && nb <= 3 ? 1 : 0);
    }
    // the Cranny's upgrade rule, as the game's rule (the save counts neither the days nor the Bells traded; Nookipedia,
    // Nook's Cranny), with no bar and no counter
    // shops10 (judge b06: the rule was the same whatever the shop): the shop's stage (Land.Shop level, the map's
    // xs.shop_level_map: 2 the first Cranny, 3 the upgraded one) picks the line; a renovation under way says so
    const int stage = xs.shop_level_map;
    if (stage >= 3) {
        o_shop.T("shop.rule.1", "Nook's Cranny is upgraded: two floors,");
        o_shop.T("shop.rule.2", "the most a shop on this island grows to.");
    } else if (stage == 2 && xs.market_construction2 > 0) {
        o_shop.T("shop.rule.1", "Nook's Cranny is being upgraded:");
        o_shop.T("shop.rule.2", "it opens again with two floors tomorrow.");
    } else {
        o_shop.T("shop.rule.1", "To upgrade Nook's Cranny: open 30 days,");
        o_shop.T("shop.rule.2", "about 200,000 Bells traded, Mabel visited once.");
    }
    o_shop_good = o_shop;
    if (force_stale) {
        o_shop.SetI("shop.stale", 1);
        o_shop.SetT("shop.hours", "Old figures, l" + LastRead(shop_read_hm).substr(1));  // shops10: alert ink in the manifest
    }
}

} // namespace acnh
