// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: no probe reads the drop-off box, the event day or which bridge talk is open, so screens 1, 3 and 4 are diagnostics only
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_goods.h"
#include "acnh_lang.h"
#include "acnh_shops.h"

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {

using namespace pub;

namespace {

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
}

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
    const int forced = ForcedPg2();
    const int at = !forced && page_priority::Yields(page_priority::Pg::OwnHouse, claims) ? 0 : Pg2Of(s);
    const bool storage = house::Cap(s) > 0 || std::any_of(s.chest.begin(), s.chest.end(), [](const live::Item& i) { return !i.Empty(); });
    const int want = at == 2 && !storage ? 0 : at;
    if (const int place = Pg2Of(s); place != pg2_was) {
        pg2_dismissed = false;
        pg2_was = place;
    }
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

    int fy = 0, hty = 0;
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
        o.I("pg2.kx", kicon.empty() ? 0 : 44);
        o.I("pg2.kcx", -((kicon.empty() ? 0 : 48 + 14) + DrawnW(widths, kind, 34)) / 2);
        o.T("pg2.kind", kind);
        o.T("pg2.name", name);
    };
    const auto band = [&](int type, const std::string& bicon, const std::string& txt) {
        // WHY: DESIGN.md rule "panels ... close to the cream, nothing too colourful": one neutral strip, the warning keeps its tone
        static const char* const cols[] = {"", "f6efd8", "f6efd8", "fbe3d2"};
        o.T("pg2.band", type > 0 && !txt.empty() ? ui + "card?w=872&h=64&r=18&c=" + cols[type] : std::string{});
        o.T("pg2.bicon", type > 0 && !txt.empty() ? bicon : std::string{});
        o.T("pg2.btxt", type > 0 ? txt : std::string{});
        o.I("pg2.bx", bicon.empty() ? -38 : 0);
        o.I("pg2.by", want == 2 || want == 3 ? 6 : 0);
        for (int k = 1; k <= 3; ++k)
            o.I("pg2.bk" + std::to_string(k), type == k && !txt.empty() ? 1 : 0);
    };
    struct Fact {
        std::string l, i, v;
    };
    const auto facts = [&](std::vector<Fact> fs, bool wide = false) {
        o.I("pg2.fw.on", wide ? 1 : 0);
        o.T("pg2.fw.v", wide && !fs.empty() ? fs[0].v : std::string{});
        for (size_t k = 0; k < 3; ++k) {
            const std::string p = "pg2.f" + std::to_string(k) + ".";
            const Fact f = k < fs.size() ? fs[k] : Fact{};
            o.T(p + "l", f.l);
            o.T(p + "i", f.i);
            o.T(p + "v", wide ? std::string{} : f.v.empty() ? std::string{"-"} : f.v);
            o.I(p + "vx", f.i.empty() ? 0 : 44);
            o.I(p + "cx", -((f.i.empty() ? 0 : 44) + DrawnW(widths, f.v.empty() ? std::string{"-"} : f.v, 34)) / 2);
            o.I(p + "on", f.l.empty() ? 0 : 1);
        }
        const bool one = want == 5 && fs.size() == 1 && !fs[0].v.empty();
        const int lw = one ? DrawnW(widths, fs[0].l, 34) : 0, vw = one ? DrawnW(widths, fs[0].v, 34) : 0;
        const int x = -(lw + 14 + 34 + 8 + vw) / 2;
        o.I("pg2.one", one ? 1 : 0);
        o.I("pg2.one.lx", x);
        o.I("pg2.one.ix", x + lw + 14);
        o.I("pg2.one.vx", x + lw + 14 + 34 + 8);
    };
    static constexpr char kSections[] = {'A', 'B', 'C', 'T'};
    bool told[std::size(kSections)] = {};
    const auto section = [&](char X, int rows, const std::string& t, const std::string& note) {
        for (size_t k = 0; k < std::size(kSections); ++k)
            told[k] = told[k] || kSections[k] == X;
        const std::string p = std::string{"pg2.p"} + X;
        for (int k = 0; k <= 4; ++k)
            o.I(std::string{"pg2."} + X + "h" + std::to_string(k), k == rows && !t.empty() ? 1 : 0);
        const int pw = std::clamp(w30(t) + 64, 120, 700);
        o.T(p, t.empty() ? std::string{}
                         : ui + "nameplate?w=" + std::to_string(pw) + "&h=56&c=" + kGreen + "&cw=700");
        o.T(p + "t", t);
        o.I(p + "c", pw / 2);
        o.T(p + "n", note);
    };
    struct Row {
        std::string i, l, v;
        int bar = -1;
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
    case 1: {
        const bool de = lang == static_cast<int>(Lang::EUde);
        const auto L = [&](const char* a, const char* b) { return std::string{de ? b : a}; };
        title(L("Drop-off box", "Verkaufskiste"), "");
        int at = -1;
        // WHY: the box's own sign (TalkObj OBJ_PurchaseBox 101): turnips are traded inside the store only
        const auto turnips = [](uint16_t id) { return field::Turnips(id) > 0; };
        if (s.bag_cursor >= 0 && s.bag_cursor < slots && !s.pockets[s.bag_cursor].Empty())
            at = s.bag_cursor;
        for (int i = 0; at < 0 && i < slots; ++i)
            if (!s.pockets[i].Empty())
                if (const auto* ci = cat->FindItem(s.pockets[i].id); ci && ci->price > 0 && !turnips(s.pockets[i].id))
                    at = i;
        if (at < 0) {
            look(ui + "icon/box?s=190", ui + "icon/pocket?s=34", L("Nothing \xC2\xB7 in your pockets", "Nichts \xC2\xB7 in deinen Taschen"), L("Nothing to drop off", "Nichts zu verkaufen"));
            band(0, "", "");
            facts({{L("Box pays", "Kiste zahlt"), bell34, L("80% of the counter price", "80 % vom Preis an der Kasse")}}, true);
            section('A', 0, "", "");
            rows('A', 2, {});
            break;
        }
        const live::Item& it = s.pockets[at];
        const auto* ci = cat->FindItem(it.id);
        const int64_t n = StackCount(*cat, it);
        const bool inside = turnips(it.id);
        const int64_t counter = NookPays(s, it.id) * n;
        const int64_t box = inside ? 0 : counter * 8 / 10;
        static const uint32_t kMus[] = {Crc32("Insect"), Crc32("Fish"), Crc32("DiveFish"), Crc32("Fossil"),
                                        Crc32("Picture"), Crc32("Sculpture")};
        const auto wing = ci ? std::find(std::begin(kMus), std::end(kMus), ci->kind) : std::end(kMus);
        const bool museum = wing != std::end(kMus);
        const bool donated =
            s.donated_ok && std::find(s.donated.begin(), s.donated.end(), it.id) != s.donated.end();
        const museum::Desk desk = MuseumDesk(s, museum::FindOf(static_cast<size_t>(wing - std::begin(kMus))));
        const museum::Words say = museum::Say(desk, de);
        const museum::Has has = museum::Given(MuseumDesk(), de);
        const bool wanted = museum && s.donated_ok && !donated;
        static const std::tuple<uint32_t, const char*, const char*> kKind[] = {
            {Crc32("Fossil"), "Fossil", "Fossil"}, {Crc32("Insect"), "Bug", "Insekt"}, {Crc32("Fish"), "Fish", "Fisch"},
            {Crc32("DiveFish"), "Sea creature", "Meerestier"}, {Crc32("Picture"), "Art", "Kunst"},
            {Crc32("Sculpture"), "Art", "Kunst"}, {Crc32("Axe"), "Tool", "Werkzeug"},
            {Crc32("AxeStone"), "Tool", "Werkzeug"}, {Crc32("Net"), "Tool", "Werkzeug"},
            {Crc32("FishingRod"), "Tool", "Werkzeug"}, {Crc32("Shovel"), "Tool", "Werkzeug"},
            {Crc32("Slingshot"), "Tool", "Werkzeug"}, {Crc32("Ladder"), "Tool", "Werkzeug"},
            {Crc32("Watering"), "Tool", "Werkzeug"}, {Crc32("Ftr"), "Furniture", "Möbel"},
            {Crc32("Tops"), "Clothing", "Kleidung"}, {Crc32("Bottoms"), "Clothing", "Kleidung"},
            {Crc32("Cap"), "Clothing", "Kleidung"}, {Crc32("Shoes"), "Clothing", "Kleidung"},
            {Crc32("Socks"), "Clothing", "Kleidung"}, {Crc32("Accessory"), "Clothing", "Kleidung"},
            {Crc32("Bag"), "Clothing", "Kleidung"}, {Crc32("Fruit"), "Fruit", "Obst"},
            {Crc32("Umbrella"), "Clothing", "Kleidung"}, {Crc32("Flower"), "Flower", "Blume"},
            {Crc32("Ore"), "Material", "Material"}, {Crc32("Turnip"), "Turnips", "Rüben"},
            {Crc32("Vegetable"), "Crop", "Gemüse"}, {Crc32("Rug"), "Rug", "Teppich"}, {Crc32("Music"), "Song", "Lied"},
            {Crc32("Poster"), "Poster", "Poster"}, {Crc32("Fence"), "Fence", "Zaun"}, {Crc32("Gyroid"), "Gyroid", "Gyroid"},
            {Crc32("Money"), "Bells", "Sternis"}};
        const char* word = de ? "Gegenstand" : "Item";
        for (const auto& [k, w, w_de] : kKind)
            if (ci && ci->kind == k)
                word = de ? w_de : w;
        std::string kic = ui + "icon/pocket?s=34";
        if (museum)
            kic = std::string{Key} + "map/icon/museum?s=34";
        else if (ci && ci->menu_icon.starts_with("Layout_MenuIcon_"))
            kic = std::string{Key} + "icon/menu/" + ci->menu_icon.substr(16) + "?s=34";
        const std::string where = std::string{word} + L("  \xC2\xB7  in your pockets", "  \xC2\xB7  in deinen Taschen");
        look(icon(it.id, 190), kic, inside ? L("In your pockets", "In deinen Taschen") : where, name_of(it.id, it.free));
        if (wanted)
            band(3, std::string{Key} + "icon/npc/" + say.face + "?s=36&trim=1", say.wants);
        else if (museum && donated)
            band(2, std::string{Key} + "icon/npc/" + has.face + "?s=36&trim=1", has.box);
        else if (inside)
            band(1, ui + "icon/box?s=36", L("Only the counter buys them", "Nur die Kasse kauft sie"));
        else if (counter > 0)
            band(1, ui + "icon/box?s=36", L("The box takes it at any hour", "Die Kiste nimmt es jederzeit"));
        else
            band(1, ui + "icon/pocket?s=36", L("Nook's Cranny does not buy this one", "Nooks Laden kauft es nicht"));
        if (box > 0)
            facts({{L("Box pays", "Kiste zahlt"), bell34, Num(box)}, {L("Paid", "Geld kommt"), ui + "icon/timer?s=34", L("Tomorrow", "Morgen")},
                   {L("Counter pays", "Kasse zahlt"), bell34, Num(counter)}});
        else
            facts({{L("Counter pays", "Kasse zahlt"), bell34, counter > 0 ? Num(counter) : inside ? L("No turnip price right now", "Gerade kein Rübenpreis") : L("Nothing", "Nichts")}}, true);
        std::vector<Row> rs;
        if (wanted && *say.give)
            rs.push_back({std::string{Key} + (desk == museum::Desk::Nook ? "icon/npc/rco?s=60" : "map/icon/museum?s=60"), say.give, say.where});
        {
            int64_t all = 0, all_counter = 0;
            int things = 0, last = -1;
            static const uint32_t kKeep[] = {Crc32("Axe"),     Crc32("AxeStone"),  Crc32("Net"),
                                             Crc32("FishingRod"), Crc32("Shovel"), Crc32("Slingshot"),
                                             Crc32("Ladder"),  Crc32("Watering"),  Crc32("Money")};
            for (int i = 0; i < slots; ++i) {
                if (i == at || s.pockets[i].Empty())
                    continue;
                const auto* pi = cat->FindItem(s.pockets[i].id);
                if (!pi || pi->price <= 0 || turnips(s.pockets[i].id) || std::find(std::begin(kKeep), std::end(kKeep), pi->kind) != std::end(kKeep))
                    continue;
                const int64_t pays = NookPays(s, s.pockets[i].id) * StackCount(*cat, s.pockets[i]);
                all += pays * 8 / 10;
                all_counter += pays;
                ++things;
                last = i;
            }
            if (things > 0 && all > 0) {
                rs.push_back({ui + "icon/bellr?s=64", things == 1 ? name_of(s.pockets[last].id, s.pockets[last].free) : L("Your ", "Deine ") + std::to_string(things) + L(" other things", " anderen Teile"),
                              L("Box ", "Kiste ") + Num(all) + L(" · Counter ", " · Kasse ") + Num(all_counter)});
            }
        }
        section('A', static_cast<int>(std::min<size_t>(rs.size(), 3)), rs.empty() ? "" : wanted ? L("Other ways to part with it", "Was sonst noch geht") : L("Also in your pockets", "Auch in deinen Taschen"), "");
        rows('A', 3, rs);
        break;
    }
    case 2: {
        // WHY: PlayerHouse.HouseLevel and the loan at main.dat 0x33CBE0 + player x 0x28A28 (+0, +0x10), loans taken +0x18, storage capacity PlayerOther +0x496AC
        const int lv = s.house_level;
        const int64_t loan = house::LoanLeft(s), paid = house::Paid(s);
        const int cap = house::Cap(s);
        const bool top = lv == house::Top;
        int64_t stored = 0;
        for (const live::Item& it : s.chest)
            stored += it.Empty() ? 0 : 1;
        title("Your house", "Its loans and rooms");
        // WHY: the map's house mark is not drawn off the map page, so the game's home mark (IconCatHome) is used
        look(ui + "icon/house?s=190", std::string{Key} + "icon/npc/rco?s=34",
             "Built by Tom Nook",
             lv >= 1 ? StageTitle(lv) : std::string{});
        if (loan > 0)
            band(s.bank >= loan ? 2 : 3, bell34, Num(loan) + " Bells left on the loan" +
                                (s.bank >= loan ? ": your savings cover it" : ", paid at the ATM"));
        else if (loan == 0 && !top && lv >= 1)
            band(2, bell34, std::string{"Loan paid off: "} + Lower1(house::Next(lv)) + " is next");
        else if (loan == 0 && top)
            band(2, bell34, "Every loan paid off and every room built");
        else
            band(0, "", "");
        facts({{"Loans paid", bell34, paid >= 0 ? Num(paid) : ""},
               {"In savings", bell34, s.bank >= 0 ? Num(s.bank) : ""},
               {"Upgrades", "", lv >= 1 ? of(lv - 1, house::Top - 1) : ""}});
        std::vector<Row> rs;
        if (cap > 0)
            rs.push_back({ui + "icon/box?s=64", "Items stored", of(stored, cap), permille(stored, cap)});
        if (lv >= 1 && !top) {
            rs.push_back({ui + "icon/bellr?s=64",
                          "Next: " + Lower1(house::Next(lv)), Num(house::Loan(lv)) + " Bells"});
            rs.push_back({ui + "icon/box?s=64", "Then it holds", Num(house::Storage(lv + 1)) + " items"});
        } else if (top && cap > 0) {
            const int done = house::ExpansionsDone(cap);
            rs.push_back({ui + "icon/box?s=64", "Storage upgrades", of(done, 6), permille(done, 6)});
            if (done < 6)
                rs.push_back({ui + "icon/box?s=64", "Next storage", Num(house::Expansions[done]) + " items"});
        }
        section('A', static_cast<int>(std::min<size_t>(rs.size(), 3)),
                top ? "Your storage" : "Storage and the next room", "");
        rows('A', 3, rs);
        break;
    }
    case 3: {
        title("Bridges and inclines", "Tom Nook's construction kits");
        look(std::string{Key} + "icon/menu/Bridge?s=190", std::string{Key} + "icon/npc/rco?s=34&trim=1",
             "Bridge kit \xC2\xB7 Resident Services", "Stone bridge");
        const auto* ci = cat->FindItem(by_label("BridgeStone"));
        const int64_t price = ci ? ci->price : 0;
        const int64_t cash = Cash(s);
        if (price > 0 && s.bank >= 0 && cash >= 0)
            band(s.bank + cash >= price ? 2 : 3, bell34,
                 s.wallet >= price          ? "Your wallet covers it"
                 : cash >= price            ? "Your wallet and Bell bags cover it"
                 : s.bank + cash >= price   ? "Withdraw " + Num(price - cash) + " Bells at the ATM to buy it"
                                            : Num(price - s.bank - cash) + " Bells short");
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
        // WHY: the game allows 10 of each since version 2.0 (8 before)
        constexpr int kMax = 10;
        section('A', read ? 3 : 0, "Built on your island", "");
        if (read) {
            rows('A', 3, {{std::string{Key} + "icon/menu/Bridge?s=64", "Bridges", of(bridges, kMax), permille(bridges, kMax)},
                          {std::string{Key} + "icon/menu/Slope?s=64", "Inclines", of(slopes, kMax), permille(slopes, kMax)},
                          // WHY: each bridge or incline adds 15 island rating points
                          {ui + "icon/island?s=64", "Island rating, 15 points each",
                           "+" + Num(15 * (bridges + slopes)) + " points"}});
        } else
            rows('A', 2, {});
        break;
    }
    case 4: {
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
                          read ? of(n, 3) : "", read ? permille(n, 3) : -1});
        }
        section('B', 4, "Stamps found today", read ? std::to_string(all) + " of 12 on the card" : "");
        rows('B', 4, rs);
        break;
    }
    case 5: {
        title("Hotel catalog", "");
        const uint16_t globe = by_label("FtrHotelSnowglobe");
        const auto* gi = globe ? cat->FindItem(globe) : nullptr;
        const int64_t tickets_price = gi && gi->price > 0 ? gi->price / 100 : 0;
        // WHY: the PC lab's romfs lacks the Happy Home Paradise furniture icons
        look(globe ? ItemArt(*cat, globe, 190) : ui + "icon/hotel?s=190",
             "",
             "", globe ? name_of(globe) : "");
        if (globe && xs.collect_ok) // WHY: PlayerOther.ItemCollectBit holds the items the catalog lists
            look(globe ? ItemArt(*cat, globe, 190) : ui + "icon/hotel?s=190", std::string{Key} + "ui/tex/LCatalogMenuShopBtn/DeviceIconShopCartL^t?w=34&h=34&fill=fit&c=6b5a3e&ink=1",
                 xs.Collected(globe) ? "In your catalog" : "Not in your catalog yet", name_of(globe));
        band(0, "", "");
        fy = -50;
        hty = 20;
        const uint16_t tid = by_label("HotelTicket");
        int64_t have = -1;
        if (tid && s.pockets_ok) {
            have = 0;
            for (int i = 0; i < slots; ++i)
                if (!s.pockets[i].Empty() && s.pockets[i].id == tid)
                    have += StackCount(*cat, s.pockets[i]);
        }
        std::vector<Fact> fs{{have < 0 ? "Hotel's price" : "Price",
                              ticket34, tickets_price > 0 ? Num(tickets_price) : ""}};
        if (have >= 0)
            fs.push_back({"Your tickets", ticket34, Num(have)});
        if (have >= 0 && tickets_price > 0)
            fs.push_back(have >= tickets_price ? Fact{"After buying", ticket34, Num(have - tickets_price)}
                                               : Fact{"Tickets short", ticket34, Num(tickets_price - have)});
        static const char* const kOther[] = {"FtrHotelMug", "FtrHotelClockW", "FtrHotelTowelrackWall"};
        // WHY: a souvenir costs ItemParam.Price / 100 tickets
        int64_t cheaper = 0;
        for (const char* lab : kOther)
            if (const uint16_t id = by_label(lab))
                if (const auto* ci = cat->FindItem(id); ci && ci->price > 0) {
                    cheaper += ci->price / 100 < tickets_price ? 1 : 0;
                }
        facts(fs);
        int listed = 0, known = 0;
        for (int k = 0; k < 3; ++k)
            if (const uint16_t id = by_label(kOther[k]); id && xs.collect_ok)
                ++known, listed += xs.Collected(id) ? 1 : 0;
        const bool same = known == 3 && (listed == 0 || listed == 3);
        section('T', 0, cheaper == 3 ? "For fewer tickets" : "Also at the desk",
                same ? (listed == 0 ? "none in your catalog yet" : "all three in your catalog") : "");
        std::vector<pub::Good> others;
        for (const char* label : kOther) {
            const uint16_t id = by_label(label);
            const auto* ci = id ? cat->FindItem(id) : nullptr;
            if (!ci)
                continue;
            others.push_back({ItemArt(*cat, id, 120), name_of(id), ci->price > 0 ? Num(ci->price / 100) : std::string{},
                              xs.collect_ok && !same && xs.Collected(id) ? "Owned" : ""});
        }
        pub::GoodsTiles(o, widths, "pg2.t", {pub::GoodsTickets3}, pub::GoodsTickets3, pub::TicketW, others);
        // WHY: the open rooms are Land.EventFlag HotelUnlockNormalRoomNumber (EventFlagsLandParam uid 558, 0..8); which rooms are designed is in no known save layout
        const int open = xs.place[live::ExtraSnapshot::HotelRooms];
        // WHY: a design earns 200 tickets, up to 2 rooms a day
        const std::string buy = "each room you design earns 200";
        if (open >= 0 && open <= 8) {
            section('C', 1, "Hotel rooms", buy);
            rows('C', 1, {{ui + "icon/hotel?s=64", "Rooms open", of(open, 8), permille(open, 8)}});
        } else if (have >= 0) {
            section('C', 1, "Your tickets", buy);
            rows('C', 1, {{ui + "icon/ticket?s=64", "Hotel Tickets", Num(have)}});
        } else {
            // WHY: owner 12-16 ("getting rid of that at the hotel desk thing is bad"): with no rooms or tickets read the desk card still tells what a room earns
            section('C', 0, "At the hotel desk", "each room you design earns 200 Hotel Tickets");
            rows('C', 0, {});
        }
        break;
    }
    default:
        break;
    }
    for (size_t k = 0; k < std::size(kSections); ++k)
        for (int r = 0; r <= 4 && !told[k]; ++r)
            o.I(std::string{"pg2."} + kSections[k] + "h" + std::to_string(r), 0);
    o.I("pg2.fy", fy);
    o.I("pg2.hty", hty);
}

}
