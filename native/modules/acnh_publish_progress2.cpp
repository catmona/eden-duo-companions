// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The v5 progress2 screens (context/mocks/p3, p3_progress2.py geometry): one page "pg2" (ui.pg 110,
// h-progress2/patch_v5progress2.py) for five screens. Which screen (pg2.on):
//   1 drop-off      the pockets item against the drop-off box and the counter (diagnostics only: no box probe)
//   2 own house     inside a player house (SceneStructure 1-8): storage upgrades and what storage holds
//   3 bridge        the stone bridge kit against the wallet and savings, bridges and inclines built
//                   (diagnostics only: Resident Services belongs to the ABD and Tom Nook's talk)
//   4 stamp rally   Museum Day's stamps found today, wing by wing (diagnostics only: the event day is not read)
//   5 hotel         inside the hotel (SceneStructure 42): the snow globe in tickets, the other souvenirs
// Diagnostics: `adb shell setprop debug.acnh.pg2 <n>` shows screen n, "" ends it.
// Layouts: pg2.A (look card + one section: 1, 2, 3), pg2.B (one section from the top: 4), pg2.C (look card,
// a tile section and a row section: 5). Every value is the game's, read now, or "" and drawn absent:
//   pg2.title / pg2.plate / pg2.subx / pg2.sub   the title plate and the subtitle after it
//   pg2.pic, pg2.kicon/kx, pg2.kind, pg2.name     the look card
//   pg2.band / pg2.bicon / pg2.btxt / pg2.bx      the band under the name
//   pg2.bk1 / bk2 / bk3                            1 for the band type shown (the night ink copy keys on it)
//   pg2.f<k>.l / .i / .v / .vx (k 0..2)           three facts: label, icon, value (moved past the icon)
//   pg2.sA|sB|sC, pg2.pX / pX t / pX n            a section's card (its height), pill, title and note
//   pg2.r<j>.i / .l / .v / .b, pg2.<X><j>b|n|t     gate rows: icon, label, value, bar (0..1000); on with or
//                                                  without a bar, and its "?" mark
//   pg2.t<k>.n / .v / .i / .c                      the hotel's other souvenirs: name, price in tickets, picture, catalog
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

// shops14b: "A right room" mid-line reads "a right room" (r5: the capital A in "Next: A right room")
std::string Lower1(std::string t) {
    if (!t.empty() && t[0] >= 'A' && t[0] <= 'Z')
        t[0] = static_cast<char>(t[0] - 'A' + 'a');
    return t;
}


int ForcedPg2() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.pg2", b) > 0 && b[0] >= '1' && b[0] <= '5')
        return b[0] - '0';
#endif
    return 0;
}

constexpr const char* kGreen = "2f7a5e";
} // namespace

int Publisher::Pg2Of(const live::LiveSnapshot& s) const {
    if (const int f = ForcedPg2())
        return f;
    const int sc = live::SceneStructure(s.stage_name);
    if (sc >= 1 && sc <= 8)
        return 2;
    if (sc == 42)
        return 5;
    return 0;
}

void Publisher::BuildProgress2(const live::LiveSnapshot& s) {
    // a standing page: every moment the player opened now outranks it (acnh_page_priority.h); a forced one never yields
    const int forced = ForcedPg2();
    const int want = !forced && page_priority::Yields(page_priority::Pg::OwnHouse, claims) ? 0 : Pg2Of(s);
    if (want != pg2_was)
        pg2_dismissed = false;
    pg2_was = want;
    Catalog* cat = services.catalog;
    const bool on = want > 0 && !pg2_dismissed && cat && lang >= 0;
    pg2_scr = want > 0 && cat && lang >= 0 ? want : 0;
    Out& o = o_pg2;
    o.Clear();
    o.I("pg2.on", on ? want : 0);
    if (!on)
        return;
    const Lang l = static_cast<Lang>(lang);
    const std::string ui = std::string{Key} + "ui/";
    const auto icon = [&](uint16_t id, int px) {
        return std::string{Key} + "icon/item/" + std::to_string(id) + "?s=" + std::to_string(px) + "&trim=1";
    };
    const auto name_of = [&](uint16_t id, uint32_t free = 0) {
        return ItemTitle(s, id, free, false);
    };
    const auto w30 = [&](const std::string& t) { return static_cast<int>(widths.Measure(t)) * 5 / 10; };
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
    const std::string bell34 = ui + "icon/bellc?s=34", ticket34 = ui + "icon/ticket?s=34";

    const int layout = want == 4 ? 2 : want == 5 ? 3 : 1;
    o.I("pg2.A", layout == 1 ? 1 : 0);
    o.I("pg2.B", layout == 2 ? 1 : 0);
    o.I("pg2.C", layout == 3 ? 1 : 0);
    o.I("pg2.lk", layout != 2 ? 1 : 0);

    const auto title = [&](const std::string& t, const std::string& sub) {
        const int pw = std::clamp(w44(t) + 64, 160, 880);
        o.T("pg2.title", t);
        o.T("pg2.plate", ui + "nameplate?w=" + std::to_string(pw) + "&h=88&c=" + kGreen + "&cw=900");
        o.I("pg2.subx", pw);
        o.T("pg2.sub", sub);
    };
    const auto look = [&](const std::string& pic, const std::string& kicon, const std::string& kind,
                          const std::string& name) {
        o.T("pg2.pic", pic);
        o.T("pg2.kicon", kicon);
        o.I("pg2.kx", kicon.empty() ? 0 : 44); // nightc7: a 34 px kind icon and 10 px
        o.T("pg2.kind", kind);
        o.T("pg2.name", name);
    };
    // band: 0 none, 1 total, 2 done, 3 alert
    const auto band = [&](int type, const std::string& bicon, const std::string& txt) {
        static const char* const cols[] = {"", "f6efd8", "dcebd2", "fbe3d2"}; // alert: the design's fbe3d2
        o.T("pg2.band", type > 0 && !txt.empty() ? ui + "card?w=872&h=64&r=18&c=" + cols[type] : std::string{});
        o.T("pg2.bicon", type > 0 && !txt.empty() ? bicon : std::string{});
        o.T("pg2.btxt", type > 0 ? txt : std::string{});
        o.I("pg2.bx", bicon.empty() ? -38 : 0);
        // shops14d (r5: the "g" of "Stone bridge" ended 1-2 px above the band): the band 6 px lower under a name
        o.I("pg2.by", want == 2 || want == 3 ? 6 : 0);
        for (int k = 1; k <= 3; ++k) // nightc5: the words' colour at C2 by band type (total / done cream, alert gold)
            o.I("pg2.bk" + std::to_string(k), type == k && !txt.empty() ? 1 : 0);
    };
    struct Fact {
        std::string l, i, v;
    };
    const auto facts = [&](std::vector<Fact> fs) {
        for (size_t k = 0; k < 3; ++k) {
            const std::string p = "pg2.f" + std::to_string(k) + ".";
            const Fact f = k < fs.size() ? fs[k] : Fact{};
            o.T(p + "l", f.l);
            o.T(p + "i", f.i); // the design's icon before the value, read or not (FIX-p3-shared 7)
            o.T(p + "v", f.v.empty() ? std::string{"-"} : f.v);
            o.I(p + "vx", f.i.empty() ? 0 : 44);
            o.I(p + "on", f.l.empty() ? 0 : 1);
        }
    };
    const auto section = [&](char X, int rows, const std::string& t, const std::string& note) {
        const std::string p = std::string{"pg2.p"} + X;
        for (int k = 0; k <= 4; ++k) // the section's card, as tall as its rows (a static card for each count)
            o.I(std::string{"pg2."} + X + "h" + std::to_string(k), k == rows ? 1 : 0);
        o.T(p, t.empty() ? std::string{} // no title: the plate is hidden with it
                         : ui + "nameplate?w=" + std::to_string(std::clamp(w30(t) + 48, 120, 700)) + "&h=56&c=" +
                               kGreen + "&cw=700");
        o.T(p + "t", t);
        o.T(p + "n", note);
    };
    struct Row {
        std::string i, l, v;
        int bar = -1; // 0..1000, -1 = no bar
        bool tip = false;
    };
    const auto rows = [&](char X, int max, std::vector<Row> rs) {
        for (int j = 0; j < 4; ++j) {
            const std::string p = "pg2.r" + std::to_string(j) + ".";
            const bool has = j < static_cast<int>(rs.size());
            const Row r = has ? rs[j] : Row{};
            o.T(p + "i", r.i);
            o.T(p + "l", r.l);
            o.T(p + "v", r.v);
            o.I(p + "b", std::clamp(r.bar, 0, 1000));
            // shops14d (r5 M8: own-house, bridge and stamp-rally rows held their words in the left quarter): there the
            // value ends at the tile's right edge (1176, the icon's 18 px mirrored) on the label's line, both centred
            // in the space over the bar; drop-off and the hotel keep the stacked rows (offsets 0)
            const bool right = has && (want == 2 || want == 3 || want == 4) && !r.v.empty();
            const bool bar = r.bar >= 0;
            o.I(p + "vx", right ? std::max(0, 1028 - w44(r.v)) : 0);
            o.I(p + "vy", !right ? 0 : X == 'B' ? (bar ? -44 : -42) : (bar ? -30 : -39));
            o.I(p + "ly", !right ? 0 : X == 'B' ? (bar ? 8 : 15) : (bar ? 22 : 17));
            for (const char Y : {'A', 'B', 'C'}) {
                const std::string q = std::string{"pg2."} + Y + std::to_string(j);
                const bool here = has && Y == X && j < max;
                o.I(q + "b", here && r.bar >= 0 ? 1 : 0);
                o.I(q + "n", here && r.bar < 0 ? 1 : 0);
                o.I(q + "t", here && r.tip ? 1 : 0);
            }
        }
    };
    const auto of = [&](int64_t n, int64_t m) { return Num(n) + " of " + Num(m); };
    const auto permille = [&](int64_t n, int64_t m) { return m > 0 ? static_cast<int>(n * 1000 / m) : 0; };

    // shops13 (r4): the house stage as a whole title ("A house with a left room", not the fragment "With a left room")
    const auto StageTitle = [](int lv) -> std::string {
        const std::string st = house::Stage(lv);
        if (st.rfind("With ", 0) == 0)
            return "A house w" + st.substr(1);
        if (st == "One room")
            return "A one-room house";
        if (st == "A bigger room")
            return "A house with a bigger room";
        return st;
    };
    switch (want) {
    case 1: { // drop-off: the pockets item under the cursor (or the first that sells)
        title("Drop-off box", "Outside Nook's Cranny");
        int at = -1;
        if (s.bag_cursor >= 0 && s.bag_cursor < slots && !s.pockets[s.bag_cursor].Empty())
            at = s.bag_cursor;
        for (int i = 0; at < 0 && i < slots; ++i)
            if (!s.pockets[i].Empty())
                if (const auto* ci = cat->FindItem(s.pockets[i].id); ci && ci->price > 0)
                    at = i;
        if (at < 0) {
            look(ui + "icon/box?s=190", ui + "icon/pocket?s=34", "Nothing \xC2\xB7 in your pockets", "Nothing to drop off");
            band(0, "", "");
            facts({{"The box pays", bell34, ""}, {"Paid", "", ""}, {"The counter pays", bell34, ""}});
            section('A', 0, "Instead", "");
            rows('A', 2, {});
            break;
        }
        const live::Item& it = s.pockets[at];
        const auto* ci = cat->FindItem(it.id);
        const int64_t n = StackCount(*cat, it);
        const int64_t counter = ci && ci->price > 0 ? ci->price / 4 * n : 0;
        const int64_t box = counter * 8 / 10;
        static const uint32_t kMus[] = {Crc32("Fossil"), Crc32("Insect"), Crc32("Fish"), Crc32("DiveFish"),
                                        Crc32("Picture"), Crc32("Sculpture")};
        const bool museum = ci && std::find(std::begin(kMus), std::end(kMus), ci->kind) != std::end(kMus);
        const bool donated =
            s.donated_ok && std::find(s.donated.begin(), s.donated.end(), it.id) != s.donated.end();
        const bool wanted = museum && s.donated_ok && !donated;
        // the design's "<kind icon> Fossil \xC2\xB7 in your pockets" (FIX-dropoff 1): ItemParam.ItemKind in a word
        static const std::pair<uint32_t, const char*> kKind[] = {
            {Crc32("Fossil"), "Fossil"},     {Crc32("Insect"), "Bug"},        {Crc32("Fish"), "Fish"},
            {Crc32("DiveFish"), "Sea creature"}, {Crc32("Picture"), "Art"}, {Crc32("Sculpture"), "Art"},
            {Crc32("Axe"), "Tool"},          {Crc32("AxeStone"), "Tool"},     {Crc32("Net"), "Tool"},
            {Crc32("FishingRod"), "Tool"},   {Crc32("Shovel"), "Tool"},       {Crc32("Slingshot"), "Tool"},
            {Crc32("Ladder"), "Tool"},       {Crc32("Watering"), "Tool"},     {Crc32("Ftr"), "Furniture"},
            {Crc32("Tops"), "Clothing"},     {Crc32("Bottoms"), "Clothing"}, {Crc32("Cap"), "Clothing"},
            {Crc32("Shoes"), "Clothing"},    {Crc32("Socks"), "Clothing"},   {Crc32("Accessory"), "Clothing"},
            {Crc32("Bag"), "Clothing"},      {Crc32("Umbrella"), "Clothing"}, {Crc32("Flower"), "Flower"},
            {Crc32("Ore"), "Material"},      {Crc32("Turnip"), "Turnips"},   {Crc32("Vegetable"), "Crop"},
            {Crc32("Rug"), "Rug"},           {Crc32("Music"), "Song"},       {Crc32("Poster"), "Poster"},
            {Crc32("Fence"), "Fence"},       {Crc32("Gyroid"), "Gyroid"},    {Crc32("Money"), "Bells"}};
        const char* word = "Item";
        for (const auto& [k, w] : kKind)
            if (ci && ci->kind == k)
                word = w;
        std::string kic = ui + "icon/pocket?s=34";
        if (museum)
            kic = std::string{Key} + "map/icon/museum?s=34"; // nightc7: the design's 34 px museum mark
        else if (ci && ci->menu_icon.starts_with("Layout_MenuIcon_"))
            kic = std::string{Key} + "icon/menu/" + ci->menu_icon.substr(16) + "?s=34";
        look(icon(it.id, 190), kic, std::string{word} + "  \xC2\xB7  in your pockets", name_of(it.id, it.free));
        // nightc6 (FIX-night-c5 item 4): Blathers' face before the band words, as the design draws it (not the museum mark)
        if (wanted)
            band(3, std::string{Key} + "icon/npc/owl?s=36&trim=1", "Blathers still wants this one");
        else if (museum && donated)
            band(2, std::string{Key} + "icon/npc/owl?s=36&trim=1", "Blathers has this one");
        else if (counter > 0) // visitors11 (b13): the facts give both prices and the day; the band says what they do not
            band(1, ui + "icon/box?s=36", "The box takes it at any hour");
        else
            band(1, ui + "icon/pocket?s=36", "Nook's Cranny does not buy this one");
        facts({{"The box pays", bell34, counter > 0 ? Num(box) : ""},
               {"Paid", "", "Tomorrow"},
               {"The counter pays", bell34, counter > 0 ? Num(counter) : ""}});
        std::vector<Row> rs;
        if (wanted)
            rs.push_back({std::string{Key} + "map/icon/museum?s=60", "Give it to Blathers", "Donate it at the museum"}); // nightc7: the museum building, as the design
        if (counter > 0)
            // shops13 (r4): the row leads with what the counter adds over the box, its hours on the label line
            // shops14b (r5 M15: 480 and 600 in the facts, then "120 Bells more"): the row says when, not the sum again
            rs.push_back({ui + "icon/bellr?s=64", "Or sell it at the counter today", "8 AM to 10 PM"});
        // home12 (newday/drop-off hole): what the box pays for all the pockets hold that sells, tools and Bells left out
        {
            int64_t all = 0, all_counter = 0;
            int things = 0;
            static const uint32_t kKeep[] = {Crc32("Axe"),     Crc32("AxeStone"),  Crc32("Net"),
                                             Crc32("FishingRod"), Crc32("Shovel"), Crc32("Slingshot"),
                                             Crc32("Ladder"),  Crc32("Watering"),  Crc32("Money")};
            for (int i = 0; i < slots; ++i) {
                if (s.pockets[i].Empty())
                    continue;
                const auto* pi = cat->FindItem(s.pockets[i].id);
                if (!pi || pi->price <= 0 || std::find(std::begin(kKeep), std::end(kKeep), pi->kind) != std::end(kKeep))
                    continue;
                all += pi->price / 4 * StackCount(*cat, s.pockets[i]) * 8 / 10;
                all_counter += pi->price / 4 * StackCount(*cat, s.pockets[i]);
                ++things;
            }
            // shops13 (r4): the whole pockets as the alternatives (it repeated "the box pays tomorrow" as a row), the box
            // and the counter, so the card fills the page
            if (things > 1 && all > box) {
                // shops14b (r5 M19: the rows were about all 28 things, not the item): one row, named as the whole
                // pockets with this item among them
                rs.push_back({ui + "icon/box?s=64",
                              "With the " + std::to_string(things - 1) + " other things you carry: box " + Num(all) + " Bells",
                              "counter " + Num(all_counter)});
            }
        }
        section('A', static_cast<int>(std::min<size_t>(rs.size(), 3)), "Other ways to part with it", "");
        rows('A', 3, rs);
        break;
    }
    case 2: { // own house: the stage, the loan, the storage and the next room, all from the save (home9)
        // PlayerHouse.HouseLevel and the loan (main.dat 0x33CBE0 + player x 0x28A28, +0 and +0x10), the loans taken
        // (+0x18), the storage capacity (PlayerOther +0x496AC): acnh_live.cpp. "House" is said once, in the title
        const int lv = s.house_level;
        // places11: the loan and the storage only as the level read allows them (house::LoanLeft / Cap): wave 11's
        // judges saw a loan bigger than the level's and a capacity five levels up on one page
        const int64_t loan = house::LoanLeft(s), paid = house::Paid(s);
        const int cap = house::Cap(s);
        const bool top = lv == house::Top;
        int64_t stored = 0;
        for (const live::Item& it : s.chest)
            stored += it.Empty() ? 0 : 1;
        title("Your house", "Its loans and rooms"); // shops13 (r4): Tom Nook is named once, in the kicker
        // the game's home mark (IconCatHome, ui/icon/house): the map's house mark (map/icon/playerhouse) is not drawn
        // off the map page (places11: the judges saw it missing)
        look(ui + "icon/house?s=190", std::string{Key} + "icon/npc/rco?s=34",
             "Built by Tom Nook",
             lv >= 1 ? StageTitle(lv) : "Rooms not read");
        // each value once (places11, b09: the storage twice, the loan three times): the band the loan left, the
        // facts what is paid, the savings and the rooms, the rows the storage and what the next room brings
        if (loan > 0)
            band(s.bank >= loan ? 2 : 3, bell34, Num(loan) + " Bells left on the loan" + // shops13: covered is good news
                                (s.bank >= loan ? ": your savings cover it" : ", paid at the ATM"));
        else if (loan == 0 && !top && lv >= 1)
            band(2, bell34, std::string{"Loan paid off: "} + Lower1(house::Next(lv)) + " is next");
        else if (loan == 0 && top)
            band(2, bell34, "Every loan paid off and every room built");
        else
            band(0, "", "");
        facts({{"Loans paid", bell34, paid >= 0 ? Num(paid) : ""},
               {"In savings", bell34, s.bank >= 0 ? Num(s.bank) : ""},
               {"Upgrades", "", lv >= 1 ? of(lv - 1, house::Top - 1) : ""}}); // shops14b (r5: house glyph x3)
        std::vector<Row> rs;
        if (cap > 0)
            rs.push_back({ui + "icon/box?s=64", "Items stored", of(stored, cap), permille(stored, cap)});
        if (lv >= 1 && !top) {
            // shops13 (r4): the game's home mark (the flat black plyhs read as a mask by day); the next room's storage
            // as its gain, the stored count is said once (row 1)
            rs.push_back({ui + "icon/bellr?s=64",
                          "Next: " + Lower1(house::Next(lv)), Num(house::Loan(lv)) + " Bells"});
            rs.push_back({ui + "icon/box?s=64", "Then it holds", Num(house::Storage(lv + 1)) + " items"});
        } else if (top && cap > 0) {
            const int done = house::ExpansionsDone(cap);
            rs.push_back({ui + "icon/box?s=64", "Storage upgrades", of(done, 6), permille(done, 6)});
            if (done < 6)
                rs.push_back({ui + "icon/box?s=64", "Next storage", Num(house::Expansions[done]) + " items"});
        }
        // three rows: layout A has a third row (patch_v5home9) and the three-row card ends at 1056 of 1080
        section('A', static_cast<int>(std::min<size_t>(rs.size(), 3)),
                top ? "Your storage" : "Storage and the next room", "");
        rows('A', 3, rs);
        break;
    }
    case 3: { // the stone bridge kit, bridges and inclines built
        title("Bridges and inclines", "Tom Nook's construction kits");
        look(std::string{Key} + "icon/menu/Bridge?s=190", std::string{Key} + "icon/npc/rco?s=34&trim=1", // b12: tiny
             "Bridge kit \xC2\xB7 Resident Services", "Stone bridge");
        const auto* ci = cat->FindItem(by_label("BridgeStone"));
        const int64_t price = ci ? ci->price : 0;
        if (price > 0 && s.bank >= 0 && s.wallet >= 0)
            // visits13: the kit is paid in cash at the counter, so the band says what to take out of the bank
            band(s.wallet >= price ? 2 : s.bank + s.wallet >= price ? 2 : 3, bell34,
                 s.wallet >= price            ? "Your wallet covers it"
                 : s.bank + s.wallet >= price ? "Withdraw " + Num(price - s.wallet) + " Bells at the ATM to buy it"
                                              : Num(price - s.bank - s.wallet) + " Bells short");
        else
            band(0, "", "");
        facts({{"Price", bell34, price > 0 ? Num(price) : ""},
               {"In your wallet", bell34, s.wallet >= 0 ? Num(s.wallet) : ""},
               {"In savings", bell34, s.bank >= 0 ? Num(s.bank) : ""}});
        int bridges = 0, slopes = 0;
        const bool read = s.structures.size() >= 47 * 0x14;
        for (size_t e = 0; read && e < 47; ++e) {
            const uint8_t* p = s.structures.data() + e * 0x14;
            if (p[7] & 1)
                continue;
            const int uid = p[0] | p[1] << 8;
            bridges += uid == 26 ? 1 : 0;
            slopes += uid == 27 ? 1 : 0;
        }
        // a third row (wave 10, b03: two rows left about 200 px empty under the card). visitors11 (b12): "Still to
        // build" said the two counts again; the third row is the rating each one adds (it was the pill's note). The
        // game allows 10 of each since version 2.0 (8 before)
        constexpr int kMax = 10;
        section('A', read ? 3 : 0, "Built on your island", "");
        if (read) {
            rows('A', 3, {{std::string{Key} + "icon/menu/Bridge?s=64", "Bridges", of(bridges, kMax), permille(bridges, kMax)},
                          {std::string{Key} + "icon/menu/Slope?s=64", "Inclines", of(slopes, kMax), permille(slopes, kMax)},
                          // shops14b (r5: the biggest type was the static "15 points for each one built"): the
                          // value is what the built ones add, the rule on the label line
                          {ui + "icon/island?s=64", "Island rating, 15 points each",
                           "+" + Num(15 * (bridges + slopes)) + " points"}});
        } else
            rows('A', 2, {});
        break;
    }
    case 4: { // Museum Day: stamps found today
        title("Stamp rally", "Museum Day \xC2\xB7 May 18 to 31");
        o.I("pg2.lk", 0);
        static const char* const kWing[] = {"Insect", "Fish", "Fossil", "Art"};
        static const char* const kLab[] = {"Bugs wing", "Fish wing", "Fossil wing", "Art gallery"};
        static const char* const kW[] = {"i", "f", "o", "a"};
        static const char* const kC[] = {"4f8f3a", "3a74a8", "8a5a2e", "a8486a"};
        std::vector<Row> rs;
        bool read = true;
        int all = 0;
        for (int w = 0; w < 4; ++w) {
            int n = 0;
            for (int k = 1; k <= 3; ++k) {
                const int f = PlayerFlag(s, std::string{"Owl"} + kWing[w] + "StampRally" + std::to_string(k));
                if (f < 0)
                    read = false;
                n += f > 0 ? 1 : 0;
            }
            all += n;
            rs.push_back({ui + "icon/stamp?s=64&w=" + kW[w] + "&c=" + (n > 0 ? kC[w] : "b09a64"), kLab[w],
                          read ? of(n, 3) : "", read ? permille(n, 3) : -1}); // b13: no lone "?" on the first
        }
        // visits13: "today" is in the title, so the note counts the card (it said the daily reset a second time)
        section('B', 4, "Stamps found today", read ? std::to_string(all) + " of 12 on the card" : "");
        rows('B', 4, rs);
        break;
    }
    case 5: { // the hotel: the snow globe in tickets, the other souvenirs
        title("Hotel catalog", "Souvenir shop \xC2\xB7 paid in Hotel Tickets");
        const uint16_t globe = by_label("FtrHotelSnowglobe");
        const auto* gi = globe ? cat->FindItem(globe) : nullptr;
        const int64_t tickets_price = gi && gi->price > 0 ? gi->price / 100 : 0;
        // shops11b (b12 device shot: the real snow globe is drawn there, the leaf is the PC lab only, whose romfs
        // lacks the Happy Home Paradise furniture icons): the globe's own item picture; the hotel mark when unread
        look(globe ? std::string{Key} + "icon/item/" + std::to_string(globe) + "?s=190&trim=1" : ui + "icon/hotel?s=190",
             "", // chrome13b (L02): no ticket on the status line
             // shops14a (r5 M15: "Souvenir" three times on the page): the subtitle names the shop, the kicker the kind
             "Furniture", globe ? name_of(globe) : "");
        if (globe && xs.collect_ok) // PlayerOther.ItemCollectBit: the items the catalog lists
            // places12: the hotel's mark on the status line; the ticket is the price's picture, not a status
            band(xs.Collected(globe) ? 2 : 3, "", // chrome13b (L02): the pill carries its words only
                 xs.Collected(globe) ? "In your catalog" : "Not in your catalog yet");
        else
            band(0, "", "");
        const uint16_t tid = by_label("HotelTicket");
        int64_t have = -1;
        if (tid && s.pockets_ok) {
            have = 0;
            for (int i = 0; i < slots; ++i)
                if (!s.pockets[i].Empty() && s.pockets[i].id == tid)
                    have += StackCount(*cat, s.pockets[i]);
        }
        // only the values read: "After buying" when the tickets pay for it, "Tickets short" when they do not
        std::vector<Fact> fs{{"Price", ticket34, tickets_price > 0 ? Num(tickets_price) : ""}};
        if (have >= 0)
            fs.push_back({"Your tickets", ticket34, Num(have)});
        if (have >= 0 && tickets_price > 0)
            fs.push_back(have >= tickets_price ? Fact{"After buying", ticket34, Num(have - tickets_price)}
                                               : Fact{"Tickets short", ticket34, Num(tickets_price - have)});
        // visits13: the tickets held are no item in ItemParam (no HotelTicket label in the 11,445 items), so with no
        // balance read the row says what the price costs in room designs (200 tickets each, the game's constant)
        // shops14a (r5 hotel: "Rooms to design 1" unclear with no balance): the value says what it counts
        if (have < 0 && tickets_price > 0) {
            const int64_t r = (tickets_price + 199) / 200;
            // shops14f (PC lab: "1 room design" and then "Earned by designing" wrapped over their value): a short
            // label and a short value, each on one line
            fs.push_back({"Earned by", ui + "icon/hotel?s=34", Num(r) + (r == 1 ? " design" : " designs")});
        }
        static const char* const kOther[] = {"FtrHotelMug", "FtrHotelClockW", "FtrHotelTowelrackWall"};
        // shops14a (r5 M8: the stats row's right third blank): the four souvenirs' sum, ItemParam.Price / 100 each
        int64_t all4 = tickets_price, cheaper = 0;
        for (const char* lab : kOther)
            if (const uint16_t id = by_label(lab))
                if (const auto* ci = cat->FindItem(id); ci && ci->price > 0) {
                    all4 += ci->price / 100;
                    cheaper += ci->price / 100 < tickets_price ? 1 : 0;
                }
        if (fs.size() < 3 && tickets_price > 0 && all4 > tickets_price)
            fs.push_back({"All four", ticket34, Num(all4)});
        facts(fs);
        // visits13: when the three agree, the section's note says it once ("none in your catalog yet") and the tiles
        // keep their line for the one that differs only (it said "Not in catalog" three times under the globe's band)
        int listed = 0, known = 0;
        for (int k = 0; k < 3; ++k)
            if (const uint16_t id = by_label(kOther[k]); id && xs.collect_ok)
                ++known, listed += xs.Collected(id) ? 1 : 0;
        const bool same = known == 3 && (listed == 0 || listed == 3);
        // shops14a (r5 M19 and M15: "Other souvenirs" copied the shop list, "catalog" said three times): the list is
        // what costs fewer tickets than the globe (each one's ItemParam price), and its note says it once
        section('T', 0, cheaper == 3 ? "For fewer tickets" : "Also at the desk",
                same ? (listed == 0 ? "you have had none yet" : "you have had all three") : "");
        for (int k = 0; k < 3; ++k) {
            const uint16_t id = by_label(kOther[k]);
            const auto* ci = id ? cat->FindItem(id) : nullptr;
            o.T("pg2.t" + std::to_string(k) + ".n", id ? name_of(id) : "");
            o.T("pg2.t" + std::to_string(k) + ".v", ci && ci->price > 0 ? Num(ci->price / 100) : "");
            // shops11c: the souvenir's own picture (its ResName's Layout_FtrIcon_, as the globe above)
            // places12b: the picture at the tile's 120 px, and whether the catalog lists it (the globe's band read)
            o.T("pg2.t" + std::to_string(k) + ".i",
                id ? std::string{Key} + "icon/item/" + std::to_string(id) + "?s=120&trim=1" : std::string{});
            o.T("pg2.t" + std::to_string(k) + ".c",
                id && xs.collect_ok && !same ? (xs.Collected(id) ? "In your catalog" : "Not in catalog") : "");
        }
        // save11b C2: the rooms the hotel has open, Land.EventFlag HotelUnlockNormalRoomNumber (EventFlagsLandParam
        // uid 558, 0..8), read on every page; which rooms are designed is not in any save layout known, so the row
        // says open, not designed. The tickets' room designs (200 each, the hotel desk) move to the note
        const int open = xs.place[live::ExtraSnapshot::HotelRooms];
        // places12: designing a room earns the tickets (mocks/p3/NOTES-mo.md 3.1: 200 a design, up to 2 rooms a day);
        // "your tickets buy N designs" read as a price
        const std::string buy = "each room you design earns 200";
        if (open >= 0 && open <= 8) {
            section('C', 1, "Hotel rooms", buy);
            rows('C', 1, {{ui + "icon/hotel?s=64", "Rooms open", of(open, 8), permille(open, 8)}});
        } else if (have >= 0) {
            section('C', 1, "Your tickets", buy);
            rows('C', 1, {{ui + "icon/ticket?s=64", "Hotel Tickets", Num(have)}});
        } else { // the pockets not read: the desk's price alone, never an empty card (places11, b03)
            section('C', 1, "At the hotel desk", "");
            rows('C', 1, {{ui + "icon/hotel?s=64", "Each room you design earns", "200 Hotel Tickets"}});
        }
        break;
    }
    default:
        break;
    }
}

} // namespace acnh
