// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "acnh_catalog.h"
#include "acnh_lang.h"

namespace acnh {

using namespace pub;

namespace {
// WHY: the style words as ItemNpcAiEquipTaste / ColStyle name them
constexpr const char* StyleWord[] = {"", "Simple", "Gorgeous", "Cool", "Cute", "Active", "Elegant"};
constexpr int X = 394, E = 1198;
constexpr int MaxCols = 8, MaxBig = 4;
}

void Publisher::BuildWardrobe(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    // WHY: the game's wardrobe: the player in cChestOperate with the camera in cTalkFtrAction
    const bool wsig = (s.player_ok && s.player.name == "cChestOperate") || ward_chooser;
    ward_bag = wsig;
    if (!wsig)
        ward_dismissed = false;
    uint16_t id = 0xFFFE;
    Catalog::Outfit probe;
    const auto cloth_at = [&](uint16_t i) {
        return cat && lang >= 0 && i != 0xFFFE && cat->OutfitOf(static_cast<Lang>(lang), i, probe);
    };
    if (s.bag_open && s.bag_cursor >= 0 && s.bag_cursor < static_cast<int>(s.pockets.size()) &&
        cloth_at(s.pockets[static_cast<size_t>(s.bag_cursor)].id))
        id = s.pockets[static_cast<size_t>(s.bag_cursor)].id;
    else if (cloth_at(ward_last_id))
        id = ward_last_id;
    else
        for (const auto& pk : s.pockets)
            if (cloth_at(pk.id)) {
                id = pk.id;
                break;
            }
    if (id == 0xFFFE)
        for (const auto& it : s.chest)
            if (!it.Empty() && cloth_at(it.id)) {
                id = it.id;
                break;
            }
    if (id != 0xFFFE)
        ward_last_id = id;
    Catalog::Outfit of;
    const bool cloth = cat && lang >= 0 && id != 0xFFFE && cat->OutfitOf(static_cast<Lang>(lang), id, of);
    // WHY: the host clears the snapshot every tick, so the built values stay in o_ward and are sent every tick
    const bool on = wsig && cloth && !ward_dismissed;
    ward_shown = on;
    o_ward.SetI("ward.on", on ? 1 : 0);
    if (!cloth)
        return;
    const Lang lg = static_cast<Lang>(lang);

    struct Res {
        std::string label, name;
        int st[2] = {0, 0};
    };
    std::vector<Res> res;
    uint64_t rkey = 0;
    if (const Bcsv* race = cat->Table("NmlNpcRaceParam"))
        for (const auto& r : s.residents) {
            if (!r.present || r.species >= race->Rows())
                continue;
            char label[24];
            std::snprintf(label, sizeof label, "%s%02d",
                          race->Str(r.species, Bcsv::Key("Label", "string8")).c_str(), r.variant);
            const auto* v = cat->FindVillager(label);
            if (!v)
                continue;
            Res e{label, cat->VillagerName(lg, label), {v->style1, v->style2}};
            if (e.st[1] == e.st[0])
                e.st[1] = 0;
            rkey = MixBytes(rkey, label, std::strlen(label));
            res.push_back(std::move(e));
        }
    uint64_t key = Mix(Mix(id, static_cast<uint64_t>(lang)), s.chest_hash);
    key = Mix(Mix(key, rkey), static_cast<uint64_t>(s.chest.size()));
    key = Mix(key, s.pockets_ok ? 1 : 0);
    if (s.pockets_ok)
        for (const auto& pk : s.pockets)
            key = Mix(Mix(key, pk.id), static_cast<uint64_t>(pk.sys) << 8 | pk.add);
    if (key == o_ward.key)
        return;
    o_ward.key = key;
    o_ward.Clear();
    o_ward.I("ward.on", on ? 1 : 0);
    const auto W = [this](const std::string& t, int scale) { return widths.Measure(t) * scale / 10; };

    std::unordered_map<uint16_t, int> held;
    int total = 0;
    Catalog::Outfit tmp;
    std::unordered_map<uint16_t, bool> is_cloth;
    for (const auto& it : s.chest) {
        if (it.Empty())
            continue;
        auto f = is_cloth.find(it.id);
        if (f == is_cloth.end())
            f = is_cloth.emplace(it.id, cat->OutfitOf(lg, it.id, tmp)).first;
        if (f->second) {
            ++total;
            ++held[it.id];
        }
    }
    std::unordered_map<uint16_t, int> pheld;
    int ptotal = 0;
    for (const auto& pk : s.pockets) {
        if (!s.pockets_ok || pk.Empty())
            continue;
        auto f = is_cloth.find(pk.id);
        if (f == is_cloth.end())
            f = is_cloth.emplace(pk.id, cat->OutfitOf(lg, pk.id, tmp)).first;
        if (f->second) {
            ++ptotal;
            ++pheld[pk.id];
        }
    }
    o_ward.T("txt.ward.sub", (total == 0 ? std::string{"No clothes in storage"}
                                         : std::to_string(total) + (total == 1 ? " piece of clothing" : " clothes") +
                                               " in storage") +
                                 (s.pockets_ok ? ", " + std::to_string(ptotal) + " in your pockets" : std::string{}));

    const Catalog::Item* item = cat->FindItem(id);
    o_ward.T("ward.pic", "module:acnh/icon/itemart/" + std::to_string(id) + "?s=252");
    o_ward.T("txt.ward.name", ItemTitle(s, id));
    std::string kind;
    if (item && item->label.size() > 0) {
        // WHY: the game's wardrobe tabs group by the ItemKind label (Kind_Tops, Kind_OnePiece, ...)
        if (const Bcsv* ik = cat->Table("ItemKind"))
            for (size_t r = 0; r < ik->Rows(); ++r) {
                const std::string l = ik->Str(r, Bcsv::Key("Label", "string32"));
                if (Crc32(l) == item->kind) {
                    kind = l.starts_with("Kind_") ? l.substr(5) : l;
                    break;
                }
            }
    }
    static const std::unordered_map<std::string, const char*> KindIcon = {
        {"Tops", "Tops"},   {"OnePiece", "Onepiece"}, {"Bottoms", "Bottoms"}, {"Cap", "Cap"},
        {"Helmet", "Cap"},  {"Shoes", "Shoes"},       {"Socks", "Socks"},     {"Bag", "Bag"}};
    std::string kicon;
    if (const auto ki = KindIcon.find(kind); ki != KindIcon.end())
        kicon = std::string{"module:acnh/icon/menu/"} + ki->second + "?s=34";
    else if (item && item->menu_icon.starts_with("Layout_MenuIcon_"))
        kicon = "module:acnh/icon/menu/" + item->menu_icon.substr(16) + "?s=34";
    o_ward.T("ward.kicon", kicon);
    if (kind == "OnePiece")
        kind = "Dress";
    else if (kind == "Cap" || kind == "Helmet")
        kind = "Headwear";
    o_ward.T("txt.ward.kind", kind.empty()           ? of.colour
                              : of.colours.empty() ? kind + "  \xC2\xB7  " + of.colour
                                                   : kind);
    const int st1 = item ? item->style1 : 0, st2 = item && item->style2 != item->style1 ? item->style2 : 0;
    std::string style = st1 ? std::string{StyleWord[st1]} : std::string{};
    if (st2)
        style += style.empty() ? StyleWord[st2] : std::string{" / "} + StyleWord[st2];
    const int price = item && item->price > 0 ? item->price / 4 : -1;
    std::string facts = style.empty() ? std::string{} : style + " style";
    if (price >= 0)
        facts += facts.empty() ? "sells for" : " \xC2\xB7 sells for";
    o_ward.T("txt.ward.facts", facts);
    o_ward.I("ward.bell.x", W(facts, 4) + 8);
    o_ward.I("ward.price.on", price >= 0 ? 1 : 0);
    o_ward.T("txt.ward.price", price >= 0 ? std::to_string(price) : std::string{});
    o_ward.I("ward.price.x", W(facts, 4) + 8 + 30 + 6);

    const int n = std::min<int>(static_cast<int>(of.colours.size()), MaxCols);
    int stored = 0, cur = 0;
    std::vector<std::string> lab(static_cast<size_t>(n));
    std::vector<int> lw(static_cast<size_t>(n));
    const auto count = [](const std::unordered_map<uint16_t, int>& m, uint16_t c) {
        const auto f = m.find(c);
        return f == m.end() ? 0 : f->second;
    };
    for (int i = 0; i < n; ++i) {
        const uint16_t c = of.colours[static_cast<size_t>(i)];
        const int k = count(held, c) + count(pheld, c);
        stored += k > 0;
        if (c == id)
            cur = i;
        lab[i] = of.colour_names[static_cast<size_t>(i)] + (k >= 2 ? " x" + std::to_string(k) : std::string{});
    }
    const auto widths_at = [&](int scale) {
        int sum = 0;
        for (int i = 0; i < n; ++i)
            sum += lw[i] = std::max(W(lab[i], scale), 68);
        return sum;
    };
    int sum = widths_at(4);
    const bool csmall = n && sum + n * 16 > E - X;
    if (csmall)
        sum = widths_at(3);
    if (n && sum + n * 8 > E - X) {
        for (int i = 0; i < n; ++i)
            lw[i] = (E - X) / n;
        sum = lw[0] * n;
    }
    const int spare = n ? std::max(0, (E - X - sum) / n) : 0;
    o_ward.I("ward.n", n);
    o_ward.T("txt.ward.nof", std::to_string(stored) + " of " + std::to_string(n));
    int x = X;
    for (int i = 0; i < MaxCols; ++i) {
        const std::string p = "ward.c" + std::to_string(i) + ".";
        if (i >= n) {
            o_ward.T("txt." + p + "name", "");
            o_ward.T("txt." + p + "sname", "");
            continue;
        }
        const uint16_t c = of.colours[static_cast<size_t>(i)];
        const int sw = lw[i] + spare, cx = x + sw / 2;
        const bool have = held.contains(c) || pheld.contains(c);
        o_ward.I(p + "cx", cx);
        o_ward.I(p + "dx", cx - 34);
        o_ward.T(p + "disc", std::string{"module:acnh/ui/ward/"} + (have ? "disc" : "ring") + "?d=68&id=" + std::to_string(c));
        o_ward.T("txt." + p + "name", csmall ? std::string{} : lab[i]);
        o_ward.T("txt." + p + "sname", csmall ? lab[i] : std::string{});
        if (i == cur) {
            o_ward.I("ward.cur.x", x + 4 - 6);
            o_ward.T("ward.cur", "module:acnh/ui/ward/cur?w=" + std::to_string(sw - 8) + "&h=134&cw=400");
        }
        x += sw;
    }

    // WHY: rd-1216 bag v1 (owner 12-07 "I like what's shown on the wardrobe card", A67 not a spreadsheet; DESIGN.md 12-15
    // no empty bands): the residents who wear its style stand in one centred row, the others in a smaller row under
    // them with their own styles; the card takes one of three heights (ward.rk) and leaves out what it does not hold
    std::vector<const Res*> big, small;
    for (const auto& r : res) {
        const bool wears = (st1 && (r.st[0] == st1 || r.st[1] == st1)) || (st2 && (r.st[0] == st2 || r.st[1] == st2));
        (wears ? big : small).push_back(&r);
    }
    constexpr int MaxWear = 5, MaxRest = 10, Mid = 620;
    while (static_cast<int>(big.size()) > MaxWear) {
        small.insert(small.begin(), big.back());
        big.pop_back();
    }
    const int nb = static_cast<int>(big.size());
    const int ns = std::min<int>(static_cast<int>(small.size()), MaxRest);
    o_ward.I("ward.rk", res.empty() ? 0 : (nb ? 1 : 0) + (ns ? 2 : 0));
    // WHY: critic 12-16: with no residents read the item card takes the page; its picture and column sit at its middle
    o_ward.T("ward.pic2", res.empty() ? "module:acnh/icon/itemart/" + std::to_string(id) + "?s=300" : std::string{});
    o_ward.I("ward.cy", res.empty() ? 250 : 0);
    o_ward.I("ward.wn", nb);
    o_ward.I("ward.sn", ns);
    o_ward.T("txt.ward.wear", nb ? "Wear its style" : res.empty() ? "" : "Nobody here wears its style");
    o_ward.I("ward.pw", W(nb ? "Wear its style" : "Nobody here wears its style", 5) + 48);
    o_ward.T("ward.plate", res.empty() ? std::string{}
                                       : "module:acnh/ui/nameplate?w=" +
                                             std::to_string(W(nb ? "Wear its style" : "Nobody here wears its style", 5) + 48) +
                                             "&h=56&c=2f7a5e&cw=700");
    for (int j = 0; j < MaxBig + 1; ++j) {
        const std::string p = "ward.w" + std::to_string(j) + ".";
        const bool on = j < nb;
        o_ward.I(p + "cx", on ? Mid + (2 * j - (nb - 1)) * 110 : 2000);
        o_ward.T(p + "face", on ? "module:acnh/icon/npc/" + big[j]->label + "?s=104" : std::string{});
        o_ward.T("txt." + p + "name", on ? big[j]->name : std::string{});
        std::string st;
        if (on)
            for (const int k : big[j]->st)
                if (k && (k == st1 || k == st2))
                    st += (st.empty() ? "" : " \xC2\xB7 ") + std::string{StyleWord[k]};
        o_ward.T("txt." + p + "st", st);
    }
    // WHY: rd-1216 bag v2: the wearers grouped by the piece's own styles, one column a style under the style word; the
    // columns sit side by side at the card's middle (critic 12-16: no hole between them); no residents read, no columns
    const int sts[2] = {st1, st2};
    const int kn = res.empty() ? 0 : st2 ? 2 : st1 ? 1 : 0;
    o_ward.I("ward.kn", kn);
    constexpr int CellW = 150, Gap = 80;
    std::vector<const Res*> who[2];
    int width[2] = {0, 0};
    for (int c = 0; c < kn; ++c) {
        for (const auto& r : res)
            if (r.st[0] == sts[c] || r.st[1] == sts[c])
                who[c].push_back(&r);
        if (static_cast<int>(who[c].size()) > 4)
            who[c].resize(4);
        width[c] = std::max<int>(1, static_cast<int>(who[c].size())) * CellW;
    }
    const int span = width[0] + (kn == 2 ? Gap + width[1] : 0);
    int left = Mid - span / 2;
    for (int c = 0; c < 2; ++c) {
        const std::string q = "ward.k" + std::to_string(c) + ".";
        const bool con = c < kn;
        const int n = con ? static_cast<int>(who[c].size()) : 0;
        const int cx = con ? left + width[c] / 2 : 2000;
        o_ward.I(q + "cx", cx);
        o_ward.T("txt." + q + "t", con ? std::string{StyleWord[sts[c]]} : std::string{});
        o_ward.T("txt." + q + "none", con && n == 0 ? "Nobody here likes it" : "");
        o_ward.I(q + "n", n);
        for (int j = 0; j < 5; ++j) {
            const std::string f = q + "f" + std::to_string(j) + ".";
            const bool on = j < n;
            o_ward.I(f + "cx", on ? cx + (2 * j - (n - 1)) * CellW / 2 : 2000);
            o_ward.T(f + "face", on ? "module:acnh/icon/npc/" + who[c][j]->label + "?s=88" : std::string{});
            o_ward.T("txt." + f + "name", on ? who[c][j]->name : std::string{});
        }
        if (con)
            left += width[c] + Gap;
    }
    o_ward.T("txt.ward.others", ns ? (nb ? "The others like" : "What they like") : "");
    o_ward.I("ward.oy", nb ? 0 : -200);
    const int cell = ns ? std::min(280, 1120 / ns) : 0;
    o_ward.I("ward.obig", ns > 0 && ns <= 5 ? 1 : 0);
    o_ward.I("ward.osm", ns > 5 ? 1 : 0);
    for (int k = 0; k < MaxRest; ++k) {
        const std::string p = "ward.o" + std::to_string(k) + ".";
        const bool on = k < ns;
        const Res* r = on ? small[static_cast<size_t>(k)] : nullptr;
        o_ward.I(p + "cx", on ? Mid + (2 * k - (ns - 1)) * cell / 2 : 2000);
        o_ward.T(p + "face", on ? "module:acnh/icon/npc/" + r->label + "?s=64" : std::string{});
        o_ward.T("txt." + p + "name", on ? r->name : std::string{});
        for (int j = 0; j < 2; ++j)
            o_ward.T("txt." + p + "s" + std::to_string(j), on && r->st[j] ? StyleWord[r->st[j]] : "");
        std::string both;
        for (int j = 0; on && j < 2; ++j)
            if (r->st[j])
                both += (both.empty() ? "" : " \xC2\xB7 ") + std::string{StyleWord[r->st[j]]};
        o_ward.T("txt." + p + "st", both);
    }
}

}
