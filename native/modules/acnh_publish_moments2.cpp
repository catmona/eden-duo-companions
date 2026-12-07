// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The v5 home2set moments (context/mocks/p3/chest.png .. music.png, p3_home2.py geometry): one page "home2" (ui.pg
// 70, h-home2set/patch_v5home2set.py) that opens by itself for a moment around the island and lays out the module's
// m2.* values. Which moment (m2.on):
//   1 chest           storage at home (no storage-menu probe yet: diagnostics only)
//   2 cooking         the kitchen, apple recipes (no kitchen probe yet: diagnostics only)
//   3 remake          the workbench (no probe yet: diagnostics only)
//   5 airport         a talk with Orville at the desk (talk label "dod")
//   6 nook-office     a talk with Tom Nook (talk label "rco")
//   7 music           a talk with K.K. ("tkkA")
//   8 quest-visitor   a talk with Gulliver ("gul")
// (4, the villager's house, is not built: the house a stage belongs to is not read.)
// Diagnostics: `adb shell setprop debug.acnh.m2 <n>` shows moment n, "" ends it.
// Values (every one the game's, read now, or "" and drawn absent):
//   m2.title / m2.plate / m2.subx / m2.sub      the title plate (as wide as the title) and the subtitle after it
//   m2.pic (an item, 190 px) or m2.photo (the NPC's Layout_NpcBromide picture at its 256 px)
//   m2.kicon + m2.kx, m2.kind, m2.name          the kind line (an icon before it moves it m2.kx), the name
//   m2.band, m2.bicon, m2.btxt                  the band under the name (its card key carries its colour)
//   m2.f<k>.l/.lx/.i/.ix/.v/.vx (k 0, 1)        the facts line: label, icon, value and their x offsets
//   m2.p1 / m2.p1t / m2.p1n                     section 1: its pill, title and note
//   m2.t2 / m2.t3, m2.t<k>.lab/.i/.v/.vx/.s      two or three tiles: label, icon, value, its x offset, line under it
//   m2.p2 / m2.p2t / m2.p2n / m2.p2e            section 2: pill, title, note, the line when the list is empty
//   m2.g2 / m2.g3, m2.g<j>.on/.i/.n/.b/.v/.vx/.q the list (2 or 3 columns, up to 6): icon, name, Bells bag, value, quiet
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_lang.h"

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {

using namespace pub;

namespace {

int ForcedMoment() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.m2", b) > 0 && b[0] >= '1' && b[0] <= '8')
        return b[0] - '0';
#endif
    return 0;
}

int MomentOfTalk(const std::string& who) {
    if (who == "dod")
        return 5;
    if (who == "rco")
        return 6;
    if (who == "tkkA" || who == "tkk")
        return 7;
    if (who == "gul")
        return 8;
    return 0;
}

const char* const kTitles[] = {"", "Storage", "Cooking", "Customize", "", "Airport", "Resident Services",
                               "K.K. Slider", "Gulliver"};

constexpr const char* kGreen = "2f7a5e";

} // namespace

int Publisher::Moment2Of(const live::LiveSnapshot& s) const {
    if (const int f = ForcedMoment())
        return f;
    (void)s;
    return MomentOfTalk(m2_who);
}

void Publisher::BuildMoments2(const live::LiveSnapshot& s) {
    const int want = Moment2Of(s);
    if (want != m2_was)
        m2_dismissed = false; // another moment (or none, then the next) opens again
    m2_was = want;
    Catalog* cat = services.catalog;
    const bool on = want > 0 && !m2_dismissed && cat && lang >= 0;
    m2_scr = want > 0 && cat && lang >= 0 ? want : 0;
    Out& o = o_m2;
    o.Clear();
    o.I("m2.on", on ? want : 0);
    if (!on)
        return;
    const Lang l = static_cast<Lang>(lang);
    const std::string ui = std::string{Key} + "ui/";
    const auto icon = [&](uint16_t id, int px) {
        return std::string{Key} + "icon/item/" + std::to_string(id) + "?s=" + std::to_string(px) + "&trim=1";
    };
    const auto name_of = [&](uint16_t id, uint32_t free = 0) {
        return GameCase(s, "LayoutMsg/MainScreen", "0101", cat->PocketItemName(l, id, free, false));
    };
    const auto w26 = [&](const std::string& t) { return static_cast<int>(widths.Measure(t)) * 4 / 10; };
    const auto w34 = [&](const std::string& t) { return static_cast<int>(widths.Measure(t)) * 6 / 10; };
    const auto w44 = [&](const std::string& t) { return static_cast<int>(widths.Measure(t)) * 7 / 10; };
    const auto by_label = [&](std::string_view lab) -> uint16_t {
        static std::unordered_map<std::string, uint16_t> ids;
        if (ids.empty())
            for (const auto& it : cat->Items())
                if (!it.label.empty())
                    ids.emplace(it.label, it.id);
        const auto f = ids.find(std::string{lab});
        return f == ids.end() ? 0 : f->second;
    };
    const int slots = std::clamp(s.pocket_slots, 0, static_cast<int>(s.pockets.size()));
    const auto in_pockets = [&](uint16_t id) {
        int n = 0;
        for (int i = 0; i < slots; ++i)
            if (!s.pockets[i].Empty() && s.pockets[i].id == id)
                n += StackCount(*cat, s.pockets[i]);
        return n;
    };
    const auto sell_of = [&](uint16_t id) -> int64_t {
        const auto* ci = cat->FindItem(id);
        return ci && ci->price > 0 ? ci->price / 4 : 0;
    };
    const std::string bell34 = ui + "icon/bellc?s=34", bell44 = ui + "icon/bellc?s=44", bell26 = ui + "icon/bellc?s=26";
    const std::string mile34 = ui + "icon/milepict?s=34", mile44 = ui + "icon/milepict?s=44";

    // the frame: the plate as wide as the title, the subtitle after it
    const auto title = [&](const std::string& t, const std::string& sub) {
        const int pw = std::clamp(w44(t) + 64, 160, 880);
        o.T("m2.title", t);
        o.T("m2.plate", ui + "nameplate?w=" + std::to_string(pw) + "&h=88&c=" + kGreen + "&cw=900");
        o.I("m2.subx", pw);
        o.T("m2.sub", sub);
    };
    const auto look = [&](const std::string& pic, const std::string& photo, const std::string& kicon,
                          const std::string& kind, const std::string& name) {
        o.T("m2.pic", pic);
        o.T("m2.photo", photo);
        o.T("m2.kicon", kicon);
        o.I("m2.kx", kicon.empty() ? 0 : 40);
        o.T("m2.kind", kind);
        o.T("m2.name", name);
    };
    // band: 0 none, 1 total, 2 done, 3 alert
    const auto band = [&](int type, const std::string& bicon, const std::string& txt) {
        static const char* const cols[] = {"", "f6efd8", "dcebd2", "fbe3c6"};
        o.T("m2.band", type > 0 && !txt.empty() ? ui + "card?w=872&h=64&r=18&c=" + cols[type] : std::string{});
        o.T("m2.bicon", type > 0 && !txt.empty() ? bicon : std::string{});
        o.T("m2.btxt", type > 0 ? txt : std::string{});
        o.I("m2.bx", bicon.empty() ? -38 : 0);
    };
    struct Fact {
        std::string l, i, v;
    };
    const auto facts = [&](std::vector<Fact> fs) {
        int x = 0;
        for (size_t k = 0; k < 2; ++k) {
            const std::string p = "m2.f" + std::to_string(k) + ".";
            const Fact f = k < fs.size() && !fs[k].v.empty() ? fs[k] : Fact{};
            o.T(p + "l", f.l);
            o.I(p + "lx", x);
            const int lw = f.l.empty() ? 0 : w34(f.l) + 10;
            o.T(p + "i", f.i);
            o.I(p + "ix", x + lw);
            const int iw = f.i.empty() ? 0 : 40;
            o.T(p + "v", f.v);
            o.I(p + "vx", x + lw + iw);
            if (!f.v.empty())
                x += lw + iw + w34(f.v) + 36;
        }
    };
    const auto pill = [&](const char* n, const std::string& t, const std::string& note) {
        const std::string p = std::string{"m2."} + n;
        o.T(p, t.empty() ? std::string{} : ui + "nameplate?w=" + std::to_string(std::clamp(w34(t) + 48, 120, 700)) +
                                               "&h=56&c=" + kGreen + "&cw=700");
        o.T(p + "t", t);
        o.T(p + "n", note);
        o.I(p + "on", t.empty() ? 0 : 1);
    };
    struct Tile {
        std::string lab, i, v, s;
    };
    const auto tiles = [&](std::vector<Tile> ts) {
        o.I("m2.t2", ts.size() == 2 ? 1 : 0);
        o.I("m2.t3", ts.size() == 3 ? 1 : 0);
        for (size_t k = 0; k < 3; ++k) {
            const std::string p = "m2.t" + std::to_string(k) + ".";
            const Tile t = k < ts.size() ? ts[k] : Tile{};
            o.T(p + "lab", t.lab);
            o.T(p + "i", t.i);
            o.T(p + "v", t.v);
            o.I(p + "vx", t.i.empty() ? -56 : 0);
            o.T(p + "s", t.s);
        }
    };
    struct Row {
        std::string i, n, b, v, q;
    };
    const auto list = [&](int cols, std::vector<Row> rs, const std::string& empty) {
        const int n = std::min<int>(6, static_cast<int>(rs.size()));
        o.I("m2.g2", cols == 2 ? 1 : 0);
        o.I("m2.g3", cols == 3 ? 1 : 0);
        o.T("m2.p2e", n == 0 ? empty : std::string{});
        for (int j = 0; j < 6; ++j) {
            const std::string p = "m2.g" + std::to_string(j) + ".";
            const Row r = j < n && j < cols * 2 ? rs[j] : Row{};
            o.I(p + "on", j < n && j < cols * 2 ? 1 : 0);
            o.I("m2.c2." + std::to_string(j), cols == 2 && j < n && j < 4 ? 1 : 0);
            o.I("m2.c3." + std::to_string(j), cols == 3 && j < n ? 1 : 0);
            o.T(p + "i", r.i);
            o.T(p + "n", r.n);
            o.T(p + "b", r.b);
            o.T(p + "v", r.v);
            o.I(p + "vx", r.b.empty() ? -34 : 0);
            o.T(p + "q", r.q);
        }
    };

    const auto Plural = [&](int64_t n, const char* one, const char* many) {
        return Num(n) + " " + (n == 1 ? one : many);
    };
    const std::string wallet = s.wallet >= 0 ? Num(s.wallet) : "", miles = s.miles >= 0 ? Num(s.miles) : "";
    switch (want) {
    case 1: { // storage at home: the pockets item under the cursor and what the storage holds of it
        title(kTitles[1], "In your house");
        struct Have {
            uint16_t id;
            uint32_t free;
            int pockets, room, home;
        };
        std::vector<Have> hv;
        for (int i = 0; i < slots; ++i) {
            const live::Item& it = s.pockets[i];
            if (it.Empty())
                continue;
            const auto* ci = cat->FindItem(it.id);
            const int mx = ci ? ci->stack_max : 0;
            if (mx <= 1)
                continue;
            auto h = std::find_if(hv.begin(), hv.end(), [&](const Have& x) { return x.id == it.id; });
            if (h == hv.end())
                hv.push_back({it.id, it.free, 0, 0, 0}), h = hv.end() - 1;
            const int n = StackCount(*cat, it);
            h->pockets += n;
            h->room += std::max(0, mx - n);
        }
        for (const live::Item& it : s.chest)
            if (!it.Empty())
                for (auto& h : hv)
                    if (h.id == it.id)
                        h.home += StackCount(*cat, it);
        int at = -1;
        if (s.bag_cursor >= 0 && s.bag_cursor < slots && !s.pockets[s.bag_cursor].Empty())
            for (size_t k = 0; k < hv.size(); ++k)
                if (hv[k].id == s.pockets[s.bag_cursor].id)
                    at = static_cast<int>(k);
        if (at < 0)
            for (size_t k = 0; k < hv.size() && at < 0; ++k)
                if (hv[k].home > 0)
                    at = static_cast<int>(k);
        if (at < 0 && !hv.empty())
            at = 0;
        const bool chest_read = !s.chest.empty();
        if (at < 0) {
            look("", "", "", "In your storage at home", "Nothing that stacks in your pockets");
            band(0, "", "");
            facts({});
            pill("p1", "", "");
            tiles({});
        } else {
            const Have& h = hv[static_cast<size_t>(at)];
            const auto* ci = cat->FindItem(h.id);
            const int mx = ci ? ci->stack_max : 0;
            const std::string nm = name_of(h.id, h.free);
            look(icon(h.id, 190), "", ui + "icon/storage?s=30", "In your storage at home", nm);
            band(1, ui + "icon/pocket?s=36",
                 chest_read ? "You have " + Num(h.pockets + h.home) + ": " + Num(h.pockets) + " in your pockets, " +
                                  Num(h.home) + " at home"
                            : "You have " + Num(h.pockets) + " in your pockets");
            const int64_t sell = sell_of(h.id);
            facts({{"Stacks of", "", Num(mx)}, {"Nook's buys", bell34, sell > 0 ? Num(sell) : ""}});
            const int take = chest_read ? std::min(h.room, h.home) : 0;
            pill("p1", chest_read ? (take > 0 && take == h.home ? "If you take all " + Num(take) + " out"
                                                                : "If you take " + Num(take) + " out")
                                  : "If you take some out",
                 "");
            const int after = h.pockets + take;
            const int stacks = mx > 0 ? (after + mx - 1) / mx : 0;
            const int room_after = stacks * mx - after;
            tiles({{"Your pocket stack", "", Num(after) + " of " + Num(stacks * mx),
                    room_after == 0 ? "a full stack" : "room for " + Num(room_after) + " more"},
                   {"Left at home", "", chest_read ? Num(h.home - take) : "",
                    !chest_read ? "" : h.home - take > 0 ? "in your storage" : "none left"}});
        }
        pill("p2", "Stacks with room", "what you can take from home");
        std::vector<Row> rs;
        for (const Have& h : hv)
            if (h.room > 0 && h.home > 0) {
                const int k = std::min(h.room, h.home);
                rs.push_back({icon(h.id, 52), name_of(h.id, h.free) + " x" + Num(h.pockets), "",
                              (k == h.home ? "take all " : "take ") + Num(k), ""});
            }
        list(3, rs, chest_read ? "No stack in your pockets has room for more from home" : "Storage is not read yet");
        break;
    }
    case 2: { // cooking: the apple recipes and the apples in the pockets
        title(kTitles[2], "At your kitchen");
        static const uint32_t kCooking = Crc32("Cooking");
        static const uint32_t kFruit = Crc32("Fruit"); // ItemParam.ItemKind holds the CRC32 of the bare kind name
        const auto& recipes = cat->Recipes();
        uint16_t apple = 0;
        const Catalog::Recipe* tart = nullptr;
        for (const auto& r : recipes)
            if (r.item == 13947) // FtrTartApple (ItemParam 13947): the apple dish the mock shows
                tart = &r;
        if (tart)
            for (const auto& [m, n] : tart->materials)
                if (const auto* ci = cat->FindItem(m); ci && ci->kind == kFruit)
                    apple = m;
        const int apples = apple ? in_pockets(apple) : 0;
        const auto can = [&](const Catalog::Recipe& r) {
            int c = 1 << 20;
            for (const auto& [m, n] : r.materials)
                c = std::min(c, n > 0 ? in_pockets(m) / n : c);
            return c == (1 << 20) ? 0 : c;
        };
        if (!tart || !apple) {
            look("", "", "", "", "The apple recipes are not read");
            band(0, "", "");
            facts({});
            pill("p1", "", "");
            tiles({});
            list(3, {}, "");
            pill("p2", "", "");
            break;
        }
        int need = 1;
        for (const auto& [m, n] : tart->materials)
            if (m == apple)
                need = std::max<int>(1, n);
        const int n_tart = can(*tart);
        look(icon(tart->item, 190), "", "", "Dish \xC2\xB7 from your apple recipes", name_of(tart->item));
        band(1, icon(apple, 36),
             "Takes " + Num(need) + " " + (need == 1 ? "apple" : "apples") + ": you have " + Num(apples) +
                 ", enough for " + Num(apples / need));
        const int64_t sell = sell_of(tart->item);
        facts({{"Nook's buys", bell34, sell > 0 ? Num(sell) : ""}});
        pill("p1", n_tart > 0 ? "If you cook all " + Num(n_tart) : "If you cook one", "");
        const int64_t asell = sell_of(apple);
        tiles({{"Apples used", "", Num(std::max(1, n_tart) * need), "of " + Num(apples) + " in your pockets"},
               {"Nook's buys them all", sell > 0 ? bell44 : "", sell > 0 ? Num(sell * std::max(1, n_tart)) : "",
                asell > 0 ? "the apples: " + Num(asell * apples) : ""}});
        std::vector<Row> rs;
        for (const auto& r : recipes) {
            if (r.data_type != kCooking)
                continue;
            if (std::none_of(r.materials.begin(), r.materials.end(), [&](const auto& m) { return m.first == apple; }))
                continue;
            const int c = can(r);
            std::string needs;
            if (c == 0)
                for (const auto& [m, n] : r.materials)
                    if (in_pockets(m) < n)
                        needs += (needs.empty() ? "needs " : ", ") + name_of(m);
            rs.push_back({icon(r.item, 52), name_of(r.item), "", c > 0 ? "cook " + Num(c) : "", c > 0 ? "" : needs});
        }
        std::stable_sort(rs.begin(), rs.end(), [](const Row& a, const Row& b) { return !a.v.empty() && b.v.empty(); });
        pill("p2", "Apple recipes",
             rs.size() > 6 ? "6 of the game's " + Num(static_cast<int64_t>(rs.size())) : "every one the game has");
        list(3, rs, "No apple recipes");
        break;
    }
    case 3: { // the workbench: customization kits in the pockets
        title(kTitles[3], "At your workbench");
        const uint16_t kit = by_label("RemakeKit");
        const int kits = kit ? in_pockets(kit) : 0;
        look(kit ? icon(kit, 190) : "", "", "", "In your pockets", kit ? name_of(kit) : "Customization kits are not read");
        band(kit ? 1 : 0, ui + "icon/pocket?s=36", "You have " + Plural(kits, "kit", "kits") + " in your pockets");
        const int64_t sell = kit ? sell_of(kit) : 0;
        facts({{"Nook's buys", bell34, sell > 0 ? Num(sell) : ""}});
        pill("p1", "", "");
        tiles({});
        pill("p2", "", "");
        list(2, {}, "");
        break;
    }
    case 5: { // Orville at the desk: the Nook Miles Tickets in the pockets
        title(kTitles[5], "Orville at the desk");
        const uint16_t tk = by_label("MilePlaneTicket");
        const int t = tk ? in_pockets(tk) : 0;
        look(tk ? icon(tk, 190) : "", "", "", "Ticket \xC2\xB7 in your pockets",
             tk ? name_of(tk) : "Nook Miles Tickets are not read");
        band(tk ? 1 : 0, ui + "icon/pocket?s=36",
             t > 0 ? "You have " + Num(t) + ": a trip to a mystery island each" : "No tickets in your pockets");
        facts({{"Nook Miles", mile34, miles}});
        pill("p1", t > 0 ? "If you fly now" : "Your Nook Miles", "");
        if (t > 0)
            tiles({{"Tickets after", "", Num(t - 1), t - 1 > 0 ? "in your pockets" : "none left"},
                   {"Your Nook Miles", mile44, miles, "for more at the Nook Stop"}});
        else
            tiles({{"Tickets", "", "0", "get one at the Nook Stop"}, {"Your Nook Miles", mile44, miles, ""}});
        pill("p2", "", "");
        list(3, {}, "");
        break;
    }
    case 6: { // Tom Nook's desk: the bank, the wallet, the Miles and what storage holds
        title(kTitles[6], "Tom Nook's desk");
        look("", ui + "npcphoto?who=rco", "", "With Tom Nook", "Your money");
        band(0, "", "");
        facts({{"In the bank", bell34, s.bank >= 0 ? Num(s.bank) : ""}});
        pill("p1", "What you have", "");
        tiles({{"In the bank", bell44, s.bank >= 0 ? Num(s.bank) : "", "at the ATM"},
               {"In your wallet", bell44, wallet, "bank it at the ATM"},
               {"Nook Miles", mile44, miles, "for the Nook Stop"}});
        int stored = 0;
        for (const live::Item& it : s.chest)
            stored += it.Empty() ? 0 : 1;
        pill("p2", s.chest.empty() ? "" : "Items stored at home", "");
        std::vector<Row> rs;
        if (!s.chest.empty())
            rs.push_back({ui + "icon/storage?s=52", "In your storage", "", Num(stored) + " of " + Num(static_cast<int64_t>(s.chest.size())), ""});
        list(2, rs, "");
        break;
    }
    case 7: { // K.K.: the records in the game and in the pockets
        title(kTitles[7], "Plays on Saturday");
        static const uint32_t kMusic = Crc32("Music");
        int songs = 0;
        for (const auto& it : cat->Items())
            songs += it.kind == kMusic ? 1 : 0;
        look("", ui + "npcphoto?who=tkkA", "", "Singer \xC2\xB7 at the plaza", "K.K. Slider");
        const bool sat = s.clock_ok && s.wday == 6;
        band(sat ? 3 : 1, "", sat ? "He plays tonight from 6 PM" : "He plays on Saturday from 6 PM");
        facts({{"Records in the game", "", songs > 0 ? Num(songs) : ""}});
        pill("p1", "Songs", "");
        const int days = s.clock_ok ? (6 - s.wday + 7) % 7 : -1;
        tiles({{"Records in the game", "", songs > 0 ? Num(songs) : "", "K.K. songs and more"},
               {"K.K.'s next show", "", days < 0 ? "" : days == 0 ? "Tonight" : days == 1 ? "Tomorrow" : "Saturday",
                days > 1 ? "in " + Num(days) + " days" : ""}});
        pill("p2", "Records in your pockets", "Nook's buys");
        std::vector<Row> rs;
        for (int i = 0; i < slots; ++i) {
            const live::Item& it = s.pockets[i];
            const auto* ci = it.Empty() ? nullptr : cat->FindItem(it.id);
            if (!ci || ci->kind != kMusic)
                continue;
            const int64_t sell = sell_of(it.id);
            rs.push_back({icon(it.id, 52), name_of(it.id, it.free), sell > 0 ? bell26 : "", sell > 0 ? Num(sell) : "",
                          sell > 0 ? "" : "cannot be sold"});
        }
        list(3, rs, "No records in your pockets");
        break;
    }
    case 8: { // Gulliver on the beach: the communicator parts
        title(kTitles[8], "On your beach");
        const uint16_t part = by_label("JohnnyQuest1"); // ItemParam 2381, the communicator part
        const int parts = part ? in_pockets(part) : 0;
        look("", ui + "npcphoto?who=gul", "", "Visitor \xC2\xB7 on your beach", "Gulliver");
        band(1, part ? icon(part, 36) : "", "Dig up his communicator parts on the beach");
        const int64_t sell = part ? sell_of(part) : 0;
        facts({{"Nook's buys a part", bell34, sell > 0 ? Num(sell) : ""}});
        pill("p1", "His parts", "");
        tiles({{"Parts in your pockets", part ? icon(part, 44) : "", part ? Num(parts) : "", "give them to him"},
               {"Time left", "", "Today", "he leaves when the day ends at 5 AM"}});
        pill("p2", "", "");
        list(3, {}, "");
        break;
    }
    default:
        break;
    }
}

} // namespace acnh
