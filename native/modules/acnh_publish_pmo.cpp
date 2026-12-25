// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_goods.h"
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_critters.h"
#include "acnh_lang.h"

namespace acnh {

using namespace pub;

namespace {
constexpr int SlotW = 108, SlotH = 96, Gap = 8, GridY = 128 + 296 + 24, GridH = 452;
constexpr int GridX = 24 + (1192 - (10 * SlotW + 9 * Gap)) / 2;
constexpr std::array<const char*, 3> kFactKeys{"sell", "held", "stor"};
const std::array<std::string, 3> kFactWords{"Sells for", "With you", "In storage"};
}

void Publisher::BuildPmo(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    pmo_bag = s.bag_open;
    if (!s.bag_open && s.CameraKnown())
        pmo_dismissed = false;
    const int slots = std::clamp(s.pocket_slots, 0, std::min<int>(40, static_cast<int>(s.pockets.size())));
    const bool worn = s.bag_open && s.worn_open;
    const int cur = s.bag_open && !worn && s.bag_cursor >= 0 && s.bag_cursor < slots ? s.bag_cursor : -1;
    const bool on = s.bag_open && cat && lang >= 0 && slots > 0 && !pmo_dismissed &&
                    !page_priority::Yields(page_priority::Pg::Pockets, claims);
    pmo_shown = on;
    // WHY: the host clears the snapshot every tick, so the built values stay in o_pmo and are sent every tick
    o_pmo.SetI("pmo.on", on ? 1 : 0);
    if (!on)
        return;
    const Lang l = static_cast<Lang>(lang);

    uint64_t key = Mix(0x9a0, static_cast<uint64_t>(lang + 1));
    key = MixItems(key, s.pockets);
    key = Mix(key, static_cast<uint64_t>(slots));
    key = Mix(key, static_cast<uint64_t>(cur + 2));
    key = Mix(key, static_cast<uint64_t>(s.chest_hash) ^ (s.chest.empty() ? 0 : 1));
    key = Mix(key, (uint64_t(s.donated.size()) << 32) | s.fruit);
    key = Mix(key, s.case_table != nullptr);
    key = Mix(key, MuseumKey(s));
    key = Mix(key, worn ? 1 : 0);
    key = Mix(key, static_cast<uint64_t>(TurnipPrice(s)));
    for (const auto& w : s.worn)
        key = Mix(key, (uint64_t{w.id} << 32) | w.free);
    if (key == o_pmo.key)
        return;
    o_pmo.key = key;
    const Out was = o_pmo;
    const auto stood = [&](const char* n) {
        const auto e = std::find_if(was.ints.begin(), was.ints.end(), [&](const auto& x) { return x.first == n; });
        return e == was.ints.end() ? 0 : e->second;
    };
    const auto stood_t = [&](const char* n) {
        const auto e = std::find_if(was.texts.begin(), was.texts.end(), [&](const auto& x) { return x.first == n; });
        return e == was.texts.end() ? std::string{} : e->second;
    };
    o_pmo.Clear();
    o_pmo.I("pmo.on", 1);

    const auto book = [&](uint16_t item) {
        for (int k = 0; k < 3; ++k)
            for (const auto& c : cat->Critters(k))
                if (c.item == item)
                    return k;
        return -1;
    };
    static const uint32_t kFruit = Crc32("Fruit"); // WHY: ItemKind is the CRC32 of the bare word
    const auto each = [&](uint16_t item) { return NookUnit(s, item); };
    // WHY: the ItemKind label is matched by its CRC, whatever its prefix
    const auto kind_label = [&](const auto* ci) {
        std::string kl;
        if (ci)
            if (const Bcsv* ik = cat->Table("ItemKind"))
                for (size_t r = 0; r < ik->Rows(); ++r) {
                    const std::string lab = ik->Str(r, Bcsv::Key("Label", "string32"));
                    if (Crc32(lab) == ci->kind) {
                        kl = lab.starts_with("Kind_") ? lab.substr(5) : lab;
                        break;
                    }
                }
        return kl;
    };
    const auto count_of = [&](const live::Item& it, int& held, int& stor) {
        const uint32_t key = KeyOf(it);
        held = 0;
        for (int i = 0; i < slots; ++i)
            if (const live::Item& p = s.pockets[static_cast<size_t>(i)]; !p.Empty() && p.id == it.id && KeyOf(p) == key)
                held += StackCount(*cat, p);
        stor = StoredCount(s, key);
    };

    int used = 0;
    for (int i = 0; i < 40; ++i) {
        const std::string p = "pmo." + std::to_string(i) + ".";
        const live::Item& it = s.pockets[static_cast<size_t>(i)];
        const int n = i < slots && !it.Empty() ? StackCount(*cat, it) : 0;
        used += n > 0;
        const int shown = worn ? 0 : n;
        o_pmo.I(p + "count", shown);
        o_pmo.I(p + "slot", i < slots && !worn ? 1 : 0);
        o_pmo.T(p + "icon", shown > 0 ? std::string{Key} + "icon/item/" + std::to_string(it.id) + "?s=96&trim=1" : "");
        o_pmo.T("txt." + p + "n", shown >= 2 ? "x" + std::to_string(n) : "");
    }
    o_pmo.T("txt.pmo.sub", (used >= slots ? "Bag full  \xC2\xB7  " : "") + std::to_string(used) + " of " +
                               std::to_string(slots));
    o_pmo.I("pmo.cur.on", cur >= 0 ? 1 : 0);
    if (cur >= 0) {
        const int r = cur / 10, c = cur % 10;
        o_pmo.I("pmo.cur.x", GridX + c * (SlotW + Gap) - 4);
        o_pmo.I("pmo.cur.y", GridY + (GridH - (4 * SlotH + 3 * Gap)) / 2 + r * (SlotH + Gap) - 4);
    }

    const bool look = cur >= 0 && !s.pockets[static_cast<size_t>(cur)].Empty();
    o_pmo.I("pmo.look.on", look ? 1 : 0);
    o_pmo.I("pmo.look.off", look || worn ? 0 : 1);
    if (look) {
        const live::Item& it = s.pockets[static_cast<size_t>(cur)];
        const int k = book(it.id);
        const auto* ci = cat->FindItem(it.id);
        const std::string kl = kind_label(ci);
        static const std::pair<const char*, const char*> kTool[] = {
            {"Net", "net"},       {"FishingRod", "fishing rod"}, {"Shovel", "shovel"},   {"Axe", "axe"},
            {"AxeStone", "axe"},  {"Slingshot", "slingshot"},    {"Ladder", "ladder"},   {"Watering", "watering can"},
            {"VaultingPole", "vaulting pole"}};
        static const std::pair<const char*, const char*> kWord[] = {
            {"Fossil", "Fossil"},  {"Picture", "Art"},       {"Sculpture", "Art"},    {"Fruit", "Fruit"},
            {"Ftr", "Furniture"},  {"Tops", "Clothing"},     {"Bottoms", "Clothing"}, {"OnePiece", "Clothing"},
            {"Cap", "Clothing"},   {"Helmet", "Clothing"},   {"Shoes", "Clothing"},   {"Socks", "Clothing"},
            {"Accessory", "Clothing"}, {"Bag", "Clothing"},  {"Umbrella", "Clothing"}, {"Flower", "Flower"},
            {"FlowerSeed", "Seeds"}, {"Ore", "Material"},    {"CraftMaterial", "Material"}, {"Turnip", "Turnips"},
            {"Vegetable", "Crop"}, {"Rug", "Rug"},           {"Music", "Song"},       {"Poster", "Poster"},
            {"Fence", "Fence"},    {"Gyroid", "Gyroid"},     {"Money", "Bells"},      {"RoomWall", "Wallpaper"},
            {"RoomFloor", "Flooring"}, {"DiyRecipe", "DIY recipe"}};
        static constexpr const char* KindWord[3] = {"Bug", "Fish", "Sea creature"};
        std::string kind;
        if (k >= 0) {
            kind = KindWord[k];
            std::string pl = FindCritterInfo(*cat, k, it.id).place[0];
            const size_t at = pl.find(", on the ");
            if (at != std::string::npos)
                pl = pl.substr(0, at) + " (" + pl.substr(at + 9) + ")";
            if (!pl.empty() && pl[0] >= 'A' && pl[0] <= 'Z')
                pl[0] = static_cast<char>(pl[0] - 'A' + 'a');
            if (!pl.empty())
                kind += "  ·  " + pl;
        } else {
            for (const auto& [lab, w] : kTool)
                if (kl == lab)
                    kind = std::string{"Tool  ·  "} + w;
            for (const auto& [lab, w] : kWord)
                if (kind.empty() && kl == lab)
                    kind = w;
            if (kind.empty())
                kind = ci && ci->kind == kFruit ? "Fruit" : "In your pockets";
        }
        o_pmo.T("pmo.pic", std::string{Key} + "icon/item/" + std::to_string(it.id) + "?s=190&trim=1");
        o_pmo.T("pmo.kicon", std::string{Key} + "icon/item/" + std::to_string(it.id) + "?s=34&trim=1");
        o_pmo.I("pmo.kicon.on", 1);
        o_pmo.I("pmo.kicon.off", 0);
        o_pmo.T("txt.pmo.kind", kind);
        o_pmo.T("txt.pmo.name", ItemTitle(s, it.id, it.free, false));
        const bool museum = k >= 0 || kl == "Fossil" || kl == "Picture" || kl == "Sculpture";
        const bool donated = museum && s.donated_ok &&
                             std::find(s.donated.begin(), s.donated.end(), it.id) != s.donated.end();
        const bool de = lang == static_cast<int>(Lang::EUde);
        const museum::Has has = museum::Given(MuseumDesk(), de);
        const museum::Desk desk = MuseumDesk(s, k >= 0 ? static_cast<museum::Find>(k) : kl == "Fossil" ? museum::Find::Fossil : museum::Find::Art);
        const bool lack = museum && s.donated_ok && !donated;
        const bool band = (museum && donated) || (lack && desk != museum::Desk::Unread);
        o_pmo.I("pmo.band.on", band ? 1 : 0);
        o_pmo.I("pmo.band.done", band ? donated : stood("pmo.band.done"));
        o_pmo.I("pmo.band.todo", band ? !donated : stood("pmo.band.todo"));
        o_pmo.T("pmo.band.txt", band ? std::string{donated ? has.bag : museum::Say(desk, de).band} : stood_t("pmo.band.txt"));
        o_pmo.T("pmo.band.pic", band ? std::string{Key} + ((donated ? std::string_view{has.face} == "rco" : desk == museum::Desk::Nook) ? "icon/npc/rco?s=34" : "map/icon/museum?s=34") : stood_t("pmo.band.pic"));
        o_pmo.I("pmo.band.none", museum ? 0 : 1);
        o_pmo.T("txt.pmo.band", museum ? "" : "Not for the museum");
        const int64_t e = NookPays(s, it.id);
        int held = 0, stor = 0;
        count_of(it, held, stor);
        FactTags(o_pmo, widths, "pmo.v.", kFactKeys, kFactWords,
                 std::array<std::string, 3>{e > 0 ? Num(e) : "", Num(held) + StackWord(it.id, held, false), s.chest.empty() ? "" : Num(stor)});
    } else {
        o_pmo.I("pmo.kicon.on", 0);
        o_pmo.I("pmo.kicon.off", 0);
        o_pmo.I("pmo.band.on", 0);
        o_pmo.I("pmo.band.done", stood("pmo.band.done"));
        o_pmo.I("pmo.band.todo", stood("pmo.band.todo"));
        o_pmo.T("pmo.band.txt", stood_t("pmo.band.txt"));
        o_pmo.T("pmo.band.pic", stood_t("pmo.band.pic"));
        o_pmo.I("pmo.band.none", 0);
        o_pmo.T("txt.pmo.band", "");
        FactTags(o_pmo, widths, "pmo.v.", kFactKeys, kFactWords, std::array<std::string, 3>{});
    }

    static const std::pair<const char*, const char*> kWorn[] = {
        {"Tops", "Top"},         {"OnePiece", "Dress"},     {"Bottoms", "Bottoms"}, {"Cap", "Headwear"},
        {"Helmet", "Headwear"},  {"Accessory", "Accessory"}, {"Socks", "Socks"},    {"Shoes", "Shoes"},
        {"Bag", "Bag"},          {"Umbrella", "Umbrella"},   {"Marine", "Wet suit"}};
    int wn = 0;
    for (const live::Item& w : s.worn) {
        const auto* ci = w.Empty() ? nullptr : cat->FindItem(w.id);
        if (!worn || !ci)
            continue;
        const std::string p = "pmo.w" + std::to_string(wn) + ".";
        std::string kind = "Clothing";
        const std::string kl = kind_label(ci);
        for (const auto& [lab, word] : kWorn)
            if (kl == lab)
                kind = word;
        o_pmo.I(p + "on", 1);
        o_pmo.T(p + "icon", std::string{Key} + "icon/item/" + std::to_string(w.id) + "?s=96&trim=1");
        o_pmo.T("txt." + p + "kind", kind);
        o_pmo.T("txt." + p + "name", ItemTitle(s, w.id, w.free, false));
        const int64_t e = each(w.id);
        // WHY: owner 12-20 (Thor release-1220c p4): a zero count is not shown and the next facts close up (patch_r1220pages.py worn)
        o_pmo.T("txt." + p + "sell", e > 0 ? Num(e) : "");
        o_pmo.I(p + "sell.on", e > 0 ? 1 : 0);
        int held = 0, stor = 0;
        count_of(w, held, stor);
        const bool held_on = held > 0, stor_on = !s.chest.empty() && stor > 0;
        o_pmo.T("txt." + p + "held", held_on ? Num(held) : "");
        o_pmo.I(p + "held.on", held_on ? 1 : 0);
        o_pmo.I(p + "held.x", e > 0 ? 0 : -150);
        o_pmo.T("txt." + p + "stor", stor_on ? Num(stor) : "");
        o_pmo.I(p + "stor.on", stor_on ? 1 : 0);
        o_pmo.I(p + "stor.x", (e > 0 ? 0 : -150) + (held_on ? 0 : -112));
        ++wn;
    }
    for (int j = wn; j < static_cast<int>(s.worn.size()); ++j)
        o_pmo.I("pmo.w" + std::to_string(j) + ".on", 0);
    o_pmo.I("pmo.worn.on", worn ? 1 : 0);
    o_pmo.I("pmo.worn.off", worn ? 0 : 1);
    const int rows = std::max(1, (wn + 1) / 2);
    for (int r = 1; r <= 4; ++r)
        o_pmo.I("pmo.worn.r" + std::to_string(r), worn && rows == r ? 1 : 0);
    o_pmo.I("pmo.worn.none", worn && wn == 0 ? 1 : 0);

    struct Group {
        uint16_t id;
        uint32_t free;
        int n;
        int64_t v;
    };
    std::vector<Group> groups;
    for (int i = 0; i < slots; ++i) {
        const live::Item& it = s.pockets[static_cast<size_t>(i)];
        if (it.Empty())
            continue;
        const auto* ci = cat->FindItem(it.id);
        if (book(it.id) < 0 && !(ci && ci->kind == kFruit))
            continue;
        const int64_t e = each(it.id);
        const int n = StackCount(*cat, it);
        if (e <= 0 || n <= 0)
            continue;
        auto g = std::find_if(groups.begin(), groups.end(), [&](const Group& x) { return x.id == it.id; });
        if (g == groups.end())
            groups.push_back({it.id, it.free, n, e * n});
        else
            g->n += n, g->v += e * n;
    }
    std::stable_sort(groups.begin(), groups.end(), [](const Group& a, const Group& b) { return a.v < b.v; });
    const int nm = std::min<int>(3, static_cast<int>(groups.size()));
    o_pmo.I("pmo.m.n", nm);
    o_pmo.I("pmo.m.none", nm == 0 ? 1 : 0);
    constexpr int NameRoom = 158;
    std::array<std::string, 3> big, small;
    bool fits = true;
    for (int j = 0; j < nm; ++j) {
        const Group& g = groups[static_cast<size_t>(j)];
        small[static_cast<size_t>(j)] = ItemTitle(s, g.id, g.free, g.n > 1);
        big[static_cast<size_t>(j)] = FitName(widths, small[static_cast<size_t>(j)], 26, NameRoom, 1, false);
        fits = fits && !big[static_cast<size_t>(j)].empty();
    }
    for (std::string& name : small)
        name = fits || name.empty() ? std::string{} : FitName(widths, name, 20, NameRoom, 2, true);
    if (!fits)
        big.fill({});
    o_pmo.I("pmo.m.two", std::any_of(small.begin(), small.end(), [](const std::string& n) { return n.find('\n') != std::string::npos; }) ? 1 : 0);
    for (int j = 0; j < 3; ++j) {
        const std::string p = "pmo.m" + std::to_string(j) + ".";
        o_pmo.T("txt." + p + "name", big[static_cast<size_t>(j)]);
        o_pmo.T("txt." + p + "small", small[static_cast<size_t>(j)]);
        if (j >= nm) {
            o_pmo.I(p + "on", 0);
            o_pmo.T(p + "icon", "");
            o_pmo.T("txt." + p + "v", "");
            continue;
        }
        const Group& g = groups[static_cast<size_t>(j)];
        o_pmo.I(p + "on", 1);
        o_pmo.T(p + "icon", std::string{Key} + "icon/item/" + std::to_string(g.id) + "?s=96&trim=1");
        o_pmo.T("txt." + p + "v", Num(g.v));
    }
}

}
