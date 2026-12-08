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
// (4, the villager's house, has no moment of its own: the save's NpcHouseList owner of the house stage opens the talk
// page's "At home" card (house1, acnh_publish_scene.cpp) with the save's Friendship and talked-today rows, save11a.)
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
#include "acnh_msbt.h"
#include "acnh_remake.h"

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

// shops14b: a colour's game name ("Light blue", "Black") as RGB for a swatch disc; "" when no word is known
std::string SwatchRgb(std::string name) {
    for (char& c : name)
        c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    static const std::pair<const char*, const char*> kTwo[] = {
        {"light blue", "8CC8F0"}, {"dark blue", "2C3E8C"}, {"light brown", "C8A070"}, {"dark brown", "5A3A22"},
        {"light green", "A6D67A"}, {"dark green", "2F6B3A"}, {"light pink", "F6BED2"}};
    for (const auto& [k, v] : kTwo)
        if (name.find(k) != std::string::npos)
            return v;
    static const std::pair<const char*, const char*> kOne[] = {
        {"black", "2A2A2A"}, {"white", "F4F1E8"}, {"gray", "9A9A9A"},   {"grey", "9A9A9A"},  {"silver", "C0C4C8"},
        {"gold", "D4AF37"},  {"red", "D23C32"},   {"orange", "EE8A2A"}, {"yellow", "F2D23C"}, {"green", "5AAA46"},
        {"blue", "3C6ED2"},  {"purple", "8C50B4"}, {"pink", "F08CB4"},  {"beige", "E6D2AA"}, {"brown", "8B5A2B"},
        {"natural", "D8B88A"}, {"navy", "24306A"}, {"mint", "9EE0C0"}, {"aqua", "5CC8D0"}};
    std::string word;
    for (size_t i = 0; i <= name.size(); ++i) {
        if (i < name.size() && name[i] >= 'a' && name[i] <= 'z') {
            word += name[i];
            continue;
        }
        for (const auto& [k, v] : kOne)
            if (word == k)
                return v;
        word.clear();
    }
    return {};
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
                               "K.K. Slider", "Visitor"};

constexpr const char* kGreen = "2f7a5e";

} // namespace

int Publisher::Moment2Of(const live::LiveSnapshot& s) const {
    if (const int f = ForcedMoment())
        return f;
    // the game's own menus (probe1 2026-12-07, signals-RESEARCH.md): storage at home is the player in cMenuWait with
    // the camera still on the room (the pockets move it to cItemMenu, the phone to cSmaphoMenu); customizing at the
    // workbench is cFtrWorkbenchThinking with the camera in cItemMenu; cooking is the player's cCooking (a guess:
    // seen only in the state table). The room only: outdoors the tool ring and the reactions ring are ALSO the player in
    // cMenuWait with the camera on cNormalField (acnh_bag_live.cpp:835-838, LIVE round 7), so cNormalField was the tool
    // ring opening the Storage screen (owner A93, Dec 8); storage was only ever tested at home (cNormalRoom)
    if (s.player_ok && s.camera_ok && !s.phone_open) {
        const std::string& p = s.player.name;
        const std::string& c = s.camera.name;
        if (p == "cMenuWait" && c == "cNormalRoom")
            return 1;
        if (p == "cCooking")
            return 2;
        if (p == "cFtrWorkbenchThinking" && c == "cItemMenu")
            return 3;
    }
    // Tom Nook's desk: the player sits on the chair in front of it (IdrOffice01, x about 140-150) and the talk runs as
    // cDemoSitSpeak with no talker label (owner's walk 12-07, states.log 22:45:23-22:45:37): the same page as the talk
    // he starts himself (talk=rco). An emotion during the sit-down keeps it
    if (s.player_ok && live::SceneStructure(s.stage_name) == 20) {
        const std::string& p = s.player.name;
        if (p.rfind("cChairSit", 0) == 0 || p == "cChairStandupAction" || p == "cDemoSitSpeak" ||
            (p == "cEmotionEffectAction" && m2_was == 6))
            return 6;
    }
    if (NookStopAt(s))
        return 0; // the terminal is the shop page's (page_priority NookStop), not Tom Nook's desk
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
    // the item's own big art first (Layout_FtrIcon_ / Layout_CookingIcon_ <res>), else its pocket icon
    const auto art = [&](uint16_t id, int px) {
        return std::string{Key} + "icon/itemart/" + std::to_string(id) + "?s=" + std::to_string(px) + "&trim=1";
    };
    const auto lower = [](std::string t) {
        for (char& c : t)
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char>(c - 'A' + 'a');
        return t;
    };
    const auto name_of = [&](uint16_t id, uint32_t free = 0) {
        return ItemTitle(s, id, free, false);
    };
    const auto w26 = [&](const std::string& t) { return DrawnW(widths, t, 26); }; // the type table scale
    const auto w34 = [&](const std::string& t) { return DrawnW(widths, t, 34); }; // the type table scale
    const auto w44 = [&](const std::string& t) { return DrawnW(widths, t, 44); }; // the type table scale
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
    // the Nook Miles ticket of the shop list (LBtnListShopBtn Icon_Mile_S^t, mocks/home.py), not the pale menu mark
    const std::string mile34 = ui + "icon/miles?s=34", mile44 = ui + "icon/miles?s=44";
    // the look card keeps its size round the hero picture (nook-office's Tom Nook at 256): a not-read band or
    // facts line drops out, the card stays. kicon40: a 40 px kicker icon (nook-office's house)
    bool band_face = false; // band_face: the band icon in a round white disc (music, K.K.)
    std::string kicon40;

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
        // a 40 px kicker icon (kicon40, nook-office's house) moves the words 48 px, the 30 px one 40
        o.I("m2.kx", !kicon40.empty() ? 48 : kicon.empty() ? 0 : 40);
        o.T("m2.kind", kind);
        o.T("m2.name", name);
    };
    // band: 0 none, 1 total, 2 done, 3 alert
    // r3-p-mo.py BANDS day fills (total, done, alert), radius 22; m2.bk<type> picks the words' colour
    const auto band = [&](int type, const std::string& bicon, const std::string& txt) {
        static const char* const cols[] = {"", "fbe9b8", "dcefd9", "fbe3d2"};
        const bool on = type > 0 && type < 4 && !txt.empty();
        o.T("m2.band", on ? ui + "card?w=872&h=64&r=22&c=" + cols[type] : std::string{});
        o.T("m2.bicon", on ? bicon : std::string{});
        o.T("m2.btxt", on ? txt : std::string{});
        // p3_home2.py faces: a 46 px disc centred x+P+26, the words at x+P+68 (bx 12); the face moves 6 px with it
        o.I("m2.bx", bicon.empty() ? -38 : band_face ? 12 : 0);
        o.I("m2.bf", on && band_face && !bicon.empty() ? 1 : 0);
        o.I("m2.bix", band_face ? 6 : 0);
        for (int k = 1; k <= 3; ++k)
            o.I("m2.bk" + std::to_string(k), on && type == k ? 1 : 0);
    };
    // gap: a value with no game source (p3_home2.py has one): the label and icon stay, the value is absent and the
    // next fact starts 48 px after them (FIX-home2-r3 airport); a fact with no gap mark and no value drops out
    struct Fact {
        std::string l, i, v;
        bool gap = false;
    };
    const auto facts = [&](std::vector<Fact> fs) {
        int x = 0;
        for (size_t k = 0; k < 2; ++k) {
            const std::string p = "m2.f" + std::to_string(k) + ".";
            const Fact f = k < fs.size() && (!fs[k].v.empty() || fs[k].gap) ? fs[k] : Fact{};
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
            else if (f.gap) // the label's end (or the 30 px icon's) and 48 px
                x += (f.i.empty() ? lw - 10 : lw + 30) + 48;
        }
    };
    bool p2_on = false;
    bool band_gap = false;
    int list_n = 0;
    const auto pill = [&](const char* n, const std::string& t, const std::string& note) {
        const std::string p = std::string{"m2."} + n;
        o.T(p, t.empty() ? std::string{} : ui + "nameplate?w=" + std::to_string(std::clamp(w34(t) + 48, 120, 700)) +
                                               "&h=56&c=" + kGreen + "&cw=700");
        o.T(p + "t", t);
        o.T(p + "n", note);
        if (p == "m2.p1")
            o.I(p + "on", t.empty() ? 0 : 1);
        else // section 2's card height is picked by what it shows, after the switch (m2.p2on / p2w / p2l)
            p2_on = !t.empty();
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
        std::string i, n, b, v, q, nc;
    };
    // cur: the row with the gold focus ring (-1 none)
    const auto list = [&](int cols, std::vector<Row> rs, const std::string& empty, int cur = -1) {
        const int n = std::min<int>(6, static_cast<int>(rs.size()));
        list_n = n;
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
            o.T(p + "nc", r.nc);
            o.I("m2.r2." + std::to_string(j), cols == 2 && j < n && j < 4 && j == cur ? 1 : 0);
            o.I("m2.r3." + std::to_string(j), cols == 3 && j < n && j == cur ? 1 : 0);
        }
    };
    // section 2 as one wide tile (nook-office) or five slots (Gulliver); published once after the switch
    Tile wide{};
    struct Slot {
        std::string i, w;
        bool found = false;
    };
    std::vector<Slot> slot_row;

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
        const bool on_cursor = at >= 0; // else the first stack storage also holds
        if (at < 0)
            for (size_t k = 0; k < hv.size() && at < 0; ++k)
                if (hv[k].home > 0)
                    at = static_cast<int>(k);
        if (at < 0 && !hv.empty())
            at = 0;
        const bool chest_read = !s.chest.empty();
        int chest_n = 0;
        for (const live::Item& it : s.chest)
            chest_n += it.Empty() ? 0 : 1;
        const int chest_cap = house::Cap(s);
        if (at < 0) {
            look("", "", ui + "icon/storage?s=30", "Under your pockets cursor", "Nothing that stacks in your pockets");
            band(0, "", "");
            facts({});
            pill("p1", "", "");
            tiles({});
        } else {
            const Have& h = hv[static_cast<size_t>(at)];
            const auto* ci = cat->FindItem(h.id);
            const int mx = ci ? ci->stack_max : 0;
            const std::string nm = name_of(h.id, h.free);
            // shops13 (r4): the pockets kicker carries the pocket mark (it had the storage box)
            look(icon(h.id, 190), "", ui + "icon/pocket?s=30", on_cursor ? "Under your pockets cursor" : "In your pockets", nm);
            // shops13 (r4): the count said once ("You have 30: 30 in your pockets, 0 in storage" said 30 twice)
            // shops14b (r5 M15: pockets x3, storage x5): the band says where the rest is in other words
            band(1, "",
                 !chest_read   ? "You carry " + Num(h.pockets)
                 : h.home == 0 ? std::string{"None of it is put away at home"}
                               : "You carry " + Num(h.pockets) + ", and " + Num(h.home) + " more are put away");
            const int64_t sell = sell_of(h.id);
            facts({{"Stacks of", "", Num(mx)}, {"Nook's buys", bell34, sell > 0 ? Num(sell) : ""}});
            const int take = chest_read ? std::min(h.room, h.home) : 0;
            // places11 (b08): never "if you take 0 out": with nothing to take the pill says why
            pill("p1", !chest_read     ? "Your pocket stacks"
                       : take > 0      ? (take == h.home ? "If you take all " + Num(take) + " out"
                                                         : "If you take " + Num(take) + " out")
                       : h.home > 0    ? "Your stack is full"
                                       : "Your stack and your storage",
                 "");
            const int after = h.pockets + take;
            const int stacks = mx > 0 ? (after + mx - 1) / mx : 0;
            const int room_after = stacks * mx - after;
            // shops14b (r5 M15: "Stacks of 254" then "30 of 254"): the stack size is said once, in the facts
            tiles({{take > 0 ? "You will carry" : "Your stack", icon(h.id, 44), Num(after),
                    room_after == 0 ? "a full stack" : "room for " + Num(room_after) + " more"},
                   // with nothing to take, the storage itself (its items against its capacity) in place of "0, none left"
                   chest_read && take > 0
                       ? Tile{"Left at home", ui + "icon/storage?s=44", Num(h.home - take),
                              h.home - take > 0 ? "from " + Num(h.home) : "none left"}
                   : chest_read ? Tile{"Put away", ui + "icon/storage?s=44", Num(chest_n),
                                       chest_cap > 0 ? "of " + Num(chest_cap) + " spaces" : ""}
                                : Tile{"Room in them", icon(h.id, 44), Num(h.room), h.room ? "more fit" : "all full"}});
        }
        std::vector<Row> rs;
        int ring = -1; // shops13 (r4): the gold ring marks the hero's own row, none when it is not listed
        for (const Have& h : hv)
            if (h.room > 0 && h.home > 0) {
                if (at >= 0 && h.id == hv[static_cast<size_t>(at)].id)
                    ring = static_cast<int>(rs.size());
                const int k = std::min(h.room, h.home);
                rs.push_back({icon(h.id, 52), name_of(h.id, h.free) + " x" + Num(h.pockets), "",
                              (k == h.home ? "take all " : "take ") + Num(k), ""});
            }
        // places11 (b08): no stack to top up: the list shows what storage holds instead of an empty card
        // shops14b (r5 M19: six unrelated x1 items, icons of mixed sizes): the things that stack, as the hero
        // does, the biggest piles first
        const bool topup = !rs.empty();
        if (!topup && chest_read) {
            std::vector<std::pair<uint16_t, uint32_t>> kinds;
            std::vector<int> counts;
            for (const live::Item& it : s.chest) {
                if (it.Empty())
                    continue;
                size_t k = 0;
                while (k < kinds.size() && kinds[k].first != it.id)
                    ++k;
                if (const auto* ki = cat->FindItem(it.id); !ki || ki->stack_max <= 1)
                    continue;
                if (k == kinds.size())
                    kinds.push_back({it.id, it.free}), counts.push_back(0);
                counts[k] += StackCount(*cat, it);
            }
            std::vector<size_t> ord(kinds.size());
            for (size_t k = 0; k < ord.size(); ++k)
                ord[k] = k;
            std::stable_sort(ord.begin(), ord.end(), [&](size_t a, size_t b) { return counts[a] > counts[b]; });
            for (const size_t k : ord) {
                if (at >= 0 && kinds[k].first == hv[static_cast<size_t>(at)].id)
                    ring = static_cast<int>(rs.size());
                rs.push_back({icon(kinds[k].first, 52), name_of(kinds[k].first, kinds[k].second), "",
                              "x" + Num(counts[k]), ""});
            }
        }
        pill("p2", topup ? "Stacks with room" : chest_read && !rs.empty() ? "Biggest piles at home" : "Stacks with room", "");
        list(3, rs, chest_read ? (chest_n ? "Nothing that stacks is put away" : "Your storage is empty") : "Open a storage page to match it to your pockets", ring < 6 ? ring : -1);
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
            look("", "", "", "", ""); // not read: nothing shows (only what is true now)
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
        look(art(tart->item, 190), "", "", "Dish \xC2\xB7 cooked at the kitchen", name_of(tart->item));
        // places11 (b08): "enough for" counts every material, and names the ones missing (it counted the apples only)
        std::vector<std::string> lack;
        for (const auto& [m, n] : tart->materials)
            if (m != apple && in_pockets(m) < n)
                lack.push_back(lower(name_of(m)));
        std::string short_of; // "flour and sugar", "flour, sugar and butter"
        for (size_t k = 0; k < lack.size(); ++k)
            short_of += (k == 0 ? "" : k + 1 == lack.size() ? " and " : ", ") + lack[k];
        // shops13 (r4): what is missing is said once, in the "Still to get" tile
        // shops14b (r5: "Takes 1 apple" read as the whole recipe): the band counts the other materials too
        const int others = static_cast<int>(tart->materials.size()) - 1;
        band(1, icon(apple, 40),
             Num(need) + " " + (need == 1 ? "apple" : "apples") +
                 (others > 0 ? " and " + Plural(others, "more material", "more materials") : std::string{}) +
                 ": you have " + Num(apples) + (apples == 1 ? " apple" : " apples") +
                 (n_tart > 0 || lack.empty() ? ", enough for " + Num(n_tart) : ""));
        const int64_t sell = sell_of(tart->item);
        facts({{"Nook's buys one", bell34, sell > 0 ? Num(sell) : ""}});
        // shops13 (r4): with none to cook the section says what one still needs (it promised "If you cook one" of a
        // dish that cannot be cooked); the gain counts every material's price, not the apples' only
        pill("p1", n_tart > 0 ? "If you cook all " + Num(n_tart) : "To cook one", "");
        int64_t mat_sell = 0; // what the materials of one dish sell for
        bool mat_ok = true;
        for (const auto& [m, n] : tart->materials) {
            const int64_t v = sell_of(m);
            mat_ok = mat_ok && v > 0;
            mat_sell += v * n;
        }
        const int cooked = std::max(1, n_tart);
        const int used = cooked * need;
        const int64_t dish = sell * cooked, raw = mat_sell * cooked;
        const Tile gain{dish >= raw ? "Cooking adds" : "Cooking loses", sell > 0 && mat_ok ? bell44 : "",
                        sell > 0 && mat_ok ? Num(dish >= raw ? dish - raw : raw - dish) : "",
                        sell > 0 && mat_ok ? (tart->materials.size() > 1 ? "over selling what it takes" : "over selling the apples") : ""};
        if (n_tart > 0)
            tiles({{"Apples used", icon(apple, 44), Num(used),
                    apples >= used ? Num(apples - used) + " left over" : "of " + Num(apples) + " in your pockets"},
                   gain});
        else if (!lack.empty())
            tiles({{lack.size() == 1 ? "Material to get" : "Materials to get", "", Num(static_cast<int64_t>(lack.size())),
                    w26(short_of) <= 300 ? short_of : lack[0] + " and " + Num(static_cast<int64_t>(lack.size() - 1)) + " more"},
                   gain});
        else
            tiles({{"Apples it takes", icon(apple, 44), Num(need), Num(need - apples) + " more than you have"}, gain});
        std::vector<Row> rs;
        for (const auto& r : recipes) {
            if (r.data_type != kCooking)
                continue;
            if (std::none_of(r.materials.begin(), r.materials.end(), [&](const auto& m) { return m.first == apple; }))
                continue;
            const int c = can(r);
            // one line at one size (p3 cooking: "needs flour, sugar"): the missing materials in lower case, as many
            // as fit the row
            // shops13 (r4): every missing material is counted; what does not fit the row is "and N more"
            std::string needs;
            if (c == 0) {
                std::vector<std::string> miss;
                for (const auto& [m, n] : r.materials)
                    if (in_pockets(m) < n)
                        miss.push_back(lower(name_of(m)));
                size_t k = 0;
                for (; k < miss.size(); ++k) {
                    const std::string t = needs + (needs.empty() ? "needs " : ", ") + miss[k];
                    const size_t rest = miss.size() - k - 1;
                    // shops14b (r5: "needs flour +3" was cryptic): "needs flour and 3 more"
                    if (w26(t + (rest ? " and " + std::to_string(rest) + " more" : "")) > 280 && k > 0)
                        break;
                    needs = t;
                }
                if (k < miss.size())
                    needs += " and " + std::to_string(miss.size() - k) + " more";
            }
            rs.push_back({art(r.item, 52), name_of(r.item), "", "", c > 0 ? "cook " + Num(c) : needs});
            if (r.item == tart->item)
                rs.back().b = "*"; // marks the current dish; cleared below
        }
        std::stable_sort(rs.begin(), rs.end(),
                         [](const Row& a, const Row& b) { return a.q.rfind("cook", 0) == 0 && b.q.rfind("cook", 0) != 0; });
        int cur = -1;
        for (size_t k = 0; k < rs.size(); ++k)
            if (rs[k].b == "*") {
                rs[k].b.clear();
                if (k < 6)
                    cur = static_cast<int>(k);
            }
        pill("p2", "Apple recipes",
             rs.size() > 6 ? "6 of the game's " + Num(static_cast<int64_t>(rs.size())) : "every one the game has");
        list(3, rs, "No apple recipes", cur);
        break;
    }
    case 3: { // the workbench: customization kits and the first item in the pockets that can be customized
        title(kTitles[3], "At your workbench");
        const uint16_t kit = by_label("RemakeKit");
        const int kits = kit ? in_pockets(kit) : 0;
        uint16_t it_id = 0;
        uint32_t it_free = 0;
        for (int i = 0; i < slots && !it_id; ++i)
            if (const live::Item& it = s.pockets[i]; !it.Empty() && it.id != kit)
                if (const auto* ci = cat->FindItem(it.id); ci && ci->remake >= 0)
                    it_id = it.id, it_free = it.free;
        // ItemRemake (p3_home2.py): the kits one change takes (RemakeKitNum) and the colours (ReBodyPatternNum is the
        // last index, so +1); its row is the one whose ItemUniqueID is the item
        int cost = 0, colours = 0;
        if (it_id)
            if (const Bcsv* rm = cat->Table("ItemRemake")) {
                const uint32_t kId = Bcsv::Key("ItemUniqueID", "u16"), kKits = Bcsv::Key("RemakeKitNum", "u16"),
                               kBody = Bcsv::Key("ReBodyPatternNum", "s8");
                for (size_t r = 0; r < rm->Rows(); ++r)
                    if (rm->U(r, kId) == it_id) {
                        cost = static_cast<int>(rm->U(r, kKits));
                        colours = rm->Has(kBody) ? rm->S(r, kBody) + 1 : 0;
                        break;
                    }
            }
        const std::string kit_i = kit ? icon(kit, 40) : "";
        if (it_id) // no workbench probe: the item is the first in the pockets that can be customized
            look(art(it_id, 190), "", "", "Can be customized  \xC2\xB7  you carry it", name_of(it_id, it_free));
        else
            look(kit ? icon(kit, 190) : "", "", "", "In your pockets",
                 kit ? name_of(kit) : "Customization kits are not read");
        // places11 (b08): no "0 kits, enough for 0 changes"
        band(kit ? 1 : 0, kit_i,
             kits == 0     ? std::string{"You carry no kits"}
             : cost > 0    ? "You have " + Plural(kits, "kit", "kits") + ", enough for " +
                              Plural(kits / cost, "change", "changes")
                           : "You carry " + Plural(kits, "kit", "kits"));
        const int64_t sell = it_id ? sell_of(it_id) : kit ? sell_of(kit) : 0;
        facts({{"Colours", "", colours > 0 ? Num(colours) : ""}, {"Nook's buys", bell34, sell > 0 ? Num(sell) : ""}});
        pill("p1", it_id ? "What a change costs" : "", ""); // shops14b (r5 M15: customize x3)
        // the colour made now and the colours made before are not read: "Colours not made yet" keeps its label with
        // the value absent (gap rule), the line says how many colours there are
        // shops11c (b08): the band says the kits in the pockets once; the tiles give what a change takes and what a
        // kit costs (the kit's ItemParam price), not the pocket count again
        const auto* kci = kit ? cat->FindItem(kit) : nullptr;
        const int64_t kit_buy = kci && kci->price > 0 ? kci->price : 0;
        if (it_id)
            tiles({{"Each change takes", kit_i.empty() ? "" : icon(kit, 44), cost > 0 ? Num(cost) : "",
                    cost <= 0          ? ""
                    : kits >= cost     ? Plural(kits - cost, "kit", "kits") + " left after it"
                    : kits == 0        ? std::string{"you have none yet"}
                                       : "you need " + Num(cost - kits) + " more"},
                   // shops13 (r4): where the kit is sold, not "Bells, its price" (the band already says none are held)
                   {"A kit costs", kit_buy > 0 ? bell44 : "", kit_buy > 0 ? Num(kit_buy) : "",
                    kit_buy > 0 ? "Bells at Nook's Cranny" : ""}});
        else
            tiles({});
        // the game's colour names (String/Remake/STR_Remake_BodyColor, labels "<kind>_<id>_<index>"), in index order
        std::vector<std::pair<int, std::string>> names;
        if (it_id)
            if (const auto msg = cat->Message(l, "String/Remake/STR_Remake_BodyColor"))
                for (const auto& [label, raw] : msg->All())
                    if (const int n = RemakeColourIndex(label, it_id); n >= 0)
                        names.emplace_back(n, Msbt::ToUtf8(raw));
        std::sort(names.begin(), names.end());
        // shops11c (b08): each colour with the game's own picture of the item in it (Layout_FtrIcon_<res>_Remake_<n>_0,
        // the name the item icon resolver uses for colour 0), six to a card; a colour whose picture the romfs does
        // not have keeps its name only (no placeholder)
        const auto* ici = it_id ? cat->FindItem(it_id) : nullptr;
        const std::string res = ici ? ici->res_name : "";
        // shops14b (r5: empty icon slots): a colour with no picture of its own (the Thor's romfs has the tools'
        // colour 0 only) shows a disc in the colour its game name says, so no slot is left empty
        std::vector<Row> rs;
        for (const auto& [n, name] : names) {
            const std::string pic = res.empty() ? "" : "Layout_FtrIcon_" + res + "_Remake_" + std::to_string(n) + "_0";
            const std::string rgb = !pic.empty() && cat->HasModel(pic) ? "" : SwatchRgb(name);
            rs.push_back(Row{.i = rgb.empty() ? (!pic.empty() && cat->HasModel(pic)
                                                     ? std::string{Key} + "icon/ftr/" + pic.substr(15) + "?s=48&trim=1"
                                                     : "")
                                              : ui + "tex/LPocketBtn/Maru128_00^s?w=44&h=44&fill=fit&c=" + rgb + "ff",
                             .n = name});
        }
        // shops13 (r4): the colours past the six rows are named in the note ("6 of 8" repeated the facts' 8)
        std::string more;
        for (size_t k = 6; k < rs.size(); ++k)
            more += (k == 6 ? "also " : k + 1 == rs.size() ? " and " : ", ") + rs[k].n;
        if (w26(more) > 420)
            more = "and " + Num(static_cast<int64_t>(rs.size() - 6)) + " more";
        pill("p2", it_id ? "Colours" : "", more);
        list(3, rs, "Its colours are not read yet");
        break;
    }
    case 5: { // Orville at the desk: the Nook Miles Tickets in the pockets
        title(kTitles[5], "Orville at the desk");
        const uint16_t tk = by_label("MilePlaneTicket");
        const int t = tk ? in_pockets(tk) : 0;
        look(tk ? icon(tk, 190) : "", "", "", "Ticket  \xC2\xB7  a trip to a mystery island",
             tk ? name_of(tk) : "Nook Miles Tickets are not read");
        band(tk ? 1 : 0, "",
             t > 0 ? "You have " + Num(t) + " in your pockets, one per trip" : "None in your pockets yet");
        const int64_t tsell = tk ? sell_of(tk) : 0;
        // the Nook Stop price (miles) is not in a game table: the facts say what the trip needs instead, the free
        // pocket spaces to bring things home in
        int free = 0;
        for (int i = 0; i < slots; ++i)
            free += s.pockets[i].Empty() ? 1 : 0;
        if (s.pockets_ok)
            facts({{"Free spaces", ui + "icon/pocket?s=34", Num(free)},
                   {"Nook's buys", bell34, tsell > 0 ? Num(tsell) : ""}});
        else
            facts({{"Nook's buys", bell34, tsell > 0 ? Num(tsell) : ""}});
        pill("p1", t > 0 ? "If you fly now" : "To get one", "");
        if (t > 0)
            tiles({{"Tickets after", icon(tk, 44), Num(t - 1), t - 1 > 0 ? "in your pockets" : "none left"},
                   {"Your Nook Miles", mile44, miles, "buy more at the Nook Stop"}});
        else
            // shops14b (r5 asked for the ticket's miles price): no game table holds it (ItemParam has Price only),
            // so the screen does not state one
            tiles({{"Your Nook Miles", mile44, miles, "to spend"},
                   {"Where", tk ? icon(tk, 44) : "", "Nook Stop", "in Resident Services"}});
        // the mystery islands are not read: the section shows the tools a trip needs and which are in the pockets
        // (ItemParam.ItemKind), the trip's checklist
        static const std::pair<uint32_t, const char*> kTools[] = {
            {Crc32("Axe"), "Axe"},         {Crc32("Shovel"), "Shovel"}, {Crc32("Net"), "Net"},
            {Crc32("FishingRod"), "Fishing rod"}, {Crc32("Ladder"), "Ladder"}, {Crc32("Slingshot"), "Slingshot"}};
        std::vector<Row> rs;
        int with = 0;
        for (const auto& [kind, word] : kTools) {
            const ToolPick tp = PickTool(*cat, s, slots, kind, kind == kTools[0].first);
            const uint16_t got = tp.got, any = tp.any;
            with += got ? 1 : 0;
            if (got || any)
                // shops14b (r5: labels on the top line of a 2-line slot, ladder 28 px vs 50): one icon size, the name
                // centred when it is with you
                rs.push_back(got ? Row{icon(got, 52), "", "", "", "", word} : Row{icon(any, 52), word, "", "", "left at home"});
        }
        pill("p2", s.pockets_ok && !rs.empty() ? "Take on the trip" : "",
             // shops13 (r4): the rows say which stay home; the note gives the count once
             !s.pockets_ok || rs.empty()                     ? std::string{}
             : with == static_cast<int>(rs.size())           ? std::string{"all with you"}
                                                             : Num(static_cast<int64_t>(rs.size()) - with) + " left at home");
        list(3, s.pockets_ok ? rs : std::vector<Row>{}, "");
        break;
    }
    case 6: { // Tom Nook's desk: the loan, the upgrades, the money to pay with and what the next room brings
        title(kTitles[6], "Tom Nook's desk");
        // home9 (owner 12-07): his whole face from the loading tips on a disc (the photo cut his ears and body), the
        // loan from the save (PlayerHouse, acnh_live.cpp), the storage against its real capacity (PlayerOther
        // +0x496AC, the owner's 240, not the 9,000-slot array). The kicker's house: FullMapIconPlyHs02, 40 px
        // visitors11 (b09): the game's textured home mark (IconCatHome, own-house's), not the flat black map house
        kicon40 = ui + "icon/house?s=40";
        const int lv = s.house_level;
        // places11: only what the level allows (house::LoanLeft / Cap), each value and "the ATM" once
        const int64_t loan = house::LoanLeft(s), paid = house::Paid(s);
        const int cap = house::Cap(s);
        const bool top = lv == house::Top;
        look("", ui + "npcphoto?who=rco&face=1&s=256", "", "Home loan",
             loan > 0   ? Num(loan) + " Bells to pay"
             : loan == 0 ? std::string{"Loan paid off"}
                         : std::string{"Your home loan"});
        if (loan > 0)
            band(s.bank >= loan ? 2 : 3, bell34, s.bank >= loan ? "Your savings cover it: pay at the ATM"
                                           : "Pay it off at the ATM, any amount at a time");
        else if (loan == 0 && lv >= 1 && !top)
            band(2, bell34, std::string{"He can build "} + lower(house::Next(lv)) + " for " + Num(house::Loan(lv)) +
                                " Bells");
        else if (loan == 0 && top)
            band(2, bell34, "Every room is built; he can still add storage");
        else
            band_gap = true; // the loan is not read: the facts close up into the band's place
        facts({{"Upgrades", "", lv >= 1 ? Num(lv - 1) + " of " + Num(house::Top - 1) : "", true},
               {"Loans paid", bell34, paid >= 0 ? Num(paid) : "", true}});
        pill("p1", "Your money", "");
        tiles({{"In the bank", bell44, s.bank >= 0 ? Num(s.bank) : "",
                s.bank < 0 || loan <= 0 ? "your savings"
                : s.bank >= loan        ? Num(s.bank - loan) + " once paid" // shops13 (r4): one line, says what it leaves
                                        : Num(loan - s.bank) + " short"},
               {"In your wallet", bell44, wallet, "cash to spend"},
               // shops13 (r4): the third tile is the next loan to set the money against (Nook Miles were off the desk's
               // subject); with no next room it stays the miles
               lv >= 1 && !top ? Tile{"The next loan", bell44, Num(house::Loan(lv)), "no interest"}
                                            : Tile{"Nook Miles", mile44, miles, "for the Nook Stop"}});
        int stored = 0;
        for (const live::Item& it : s.chest)
            stored += it.Empty() ? 0 : 1;
        // section 2: what the next room brings, two by two (the rest of the page)
        std::vector<Row> rs;
        if (cap > 0)
            rs.push_back({ui + "icon/box?s=52", "Items stored at home", "", Num(stored) + " of " + Num(cap), "", ""});
        if (lv >= 1 && !top) {
            // shops13 (r4): "It adds" under the pill "The next room" (it said "Next room" twice); the loan row gives way
            // to the spaces gained when the loan is a tile
            rs.push_back({ui + "icon/house?s=52", "It adds", "", house::Next(lv), "", ""});
            // shops14b (r5 M15: 164 of 320 / 400 items / +80): the gain rides on the same row
            rs.push_back({ui + "icon/box?s=52", "Storage after it", "", Num(house::Storage(lv + 1)) + " items",
                          cap > 0 && house::Storage(lv + 1) > cap ? Num(house::Storage(lv + 1) - cap) + " more" : "", ""});
        } else if (top && cap > 0) {
            const int done = house::ExpansionsDone(cap);
            rs.push_back({ui + "icon/box?s=52", "Storage upgrades", "", Num(done) + " of 6", "", ""});
            if (done < 6)
                rs.push_back({ui + "icon/box?s=52", "Next storage", "", Num(house::Expansions[done]) + " items", "", ""});
        }
        pill("p2", rs.empty() ? "" : top ? "Your storage" : "The next room", "");
        list(2, rs, "");
        break;
    }
    case 7: { // K.K.: his show, a record's price and the songs to ask for (owned = PlayerOther.ItemCollectBit)
        title(kTitles[7], "His records"); // shops14b (r5 M15: K.K. Slider in pill and subtitle) // shops13 (r4): Saturday is said once, on the show tile
        static const uint32_t kMusic = Crc32("Music");
        std::vector<const Catalog::Item*> kk;
        for (const auto& it : cat->Items())
            if (it.kind == kMusic)
                kk.push_back(&it);
        const int songs = static_cast<int>(kk.size());
        // owned songs: the catalog's collect bits (PlayerOther.ItemCollectBit, the read the Critterpedia and the
        // catalog bands use). Read: the songs to ask for are the ones not collected yet; not read: every song
        const bool own_ok = xs.collect_ok;
        int have = 0;
        std::vector<const Catalog::Item*> ask;
        for (const auto* it : kk) {
            if (own_ok && xs.Collected(it->id))
                ++have;
            else
                ask.push_back(it);
        }
        // visitors11 (b09): the songs keep their catalog order (they turned with the day, unexplained); the hero
        // features the focused one (the grid's first), the pill says how many of them the grid shows
        const Catalog::Item* rec = ask.empty() ? nullptr : ask[0];
        look(rec ? art(rec->id, 190) : "", "", "",
             own_ok ? "Song  \xC2\xB7  not in your music yet" : "Song  \xC2\xB7  a K.K. record",
             rec ? name_of(rec->id) : own_ok && songs > 0 ? "You have every K.K. song" : "K.K.'s songs are not read");
        const bool sat = s.clock_ok && s.wday == 6;
        band_face = true; // p3_home2.py: K.K.'s face in a round white disc, the words after it
        band(3, std::string{Key} + "icon/npc/tkkA?s=40",
             sat ? "Ask for it at his show tonight" : "Ask for it at his show");
        // visitors11 (b09): Nook's Cranny does not sell K.K. songs; K.K. gives the one he plays at his show, and
        // Nook Shopping orders only the songs you already have
        facts({{"Its price", "", rec ? std::string{"Free"} : ""}});
        pill("p1", "Your music", "");
        const int days = s.clock_ok ? (6 - s.wday + 7) % 7 : -1;
        std::string when;
        if (days >= 0) { // the show's day and date, "Sat. Dec. 12"
            static const char* const mon[] = {"Jan.", "Feb.", "Mar.", "Apr.", "May", "June",
                                              "July", "Aug.", "Sep.", "Oct.", "Nov.", "Dec."};
            int y = s.y, mo = s.mo, d = s.d + days;
            const auto dim = [](int yy, int mm) {
                static const int n[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
                return mm == 2 && (yy % 4 == 0 && (yy % 100 != 0 || yy % 400 == 0)) ? 29 : n[(mm - 1) % 12];
            };
            if (mo >= 1 && mo <= 12) {
                while (d > dim(y, mo)) {
                    d -= dim(y, mo);
                    if (++mo > 12)
                        mo = 1, ++y;
                }
                when = "Sat. " + std::string{mon[mo - 1]} + " " + std::to_string(d);
            }
        }
        const std::string note = rec && !rec->menu_icon.empty() && rec->menu_icon.rfind("Layout_MenuIcon_", 0) == 0
                                     ? std::string{Key} + "icon/menu/" + rec->menu_icon.substr(16) + "?s=44&trim=1"
                                     : std::string{};
        // "Songs you have": the collected songs; the tile is hidden when the collect bits are not read
        const Tile show{"K.K.'s next show", "", when,
                        days < 0 ? "" : days == 0 ? "tonight from 6 PM" : days == 1 ? "tomorrow" : "in " + Num(days) + " days"};
        if (own_ok)
            tiles({{"Songs you have", note, Num(have), songs > 0 ? Num(songs - have) + " still to get" : ""}, show});
        else if (songs > 0) // the collect bits are not read: the songs K.K. knows, every one can be asked for
            tiles({{"K.K. songs", note, Num(songs), "ask for any at his show"}, show});
        else
            tiles({});
        // shops14b (r5 M19: "the first 6 in his list" of 107): the note says what the six are out of
        pill("p2", "Songs you could ask for",
             ask.size() > 6 ? "6 of the " + Num(static_cast<int64_t>(ask.size())) + (own_ok ? " you do not have" : " he knows")
                            : std::string{});
        std::vector<Row> rs;
        for (size_t k = 0; k < ask.size() && k < 6; ++k) {
            const auto* it = ask[k];
            rs.push_back({art(it->id, 52), "", "", "", "", name_of(it->id)});
        }
        list(3, rs, "", 0);
        break;
    }
    case 8: { // Gulliver on the beach: the communicator parts
        title(kTitles[8], "On your beach"); // visitors11 (b09): the beach said once, here
        const uint16_t part = by_label("JohnnyQuest1"); // ItemParam 2381, the communicator part
        // save11b C9: the parts are read from the save. Player.EventFlag JohnnyPartsCount (EventFlagsPlayerParam
        // uid 387) is the count found, Land.EventFlag JohnnyRequirePartsNum (EventFlagsLandParam uid 169) the count
        // he asks for; either unread leaves its half out (no guessed 5), the pockets stay the fallback
        const int need_r = xs.place[live::ExtraSnapshot::JohnnyNeed];
        const int need = need_r > 0 && need_r <= 9 ? need_r : 0;
        const int slots = need ? need : 5;
        const int got_r = PlayerFlag(s, "JohnnyPartsCount");
        const int found = got_r >= 0 ? std::min(got_r, slots) : -1;
        const int parts = part ? std::min(slots, in_pockets(part)) : 0;
        const int have = found >= 0 ? found : parts;
        // the whole flat face on a disc (the photo cut him at the right and bottom), as Tom Nook's desk
        // c06: his name once, on the card; the title plate says what he is
        // a91: his name is the game's (STR_SNpcName "gul"), not typed; a failed read shows no name (A85)
        look("", ui + "npcphoto?who=gul&face=1&s=256", "", "A seagull sailor", Msg("String/Npc/STR_SNpcName", "gul"));
        const std::string all = need ? "all " + std::to_string(need) : std::string{"all his"};
        band(1, part ? icon(part, 40) : "",
             (need && have >= need) || (!need && found < 0 && parts >= 5)
                 ? "You have " + all + " communicator parts: give them to him"
                 : "Dig up his communicator parts for him");
        // b09: the part's 20 Bells said nothing; where the parts are buried does
        // c06: not "the cracks" (those are the fossils'): his parts lie buried along the beach
        facts({{"Where they are", "", part ? std::string{"buried in the sand"} : ""}});
        pill("p1", "Before he leaves", "");
        std::string left;
        if (s.clock_ok) {
            const int now = s.h * 60 + s.mi, m = ((5 * 60 - now) % 1440 + 1440) % 1440;
            left = std::to_string(m / 60) + " h " + std::to_string(m % 60) + " min";
        }
        // the parts are counted once, in section 2's note and its slots (b09: "0 of 5" in a tile and the slots)
        tiles({{"His thanks", "", "A souvenir", "in the mail the next day"},
               {"Time left", "", left, "he sails away at 5 AM"}});
        // the discs: one per part he asks for when that is read; else one per part found (no guessed total); no
        // disc to draw leaves section 2 out (no empty band). Nothing read from the save: the pockets' 5 as before
        const std::string of = need ? " of " + std::to_string(need) : "";
        const int discs = need ? need : found >= 0 ? found : 5; // neither read: the pockets as before (v5 visitors)
        // c06: none found yet (the count read, the total not) is said in a line, not left as an empty band
        const bool sec2 = part && (discs > 0 || found == 0);
        pill("p2", sec2 ? "Found so far" : "", // visits14 (r5 M15): the parts are named once, in the band
             !sec2 || discs == 0 ? ""
             : found >= 0        ? std::to_string(found) + of + " found"
                                 : std::to_string(parts) + of + " in your pockets");
        list(3, {},
             sec2 && discs == 0
                 ? "None found yet" + (parts > 0 ? ", " + Plural(parts, "part", "parts") + " in your pockets" : std::string{})
                 : "");
        for (int k = 0; sec2 && k < discs; ++k)
            slot_row.push_back({icon(part, 64), "", k < have});
        break;
    }
    default:
        break;
    }
    o.T("m2.kicon40", kicon40);
    // patch_v5home2set.py look(): the facts line moves up from y+234 to the band's centre y+140 when the band is a gap
    o.I("m2.fy", band_gap ? -94 : 0);
    // section 2 ends under what it shows: the list or the slots take the rest of the page, one wide tile 280 px,
    // the one line of an empty or not-read list 170 (patch_v5home2set.py LINE_H)
    const bool full2 = p2_on && (list_n > 0 || !slot_row.empty()) && wide.v.empty();
    o.I("m2.p2on", full2 ? 1 : 0);
    o.I("m2.p2w", p2_on && !wide.v.empty() ? 1 : 0);
    o.I("m2.p2l", p2_on && !full2 && wide.v.empty() ? 1 : 0);
    o.I("m2.w1", wide.v.empty() ? 0 : 1);
    o.T("m2.w.lab", wide.lab);
    o.T("m2.w.i", wide.i);
    o.T("m2.w.v", wide.v);
    o.T("m2.w.s", wide.s);
    o.I("m2.sl", slot_row.empty() ? 0 : 1);
    for (size_t k = 0; k < 5; ++k) {
        const std::string p = "m2.s" + std::to_string(k) + ".";
        const Slot sl = k < slot_row.size() ? slot_row[k] : Slot{};
        o.T(p + "i", sl.i);
        o.T(p + "w", sl.w);
        o.I(p + "f", k < slot_row.size() && sl.found ? 1 : 0);
        o.I(p + "nf", k < slot_row.size() && !sl.found ? 1 : 0);
    }
}

} // namespace acnh
