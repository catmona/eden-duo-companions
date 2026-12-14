// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The Pockets moment (v5, mock context/mocks/p3/pmo-bag.png, r3-p-mo.py bag()): while the game's pocket menu is
// open and its cursor rests on something that is not clothing (clothing opens the Wardrobe) and the player is not
// in Nook's Cranny (the shop moment shows the pockets there), the bottom screen shows the item under the cursor,
// the 40 pocket slots with the cursor's gold ring, and the three cheapest things to drop. Its values:
//   pmo.on                       1 while the moment is up (the Island button sends it away until the pockets close)
//   txt.pmo.sub                  "Bag full  ·  40 of 40" / "23 of 40"
//   pmo.look.on, pmo.pic, pmo.kicon(.on), txt.pmo.kind, txt.pmo.name
//   pmo.band.on, pmo.band.done / pmo.band.todo   the museum band for a critter, fossil or art once the museum is read
//   pmo.band.none, txt.pmo.band                  the plain pill otherwise ("Not for the museum")
//   txt.pmo.sell / held / stor   Nook's buys (each), how many in the pockets, how many in storage ("-" not read)
//   pmo.<i>.icon / count / txt.pmo.<i>.n     the slots; pmo.cur.on / x / y the cursor ring
//   pmo.m.n, pmo.m<j>.*          the three cheapest fish, bug or fruit groups (all of one item together);
//                                pmo.m<j>.two 1 when the name takes two lines
// Every value is the game's: the pockets, the cursor, storage, the museum, the catalog name and price.
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <string>
#include <vector>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_critters.h"
#include "acnh_lang.h"

namespace acnh {

using namespace pub;

namespace {
// the mock's slot grid (r3-p-mo.py: CWs 108, CHs 96, GAPs 8, GRID_Y = 128 + 296 + 24, GRID_H 452)
constexpr int SlotW = 108, SlotH = 96, Gap = 8, GridY = 128 + 296 + 24, GridH = 452;
constexpr int GridX = 24 + (1192 - (10 * SlotW + 9 * Gap)) / 2;
} // namespace

void Publisher::BuildPmo(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    pmo_bag = s.bag_open;
    if (!s.bag_open)
        pmo_dismissed = false; // closing the pockets lets the next one open the moment again
    const int slots = std::clamp(s.pocket_slots, 0, std::min<int>(40, static_cast<int>(s.pockets.size())));
    const int cur = s.bag_open && s.bag_cursor >= 0 && s.bag_cursor < slots ? s.bag_cursor : -1;
    const uint16_t id = cur >= 0 ? s.pockets[static_cast<size_t>(cur)].id : 0xFFFE;
    Catalog::Outfit of;
    const bool cloth = cat && lang >= 0 && id != 0xFFFE && cat->OutfitOf(static_cast<Lang>(lang), id, of);
    // the shop page, the Customize moment and the workbench craft list outrank it (acnh_page_priority.h)
    const bool on = s.bag_open && cat && lang >= 0 && slots > 0 && !cloth && !pmo_dismissed &&
                    !page_priority::Yields(page_priority::Pg::Pockets, claims);
    pmo_shown = on;
    // The snapshot is cleared every tick: the built values stay in o_pmo and are sent every tick; only pmo.on is
    // set here, and the body is rebuilt when its inputs change (clearing it first left pmo.on alone: an empty page)
    o_pmo.SetI("pmo.on", on ? 1 : 0);
    if (!on)
        return; // the last values stay under the fading page
    const Lang l = static_cast<Lang>(lang);

    uint64_t key = Mix(0x9a0, static_cast<uint64_t>(lang + 1));
    key = MixItems(key, s.pockets);
    key = Mix(key, static_cast<uint64_t>(slots));
    key = Mix(key, static_cast<uint64_t>(cur + 2));
    key = Mix(key, static_cast<uint64_t>(s.chest_hash) ^ (s.chest.empty() ? 0 : 1));
    key = Mix(key, (uint64_t(s.donated.size()) << 32) | s.fruit);
    key = Mix(key, s.case_table != nullptr);
    key = Mix(key, s.donated_ok ? 1 : 0);
    if (key == o_pmo.key)
        return;
    o_pmo.key = key;
    o_pmo.Clear();
    o_pmo.I("pmo.on", 1);

    // a critter's book: 0 bug, 1 fish, 2 sea creature, -1 none
    const auto book = [&](uint16_t item) {
        for (int k = 0; k < 3; ++k)
            for (const auto& c : cat->Critters(k))
                if (c.item == item && !c.res.empty()) // shops10: the fish table's art-less "Stone" row is no catch
                    return k;
        return -1;
    };
    static const uint32_t kFruit = Crc32("Fruit"); // shops10: ItemKind is the CRC32 of the bare word
    const auto each = [&](uint16_t item) -> int64_t {
        const auto* ci = cat->FindItem(item);
        if (!ci || ci->price <= 0)
            return 0;
        return item == s.fruit ? ci->price / 20 : ci->price / 4;
    };

    // the slots
    int used = 0;
    for (int i = 0; i < 40; ++i) {
        const std::string p = "pmo." + std::to_string(i) + ".";
        const live::Item& it = s.pockets[static_cast<size_t>(i)];
        const int n = i < slots && !it.Empty() ? StackCount(*cat, it) : 0;
        used += n > 0;
        o_pmo.I(p + "count", n);
        o_pmo.I(p + "slot", i < slots ? 1 : 0);
        o_pmo.T(p + "icon", n > 0 ? std::string{Key} + "icon/item/" + std::to_string(it.id) + "?s=96&trim=1" : "");
        o_pmo.T("txt." + p + "n", n >= 2 ? "x" + std::to_string(n) : "");
    }
    o_pmo.T("txt.pmo.sub", (used >= slots ? "Bag full  \xC2\xB7  " : "") + std::to_string(used) + " of " +
                               std::to_string(slots));
    o_pmo.I("pmo.cur.on", cur >= 0 ? 1 : 0);
    if (cur >= 0) {
        const int r = cur / 10, c = cur % 10;
        o_pmo.I("pmo.cur.x", GridX + c * (SlotW + Gap) - 4);
        o_pmo.I("pmo.cur.y", GridY + (GridH - (4 * SlotH + 3 * Gap)) / 2 + r * (SlotH + Gap) - 4);
    }

    // the item under the cursor
    const bool look = cur >= 0 && !s.pockets[static_cast<size_t>(cur)].Empty();
    o_pmo.I("pmo.look.on", look ? 1 : 0);
    o_pmo.I("pmo.look.off", look ? 0 : 1);
    if (look) {
        const live::Item& it = s.pockets[static_cast<size_t>(cur)];
        const int k = book(it.id);
        const auto* ci = cat->FindItem(it.id);
        // the kind in a word from the item's ItemKind label (Kind_Fish -> Fish; matched by its CRC as the Wardrobe does,
        // whatever the label's prefix), then the critter's place or the tool's own word: "Fish  ·  river", "Tool  ·  net"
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
        // the line's icon is the item's own small picture, as the design's fish before "Fish · river"
        o_pmo.T("pmo.kicon", std::string{Key} + "icon/item/" + std::to_string(it.id) + "?s=34&trim=1");
        o_pmo.I("pmo.kicon.on", 1);
        o_pmo.I("pmo.kicon.off", 0);
        o_pmo.T("txt.pmo.kind", kind);
        o_pmo.T("txt.pmo.name", ItemTitle(s, it.id, it.free, false));
        // the status pill: a museum piece (critters, fossils, art) donated or not once the museum is read; any other
        // item, or the museum unread, a plain tinted pill that says so (FIX-pmo-bag 4)
        const bool museum = k >= 0 || kl == "Fossil" || kl == "Picture" || kl == "Sculpture";
        const bool donated = museum && s.donated_ok &&
                             std::find(s.donated.begin(), s.donated.end(), it.id) != s.donated.end();
        o_pmo.I("pmo.band.on", museum && s.donated_ok ? 1 : 0);
        o_pmo.I("pmo.band.done", donated ? 1 : 0);
        o_pmo.I("pmo.band.todo", museum && s.donated_ok && !donated ? 1 : 0);
        o_pmo.I("pmo.band.none", museum && s.donated_ok ? 0 : 1);
        o_pmo.T("txt.pmo.band", !museum ? "Not for the museum" : s.donated_ok ? "" : "The museum is not read yet");
        const int64_t e = each(it.id);
        o_pmo.T("txt.pmo.sell", e > 0 ? Num(e) : "-");
        o_pmo.I("pmo.sell.on", e > 0 ? 1 : 0);
        int held = 0, stor = 0;
        for (int i = 0; i < slots; ++i)
            if (!s.pockets[static_cast<size_t>(i)].Empty() && s.pockets[static_cast<size_t>(i)].id == it.id)
                held += StackCount(*cat, s.pockets[static_cast<size_t>(i)]);
        for (const auto& c : s.chest)
            if (!c.Empty() && c.id == it.id)
                stor += StackCount(*cat, c);
        o_pmo.T("txt.pmo.held", Num(held));
        o_pmo.T("txt.pmo.stor", s.chest.empty() ? "-" : Num(stor));
    } else {
        o_pmo.I("pmo.kicon.on", 0);
        o_pmo.I("pmo.kicon.off", 0);
        o_pmo.I("pmo.band.on", 0);
        o_pmo.I("pmo.band.done", 0);
        o_pmo.I("pmo.band.todo", 0);
        o_pmo.I("pmo.band.none", 0);
        o_pmo.T("txt.pmo.band", "");
        o_pmo.I("pmo.sell.on", 0);
    }

    // make room: the three cheapest fish, bug or fruit groups by what all of them fetch (tools and materials kept)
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
    for (int j = 0; j < 3; ++j) {
        const std::string p = "pmo.m" + std::to_string(j) + ".";
        if (j >= nm) {
            o_pmo.I(p + "on", 0);
            o_pmo.T(p + "icon", "");
            o_pmo.T("txt." + p + "name", "");
            o_pmo.T("txt." + p + "v", "");
            o_pmo.I(p + "two", 0);
            continue;
        }
        const Group& g = groups[static_cast<size_t>(j)];
        o_pmo.I(p + "on", 1);
        o_pmo.T(p + "icon", std::string{Key} + "icon/item/" + std::to_string(g.id) + "?s=96&trim=1");
        const std::string name = ItemTitle(s, g.id, g.free, g.n > 1);
        o_pmo.T("txt." + p + "name", name);
        // two: the name wraps to a second line at the row's size (the chip's 158 px holds about 10 letters at scale 4;
        // no shrink-to-fit): the page moves the name up and the price down by 14 px
        int letters = 0;
        for (const char ch : name)
            letters += (static_cast<unsigned char>(ch) & 0xC0) != 0x80 ? 1 : 0;
        o_pmo.I(p + "two", letters > 10 ? 1 : 0);
        o_pmo.T("txt." + p + "v", Num(g.v));
    }
}

} // namespace acnh
