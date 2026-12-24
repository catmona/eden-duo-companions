// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "acnh_bcsv.h"
#include "acnh_dish_rows.h"
#include "acnh_field.h"
#include "acnh_goods.h"
#include "acnh_catalog.h"
#include "acnh_lang.h"
#include "acnh_msbt.h"
#include "acnh_remake.h"
#include "acnh_stack_key.h"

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

constexpr int kMomentsVersion = 2;
const char* const kTitles[] = {"", "Storage", "Cooking", "Customize", "", "Airport", "Resident Services",
                               "K.K. Slider", "Visitor"};

constexpr const char* kGreen = "2f7a5e";

}

int Publisher::MomentAt(const live::LiveSnapshot& s) const {
    if (const int f = ForcedMoment())
        return f;
    // WHY: the game's menus: storage at home is cMenuWait with the camera on the room (pockets: cItemMenu, phone: cSmaphoMenu); the workbench is cFtrWorkbenchThinking with the camera in cItemMenu; cooking is cCooking (seen only in the state table); outdoors the tool and reactions rings are also cMenuWait on cNormalField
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
    // WHY: at Tom Nook's desk the talk runs as cDemoSitSpeak with no talker label (IdrOffice01, x about 140-150)
    if (s.player_ok && live::SceneStructure(s.stage_name) == 20) {
        const std::string& p = s.player.name;
        if (p.rfind("cChairSit", 0) == 0 || p == "cChairStandupAction" || p == "cDemoSitSpeak" ||
            (p == "cEmotionEffectAction" && m2_was == 6))
            return 6;
    }
    if (NookStopAt(s))
        return 0; // WHY: the terminal is the shop page's (page_priority NookStop), not Tom Nook's desk
    return MomentOfTalk(m2_who);
}

bool Publisher::MomentRead(int moment, const live::LiveSnapshot& s) {
    switch (moment) {
    case 1:
        return page_read::Pockets(s) || !s.chest.empty();
    case 2:
        // WHY: a storage that was read has all its slots, empty ones too; an empty list is a failed read
        return page_read::Pockets(s) && s.recipes_ok && s.flags_ok && (!StorageServes(s) || !s.chest.empty());
    case 3:
    case 5:
        return page_read::Pockets(s);
    case 6:
        return page_read::Office(s);
    case 8:
        return page_read::Pockets(s) || PlayerFlag(s, "JohnnyPartsCount") >= 0;
    default:
        return true;
    }
}

bool Publisher::MomentTalkRead(const std::string& who, const live::LiveSnapshot& s) {
    return MomentRead(MomentOfTalk(who), s);
}

int Publisher::Moment2Of(const live::LiveSnapshot& s) {
    const int moment = MomentAt(s);
    return MomentRead(moment, s) ? moment : 0;
}

void Publisher::BuildMoments2(const live::LiveSnapshot& s) {
    const int at = MomentAt(s);
    if (s.SceneKnown()) {
        if (at != m2_was)
            m2_dismissed = false;
        m2_was = at;
    }
    const int want = Moment2Of(s);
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
    const bool english = lang == static_cast<int>(Lang::USen) || lang == static_cast<int>(Lang::EUen);
    const auto in_line = [&](uint16_t id) { return cat->PocketItemName(l, id, 0, false); };
    const auto w26 = [&](const std::string& t) { return DrawnW(widths, t, 26); };
    const auto w34 = [&](const std::string& t) { return DrawnW(widths, t, 34); };
    const auto w44 = [&](const std::string& t) { return DrawnW(widths, t, 44); };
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
    // WHY: the Nook Miles ticket of the shop list (LBtnListShopBtn Icon_Mile_S^t), not the pale menu mark
    const std::string mile34 = ui + "icon/miles?s=34", mile44 = ui + "icon/miles?s=44";
    bool band_face = false;
    bool band_flat = false;
    bool band_kk = false;
    std::string kicon40;
    bool kind_on = false, band_on = false;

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
        o.I("m2.kx", !kicon40.empty() ? 48 : kicon.empty() ? 0 : 40);
        o.T("m2.kind", kind);
        o.T("m2.name", name);
        kind_on = !kind.empty();
    };
    const auto band = [&](int type, const std::string& bicon, const std::string& txt) {
        // WHY: DESIGN.md rule "panels ... close to the cream, nothing too colourful": good news takes the neutral strip, the attention (1) and warning (3) tones stay
        static const char* const cols[] = {"", "fbe9b8", "f6efd8", "fbe3d2"};
        const bool on = type > 0 && type < 4 && !txt.empty();
        band_on = on;
        // WHY: final critic 12-16: Storage's flat band takes the Pockets DIY band's colour (its night tone too)
        o.T("m2.band", on ? ui + "card?w=872&h=64&r=22&c=" +
                                (band_kk ? std::string{"f8ecd6"} : band_flat && type == 2 ? std::string{"dcefe0"} : std::string{cols[type]}) +
                                (band_flat || band_kk ? "&ne=1" : "")
                          : std::string{});
        o.T("m2.bicon", on ? bicon : std::string{});
        o.T("m2.btxt", on ? txt : std::string{});
        o.I("m2.bx", bicon.empty() ? -38 : band_face ? 12 : 0);
        o.I("m2.bf", on && band_face && !bicon.empty() ? 1 : 0);
        o.I("m2.bix", band_face ? 6 : 0);
        for (int k = 1; k <= 3; ++k)
            o.I("m2.bk" + std::to_string(k), on && type == k ? 1 : 0);
    };
    struct Fact {
        std::string l, i, v;
        bool gap = false;
    };
    bool line_on = false;
    const auto facts = [&](std::vector<Fact> fs) {
        int x = 0;
        line_on = !fs.empty() && (!fs[0].v.empty() || fs[0].gap);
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
            else if (f.gap)
                x += (f.i.empty() ? lw - 10 : lw + 30) + 48;
        }
    };
    bool p2_on = false;
    bool p1_on = false;
    bool short_tiles = false, tag_tiles = false;
    size_t tiles_n = 0;
    std::vector<std::pair<std::string, std::string>> chips;
    int hty = 0, bdy = 0;
    bool compact = false, tiny = false;
    int p2y = 0;
    bool band_gap = false;
    int list_n = 0, list_cols = 0;
    const auto pill = [&](const char* n, const std::string& t, const std::string& note) {
        const std::string p = std::string{"m2."} + n;
        const int pw = std::clamp(w34(t) + 48, 120, 700);
        o.T(p, t.empty() ? std::string{} : ui + "nameplate?w=" + std::to_string(pw) + "&h=56&c=" + kGreen + "&cw=700");
        o.T(p + "t", t);
        o.I(p + "c", pw / 2);
        o.T(p + "n", note);
        if (p == "m2.p1")
            o.I(p + "on", t.empty() ? 0 : 1), p1_on = !t.empty();
        else
            p2_on = !t.empty();
    };
    struct Tile {
        std::string lab, i, v, s, small{};
    };
    const auto tiles = [&](std::vector<Tile> ts) {
        tiles_n = ts.size();
        o.I("m2.t2", ts.size() == 2 && !tag_tiles ? 1 : 0);
        o.I("m2.t3", ts.size() == 3 ? 1 : 0);
        for (size_t k = 0; k < 3; ++k) {
            const std::string p = "m2.t" + std::to_string(k) + ".";
            const Tile t = k < ts.size() ? ts[k] : Tile{};
            o.T(p + "lab", t.lab);
            o.T(p + "small", t.small);
            o.T(p + "i", t.i);
            o.T(p + "v", t.v);
            o.I(p + "vx", t.i.empty() ? -56 : 0);
            o.I(p + "tx", -(44 + 12 + DrawnW(widths, t.v, 34)) / 2);
            o.T(p + "s", t.s);
        }
    };
    struct Row {
        std::string i, n, b, v, q, nc;
    };
    struct Dish {
        std::string i, n;
        int x = 0, y = 0;
    };
    struct {
        std::vector<Dish> ready, rows, things;
        std::vector<std::string> more;
        std::string head, need, ready_more;
        std::vector<int> more_x;
        int lines = 0, ready_x = 0, ready_y = 0, need_x = 0, name_w = 0, y = 0, h = 0;
    } ck;
    const auto list = [&](int cols, std::vector<Row> rs, const std::string& empty, int cur = -1) {
        const int n = std::min<int>(6, static_cast<int>(rs.size()));
        list_n = n;
        list_cols = cols;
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
    case 1: {
        // WHY: rd-1216 bag round 2 (critic: the page was bare under y725): Storage takes the game's own storage-screen
        // form: the item card, then the pockets in the game's rows with a box on every stack that has more at home,
        // then what can be filled from storage and the storage meter (Pockets' bottom row form)
        title(kTitles[1], "");
        struct Have {
            uint32_t key;
            uint16_t id;
            uint32_t free;
            int pockets, room, home;
        };
        std::vector<Have> hv;
        std::array<uint32_t, 40> keys{};
        for (int i = 0; i < slots; ++i) {
            const live::Item& it = s.pockets[i];
            if (it.Empty())
                continue;
            const uint32_t key = keys[static_cast<size_t>(i)] = KeyOf(it);
            auto h = std::find_if(hv.begin(), hv.end(), [&](const Have& x) { return x.key == key; });
            if (h == hv.end())
                hv.push_back({key, it.id, it.free, 0, 0, StoredCount(s, key)}), h = hv.end() - 1;
            const auto* ci = cat->FindItem(it.id);
            const int mx = ci ? ci->stack_max : 0;
            const int n = StackCount(*cat, it);
            h->pockets += n;
            h->room += mx > 1 ? std::max(0, mx - n) : 0;
        }
        const bool chest_read = !s.chest.empty();
        int chest_n = 0;
        for (const live::Item& it : s.chest)
            chest_n += it.Empty() ? 0 : 1;
        const int chest_cap = house::Cap(s);
        const auto have_of = [&](int i) -> const Have* {
            for (const Have& h : hv)
                if (h.key == keys[static_cast<size_t>(i)])
                    return &h;
            return nullptr;
        };
        int cur = s.bag_cursor >= 0 && s.bag_cursor < slots && !s.pockets[s.bag_cursor].Empty() ? s.bag_cursor : -1;
        // WHY: with no game cursor read, the first stack that can be filled from storage, else the first stack, else the first item
        for (int pass = 0; pass < 3 && cur < 0; ++pass)
            for (int i = 0; i < slots && cur < 0; ++i) {
                if (s.pockets[i].Empty())
                    continue;
                const Have* h = have_of(i);
                if (pass == 2 || (h && h->room > 0 && (pass == 1 || h->home > 0)))
                    cur = i;
            }
        o.I("m2.chest", 1);
        const int rows = std::clamp((slots + 9) / 10, 1, 4);
        o.I("m2.k.rows", rows);
        o.I("m2.k.dy", (rows - 4) * 96);
        for (int i = 0; i < 40; ++i) {
            const std::string p = "m2.k." + std::to_string(i) + ".";
            const bool in = i < slots;
            const live::Item& it = s.pockets[i];
            const int n = in && !it.Empty() ? StackCount(*cat, it) : 0;
            const Have* h = n > 0 ? have_of(i) : nullptr;
            o.I(p + "in", in ? 1 : 0);
            o.T(p + "icon", n > 0 ? std::string{Key} + "icon/item/" + std::to_string(it.id) + "?s=96&trim=1" : "");
            o.I(p + "n", n);
            o.T(p + "x", n >= 2 ? "x" + Num(n) : "");
            o.I(p + "home", h && h->home > 0 ? 1 : 0);
        }
        o.I("m2.k.cur.on", cur >= 0 ? 1 : 0);
        o.I("m2.k.cx", cur >= 0 ? (cur % 10) * 116 : 0);
        o.I("m2.k.cy", cur >= 0 ? (cur / 10) * 96 : 0);
        if (cur < 0) {
            look("", "", ui + "icon/pocket?s=30", "Under your pockets cursor", "Your pockets are empty");
            band(0, "", "");
            facts({});
        } else {
            const live::Item& it = s.pockets[cur];
            const Have& h = *have_of(cur);
            const int take = chest_read ? std::min(h.room, h.home) : 0;
            band_flat = true;
            // WHY: critic round 5: one pocket mark: the kicker takes the With you bag (icon/menu/Bag)
            look(icon(it.id, 190), "", std::string{Key} + "icon/menu/Bag?s=30&trim=1",
                 s.bag_cursor == cur ? "Under your pockets cursor" : "In your pockets", name_of(it.id, it.free));
            const std::string tk =
                 !chest_read    ? std::string{}
                 : h.home == 0  ? std::string{}
                 : take == 0    ? "Your stack is full, " + Num(h.home) + " more at home"
                 : take == h.home ? "Take all " + Num(take) + " out and you carry " + Num(h.pockets + take)
                                  : "Take " + Num(take) + " out to fill it, " + Num(h.home - take) + " stay at home";
            band(0, "", "");
            facts({});
            // WHY: critic round 4, one format per kind: the facts as Pockets stacks them; the take-out sum on its own line
            // WHY: critic round 5: "None of it is put away" said what "In storage 0" says; no line, the facts close up
            o.T("m2.tk", tk);
            o.I("m2.tk.on", tk.empty() ? 0 : 1);
            o.I("m2.v.fy", tk.empty() ? -44 : 0);
            const int64_t sell = sell_of(it.id);
            FactTags(o, widths, "m2.v.", std::array<const char*, 3>{"sell", "held", "stor"},
                     std::array<std::string, 3>{"Sells for", "With you", "In storage"},
                     std::array<std::string, 3>{sell > 0 ? Num(sell) : "", Num(h.pockets), chest_read ? Num(h.home) : ""});
        }
        pill("p1", "", "");
        tiles({});
        pill("p2", "", "");
        list(3, {}, "");
        std::vector<const Have*> fill;
        for (const Have& h : hv)
            if (chest_read && h.room > 0 && h.home > 0 && !(cur >= 0 && h.key == keys[static_cast<size_t>(cur)]))
                fill.push_back(&h);
        // WHY: final critic 12-16: with nothing to fill, no "Fill from storage" line: the storage meter takes the row
        o.T("m2.f.l", chest_read && !fill.empty() ? "Fill from storage" : "");
        o.T("m2.f.none", "");
        for (int j = 0; j < 2; ++j) {
            const std::string p = "m2.f." + std::to_string(j) + ".";
            const bool on = j < static_cast<int>(fill.size());
            const Have* h = on ? fill[static_cast<size_t>(j)] : nullptr;
            o.T(p + "i", on ? icon(h->id, 52) : "");
            o.T(p + "n", on ? name_of(h->id, h->free) : "");
            const int k = on ? std::min(h->room, h->home) : 0;
            o.T(p + "t", on ? (k == h->home ? "take all " : "take ") + Num(k) : "");
        }
        o.T("m2.st", chest_read ? std::string{fill.empty() ? "Spaces used at home " : "At home "} + Num(chest_n) + (chest_cap > 0 ? " of " + Num(chest_cap) : std::string{}) : "");
        o.I("m2.st.on", chest_read ? 1 : 0);
        o.I("m2.st.m", chest_read && chest_cap > 0 && !fill.empty() ? 1 : 0);
        o.I("m2.st.wide", chest_read && chest_cap > 0 && fill.empty() ? 1 : 0);
        o.I("m2.st.x", fill.empty() ? 60 - 842 : 0);
        o.I("m2.st.b", chest_read && chest_cap > 0 ? static_cast<int>(std::min<int64_t>(1000, int64_t{chest_n} * 1000 / chest_cap)) : 0);
        break;
    }
    case 2: {
        static const uint32_t kCooking = Crc32("Cooking");
        // WHY: the dish picked in the game's cooking menu is not read, so the page shows only what is read: the cooking recipes you know and what you hold; the kitchen takes from the pockets and from home storage (game text DIALOG_Msg 10101)
        const auto& recipes = cat->Recipes();
        const bool storage = StorageServes(s);
        const auto on_hand = [&](uint16_t id) {
            return in_pockets(id) + (storage ? StoredCount(s, StackKey(id, 0, "")) : 0);
        };
        const auto knows = [&](const Catalog::Recipe& r) {
            return r.uid < 2048 && (s.recipe_collect[r.uid >> 3] >> (r.uid & 7)) & 1;
        };
        const auto can = [&](const Catalog::Recipe& r) {
            int c = 1 << 20;
            for (const auto& [m, n] : r.materials)
                c = std::min(c, n > 0 ? on_hand(m) / n : c);
            return c == (1 << 20) ? 0 : c;
        };
        struct Short {
            uint16_t id;
            int n;
            bool held;
        };
        const auto missing = [&](const Catalog::Recipe& r) {
            std::vector<Short> miss;
            for (const auto& [m, n] : r.materials)
                if (const int have = on_hand(m); have < n)
                    miss.push_back({m, n - have, have > 0});
            return miss;
        };
        const auto lack = [&](const Catalog::Recipe& r) {
            const auto miss = missing(r);
            pub::DishLack out{can(r), 0, miss.size()};
            for (const Short& m : miss)
                out.units += m.n;
            return out;
        };
        // WHY: the kitchen takes only the bundle of exactly 10 turnips and does not split a bigger one (player reports, chiebukuro q12252727767)
        const auto other_bundle = [&](uint16_t id) {
            return field::Turnips(id) > 0 && std::any_of(s.pockets.begin(), s.pockets.begin() + slots, [&](const live::Item& it) { return it.id != id && field::Turnips(it.id) > 0; });
        };
        const auto times = [&](const Short& m) { return m.n > 1 || m.held ? "x" + Num(m.n) : std::string{}; };
        const auto short_of = [&](const Short& m) {
            if (other_bundle(m.id))
                return in_line(m.id) + " (split a bundle)";
            const std::string x = times(m);
            return in_line(m.id) + (x.empty() ? "" : " " + x);
        };
        const auto taken = [&](uint16_t id) { return field::Turnips(id) > 0 ? "Bundle of " + in_line(id) : name_of(id); };
        std::vector<const Catalog::Recipe*> mine;
        for (const auto& r : recipes)
            if (r.data_type == kCooking && knows(r))
                mine.push_back(&r);
        std::stable_sort(mine.begin(), mine.end(), [&](const auto* a, const auto* b) { return lack(*a).Before(lack(*b)); });
        int ready = 0;
        for (const auto* r : mine)
            ready += can(*r) > 0 ? 1 : 0;
        title(kTitles[2], mine.empty()            ? std::string{"No recipes learned yet"}
                          : ready == 0            ? std::string{"None to cook right now"}
                                                  : Plural(ready, "dish to cook now", "dishes to cook now"));
        if (mine.empty()) {
            uint16_t most = 0;
            int most_n = 0;
            for (const auto& r : recipes)
                if (r.data_type == kCooking)
                    for (const auto& [m, n] : r.materials)
                        if (const auto* ci = cat->FindItem(m); ci && (ci->kind == Crc32("Fruit") || ci->kind == Crc32("Vegetable") ||
                                                                      ci->kind == Crc32("CookingMaterial")))
                            if (const int h = in_pockets(m); h > most_n)
                                most = m, most_n = h;
            look(most ? icon(most, 190) : "", "", "", most ? "In your pockets: " + Num(most_n) : "", most ? name_of(most) : "");
            band(0, "", "");
            band_gap = true;
            hty = 56;
            const int64_t msell = most ? sell_of(most) : 0;
            facts({{"Nook's Cranny buys one", bell34, msell > 0 ? Num(msell) : ""}});
            pill("p1", "", "");
            tiles({});
            std::vector<Row> rs;
            for (const auto& r : recipes)
                if (most && r.data_type == kCooking && rs.size() < 6 && w26(name_of(r.item)) <= 220)
                    for (const auto& [m, n] : r.materials)
                        if (m == most) {
                            rs.push_back({art(r.item, 52), name_of(r.item), "", "",
                                          "needs " + Num(n)});
                            break;
                        }
            pill("p2", rs.empty() ? "" : "Recipes to find", "");
            list(3, rs, "");
            break;
        }
        const auto wide = [&](const std::string& t) { return pub::LineW(widths, t, 26); };
        const auto more = [&](size_t n) { return "+" + Num(static_cast<int64_t>(n)) + " more"; };
        const Catalog::Recipe& top = *mine.front();
        const int n_top = can(top);
        look(art(top.item, 190), "", "", n_top > 0 ? "You can cook this now" : "Closest to cooking", name_of(top.item));
        const int64_t sell = sell_of(top.item);
        const std::string sells = sell > 0 ? "Nook's Cranny buys one for " + Num(sell) : std::string{};
        if (n_top > 0)
            band(2, "", "Enough for " + Num(n_top) + (sells.empty() || kMomentsVersion == 2 ? "" : "  \xC2\xB7  " + sells));
        else {
            // WHY: the band's label is 780 px wide in the manifest; a second line stands 5 px from the band's edges
            const auto miss = missing(top);
            std::string t;
            for (size_t k = 0; k < miss.size(); ++k) {
                const size_t left = miss.size() - k - 1;
                const std::string next = t + (k == 0 ? "" : left == 0 && english ? " and " : ", ") + short_of(miss[k]);
                if (k > 0 && wide("Still needs " + next + (left > 0 ? "  " + more(left) : "")) > 780) {
                    t += "  " + more(left + 1);
                    break;
                }
                t = next;
            }
            band(1, "", "Still needs " + t);
        }
        facts({});
        if (kMomentsVersion == 2)
            facts({{"Nook's Cranny buys one", bell34, sell > 0 ? Num(sell) : ""}});
        if (kMomentsVersion == 2) {
            std::vector<Tile> ts;
            for (const auto& [m, n] : top.materials)
                if (ts.size() < 3)
                    ts.push_back({taken(m) + ", needs " + Num(n), icon(m, 44), "you have " + Num(on_hand(m)), ""});
            if (ts.size() == 3) {
                // WHY: in the package's manifest a tile of three has 344 px for its name and 306 px beside its picture
                const bool small = std::any_of(top.materials.begin(), top.materials.begin() + 3, [&](const auto& at) { return wide(taken(at.first)) > 344; });
                for (size_t k = 0; k < 3; ++k) {
                    const auto& [m, n] = top.materials[k];
                    const std::string needs = "needs " + Num(n) + ", ", have = "have " + Num(on_hand(m)), both = needs + "you " + have;
                    ts[k] = {small ? "" : taken(m), icon(m, 32), wide(both) > 306 ? needs + have : both, "", small ? taken(m) : ""};
                }
            }
            if (ts.size() == 1) {
                const auto& [m, n] = top.materials[0];
                tag_tiles = true;
                ts[0] = {"", icon(m, 44), taken(m) + ": needs " + Num(n) + ", you have " + Num(on_hand(m)), ""};
            }
            pill("p1", ts.empty() ? "" : "What it takes", top.materials.size() > ts.size() ? more(top.materials.size() - ts.size()) : "");
            tiles(ts);
            short_tiles = !ts.empty();
        } else {
            pill("p1", "", "");
            tiles({});
            const size_t nm = top.materials.size();
            for (size_t k = 0; k < nm && k < 3; ++k) {
                const auto& [m, n] = top.materials[k];
                if (k == 2 && nm > 3)
                    chips.push_back({"", "and " + Num(static_cast<int64_t>(nm - 2)) + " more"});
                else
                    chips.push_back({icon(m, 40), "needs " + Num(n) + " \xC2\xB7  has " + Num(on_hand(m))});
            }
        }
        // WHY: the package's manifest draws the plates: a face is 1144 px wide, words begin 20 px in, pictures 22; a dish's picture is 40 px, a thing's 32 px
        constexpr int Face = 1144, Pad = 20, PicW = 40 + 10, ThingW = 32 + 8;
        ck.head = "Ready to cook", ck.need = "Needs";
        std::vector<const Catalog::Recipe*> now, later;
        std::vector<int> now_w;
        for (size_t k = 1; k < mine.size(); ++k)
            (can(*mine[k]) > 0 ? now : later).push_back(mine[k]);
        for (const auto* r : now)
            now_w.push_back(PicW + wide(name_of(r->item)));
        const int head_w = Pad + wide(ck.head) + pub::DishReadyGap;
        const auto rows = pub::RowsOfDishes(now_w, later.size(), Face - Pad - head_w, wide("+" + Num(static_cast<int64_t>(now.size()))));
        for (const auto& at : rows.ready)
            ck.ready.push_back({art(now[at.k]->item, 40), name_of(now[at.k]->item), head_w + at.x, at.line * pub::DishLineDy});
        for (size_t j = 0; j < rows.missing; ++j) {
            ck.rows.push_back({art(later[j]->item, 40), name_of(later[j]->item), 0, static_cast<int>(j) * pub::DishRowDy});
            ck.name_w = std::max(ck.name_w, wide(ck.rows.back().n));
        }
        ck.lines = rows.lines, ck.y = rows.MissingY(), ck.h = rows.Height();
        ck.ready_more = rows.ready_left > 0 ? "+" + Num(static_cast<int64_t>(rows.ready_left)) : "";
        ck.ready_x = head_w + rows.ready_end + pub::DishReadyGap, ck.ready_y = (rows.lines - 1) * pub::DishLineDy;
        ck.need_x = Pad + 2 + PicW + ck.name_w + 36;
        const int things_x = ck.need_x + wide(ck.need) + 14;
        for (size_t j = 0; j < rows.missing; ++j) {
            const auto miss = missing(*later[j]);
            std::vector<pub::DishThing> w;
            for (const Short& m : miss)
                w.push_back({ThingW + wide(short_of(m)), times(m).empty() ? 32 : ThingW + wide(times(m)), other_bundle(m.id)});
            const auto fit = pub::ThingsOfDish(w, Face - Pad - things_x, wide("+9"));
            int x = things_x;
            const auto put = [&](size_t k, const std::string& t, int width, int gap) {
                ck.things.push_back({icon(miss[k].id, 32), t, x, static_cast<int>(j) * pub::DishRowDy});
                x += width + gap;
            };
            for (const size_t k : fit.named)
                put(k, short_of(miss[k]), w[k].full, pub::DishThingGap);
            for (const size_t k : fit.bare)
                put(k, times(miss[k]), w[k].bare, pub::DishPicGap);
            ck.more.push_back(fit.left > 0 ? "+" + Num(static_cast<int64_t>(fit.left)) : "");
            ck.more_x.push_back(x);
        }
        pill("p2", ck.h > 0 ? "Your other recipes" : "", rows.missing_left > 0 ? more(rows.missing_left) + (rows.missing_left == 1 ? " needs something" : " need something") : "");
        list(3, {}, "");
        break;
    }
    case 3: {
        const uint16_t kit = by_label("RemakeKit");
        const int kits = kit ? in_pockets(kit) : 0;
        // WHY: ItemRemake: RemakeKitNum kits a change; ReBodyPatternNum is the last index, so +1
        const auto remake_of = [&](uint16_t id, int& cost, int& colours) {
            cost = 0, colours = 0;
            if (const Bcsv* rm = cat->Table("ItemRemake")) {
                const uint32_t kId = Bcsv::Key("ItemUniqueID", "u16"), kKits = Bcsv::Key("RemakeKitNum", "u16"),
                               kBody = Bcsv::Key("ReBodyPatternNum", "s8");
                for (size_t r = 0; r < rm->Rows(); ++r)
                    if (rm->U(r, kId) == id) {
                        cost = static_cast<int>(rm->U(r, kKits));
                        colours = rm->Has(kBody) ? rm->S(r, kBody) + 1 : 0;
                        return;
                    }
            }
        };
        struct Can {
            uint16_t id;
            uint32_t free;
            int cost, colours;
        };
        std::vector<Can> cans;
        for (int i = 0; i < slots; ++i)
            if (const live::Item& it = s.pockets[i]; !it.Empty() && it.id != kit)
                if (const auto* ci = cat->FindItem(it.id); ci && ci->remake >= 0 &&
                    std::none_of(cans.begin(), cans.end(), [&](const Can& c) { return c.id == it.id; })) {
                    Can c{it.id, it.free, 0, 0};
                    remake_of(it.id, c.cost, c.colours);
                    cans.push_back(c);
                }
        // WHY: the item chosen at the workbench is the pockets cursor's item (cItemMenu); with no cursor on one, nothing is claimed
        int at = -1;
        if (s.bag_cursor >= 0 && s.bag_cursor < slots && !s.pockets[s.bag_cursor].Empty())
            for (size_t k = 0; k < cans.size(); ++k)
                if (cans[k].id == s.pockets[s.bag_cursor].id)
                    at = static_cast<int>(k);
        const bool on_cursor = at >= 0;
        if (at < 0 && !cans.empty())
            at = 0;
        title(kTitles[3], cans.empty() ? std::string{"Nothing to customize"}
                                       : Num(static_cast<int64_t>(cans.size())) + " can be customized");
        const std::string kit_i = kit ? icon(kit, 40) : "";
        if (at < 0) {
            look(kit ? icon(kit, 190) : "", "", "", "In your pockets", kits > 0 ? Plural(kits, "kit", "kits") : std::string{"No kits"});
            band(0, "", "");
            facts({});
            pill("p1", "", "");
            tiles({});
            list(3, {}, "");
            pill("p2", "", "");
            break;
        }
        const Can& c = cans[static_cast<size_t>(at)];
        std::vector<Row> rs;
        if (kMomentsVersion == 2 && kits > 0) {
            int low = 0, high = 0;
            for (const Can& x : cans)
                low = x.cost > 0 && (low == 0 || x.cost < low) ? x.cost : low, high = std::max(high, x.cost);
            look(kit ? icon(kit, 190) : "", "", "", "In your pockets", kits > 0 ? Plural(kits, "kit", "kits") : std::string{"No kits"});
            band(low > 0 ? 2 : 0, "", low <= 0 ? std::string{} : "Each change takes " + (low == high ? Plural(low, "kit", "kits") : Num(low) + " to " + Num(high) + " kits"));
            const int64_t ksell = kit ? sell_of(kit) : 0;
            facts({{"Nook's Cranny buys a kit for", bell34, ksell > 0 ? Num(ksell) : ""}});
            pill("p1", "", "");
            tiles({});
            for (const Can& x : cans)
                if (const std::string nm = name_of(x.id, x.free); w26(nm) <= 220)
                    rs.push_back({art(x.id, 52), nm, "", "",
                                  x.colours > 0 ? Plural(x.colours, "color", "colors") : std::string{}});
            pill("p2", rs.empty() ? "" : "What you can customize", "");
            list(3, rs, "");
            break;
        }
        look(art(c.id, 190), "", "", on_cursor ? std::string{"Under your pockets cursor"} : std::string{"In your pockets"},
             name_of(c.id, c.free));
        band(c.cost > 0 && kits >= c.cost ? 2 : 1, kit_i,
             c.cost <= 0         ? std::string{"A change takes a kit"}
             : kits >= c.cost    ? Plural(c.cost, "kit", "kits") + " a change: enough for " + Plural(kits / c.cost, "change", "changes")
             : kits == 0         ? Plural(c.cost, "kit", "kits") + " a change: you have none"
                                 : Plural(c.cost, "kit", "kits") + " a change: " + Num(c.cost - kits) + " more needed");
        const int64_t sell = sell_of(c.id);
        facts({{c.colours > 0 ? Plural(c.colours, "color", "colors") + "  \xC2\xB7  Nook's Cranny buys" : std::string{"Nook's Cranny buys"}, bell34,
                sell > 0 ? Num(sell) : ""}});
        pill("p1", "", "");
        tiles({});
        for (size_t k = 0; k < cans.size(); ++k)
            if (const std::string nm = name_of(cans[k].id, cans[k].free); static_cast<int>(k) != at && w26(nm) <= 220)
                rs.push_back({art(cans[k].id, 52), nm, "", "",
                              cans[k].colours > 0 ? Plural(cans[k].colours, "color", "colors") : ""});
        pill("p2", rs.empty() ? "" : "Also in your pockets", "");
        list(3, rs, "");
        break;
    }
    case 5: {
        title(kTitles[5], "");
        const uint16_t tk = by_label("MilePlaneTicket");
        const int t = tk ? in_pockets(tk) : 0;
        look(tk ? icon(tk, 190) : "", "", "", "", tk ? name_of(tk) : std::string{});
        band(tk ? 1 : 0, "",
             t > 0 ? "You have " + Num(t) + " in your pockets, one per trip" : "None in your pockets yet");
        const int64_t tsell = tk ? sell_of(tk) : 0;
        // WHY: the Nook Stop ticket price (miles) is not in a game table (ItemParam has Price only)
        int free = 0;
        for (int i = 0; i < slots; ++i)
            free += s.pockets[i].Empty() ? 1 : 0;
        if (s.pockets_ok)
            facts({{"Free spaces", ui + "icon/pocket?s=34", Num(free)},
                   {"Nook's Cranny buys", bell34, tsell > 0 ? Num(tsell) : ""}});
        else
            facts({{"Nook's Cranny buys", bell34, tsell > 0 ? Num(tsell) : ""}});
        pill("p1", "", "");
        tiles({});
        pill("p2", "", "");
        list(3, {}, "");
        break;
    }
    case 6: {
        title(kTitles[6], "");
        // WHY: the loan is PlayerHouse and the storage capacity PlayerOther +0x496AC, not the 9,000-slot array
        kicon40 = ui + "icon/house?s=40";
        const int lv = s.house_level;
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
            band_gap = true;
        facts({{"Upgrades", "", lv >= 1 ? Num(lv - 1) + " of " + Num(house::Top - 1) : "", true},
               {"Loans paid", bell34, paid >= 0 ? Num(paid) : "", true}});
        pill("p1", "Your money", "");
        tiles({{"In the bank", bell44, s.bank >= 0 ? Num(s.bank) : "",
                s.bank < 0 || loan <= 0 ? "your savings"
                : s.bank >= loan        ? Num(s.bank - loan) + " once paid"
                                        : Num(loan - s.bank) + " short"},
               {"In your wallet", bell44, wallet, "cash to spend"},
               lv >= 1 && !top ? Tile{"The next loan", bell44, Num(house::Loan(lv)), "no interest"}
                                            : Tile{"Nook Miles", mile44, miles, "for the Nook Stop"}});
        int stored = 0;
        for (const live::Item& it : s.chest)
            stored += it.Empty() ? 0 : 1;
        std::vector<Row> rs;
        if (cap > 0)
            rs.push_back({ui + "icon/box?s=52", "Items stored at home", "", Num(stored) + " of " + Num(cap), "", ""});
        if (lv >= 1 && !top) {
            rs.push_back({ui + "icon/house?s=52", "It adds", "", house::Next(lv), "", ""});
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
    case 7: {
        title(kTitles[7], "");
        static const uint32_t kMusic = Crc32("Music");
        std::vector<const Catalog::Item*> kk;
        for (const auto& it : cat->Items())
            if (it.kind == kMusic)
                kk.push_back(&it);
        const int songs = static_cast<int>(kk.size());
        // WHY: owned songs: PlayerOther.ItemCollectBit, the same read the Critterpedia uses
        const bool own_ok = xs.collect_ok;
        int have = 0;
        std::vector<const Catalog::Item*> ask;
        for (const auto* it : kk) {
            if (own_ok && xs.Collected(it->id))
                ++have;
            else
                ask.push_back(it);
        }
        const Catalog::Item* rec = ask.empty() ? nullptr : ask[0];
        look(rec ? art(rec->id, 190) : "", "", "",
             own_ok ? "Song  \xC2\xB7  not in your music yet" : "Song  \xC2\xB7  a K.K. record",
             rec ? name_of(rec->id) : own_ok && songs > 0 ? "You have every K.K. song" : std::string{});
        const bool sat = s.clock_ok && s.wday == 6;
        band_face = true;
        band_kk = true;
        band(3, std::string{Key} + "icon/npc/tkkA?s=40",
             sat ? "Ask for it at his show tonight" : "Ask for it at his show");
        // WHY: Nook's Cranny does not sell K.K. songs; K.K. gives the one he plays, and Nook Shopping orders only songs you have
        facts({});
        hty = 50;
        bdy = 50;
        pill("p1", own_ok ? "Your music" : "K.K.'s songs", "");
        const int days = s.clock_ok ? (6 - s.wday + 7) % 7 : -1;
        std::string when;
        if (days >= 0) {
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
        // WHY: critic 12-20 (D1): "Your music" read as label-over-value blocks; each fact is a plate with its icon and one line
        const std::string kk44 = std::string{Key} + "icon/npc/tkkA?s=44";
        const Tile show{"", kk44,
                        days < 0 ? "" : days == 0 ? "Tonight from 6 PM" : when + (days == 1 ? ", tomorrow" : ", in " + Num(days) + " days"), ""};
        const std::string mine = own_ok ? Num(have) + " of " + Num(songs) + " songs" : songs > 0 ? Num(songs) + " songs in all" : "";
        short_tiles = tag_tiles = !mine.empty();
        if (!tag_tiles)
            tiles({});
        else if (show.v.empty())
            tiles({{"", note, mine, ""}});
        else
            tiles({{"", note, mine, ""}, show});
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
    case 8: {
        title(kTitles[8], "");
        const uint16_t part = by_label("JohnnyQuest1"); // WHY: ItemParam 2381, the communicator part
        // WHY: Player.EventFlag JohnnyPartsCount (EventFlagsPlayerParam uid 387) is the count found, Land.EventFlag JohnnyRequirePartsNum (EventFlagsLandParam uid 169) the count he asks for
        const int need_r = xs.place[live::ExtraSnapshot::JohnnyNeed];
        const int need = need_r > 0 && need_r <= 9 ? need_r : 0;
        const int slots = need ? need : 5;
        const int got_r = PlayerFlag(s, "JohnnyPartsCount");
        const int found = got_r >= 0 ? std::min(got_r, slots) : -1;
        const int parts = part ? std::min(slots, in_pockets(part)) : 0;
        const int have = found >= 0 ? found : parts;
        // WHY: his name is the game's (STR_SNpcName "gul")
        look("", ui + "npcphoto?who=gul&face=1&s=256", "", "A seagull sailor", Msg("String/Npc/STR_SNpcName", "gul"));
        const std::string all = need ? "all " + std::to_string(need) : std::string{"all his"};
        band(1, part ? icon(part, 40) : "",
             (need && have >= need) || (!need && found < 0 && parts >= 5)
                 ? "You have " + all + " communicator parts: give them to him"
                 : "Dig up his communicator parts for him");
        facts({{"Where they are", "", part ? std::string{"buried in the sand"} : ""}});
        pill("p1", "Before he leaves", "");
        std::string left;
        if (s.clock_ok) {
            const int now = s.h * 60 + s.mi, m = ((5 * 60 - now) % 1440 + 1440) % 1440;
            left = std::to_string(m / 60) + " h " + std::to_string(m % 60) + " min";
        }
        tiles({{"His thanks", "", "A souvenir", "in the mail the next day"},
               {"Time left", "", left, "he sails away at 5 AM"}});
        const std::string of = need ? " of " + std::to_string(need) : "";
        const int discs = need ? need : found >= 0 ? found : 5;
        const bool sec2 = part && (discs > 0 || found == 0);
        pill("p2", sec2 ? "Found so far" : "",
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
    const bool even = !compact && !tiny && !band_gap && hty == 0 && bdy == 0 && band_on && line_on;
    if (even)
        hty = kind_on ? 27 : 9, bdy = kind_on ? 33 : 15;
    o.I("m2.fy", compact ? -96 : band_gap ? -94 + hty : even ? (kind_on ? -1 : -19) : 0);
    o.I("m2.hty", hty);
    o.I("m2.bdy", bdy);
    const int cut = tiny ? 140 : compact ? 80 : 0;
    o.I("m2.p2y", p2y - cut);
    o.I("m2.hmn", 10 - cut / 20);
    o.I("m2.hfy", -cut);
    o.I("m2.htx", tiny ? -140 : 0);
    if (tiny)
        o.I("m2.kx", (kicon40.empty() ? 40 : 48) - 140);
    o.I("m2.hsc", tiny ? 423 : compact ? 654 : 962);
    const bool full2 = p2_on && (list_n > 0 || ck.h > 0 || !slot_row.empty()) && wide.v.empty();
    o.I("m2.p2on", full2 ? 1 : 0);
    const int p2dy = ((want == 2 || want == 3) && !p1_on ? -304 : short_tiles ? -50 : 0) + p2y - cut;
    o.I("m2.p2dy", p2dy);
    o.I("m2.p2dy2", p2dy);
    // WHY: critic 12-17: cooking and remake tiles had 8 px above and below their two lines; lifted pages have room under the card, so their tiles grow 16 px and the card 31 px
    const bool c3t = (want == 2 || (want == 3 && !p1_on)) && list_cols == 3 && list_n > 0;
    o.I("m2.c3t", c3t ? 1 : 0);
    const int songs_dy = tag_tiles && list_cols == 3 ? 7 : 0;
    o.I("m2.c3b1", p2dy + songs_dy);
    o.I("m2.c3b2", p2dy + songs_dy);
    o.I("m2.c3y1", p2dy + songs_dy + (c3t ? 8 : 0));
    o.I("m2.c3y2", p2dy + songs_dy + (c3t ? 23 : 0));
    // WHY: the package's manifest: the card's body is strips from 794 down, its foot at 1014 plus card_dy; with nothing under the plates it ends 21 px below them, 191 px of plates is the foot as drawn
    const int card_dy = ck.h > 0 ? ck.h - 191 : songs_dy + (c3t ? 31 : 0);
    o.I("m2.p2dyb", p2dy + card_dy);
    o.I("m2.p2mid", std::clamp((card_dy + 179) / 20, 0, 11));
    const auto each = [&](const std::string& name, const std::vector<Dish>& ds, size_t most, int dy) {
        o.I("m2.ck." + name + ".n", static_cast<int>(ds.size()));
        for (size_t k = 0; k < most; ++k) {
            const Dish d = k < ds.size() ? ds[k] : Dish{};
            const std::string p = "m2.ck." + name + "." + std::to_string(k) + ".";
            o.T(p + "i", d.i);
            o.T(p + "n", d.n);
            o.I(p + "x", d.x);
            o.I(p + "y", dy + d.y);
        }
    };
    each("r", ck.ready, pub::DishReadyMax, p2dy);
    each("d", ck.rows, pub::DishRowsMax, p2dy + ck.y);
    each("t", ck.things, pub::DishRowsMax * pub::DishThingsMax, p2dy + ck.y);
    for (int k = 0; k < pub::DishRowsMax; ++k) {
        const std::string p = "m2.ck.d." + std::to_string(k) + ".";
        const bool on = static_cast<size_t>(k) < ck.more.size();
        o.I("m2.ck.l" + std::to_string(k + 1), ck.lines == k + 1 ? 1 : 0);
        o.T(p + "more", on ? ck.more[static_cast<size_t>(k)] : std::string{});
        o.I(p + "mx", on ? ck.more_x[static_cast<size_t>(k)] : 0);
    }
    o.I("m2.ck.dy", p2dy + ck.y);
    o.I("m2.ck.nx", ck.need_x);
    o.T("m2.ck.rmore", ck.ready_more);
    o.I("m2.ck.rmx", ck.ready_x);
    o.I("m2.ck.rmy", p2dy + ck.ready_y);
    o.T("m2.ck.head", ck.lines > 0 ? ck.head : "");
    o.T("m2.ck.need", ck.rows.empty() ? "" : ck.need);
    o.I("m2.t2l", tiles_n == 2 && !tag_tiles && !short_tiles ? 1 : 0);
    o.I("m2.t2s", tiles_n == 2 && !tag_tiles && short_tiles ? 1 : 0);
    o.I("m2.tg", tiles_n == 2 && tag_tiles ? 1 : 0);
    o.I("m2.tg1", tiles_n == 1 && tag_tiles ? 1 : 0);
    o.I("m2.t3l", tiles_n == 3 && !short_tiles ? 1 : 0);
    o.I("m2.t3s", tiles_n == 3 && short_tiles ? 1 : 0);
    o.I("m2.p1l", p1_on && !short_tiles ? 1 : 0);
    o.I("m2.p1s", p1_on && short_tiles ? 1 : 0);
    for (size_t k = 0; k < 4; ++k) {
        const std::string q = "m2.mc." + std::to_string(k) + ".";
        o.I(q + "on", k < chips.size() ? 1 : 0);
        o.T(q + "i", k < chips.size() ? chips[k].first : std::string{});
        o.T(q + "t", k < chips.size() ? chips[k].second : std::string{});
    }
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
    for (const char* n : {"m2.f.l", "m2.f.none", "m2.f.0.i", "m2.f.0.n", "m2.f.0.t", "m2.f.1.i", "m2.f.1.n", "m2.f.1.t", "m2.st.l", "m2.st"})
        if (std::none_of(o.texts.begin(), o.texts.end(), [&](const auto& e) { return e.first == n; }))
            o.T(n, "");
}

}
