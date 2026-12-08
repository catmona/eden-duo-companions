// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing: the Pockets, Critterpedia and DIY pages (acnh_publish.h).

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_critters.h"
#include "acnh_lang.h"
#include "acnh_lang_grammar.h"
#include "acnh_map.h"
#include "acnh_msbt.h"
#include "acnh_romfs.h"

namespace acnh {
using namespace pub;
namespace {

/// Minimal BYML (v2-v4 "YB") walk for the PictureBook files: root dict -> first array -> per
/// element dict -> first int value. False on anything unexpected.
bool BookByml(const std::vector<uint8_t>& b, std::vector<uint16_t>& out) {
    out.clear();
    const auto u8 = [&](size_t o) -> int { return o < b.size() ? b[o] : -1; };
    const auto u24 = [&](size_t o) -> int64_t {
        return o + 3 <= b.size() ? int64_t{b[o]} | int64_t{b[o + 1]} << 8 | int64_t{b[o + 2]} << 16
                                 : -1;
    };
    const auto u32 = [&](size_t o) -> int64_t {
        if (o + 4 > b.size())
            return -1;
        uint32_t v;
        std::memcpy(&v, b.data() + o, 4);
        return v;
    };
    if (b.size() < 16 || b[0] != 'Y' || b[1] != 'B' || u8(2) < 2 || u8(2) > 4)
        return false;
    const int64_t root = u32(0xC);
    if (root <= 0 || u8(root) != 0xC1 || u24(root + 1) < 1)
        return false;
    int64_t arr = -1;
    for (int64_t i = 0, n = u24(root + 1); i < n && arr < 0; ++i)
        if (u8(root + 4 + i * 8 + 3) == 0xC0)
            arr = u32(root + 4 + i * 8 + 4);
    if (arr <= 0 || u8(arr) != 0xC0)
        return false;
    const int64_t n = u24(arr + 1);
    const int64_t vals = arr + 4 + ((n + 3) & ~int64_t{3});
    for (int64_t i = 0; i < n; ++i) {
        if (u8(arr + 4 + i) != 0xC1)
            return false;
        const int64_t d = u32(vals + i * 4);
        if (d <= 0 || u8(d) != 0xC1 || u24(d + 1) < 1)
            return false;
        const int t = u8(d + 4 + 3);
        const int64_t v = u32(d + 4 + 4);
        if ((t != 0xD1 && t != 0xD3) || v < 0 || v > 0xFFFF)
            return false;
        out.push_back(static_cast<uint16_t>(v));
    }
    return !out.empty();
}

// DIY categories. The icon index is core's RecipeCatIcons (= gen_manifest.py RECIPE_CATS):
// 0 All 1 Tool 2 Furniture 3 Goods 4 WallMount 5 Ceiling 6 FloorWall 7 Ring 8 GoodsBag 9 Food
// 10 Dessert 11 Season 12 CanMake 13 CanMakeBoth 14 Favorite 15 Request 16 TradeBox.
// UI categories each icon stands for (ItemParam.ItemUICategory; the category predicates test the
// result item's enum: 0x49e85xx..): used for the detail panel's category square.
const std::vector<std::vector<std::string_view>> DiyCatUi = {
    {},
    {"Tool"},
    {"Floor"},
    {"Upper"},
    {"Wall"},
    {"Ceiling"},
    {"RoomWall", "RoomFloor", "Ceiling_Rug"},
    {"Clothes"},
    {"Others"},
    {"Food"},
    {"Desert"}};
// The DIY app's own category list, in its order (MenuRecipe table main+0x55cb9c8, 17 x 0x70,
// static init 0x2e94240; enable rules from the jump table 0x4081598 at 0x2e9e448): label
// (String/STR_CategoryName), icon, rule.
enum class DiyRule {
    All,
    Requests,
    Seasonal,
    Ui,
    Other,
    Cooking,
    Craftable,
    CraftableBoth,
    Favorites,
    DiyRequests
};
struct DiyCatDef {
    const char* label;
    int icon;
    DiyRule rule;
};
const DiyCatDef DiyCats[] = {{"1801", 0, DiyRule::All},
                             {"1819", 15, DiyRule::Requests},
                             {"1814", 11, DiyRule::Seasonal},
                             {"1806", 1, DiyRule::Ui},
                             {"1807", 2, DiyRule::Ui},
                             {"1808", 3, DiyRule::Ui},
                             {"1809", 4, DiyRule::Ui},
                             {"1817", 5, DiyRule::Ui},
                             {"1813", 6, DiyRule::Ui},
                             {"1812", 7, DiyRule::Ui},
                             {"1811", 8, DiyRule::Other},
                             {"1815", 9, DiyRule::Cooking},
                             {"1816", 10, DiyRule::Cooking},
                             {"1802", 12, DiyRule::Craftable},
                             {"1802", 13, DiyRule::CraftableBoth},
                             {"1803", 14, DiyRule::Favorites},
                             {"1818", 16, DiyRule::DiyRequests}};

/// Hours (bit h = clock hour h) a critter appears in month `mo` (1-12) in hemisphere `hemi`: any
/// non-zero slot of its appear-table row(s). Slots -> hour pieces of the Critterpedia detail bar:
/// insects Morning 4-8, Daytime 8-16, Evening1 16-17, Evening2 17-19, Night 19-23, Midnight 23-4;
/// fish / sea creatures MorningAndEvening 4-9 + 16-21, Daytime 9-16, Night 21-4.
uint32_t ActiveHours(Catalog& cat, int kind, uint16_t item, int mo, int hemi) {
    static const char* const InsectMonth[] = {"January",   "Februay", "March",    "April",
                                              "May",       "June",    "July",     "August",
                                              "September", "October", "November", "December"};
    static const char* const Short[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const auto span = [](int a, int b) { return ((1u << b) - 1) & ~((1u << a) - 1); };
    struct Slot {
        const char* name;
        uint32_t hours;
    };
    const Slot Ins[] = {{"Morning", span(4, 8)},    {"Daytime", span(8, 16)},
                        {"Evening1", span(16, 17)}, {"Evening2", span(17, 19)},
                        {"Night", span(19, 23)},    {"Midnight", span(23, 24) | span(0, 4)}};
    const Slot Fsh[] = {{"MorningAndEvening", span(4, 9) | span(16, 21)},
                        {"Daytime", span(9, 16)},
                        {"Night", span(21, 24) | span(0, 4)}};
    if (mo < 1 || mo > 12)
        return 0;
    uint32_t out = 0;
    const auto scan = [&](const char* table, const Slot* slots, size_t n,
                          const std::string& month) {
        const Bcsv* t = cat.Table(table);
        if (!t)
            return;
        const uint32_t area_u8 = Bcsv::Key("AppearArea", "u8"), kitem = Bcsv::Key("ItemID", "u16");
        for (size_t r = 0; r < t->Rows(); ++r) {
            if (t->U(r, kitem) != item)
                continue;
            if (t->Has(area_u8) ? static_cast<int>(t->U(r, area_u8)) != hemi
                                : (t->Has(0x64330cb0) &&
                                   t->U(r, 0x64330cb0) != Crc32(hemi ? "South" : "North")))
                continue;
            for (size_t i = 0; i < n; ++i) {
                const uint32_t kc = Bcsv::Key("Prob" + month + slots[i].name, "u16");
                if (t->Has(kc) && t->U(r, kc) > 0)
                    out |= slots[i].hours;
            }
        }
    };
    if (kind == 0) {
        scan("InsectAppearParam", Ins, std::size(Ins), InsectMonth[mo - 1]);
    } else if (kind == 1) {
        scan("FishAppearRiverParam", Fsh, std::size(Fsh), Short[mo - 1]);
        scan("FishAppearSeaParam", Fsh, std::size(Fsh), Short[mo - 1]);
    } else {
        scan("SeafoodAppearParam", Fsh, std::size(Fsh), Short[mo - 1]);
    }
    return out;
}

} // namespace

uint32_t CritterHours(Catalog& cat, int kind, uint16_t item, int mo, int hemi) {
    return ActiveHours(cat, kind, item, mo, hemi);
}

// ---- bag page --------------------------------------------------------------------------------
void Publisher::BuildBag(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    uint64_t key = Mix(0xba9, static_cast<uint64_t>(lang + 1));
    key = MixItems(key, s.pockets);
    key = Mix(key, static_cast<uint64_t>(s.pocket_slots));
    key = Mix(key, static_cast<uint64_t>(s.miles + 2));
    key = Mix(key, static_cast<uint64_t>(s.bank + 2));
    key = Mix(key, static_cast<uint64_t>(s.wallet + 2));
    // the Pockets page keeps its own selection: while the game's pocket menu is open the page is
    // covered by the blocking card anyway (owner 2026-10-02: no following the game's cursor)
    key = Mix(key, static_cast<uint64_t>(bag_sel + 1));
    key = Mix(key, s.personal_ok);
    key = Mix(key, s.case_table != nullptr);
    // T9d details / stats rows: storage, recipes (craftable count), museum, turnips, native fruit
    key = Mix(key, static_cast<uint64_t>(s.chest_hash) ^ (s.chest.empty() ? 0 : 1));
    key = MixBytes(key, s.recipe_collect.data(), 0x100);
    key = Mix(key, static_cast<uint64_t>(PlayerFlag(s, "HasLookMyHouseExplain") + 2));
    // shops11c: the storage meter's room (house::Cap reads the level and the save's capacity)
    key = Mix(key, (uint64_t(uint32_t(s.house_level + 2)) << 32) | uint32_t(s.chest_cap + 2));
    key = Mix(key, (uint64_t(s.donated.size()) << 32) | s.fruit);
    for (uint16_t id : s.donated)
        key = Mix(key, id);
    key = Mix(key, (uint64_t(s.kabu_sun) << 8) | uint64_t(s.clock_ok ? s.wday * 2 + (s.h >= 12) : 99));
    key = MixBytes(key, reinterpret_cast<const uint8_t*>(s.kabu.data()), sizeof s.kabu);
    if (o_bag.key == key)
        return;
    o_bag.Clear();
    o_bag.key = key;
    if (!s.personal_ok || !cat)
        return;
    const int slots = s.pocket_slots;
    int used = 0;
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    std::array<std::string, 40> names;
    for (int i = 0; i < 40; ++i) {
        const std::string p = "bag." + std::to_string(i) + ".";
        const live::Item& it = s.pockets[i];
        const bool in = i < slots;
        const int count = in ? StackCount(*cat, it) : 0;
        o_bag.I(p + "count", count);
        o_bag.I(p + "fav", in && !it.Empty() && it.fav >= 0 ? 1 : 0);
        // every slot publishes every name ("" = nothing to draw), so no stale value can show
        if (count > 0)
            ++used;
        o_bag.T(p + "icon", count > 0
                                ? std::string{Key} + "icon/item/" + std::to_string(it.id) + "?s=96&trim=1"
                                : "");
        // the pocket balloon: LayoutMsg/MainScreen 0101 ("{50:3}{item}": "Golden shovel"); a stack
        // shows the plural form (LIVE: 50 x iron fence = "Iron fencing"; LEAD: the tag's count
        // rule)
        names[i] = count > 0 ? ItemTitle(s, it.id, it.free, count > 1) : "";
        o_bag.T(p + "name", names[i]);
        o_bag.T(p + "num", count >= 2
                               ? std::string{Key} + "num/outline/" + std::to_string(count) + "?h=33"
                               : "");
        // the count badge text (FIX-pockets 3): "x2" on a dark rounded badge
        o_bag.T(p + "x", count >= 2 ? "x" + std::to_string(count) : "");
    }
    o_bag.I("bag.slots", slots);
    o_bag.I("bag.used", used);
    // r9 (owner 2026-10-03, reverses "always a selection"): nothing is selected until an item is
    // tapped; a tap on anything that is not an item (an empty slot, the page around the bag)
    // clears it, and an item that leaves its slot takes the selection with it
    // owner 11:00 PM Nov 30 (reverses r9's empty entry): on entry (-2) the first item is selected so
    // the details card shows something; the player's own pick (a tap) is kept from then on
    if (bag_sel == -2) {
        for (int i = 0; i < slots && bag_sel == -2; ++i)
            if (!s.pockets[i].Empty() && StackCount(*cat, s.pockets[i]) > 0)
                bag_sel = i;
        if (bag_sel == -2)
            bag_sel = -1;
    }
    if (bag_sel >= slots || bag_sel < 0 || s.pockets[bag_sel].Empty())
        bag_sel = -1;
    o_bag.I("bag.sel", bag_sel);
    // the name balloon (ui/paper/balloon, 340 wide, its body centred) is sized to the name and stays on
    // the page, the beak points at the item; the manifest adds the row's own shift to y
    const int name_w = bag_sel >= 0 ? widths.Measure(names[bag_sel]) : 0; // at text_scale 10, shown at 5
    const int col = std::max(bag_sel, 0) % 10;
    const int body = std::clamp((name_w / 2 + 40 + 7 + 7) / 8 * 8, 120, 324), middle = 152 + 104 * col;
    const int left = std::clamp(middle - body / 2, 104, 1136 - body);
    o_bag.T("bag.sel.name", bag_sel >= 0 ? names[bag_sel] : "");
    o_bag.T("bag.sel.img", bag_sel >= 0 ? std::string{Key} + "ui/paper/balloon?w=" + std::to_string(body) +
                                              "&h=66&tip=" + std::to_string(middle - left)
                                        : "");
    if (s.miles >= 0)
        o_bag.T("miles.txt", Num(s.miles));
    if (s.bank >= 0)
        o_bag.T("bank.txt", Num(s.bank));
    // T9d stats card: the Bells in the pockets wallet
    if (s.wallet >= 0)
        o_bag.T("wallet.txt", Num(s.wallet));
    BagRows(s, *cat);
    PocketsV5(s, *cat);
}

// T9d Pockets rows (t9d-R notes: selected-item details card + island stats card). Each row shows
// only when its value is read; bag.<d|s>.<row>.on / .k (its slot in the card) / .txt, and
// bag.<d|s>.n rows shown, so the rows below a hidden one close up. No new save reads: the catalog,
// the museum, recipes, storage and turnip reads the other pages already make (WhatToRead page 2).
// Not shown (nothing reads them): the hot-item day (2x) and "catalogued".
void Publisher::BagRows(const live::LiveSnapshot& s, Catalog& cat) {
    const bool de = lang == static_cast<int>(Lang::EUde);
    const std::string bells = de ? " Sternis" : " Bells";
    int nd = 0, ns = 0;
    const auto row = [&](const char* card, int& n, const char* name, const std::string& txt) {
        const std::string p = std::string{"bag."} + card + "." + name + ".";
        o_bag.I(p + "on", 1);
        o_bag.I(p + "k", n++);
        o_bag.T(p + "txt", txt);
    };
    if (bag_sel >= 0) {
        const live::Item& it = s.pockets[bag_sel];
        // sell price: ItemParam.Price / 4 (net 400 -> 100, LIVE); the island's own fruit sells
        // for a fifth of the foreign price (apple Price 2000: 500 foreign, 100 native: LEAD)
        const auto* ci = cat.FindItem(it.id);
        if (ci && ci->price > 0) {
            const int64_t v = it.id == s.fruit ? ci->price / 20 : ci->price / 4;
            if (v > 0)
                row("d", nd, "sell", Num(v) + bells);
        }
        // museum: a critter (the critterpedia item ids) donated or not; fossils / art are not
        // matched here, so their row stays hidden
        bool critter = false;
        for (int k = 0; k < 3 && !critter; ++k)
            for (const auto& c : cat.Critters(k))
                if (c.item == it.id) {
                    critter = true;
                    break;
                }
        if (critter) {
            const bool got =
                std::find(s.donated.begin(), s.donated.end(), it.id) != s.donated.end();
            row("d", nd, "museum",
                got ? (de ? "Gespendet" : "Donated") : (de ? "Nicht gespendet" : "Not donated"));
        }
        // the item's DIY recipe: learned or not (RecipeCollect bits); no recipe = "None"
        const Catalog::Recipe* rec = nullptr;
        for (const auto& r : cat.Recipes())
            if (r.item == it.id) {
                rec = &r;
                break;
            }
        const auto bit = [&](unsigned u) {
            return u < 2048 && (s.recipe_collect[u >> 3] >> (u & 7)) & 1;
        };
        row("d", nd, "recipe",
            !rec ? (de ? "Keine" : "None")
                 : bit(rec->uid) ? (de ? "Gelernt" : "Learned") : (de ? "Nicht gelernt" : "Not learned"));
    }
    o_bag.I("bag.d.n", nd);
    // the selected stack's count for the card: the hand covers it in the grid
    const int dc = bag_sel >= 0 ? StackCount(cat, s.pockets[bag_sel]) : 0;
    o_bag.I("bag.d.count", dc);
    o_bag.T("bag.d.num",
            dc >= 2 ? std::string{Key} + "num/outline/" + std::to_string(dc) + "?h=33" : "");
    o_bag.I("bag.de", de ? 1 : 0); // the ring's labels are pictures: they get the pages' language
    if (s.wallet >= 0)
        row("s", ns, "wallet", Num(s.wallet));
    if (s.bank >= 0)
        row("s", ns, "bank", Num(s.bank));
    int stored = 0;
    for (const auto& c : s.chest)
        stored += c.Empty() ? 0 : 1;
    if (!s.chest.empty())
        row("s", ns, "storage", Num(stored));
    // turnips today: Daisy Mae's Sunday price, else this half-day's Nook's Cranny price
    if (s.clock_ok) {
        const int64_t v = s.wday == 0 ? s.kabu_sun
                          : s.wday >= 1 && s.wday <= 6
                              ? s.kabu[2 + (s.wday - 1) * 2 + (s.h >= 12 ? 1 : 0)]
                              : 0;
        if (v > 0)
            row("s", ns, "turnip", Num(v) + bells);
    }
    o_bag.I("bag.s.n", ns);
    // the DIY pill: known recipes craftable from the pockets (+ storage once the app has it), the
    // DIY page's Craftable rule (CanCraft)
    std::unordered_map<uint16_t, int> have_p, have_s;
    for (int i = 0; i < s.pocket_slots && i < 40; ++i)
        if (!s.pockets[i].Empty())
            have_p[s.pockets[i].id] += StackCount(cat, s.pockets[i]);
    for (const auto& it : s.chest)
        if (!it.Empty())
            have_s[it.id] += StackCount(cat, it);
    const bool storage = PlayerFlag(s, "HasLookMyHouseExplain") > 0;
    int n = 0;
    for (const auto& r : cat.Recipes())
        if (r.uid < 2048 && (s.recipe_collect[r.uid >> 3] >> (r.uid & 7)) & 1 &&
            CanCraft(r, have_p, have_s, storage))
            ++n;
    o_bag.I("bag.craft.n", n);
    o_bag.T("bag.craft.txt", Msg("String/STR_Common", "999", "DIY") + " " + std::to_string(n));
}

// The game's "can craft" (BuildDiy notes): the pockets (+ storage when the app's storage flag is
// set) reach every material amount.
bool Publisher::CanCraft(const Catalog::Recipe& r, std::unordered_map<uint16_t, int>& have_p,
                         std::unordered_map<uint16_t, int>& have_s, bool storage) {
    for (const auto& [m, n] : r.materials) {
        const int h = (have_p.contains(m) ? have_p[m] : 0) +
                      (storage && have_s.contains(m) ? have_s[m] : 0);
        if (h < n)
            return false;
    }
    return true;
}

// ---- critters page ---------------------------------------------------------------------------
constexpr int CritCellW = 142, CritCellH = 84; // the page's grid

// 120 ms ease-out to 0, every tick and outside o_crit, whose facts stay as they are meanwhile. A
// second tap starts it again for the newer list, so it always ends at 0.
void Publisher::PublishCritSlide(const EdenDsmodHostApi& host) {
    constexpr uint64_t SlideMs = 120;
    int64_t x = 0;
    if (crit_slide_ms) {
        const uint64_t gone = live::NowMs() - crit_slide_ms;
        if (gone < SlideMs) {
            const double left = 1.0 - static_cast<double>(gone) / SlideMs;
            x = std::lround(crit_slide_from * left * left * left);
        } else {
            crit_slide_ms = 0;
        }
    }
    // another entry: the hand travels from the old cell, the picture and the shadow's tile spring up
    double left = 0, pop = 1, tile = 1;
    if (crit_pop_ms) {
        const double gone = static_cast<double>(live::NowMs() - crit_pop_ms);
        const auto spring = [&](double start, double ms) {
            const double t = (gone - start) / ms;
            return t <= 0 ? 0.0 : t >= 1 ? 1.0 : 1 - std::exp(-6 * t) * std::cos(9 * t);
        };
        left = std::pow(std::max(0.0, 1 - gone / 220), 3);
        pop = 0.4 + 0.6 * spring(0, 520);
        tile = 0.7 + 0.3 * spring(60, 460);
        if (gone > 520)
            crit_pop_ms = 0;
    }
    if (!host.publish_i64)
        return;
    host.publish_i64(host.userdata, "crit.slide", x);
    host.publish_i64(host.userdata, "crit.hand.x", x + std::lround(crit_hand_dx * left));
    host.publish_i64(host.userdata, "crit.hand.y", std::lround(crit_hand_dy * left));
    host.publish_i64(host.userdata, "crit.pop", std::lround(pop * 1000));
    host.publish_i64(host.userdata, "crit.pop.tile", std::lround(tile * 1000));
}

/// The Critterpedia's own lists, read once. The StatusParam tables also hold creatures the game does not use.
void Publisher::LoadBook() {
    if (book_tried || !services.romfs)
        return;
    book_tried = true;
    std::vector<uint8_t> pack, byml;
    static const char* const Files[] = {"ItemInsectBookData", "ItemFishBookData", "ItemSeafoodBookData"};
    if (services.romfs->Read("Pack/StaticParam.pack", pack))
        for (int i = 0; i < 3; ++i)
            if (!Romfs::SarcFind(pack, std::string{"Param/Item/PictureBook/"} + Files[i] + ".byml", byml) ||
                !BookByml(byml, book_items[i]))
                book_items[i].clear();
}

void Publisher::BuildCritters(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    // the companion's Critterpedia keeps its own tab / filter / selection (owner 2026-10-02: it
    // does not follow the game's Critterpedia cursor)
    const int k = std::clamp(crit_kind, 0, 2);
    uint64_t key = Mix(0xc417, static_cast<uint64_t>(lang + 1));
    key = Mix(key, static_cast<uint64_t>(k * 16 + crit_filter));
    for (const auto& v : s.caught)
        key = MixBytes(key, v.data(), v.size() * 2);
    key = Mix(key, xs.collect_ok);
    key = MixBytes(key, xs.collect_bits.data(), xs.collect_bits.size());
    key = MixBytes(key, s.donated.data(), s.donated.size() * 2);
    key = Mix(key, static_cast<uint64_t>(crit_sel + 1));
    key = Mix(key, static_cast<uint64_t>(crit_card + 2));
    key = Mix(key, static_cast<uint64_t>(crit_list));
    key = Mix(key, (uint64_t(s.mo) << 8) | uint64_t(s.hemi + 1));
    key = Mix(key, s.order_ok);
    key = Mix(key, s.case_table != nullptr);
    key = Mix(key, static_cast<uint64_t>(s.h));
    key = Mix(key, static_cast<uint64_t>(CritCaughtPhase() + 1)); // motion12c: the caught row's phases
    if (o_crit.key == key)
        return;
    o_crit.Clear();
    o_crit.key = key;
    if (!cat || !s.personal_ok) {
        // collect12b: the cards' mid strips draw fill_bind / max, so a list not built yet keeps them full size
        static const std::pair<const char*, int> Full[] = {{"crit.v5.hf0", 399}, {"crit.v5.hf1", 402},
                                                           {"crit.v5.hf2", 412}, {"crit.v5.lf0", 261},
                                                           {"crit.v5.lf1", 260}, {"crit.v5.lf2", 266}};
        for (const auto& [n, v] : Full)
            o_crit.I(n, v);
        return;
    }
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const auto& all = cat->Critters(k);
    // caught = the game's Critterpedia rule: the item's ItemCollectBit (xs.Collected; LIVE round 7,
    // r7-pages.md §5); the per-kind catch lists (Fish/Insect/DiveFishCollection) only as a fallback
    // while the bits are not read
    std::unordered_set<uint16_t> caught;
    if (xs.collect_ok) {
        for (const auto& c : all)
            if (xs.Collected(c.item))
                caught.insert(c.item);
    } else {
        caught.insert(s.caught[k].begin(), s.caught[k].end());
    }
    std::unordered_set<uint16_t> donated(s.donated.begin(), s.donated.end());
    // the Critterpedia's own list and order (PictureBook BYML, see the header); fallback when the
    // book code is not the pinned one or the file is unreadable: rows with a book illustration in
    // table order (crit.src 0)
    LoadBook();
    std::vector<int> book;
    bool from_game = s.order_ok && !book_items[k].empty();
    if (from_game) {
        std::unordered_map<uint16_t, int> row_of;
        for (size_t i = 0; i < all.size(); ++i)
            row_of.emplace(all[i].item, static_cast<int>(i));
        for (const uint16_t it : book_items[k]) {
            const auto f = row_of.find(it);
            if (f == row_of.end()) {
                from_game = false; // an item the catalog does not know: do not guess
                break;
            }
            book.push_back(f->second);
        }
    }
    if (!from_game) {
        auto& illustrated = book_art;
        if (illustrated[k].empty() && services.romfs)
            for (size_t i = 0; i < all.size(); ++i)
                if (!all[i].book_icon.empty() &&
                    services.romfs->Exists("Model/" + all[i].book_icon + ".Nin_NX_NVN.zs"))
                    illustrated[k].push_back(static_cast<int>(i));
        book = illustrated[k];
    }
    // "available this month": any time slot of the month has a non-zero chance in the island's
    // hemisphere row (AppearArea 0 = north / 1 = south: LEAD) of the appear tables
    std::unordered_set<uint16_t> month_ok;
    if (crit_filter == 1 && s.clock_ok && s.hemi >= 0) {
        static const char* const InsectMonth[] = {"January",   "Februay", "March",    "April",
                                                  "May",       "June",    "July",     "August",
                                                  "September", "October", "November", "December"};
        const auto scan = [&](const char* table, const std::vector<std::string>& cols) {
            const Bcsv* t = cat->Table(table);
            if (!t)
                return;
            const uint32_t area_u8 = Bcsv::Key("AppearArea", "u8");
            for (size_t r = 0; r < t->Rows(); ++r) {
                if (t->Has(area_u8) && static_cast<int>(t->U(r, area_u8)) != s.hemi)
                    continue;
                if (!t->Has(area_u8) && t->Has(0x64330cb0) &&
                    t->U(r, 0x64330cb0) != Crc32(s.hemi ? "South" : "North"))
                    continue;
                for (const auto& c : cols)
                    if (t->Has(Bcsv::Key(c, "u16")) && t->U(r, Bcsv::Key(c, "u16")) > 0) {
                        month_ok.insert(static_cast<uint16_t>(t->U(r, Bcsv::Key("ItemID", "u16"))));
                        break;
                    }
            }
        };
        if (k == 0) {
            std::vector<std::string> cols;
            for (const char* slot :
                 {"Morning", "Daytime", "Evening1", "Evening2", "Night", "Midnight"})
                cols.push_back(std::string{"Prob"} + InsectMonth[s.mo - 1] + slot);
            scan("InsectAppearParam", cols);
        } else {
            std::vector<std::string> cols;
            for (const char* slot : {"MorningAndEvening", "Daytime", "Night"})
                cols.push_back(std::string{"Prob"} + MonthShort[s.mo - 1] + slot);
            if (k == 1) {
                scan("FishAppearRiverParam", cols);
                scan("FishAppearSeaParam", cols);
            } else {
                scan("SeafoodAppearParam", cols);
            }
        }
    }
    crit_rows.clear();
    int n_caught = 0, n_donated = 0;
    for (const int i : book) {
        const auto& c = all[i];
        const bool got = caught.contains(c.item);
        n_caught += got;
        n_donated += donated.contains(c.item);
        if (crit_filter == 2 && got)
            continue;
        if (crit_filter == 1 && !month_ok.contains(c.item))
            continue;
        crit_rows.push_back(i);
    }
    // The game's Critterpedia lays its list out column-major, 5 rows high, scrolling sideways (LIVE
    // round 7, sea tab: book entries 0 / 1 / 3 / 19 / 34 / 35 at column i / 5, row i % 5). The
    // companion's grid is 8 wide and scrolls down, so the unfiltered list is published in blocks of
    // the game's 8 columns x 5 rows: display cell d (row-major) = book entry 40 (d / 40) +
    // 5 (d % 8) + (d % 40) / 8. Each block then looks exactly like one screen of the game's
    // Critterpedia (the sea tab's 40 entries are one block). Filtered lists stay in book order.
    if (crit_filter == 0 && !crit_rows.empty() && crit_rows.size() % 40 == 0) {
        std::vector<int> grid(crit_rows.size());
        for (size_t d = 0; d < grid.size(); ++d)
            grid[d] = crit_rows[(d / 40) * 40 + (d % 8) * 5 + (d % 40) / 8];
        crit_rows = std::move(grid);
    }
    o_crit.I("crit.kind", k);
    o_crit.I("crit.filter", crit_filter);
    o_crit.I("crit.total", static_cast<int64_t>(book.size()));
    o_crit.I("crit.caught", n_caught);
    o_crit.I("crit.donated", n_donated);
    o_crit.I("crit.n", static_cast<int64_t>(crit_rows.size()));
    // the sheet is ruled to the end of its last row and never shorter than the five rows shown; an
    // empty one has no lines and says why
    o_crit.I("crit.cells",
             crit_rows.empty()
                 ? 0
                 : std::max<int64_t>(40, (static_cast<int64_t>(crit_rows.size()) + 7) / 8 * 8));
    const bool de = lang == static_cast<int>(Lang::EUde);
    o_crit.T("crit.don.txt", std::to_string(n_donated) + (de ? " gespendet" : " donated"));
    o_crit.T("crit.empty.txt", !crit_rows.empty() ? ""
                               : crit_filter == 2 ? (de ? "Du hast alle gefangen!" : "You caught them all!")
                               : de               ? "Diesen Monat gibt es nichts zu fangen"
                                                  : "Nothing to catch this month");
    o_crit.I("crit.list", crit_list);
    char lab[8];
    std::snprintf(lab, sizeof lab, "%04d", 1001 + k);
    o_crit.I("crit.cat.w", widths.Measure(Msg("String/STR_CategoryName", lab)));
    for (size_t j = 0; j < crit_rows.size(); ++j) {
        const auto& c = all[crit_rows[j]];
        const std::string p = "crit." + std::to_string(j) + ".";
        const int state = donated.contains(c.item) && caught.contains(c.item) ? 2
                          : caught.contains(c.item)                           ? 1
                                                                              : 0;
        o_crit.I(p + "state", state);
        o_crit.T(p + "icon", std::string{Key} + "ui/crit/pic/" + std::to_string(k) + "/" +
                                 std::to_string(c.uid) +
                                 (state == 2   ? "?w=116&h=76" // room for the owl
                                  : state == 1 ? "?w=128&h=76"
                                               : "?w=128&h=76&shade=1"));
    }
    // the Critterpedia always has a cursor: entry 0 by default (-1 only for an empty list)
    if (crit_sel < 0 || crit_sel >= static_cast<int>(crit_rows.size()))
        crit_sel = crit_rows.empty() ? -1 : 0;
    o_crit.I("crit.sel", crit_sel);
    if (crit_sel != crit_par_sel || crit_list != crit_par_list) {
        crit_par ^= 1;
        const bool travels = crit_list == crit_par_list && crit_sel >= 0 && crit_par_sel >= 0;
        crit_hand_dx = travels ? (crit_par_sel % 8 - crit_sel % 8) * CritCellW : 0;
        crit_hand_dy = travels ? (crit_par_sel / 8 - crit_sel / 8) * CritCellH : 0;
        crit_pop_ms = crit_quiet || crit_sel < 0 ? 0 : live::NowMs();
        crit_par_sel = crit_sel;
        crit_par_list = crit_list;
    }
    o_crit.I("crit.sel.par", crit_par);
    const bool moves = !crit_quiet && crit_was_n && !crit_rows.empty();
    if (k != crit_was_kind) {
        crit_slide_from = k > crit_was_kind ? 2 * CritCellW : -2 * CritCellW;
        crit_slide_ms = moves ? live::NowMs() : 0;
    } else if (crit_filter != crit_was_filter && moves) {
        crit_flt_par ^= 1;
    }
    crit_was_kind = k;
    crit_was_filter = crit_filter;
    crit_was_n = crit_rows.size();
    crit_quiet = false;
    o_crit.I("crit.flt.par", crit_flt_par);
    // "Current Active Hours" of the selected entry, as its detail page draws them: this month's
    // appear-table slots (island hemisphere row) as hour pieces of a 0-24 bar. Slot -> hours = the
    // detail layout's own bar panes (romfs Layout/LBookDetail W_InsectBar_* / W_FishBar_* and their
    // TimeOnOff groups, code 0x2e3bed0); LIVE-checked on the detail page (Oct, north): common
    // butterfly 4-19, moth 19-4, cricket 17-8, banded dragonfly 8-17, pale chub 9-16, dace and
    // catfish 16-9.
    {
        uint32_t hours = 0;
        // not out this month: the hours of the next month it is out
        if (crit_sel >= 0 && s.clock_ok && s.hemi >= 0)
            for (int i = 0; i < 12 && !hours; ++i)
                hours = ActiveHours(*cat, k, all[crit_rows[crit_sel]].item, (s.mo - 1 + i) % 12 + 1, s.hemi);
        for (int h = 0; h < 24; ++h)
            o_crit.I("crit.sel.hr." + std::to_string(h), (hours >> h) & 1);
        // the mask goes as hex text: ArtKey reads numbers only up to 1 << 20, so a decimal mask with
        // any hour from 20:00 on came out as 0 (an empty bar)
        char mask[8];
        std::snprintf(mask, sizeof mask, "%06x", static_cast<unsigned>(hours & 0xffffff));
        o_crit.T("crit.sel.bar", std::string{Key} + "ui/crit/hours?m=" + mask + "&w=1056&h=28");
        o_crit.I("crit.now.h", s.clock_ok ? s.h : -1);
        o_crit.I("crit.now.mo", s.clock_ok ? s.mo : 0);
        // T2 (Critterpedia a1): the selected entry's months (any slot in that month, island
        // hemisphere) under the game's own short month names (MenuBookDetail 0201..0212)
        static const char* const MoEn[] = {"Jan.", "Feb.", "Mar.", "Apr.", "May", "June",
                                           "July", "Aug.", "Sept.", "Oct.", "Nov.", "Dec."};
        char mlab[8];
        for (int mo = 1; mo <= 12; ++mo) {
            const bool on = crit_sel >= 0 && s.hemi >= 0 &&
                            ActiveHours(*cat, k, all[crit_rows[crit_sel]].item, mo, s.hemi) != 0;
            o_crit.I("crit.sel.mo." + std::to_string(mo), on ? 1 : 0);
            std::snprintf(mlab, sizeof mlab, "%04d", 200 + mo);
            o_crit.T("txt.crit.mo." + std::to_string(mo),
                     Msg("LayoutMsg/MenuBookDetail", mlab, MoEn[mo - 1]));
        }
    }
    // the selected entry's card: one that is not caught yet says everything too, only its picture
    // stays a shadow
    CritterInfo info;
    std::string name, pic, price;
    if (crit_sel >= 0) {
        const auto& c = all[crit_rows[crit_sel]];
        info = FindCritterInfo(*cat, k, c.item);
        // LEAD = the name window part's rule (Parts/PARTS_NameWindow 001 "{50:3}{item}"); live English
        // shows "Common butterfly", "Flea"
        name = ItemTitle(s, c.item);
        pic = std::string{Key} + "ui/crit/pic/" + std::to_string(k) + "/" + std::to_string(c.uid) +
              "?w=148&h=148&icon=176" + (caught.contains(c.item) ? "" : "&shade=2");
        if (const auto* it = cat->FindItem(c.item); it && it->price > 0)
            price = Num(it->price / 4);
    }
    o_crit.T("crit.sel.name", name);
    o_crit.T("crit.sel.pic", pic);
    o_crit.T("crit.sel.price", price);
    o_crit.I("crit.sel.price.w", widths.Measure(price));
    o_crit.T("crit.sel.place", info.place[de]);
    // an insect that needs no special flowers has a line less: its place goes to the middle
    o_crit.I("crit.sel.place.dy", info.shadow < 0 && !info.flowers[0] ? 26 : 0);
    o_crit.I("crit.sel.shadow", info.shadow);
    o_crit.I("crit.sel.shadows", info.shadow < 0 ? 0 : k == 1 ? 8 : 5);
    for (int i = 0; i < 3; ++i) {
        o_crit.I("crit.sel.wx." + std::to_string(i), info.weather < 0 ? -1 : (info.weather >> i) & 1);
        o_crit.T("crit.sel.flower." + std::to_string(i),
                 info.flowers[i] ? std::string{Key} + "icon/item/" + std::to_string(info.flowers[i]) + "?s=58"
                                 : std::string{});
    }
    std::vector<int> todo;
    for (const int i : book)
        if (!caught.contains(all[i].item))
            todo.push_back(i);
    CritV5(s, k, todo);
}

// ---- DIY page --------------------------------------------------------------------------------
void Publisher::BuildDiy(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    uint64_t key = Mix(0xd1, static_cast<uint64_t>(lang + 1));
    key = MixBytes(key, s.recipe_collect.data(), 0x100);
    key = MixBytes(key, s.recipe_made.data(), 0x100);
    key = MixBytes(key, s.recipe_new.data(), 0x100);
    key = MixBytes(key, s.recipe_fav.data(), 0x100);
    key = MixItems(key, s.pockets);
    key = Mix(key, static_cast<uint64_t>(s.chest_hash));
    key = Mix(key, (uint64_t(diy_cat + 1) << 32) | (uint64_t(diy_filter + 1) << 16) |
                       uint64_t(diy_sel + 1));
    for (const char* f :
         {"MainmenuRecipe_v2", "OpenDIYRecipeEtcCategory", "OpenDIYRecipeSeasonCategory",
          "HotelUnlockDIYTrade", "HasLookMyHouseExplain"})
        key = Mix(key, static_cast<uint64_t>(PlayerFlag(s, f) + 2));
    key = Mix(key, (uint64_t(s.y) << 24) | (uint64_t(s.mo) << 16) | (uint64_t(s.d) << 8) |
                       uint64_t(s.hemi + 1));
    key = Mix(key, s.case_table != nullptr);
    if (o_diy.key == key)
        return;
    o_diy.Clear();
    o_diy.key = key;
    if (!cat || !s.personal_ok)
        return;
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const auto bit = [](const std::array<uint8_t, 0x100>& a, unsigned u) {
        return u < 2048 && (a[u >> 3] >> (u & 7)) & 1;
    };
    std::unordered_map<uint16_t, int> have_p, have_s;
    for (int i = 0; i < s.pocket_slots && i < 40; ++i)
        if (!s.pockets[i].Empty())
            have_p[s.pockets[i].id] += StackCount(*cat, s.pockets[i]);
    for (const auto& it : s.chest)
        if (!it.Empty())
            have_s[it.id] += StackCount(*cat, it);
    const auto& recipes = cat->Recipes();
    // known recipes, by category
    std::vector<int> known;
    for (size_t i = 0; i < recipes.size(); ++i)
        if (bit(s.recipe_collect, recipes[i].uid))
            known.push_back(static_cast<int>(i));
    std::sort(known.begin(), known.end(), [&](int a, int b) {
        return std::pair{recipes[a].serial, recipes[a].uid} <
               std::pair{recipes[b].serial, recipes[b].uid};
    });
    const auto cat_of = [&](const Catalog::Recipe& r) {
        const auto* it = cat->FindItem(r.item);
        for (size_t c = 1; c < DiyCatUi.size(); ++c)
            for (const auto& u : DiyCatUi[c])
                if (it && it->ui == Crc32(u))
                    return static_cast<int>(c);
        return -1;
    };
    // The game's "can craft" (r9 polish, code + LIVE): every DIY list entry carries a craftable
    // byte (+0x25) set by the entry builder 0x251fb40 -> 0x2529c40: per material, the count in
    // the two pocket holders (+ the storage, only when the app's storage flag is set) must reach
    // the amount, else +0x25 = 0. The Craftable categories (both table types 2 and 25) and the
    // hammer badge read that byte; LIVE all 593 entries on s5c = pockets + storage with our stack
    // counts. Storage flag 0x32ffc10 (DIY app ctor 0x2e9aa64): player flag HasLookMyHouseExplain
    // != 0, and three conditions the publisher cannot see (scene attribute bits 0x11 / 0x19 clear,
    // a stage hash not 0xef1f0458 / 0xf70487f3, 0x2569430 = the player's house state: LEAD, they
    // hold on the own island). Material kinds the game counts by a special counter (0x19f3520 ->
    // 0x257f5b0, e.g. Money / Turnip rows: LEAD) are counted here as stacks.
    const bool storage = PlayerFlag(s, "HasLookMyHouseExplain") > 0;
    const auto can = [&](const Catalog::Recipe& r, bool with_storage) {
        return CanCraft(r, have_p, have_s, with_storage && storage);
    };
    // the app's category list and membership (see DiyCats); the v2 app (DIY Recipes+, player flag
    // MainmenuRecipe_v2) swaps Craftable for Craftable + storage and adds the cooking categories
    const bool v2 = PlayerFlag(s, "MainmenuRecipe_v2") > 0;
    const uint32_t diy_type = Crc32("DIY"), cook_type = Crc32("Cooking");
    const auto in_cat = [&](const DiyCatDef& c, const Catalog::Recipe& r) {
        switch (c.rule) {
        case DiyRule::All:
            return true;
        case DiyRule::Seasonal:
            return SeasonalRecipe(s, r);
        case DiyRule::Ui:
        case DiyRule::Other:
            return r.data_type == diy_type && cat_of(r) == c.icon;
        case DiyRule::Cooking:
            return r.data_type == cook_type && cat_of(r) == c.icon;
        case DiyRule::Craftable: // the entry's craftable byte (both types read +0x25)
            return can(r, true);
        case DiyRule::CraftableBoth:
            return can(r, true);
        case DiyRule::Favorites:
            return bit(s.recipe_fav, r.uid);
        case DiyRule::Requests:    // 0x2e9fccc + ImmQuest checks: not decoded (LEAD), never listed
        case DiyRule::DiyRequests: // the hotel trade requests: not decoded (LEAD)
            return false;
        }
        return false;
    };
    const auto count = [&](const DiyCatDef& c) {
        return std::count_if(known.begin(), known.end(),
                             [&](int i) { return in_cat(c, recipes[i]); });
    };
    diy_cats.clear();
    for (size_t c = 0; c < std::size(DiyCats); ++c) {
        const auto& d = DiyCats[c];
        bool on = false;
        switch (d.rule) {
        case DiyRule::All:
            on = true;
            break;
        case DiyRule::Favorites:
        case DiyRule::Craftable:
            on = false;
            break;
        case DiyRule::CraftableBoth:
            on = false;
            break;
        case DiyRule::Ui:
            on = count(d) > 0;
            break;
        case DiyRule::Other: // the flag is set by the app itself once the category has a recipe
            on = PlayerFlag(s, "OpenDIYRecipeEtcCategory") > 0 || count(d) > 0;
            break;
        case DiyRule::Seasonal:
            on = PlayerFlag(s, "OpenDIYRecipeSeasonCategory") > 0;
            break;
        case DiyRule::Cooking:
            on = v2 && count(d) > 0;
            break;
        case DiyRule::DiyRequests:
            on = PlayerFlag(s, "HotelUnlockDIYTrade") > 0;
            break;
        case DiyRule::Requests:
            on = false; // LEAD (not decoded)
            break;
        }
        if (on)
            diy_cats.push_back(static_cast<int>(c));
    }
    if (diy_cat < 0 || diy_cat >= static_cast<int>(diy_cats.size()))
        diy_cat = 0;
    const DiyCatDef& cdef = DiyCats[diy_cats[diy_cat]];
    diy_rows.clear();
    for (const int i : known) {
        const auto& r = recipes[i];
        if (!in_cat(cdef, r))
            continue;
        // "Craftable" chip = the game's craftable set (the hammer badge / Craftable category rule),
        // not pockets only (owner r9: the chip listed fewer recipes than had enough materials)
        if (diy_filter == 1 && !can(r, true))
            continue;
        if (diy_filter == 2 && !bit(s.recipe_fav, r.uid))
            continue;
        if (diy_filter == 3 && bit(s.recipe_made, r.uid))
            continue;
        diy_rows.push_back(i);
    }
    // the header's count is the open category's: known recipes of all the game's
    const auto cat_known = count(cdef);
    const auto cat_total =
        std::count_if(recipes.begin(), recipes.end(), [&](const auto& r) { return in_cat(cdef, r); });
    o_diy.I("diy.known", static_cast<int64_t>(cat_known));
    o_diy.I("diy.total", static_cast<int64_t>(cat_total));
    o_diy.I("diy.known.w",
            widths.Measure(std::to_string(cat_known) + "/" + std::to_string(cat_total)));
    o_diy.I("diy.n", static_cast<int64_t>(diy_rows.size()));
    o_diy.I("diy.list", diy_list);
    o_diy.I("diy.cat", diy_cat);
    o_diy.I("diy.cat.n", static_cast<int64_t>(diy_cats.size()));
    for (size_t c = 0; c < diy_cats.size(); ++c)
        o_diy.I("diy.cat." + std::to_string(c) + ".id", DiyCats[diy_cats[c]].icon);
    // more than fit: the header shows 7 of them and moves on only when the open one is outside, never past the last
    constexpr int StripMax = 7;
    const int strip_end = std::max(0, static_cast<int>(diy_cats.size()) - StripMax);
    if (diy_cat >= diy_strip + StripMax)
        diy_strip = diy_cat;
    else if (diy_cat < diy_strip)
        diy_strip = diy_cat - (StripMax - 1);
    diy_strip = std::clamp(diy_strip, 0, strip_end);
    o_diy.I("diy.strip.first", diy_strip);
    o_diy.I("diy.strip.prev", std::max(0, diy_strip - 1));
    o_diy.I("diy.strip.next", std::min(diy_strip + StripMax, static_cast<int>(diy_cats.size()) - 1));
    o_diy.I("diy.strip.sel", diy_cat - diy_strip);
    for (int k = 0; k < StripMax; ++k) {
        const int c = std::min(diy_strip + k, static_cast<int>(diy_cats.size()) - 1);
        o_diy.I("diy.strip." + std::to_string(k) + ".c", c);
        o_diy.I("diy.strip." + std::to_string(k) + ".id", DiyCats[diy_cats[c]].icon);
    }
    // an empty list shows the app's own message (MenuRecipe 0901 favourites, 0902 craftable,
    // 0905 seasonal, 0904 any other category)
    // the category has recipes, the filter chip left none (0905 already says "can craft")
    const bool chip = cat_known > 0 && cdef.rule != DiyRule::Seasonal;
    const char* empty = cdef.rule == DiyRule::Favorites || (chip && diy_filter == 2) ? "0901"
                        : cdef.rule == DiyRule::Craftable || cdef.rule == DiyRule::CraftableBoth ||
                                (chip && diy_filter == 1)
                            ? "0902"
                        : cdef.rule == DiyRule::Seasonal ? "0905"
                                                         : "0904";
    o_diy.T("diy.empty.txt", diy_rows.empty() ? Msg("LayoutMsg/MenuRecipe", empty) : "");
    o_diy.T("diy.empty.icon",
            !diy_rows.empty() ? ""
                              : std::string{Key} + "ui/diy/" +
                                    (chip && diy_filter == 2   ? "star?d=132"
                                     : chip && diy_filter == 1 ? "canmake?d=132"
                                                               : "cat/" + std::to_string(cdef.icon) + "?s=132"));
    const std::string cname = Msg("String/STR_CategoryName", cdef.label);
    o_diy.T("diy.cat.sel.name", cname);
    o_diy.I("diy.cat.sel.w", widths.Measure(cname));
    o_diy.I("diy.filter", diy_filter);
    // the DIY app always has a cursor: recipe 0 by default (-1 only for an empty list)
    if (diy_sel < 0 || diy_sel >= static_cast<int>(diy_rows.size()))
        diy_sel = diy_rows.empty() ? -1 : 0;
    o_diy.I("diy.sel", diy_sel);
    for (size_t j = 0; j < diy_rows.size(); ++j) {
        const auto& r = recipes[diy_rows[j]];
        std::string card = std::string{Key} + "ui/diy/card/" + std::to_string(r.uid) + "?w=144";
        if (bit(s.recipe_fav, r.uid))
            card += "&fav=1";
        if (bit(s.recipe_made, r.uid))
            card += "&made=1";
        // the card's badge is the hammer (LRecipeBtn N_CanMake_00 = IconCatCanMake_64) whenever the
        // materials are in the pockets + storage (LIVE: flimsy axe with every branch in storage)
        if (can(r, true))
            card += "&can=1";
        // the made item's whereabouts (LIVE: storage mark on the balancing toy; pockets first:
        // LEAD)
        if (have_p.contains(r.item))
            card += "&pocket=1";
        else if (have_s.contains(r.item))
            card += "&stor=1";
        if (bit(s.recipe_new, r.uid)) // the tag's word is drawn into the picture: name its language
            card += "&new=1&l=" + std::to_string(lang);
        if (static_cast<int>(j) == diy_sel)
            card += "&sel=1";
        o_diy.T("diy." + std::to_string(j) + ".card", card);
    }
    // an empty list keeps the last recipe's details: the panel fades out with them, not as a blank card
    if (diy_sel >= 0)
        diy_shown = diy_rows[diy_sel];
    if (diy_shown < 0) {
        o_diy.I("diy.sel.fav", 0);
        o_diy.I("diy.sel.favarg", -1);
        o_diy.I("diy.sel.n", 0);
        o_diy.I("diy.sel.cat", -1);
        o_diy.I("diy.sel.craft", 0);
        o_diy.T("diy.sel.icon", "");
        o_diy.T("diy.sel.name", "");
        o_diy.T("diy.sel.size", "");
        o_diy.I("diy.sel.size.ok", 0);
        o_diy.T("diy.sel.size.icon", "");
        for (int j = 0; j < 6; ++j) {
            const std::string p = "diy.sel.m" + std::to_string(j) + ".";
            o_diy.T(p + "icon", "");
            o_diy.T(p + "name", "");
            o_diy.I(p + "have", 0);
            o_diy.I(p + "need", 0);
            o_diy.I(p + "stor", 0);
        }
    } else {
        const auto& r = recipes[diy_shown];
        const int n = static_cast<int>(r.materials.size());
        // the detail pane's star (r9): the recipe's RecipeFavoriteBit; a tap sends diy_fav with
        // uid * 2 + the wanted state (the bag writer re-reads the bit and writes one byte)
        const bool fav = bit(s.recipe_fav, r.uid);
        o_diy.I("diy.sel.fav", fav ? 1 : 0);
        o_diy.I("diy.sel.favarg", diy_sel < 0 ? -1 : static_cast<int64_t>(r.uid) * 2 + (fav ? 0 : 1));
        const auto* item = cat->FindItem(r.item);
        const auto units = [](int v) { return std::to_string(v / 2) + (v % 2 ? ".5" : ""); };
        const bool sized = item && item->width2 > 0 && item->height2 > 0;
        o_diy.I("diy.sel.size.ok", sized);
        o_diy.T("diy.sel.size.icon", sized ? std::string{Key} + "ui/diy/sizegrid?s=44&x=" +
                                                 std::to_string(item->width2) +
                                                 "&z=" + std::to_string(item->height2)
                                           : "");
        o_diy.T("diy.sel.size", sized ? units(item->width2) + " × " + units(item->height2) : "");
        o_diy.I("diy.sel.n", n);
        o_diy.I("diy.sel.cat", std::max(0, cat_of(r)));
        o_diy.I("diy.sel.craft", can(r, false) ? 1 : can(r, true) ? 2 : 0);
        o_diy.T("diy.sel.icon", std::string{Key} + "icon/itemart/" + std::to_string(r.item) +
                                    "?s=150");
        o_diy.T("diy.sel.name",
                ItemTitle(s, r.item));
        for (int j = n; j < 6; ++j) {
            const std::string p = "diy.sel.m" + std::to_string(j) + ".";
            o_diy.T(p + "icon", "");
            o_diy.T(p + "name", "");
            o_diy.I(p + "have", 0);
            o_diy.I(p + "need", 0);
            o_diy.I(p + "stor", 0);
        }
        for (int j = 0; j < n && j < 6; ++j) {
            const auto [m, need] = r.materials[j];
            const std::string p = "diy.sel.m" + std::to_string(j) + ".";
            o_diy.T(p + "icon", std::string{Key} + "icon/item/" + std::to_string(m) +
                                (n <= 3 ? "?s=70" : "?s=56"));
            // 0201, not the app's own 1201: capitalised like the panel's title
            o_diy.T(p + "name", ItemTitle(s, m));
            o_diy.I(p + "have", have_p.contains(m) ? have_p[m] : 0);
            o_diy.I(p + "need", need);
            o_diy.I(p + "stor", storage && have_s.contains(m) ? have_s[m] : 0);
        }
        // "Pockets: n" / "Storage: n" (MenuRecipe 1702 / 1704 + 1703): the count of the made item
        const std::string sep = Msg("LayoutMsg/MenuRecipe", "1703", ": ");
        const std::string pk = Msg("LayoutMsg/MenuRecipe", "1702", "Pockets") + sep +
                               std::to_string(have_p.contains(r.item) ? have_p[r.item] : 0);
        const std::string st = Msg("LayoutMsg/MenuRecipe", "1704", "Storage") + sep +
                               std::to_string(have_s.contains(r.item) ? have_s[r.item] : 0);
        o_diy.T("diy.sel.pockets.txt", pk);
        o_diy.T("diy.sel.storage.txt", st);
        o_diy.I("diy.sel.pockets.txt.w", widths.Measure(pk));
        o_diy.I("diy.sel.storage.txt.w", widths.Measure(st));
    }
    // v5 page (context/mocks/p3/diy.png): chips with their counts in the open category, the
    // subtitle, the recipe card and its material lines in words
    const bool de = lang == static_cast<int>(Lang::EUde);
    const auto num = [](int64_t v) { return std::to_string(v); };
    for (int f = 0; f < 3; ++f) {
        const int64_t n = std::count_if(known.begin(), known.end(), [&](int i) {
            const auto& r = recipes[i];
            return in_cat(cdef, r) && (f != 1 || can(r, true)) && (f != 2 || bit(s.recipe_fav, r.uid));
        });
        static const char* const lab[] = {"3101", "0902", "0903"};
        static const char* const fb[] = {"All", "Craftable", "Favorites"};
        // the middle chip says what it counts (p3/diy.png "Can make now 9"; the game's 0902 reads "Craftable")
        const std::string name = f == 1 ? std::string{de ? "Jetzt machbar" : "Can make now"}
                                        : Msg("String/STR_CategoryName", lab[f], fb[f]);
        o_diy.T("diy.v5.c" + num(f), name + " " + num(n));
    }
    o_diy.T("diy.v5.sec", diy_filter == 1 ? std::string{de ? "Jetzt machbar" : "Can make now"}
                                          : Msg("String/STR_CategoryName", diy_filter == 2 ? "0903" : "3101",
                                                diy_filter == 2 ? "Favorites" : "All"));
    const std::string dsub = de ? num(cat_known) + " von " + num(cat_total) + " Rezepten bekannt"
                                : num(cat_known) + " of " + num(cat_total) + " recipes known";
    o_diy.T("diy.v5.sub", dsub);
    // scale-10 widths: the "?" marks sit after the subtitle and after "Materials" (p3/diy.png)
    o_diy.I("diy.v5.sub.w", widths.Measure(dsub));
    o_diy.I("diy.v5.mats.w", widths.Measure(de ? "Material" : "Materials"));
    int64_t mats = 0;
    if (diy_shown >= 0) {
        const auto& r = recipes[diy_shown];
        std::string card = std::string{Key} + "ui/diy/card/" + std::to_string(r.uid) + "?w=250";
        if (bit(s.recipe_fav, r.uid))
            card += "&fav=1";
        // pages13b (r4 diy: the tick drawn twice): the big card leaves the made tick to the "Made before" row beside it
        if (can(r, true))
            card += "&can=1";
        if (have_p.contains(r.item))
            card += "&pocket=1";
        else if (have_s.contains(r.item))
            card += "&stor=1";
        if (bit(s.recipe_new, r.uid))
            card += "&new=1&l=" + std::to_string(lang);
        o_diy.T("diy.v5.big", card);
        // the category's own name (the first app category with the recipe's icon)
        const int c = cat_of(r);
        std::string cn;
        for (const auto& d : DiyCats)
            if ((d.rule == DiyRule::Ui || d.rule == DiyRule::Cooking || d.rule == DiyRule::Other) &&
                d.icon == c) {
                cn = Msg("String/STR_CategoryName", d.label);
                break;
            }
        o_diy.T("diy.v5.cat", cn);
        // how many can be made from pockets (+ storage when the game counts it)
        int64_t most = r.materials.empty() ? 0 : INT64_MAX;
        for (const auto& [m, need] : r.materials) {
            const int64_t have = (have_p.contains(m) ? have_p[m] : 0) +
                                 (storage && have_s.contains(m) ? have_s[m] : 0);
            most = std::min<int64_t>(most, need > 0 ? have / need : 0);
        }
        o_diy.T("diy.v5.make", most > 0 ? (de ? "Du kannst " + num(most) + " machen"
                                              : "You can make " + num(most) + " now")
                                        : (de ? "Gerade nicht genug Material" : "Not enough to make it now"));
        // places12 (b: "pockets" five times, two meanings): the materials' source said once, in other words
        o_diy.T("diy.v5.from", storage ? (de ? "Mit dem, was du trägst und lagerst" : "With what you carry and store")
                                       : (de ? "Mit dem, was du trägst" : "With what you carry"));
        mats = static_cast<int64_t>(std::min<size_t>(r.materials.size(), 6));
        for (int j = 0; j < mats; ++j) {
            const auto [m, need] = r.materials[j];
            const std::string p = "diy.v5.m" + num(j) + ".";
            o_diy.I(p + "on", mats > 4 ? 2 : 1);
            o_diy.T(p + "icon", std::string{Key} + "icon/item/" + num(m) + "?s=112");
            o_diy.T(p + "line", ItemTitle(s, m) +
                                    (de ? " · braucht " : " · needs ") + num(need));
            const int64_t hp = have_p.contains(m) ? have_p[m] : 0;
            const int64_t hs = have_s.contains(m) ? have_s[m] : 0;
            // craft10: the material that holds the recipe back is marked (a red pill, "N more needed"); the
            // material cards stand in one row up to four, so the name and the need are told apart
            const int64_t got = hp + (storage ? hs : 0);
            o_diy.I(p + "k", mats * 2 + (got < need ? 1 : 0));
            o_diy.T(p + "name", ItemTitle(s, m));
            o_diy.T(p + "need", (de ? "braucht " : "needs ") + num(need));
            o_diy.T(p + "short", got < need ? (de ? "noch " + num(need - got) + " nötig"
                                                  : num(need - got) + " more needed")
                                            : "");
            o_diy.T(p + "have", storage && hs > 0 ? (de ? "Du hast " : "You have ") + num(hp) + " + " + num(hs) +
                                                        (de ? " im Lager" : " stored")
                                                  : (de ? "Du hast " : "You have ") + num(hp));
        }
        // craft10: the facts beside the picture, in place of the old second list: what the player has of the made
        // item, whether it was made before, can be customized, its size, the favourite star (only the true ones)
        {
            std::vector<std::pair<std::string, std::string>> f;
            const auto mark = [&](const char* k) { return std::string{Key} + "ui/diy/mark?k=" + k + "&s=44"; };
            // places12: what the player owns of the made item, one fact (it was "Pockets: n" and "Storage: n")
            const int64_t op = have_p.contains(r.item) ? have_p[r.item] : 0;
            const int64_t os = have_s.contains(r.item) ? have_s[r.item] : 0;
            f.emplace_back(mark(op > 0 || os == 0 ? "pocket" : "stor"),
                           op + os == 0 ? (de ? "Du hast noch keins" : "You own none yet")
                           : os == 0    ? (de ? "Du hast " : "You own ") + num(op)
                           : op == 0    ? num(os) + (de ? " im Lager" : " in storage")
                                        : (de ? "Du hast " : "You own ") + num(op) + " + " + num(os) +
                                           (de ? " im Lager" : " stored"));
            // collect11b: an empty box when the recipe was never made (a tick there said the opposite)
            const bool made = bit(s.recipe_made, r.uid);
            f.emplace_back(mark(made ? "made" : "none"), made ? (de ? "Schon gemacht" : "Made before")
                                                              : (de ? "Noch nie gemacht" : "Not made yet"));
            const auto* it = cat->FindItem(r.item);
            if (it && it->remake >= 0)
                f.emplace_back(mark("custom"), de ? "Anpassbar" : "Can customize");
            if (it && it->width2 > 0 && it->height2 > 0) {
                const auto units = [](int v) { return std::to_string(v / 2) + (v % 2 ? ".5" : ""); };
                f.emplace_back(std::string{Key} + "ui/diy/sizegrid?s=44&x=" + num(it->width2) + "&z=" +
                                   num(it->height2) + "&tile=1",
                               (de ? "Größe " : "Size ") + units(it->width2) + " × " + units(it->height2));
            }
            if (bit(s.recipe_fav, r.uid))
                f.emplace_back(mark("fav"), de ? "Favorit" : "Favorite");
            for (int k = 0; k < 6; ++k) {
                const std::string q = "diy.v5.f" + num(k) + ".";
                const bool on = k < static_cast<int>(f.size());
                o_diy.I(q + "on", on);
                o_diy.T(q + "icon", on ? f[k].first : "");
                o_diy.T(q + "txt", on ? f[k].second : "");
            }
        }
    } else {
        for (const char* k : {"diy.v5.big", "diy.v5.cat", "diy.v5.make", "diy.v5.from"})
            o_diy.T(k, "");
        for (int k = 0; k < 6; ++k) {
            o_diy.I("diy.v5.f" + num(k) + ".on", 0);
            o_diy.T("diy.v5.f" + num(k) + ".icon", "");
            o_diy.T("diy.v5.f" + num(k) + ".txt", "");
        }
    }
    for (int j = static_cast<int>(mats); j < 6; ++j) {
        const std::string p = "diy.v5.m" + num(j) + ".";
        o_diy.I(p + "on", 0);
        o_diy.T(p + "icon", "");
        o_diy.T(p + "line", "");
        o_diy.I(p + "k", 0);
        o_diy.T(p + "name", "");
        o_diy.T(p + "need", "");
        o_diy.T(p + "short", "");
        o_diy.T(p + "have", "");
    }
    o_diy.I("diy.v5.mn", mats);
    o_diy.I("diy.v5.on", diy_shown >= 0);
    // restore11: the card opens with a pop (MenuRecipe_In, 267 ms) each time another recipe is shown
    if (diy_shown != diy_popped) {
        diy_pop_ms = diy_shown >= 0 ? static_cast<int64_t>(live::NowMs()) : -1000000000; // the full clock: no wrap
        diy_popped = diy_shown;
    }
    {
        // published on the clock of chk.ms (mod 1e8) as "now minus the time since the pop", so a pop that spans the
        // wrap still reads its true age in the manifest's chk.ms - diy.v5.ms
        const int64_t now_full = static_cast<int64_t>(live::NowMs());
        const int64_t age = diy_pop_ms < 0 ? 1000000000 : std::min<int64_t>(now_full - diy_pop_ms, 1000000000);
        o_diy.I("diy.v5.ms", static_cast<int64_t>(now_full % 100000000ULL) - age);
    }
    // rows 88 apart up to four materials (the marks key under them up to two), 64 apart beyond
    o_diy.I("diy.v5.dense", mats > 4);
    o_diy.I("diy.v5.keyon", diy_shown >= 0 && mats <= 2);
}


// v5 Pockets page (context/mocks/p3/pockets.png): the header count, the card for the item looked at
// (bag_sel) and the storage card. Every value is the game's: the catalog name and price, the
// pockets and storage counts, the museum flag; storage shows its six biggest piles.
void Publisher::PocketsV5(const live::LiveSnapshot& s, Catalog& cat) {
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const bool de = l == Lang::EUde;
    int used = 0;
    for (int i = 0; i < s.pocket_slots && i < 40; ++i)
        used += s.pockets[i].Empty() || StackCount(cat, s.pockets[i]) <= 0 ? 0 : 1;
    const std::string head = std::to_string(used) + (de ? " von " : " of ") + std::to_string(s.pocket_slots) +
                             (used >= s.pocket_slots && s.pocket_slots > 0 ? (de ? ", voll" : ", full") : "");
    o_bag.T("pk.v.head", head);
    // the tip disc's centre (FIX-pages1-r3 5): the words at text_scale 4 + 28 px from their left edge
    o_bag.I("pk.v.head.qx", widths.Measure(head) * 4 / 10 + 28);
    const bool on = bag_sel >= 0 && bag_sel < 40;
    o_bag.I("pk.v.on", on ? 1 : 0);
    const bool chest = !s.chest.empty();
    if (on) {
        const live::Item& it = s.pockets[bag_sel];
        o_bag.T("pk.v.pic", std::string{Key} + "icon/item/" + std::to_string(it.id) + "?s=190&trim=1");
        o_bag.T("pk.v.name", ItemTitle(s, it.id, it.free, false));
        // the kind line: a critter's book (bug, fish, sea creature), else nothing
        int kind = -1;
        for (int k = 0; k < 3 && kind < 0; ++k)
            for (const auto& c : cat.Critters(k))
                if (c.item == it.id) {
                    kind = k;
                    break;
                }
        static constexpr const char* KindEn[3] = {"Bug", "Fish", "Sea creature"};
        static constexpr const char* KindDe[3] = {"Insekt", "Fisch", "Meerestier"};
        o_bag.T("pk.v.kind", kind >= 0 ? (de ? KindDe[kind] : KindEn[kind]) : "");
        o_bag.I("pk.v.kindn", kind + 1);   // 1 bug, 2 fish, 3 sea creature: picks the kind icon (FIX-pockets 4)
        o_bag.I("pk.v.name.dy", kind >= 0 ? 0 : -22); // no kind line: the name rises into its place (fix14 pockets)
        // the band: the museum for a critter, the item's DIY recipe otherwise
        std::string band;
        if (kind == 0) {
            // a bug: the catalog band, the shop's cart and a "?" after the words (p3_page.py CAT_BUG; FIX-pages1-r4 3, 5)
            band = de ? "Im Katalog - Tiere gibt es nie zu kaufen" : "In your catalog - critters are never for sale";
        } else if (kind > 0) {
            const bool got = std::find(s.donated.begin(), s.donated.end(), it.id) != s.donated.end();
            band = got ? (de ? "Im Museum ausgestellt" : "Donated to the museum")
                       : (de ? "Noch nicht im Museum" : "Not in the museum yet");
        } else {
            for (const auto& r : cat.Recipes())
                if (r.item == it.id) {
                    const bool got = r.uid < 2048 && (s.recipe_collect[r.uid >> 3] >> (r.uid & 7)) & 1;
                    band = got ? (de ? "Bauanleitung gelernt" : "You know its DIY recipe")
                               : (de ? "Bauanleitung fehlt noch" : "Its DIY recipe is not learned yet");
                    break;
                }
        }
        o_bag.T("pk.v.band", band);
        o_bag.I("pk.v.band.on", band.empty() ? 0 : 1);
        o_bag.I("pk.v.bandk", band.empty() ? 0 : kind == 0 ? 3 : kind > 0 ? 1 : 2);   // 1 museum, 2 DIY recipe, 3 catalog cart
        o_bag.I("pk.v.band.qa", kind == 0 ? 1 : 0);
        o_bag.I("pk.v.band.qx", widths.Measure(band) * 4 / 10 + 28);   // the "?" centre past the words' left edge
        const auto* ci = cat.FindItem(it.id);
        const int64_t sell = ci && ci->price > 0 ? (it.id == s.fruit ? ci->price / 20 : ci->price / 4) : 0;
        o_bag.T("pk.v.sell", sell > 0 ? Num(sell) : "-");
        int held = 0, stor = 0;
        for (int i = 0; i < s.pocket_slots && i < 40; ++i)
            if (!s.pockets[i].Empty() && s.pockets[i].id == it.id)
                held += StackCount(cat, s.pockets[i]);
        for (const auto& c : s.chest)
            if (!c.Empty() && c.id == it.id)
                stor += StackCount(cat, c);
        o_bag.T("pk.v.held", Num(held));
        o_bag.T("pk.v.stor", chest ? Num(stor) : ""); // pages13: an unread chest shows nothing (A85)
    }
    o_bag.T("pk.v.l.sell", de ? "Verkaufspreis" : "Sells for");   // the game's own sell words, not "Nook's buys" (b04)
    // pages13 (r4 pockets: "pockets" said three times, title, "In pockets", "Your pockets sell for")
    o_bag.T("pk.v.l.held", de ? "Dabei" : "With you");
    o_bag.T("pk.v.l.stor", de ? "Im Lager" : "In storage");
    // the bag's state (wave 10, b04: the six-pile storage strip was arbitrary): three facts, each a tile.
    // shops11c (b04): the header says "37 of 40" already, so the first tile is what the pockets sell for at Nook's
    // (each slot's ItemParam price / 4, a fruit of the island / 20, times its stack), its frame red when full
    const int free_ = std::max(0, s.pocket_slots - used);
    const bool full = s.pocket_slots > 0 && free_ == 0;
    int64_t total = 0;
    int64_t low = -1;
    uint16_t low_id = 0xFFFE;
    int low_n = 0;
    for (int i = 0; i < s.pocket_slots && i < 40; ++i) {
        const live::Item& it = s.pockets[i];
        const int n = it.Empty() ? 0 : StackCount(cat, it);
        if (n <= 0)
            continue;
        const auto* ci = cat.FindItem(it.id);
        const int64_t v = ci && ci->price > 0 ? (it.id == s.fruit ? ci->price / 20 : ci->price / 4) : 0;
        total += v * n;
        // the cheapest space to free is the slot worth least as a whole stack (b04: "Tree branches 5 Bells" was one
        // branch of fourteen)
        if (v > 0 && (low < 0 || v * n < low)) {
            low = v * n;
            low_id = it.id;
            low_n = n;
        }
    }
    // fix14 (r5 page-empty: "All of it sells for / Nothing to sell" was not a sentence): with nothing worth Bells the
    // tile reads "Sells for / 0 Bells", as its neighbours read a label and a value
    o_bag.T("pk.b.l.free", total <= 0 ? (de ? "Verkaufswert" : "Sells for")
                           : full     ? (de ? "Voll · alles bringt" : "Full · all of it sells for")
                                      : (de ? "Alles verkauft bringt" : "All of it sells for"));
    o_bag.T("pk.b.free", s.pocket_slots <= 0 ? "" : Num(total) + (de ? " Sternis" : " Bells"));
    o_bag.I("pk.b.full", full ? 1 : 0);
    o_bag.T("pk.b.l.drop", low > 0 ? (de ? "Am billigsten" : "Cheapest to drop") : (de ? "Platz" : "Room"));
    o_bag.I("pk.b.drop.on", low > 0 ? 1 : 0);
    // pages13 (r4 page-empty: the bottom row's middle tile sat off its neighbours): with no picture its words move
    // to the tile's left and the neighbours' lines (patch_v5pages13 pockets)
    o_bag.I("pk.b.drop.dx", low > 0 ? 0 : -82);
    o_bag.I("pk.b.drop.dy", low > 0 ? 0 : 17);
    // and the empty pockets say so instead of asking for a tap on nothing
    o_bag.T("pk.v.tap", used > 0 ? (de ? "Tippe etwas in deinen Taschen an" : "Tap something in your pockets to look at it")
                                 : (de ? "Deine Taschen sind leer" : "Your pockets are empty"));
    // fix14 (r5 page-empty: a 290 px card for one line): the empty card says what it will show
    o_bag.T("pk.v.tap2", used > 0 || s.pocket_slots <= 0 ? ""
                         : (de ? "Was du aufhebst oder kaufst, steht hier mit seinem Preis"
                               : "What you pick up or buy shows here, with what it sells for"));
    // pages13 (r4 page-empty: "Nothing to sell" twice): with nothing worth Bells, the tile says the free spaces
    o_bag.T("pk.b.drop", low > 0 ? ItemTitle(s, low_id, 0, low_n > 1) : "");
    // fix14 (r5 page-empty: "40 spaces free" smaller than its neighbours): the free spaces at the neighbours' size
    o_bag.T("pk.b.room", low > 0 || s.pocket_slots <= 0 ? ""
                         : Num(free_) + (de ? (free_ == 1 ? " Platz frei" : " Plätze frei") : free_ == 1 ? " space free" : " spaces free"));
    o_bag.T("pk.b.drop.v", low <= 0     ? ""
                           : low_n > 1  ? Num(low) + (de ? " Sternis für alle " : " Bells for all ") + Num(low_n)
                                        : Num(low) + (de ? " Sternis" : " Bells"));
    o_bag.T("pk.b.drop.pic", low > 0 ? std::string{Key} + "icon/item/" + std::to_string(low_id) + "?s=72&trim=1" : "");
    o_bag.T("pk.b.l.stor", de ? "Lager" : "Storage");
    int slots = 0;
    for (const auto& c : s.chest)
        slots += c.Empty() ? 0 : 1;
    // shops11c (b04): the spaces in use of the house's room (house::Cap: the save's capacity when the level allows
    // it, else the level's table), with a meter; the count alone when the room is not read
    const int cap = chest ? house::Cap(s) : -1;
    const bool meter = chest && cap > 0;
    // places12 (nostale: the storage is read on every page): an empty list is a failed read and shows nothing
    o_bag.T("pk.b.stor", !chest  ? "-"
                         : meter ? Num(slots) + (de ? " von " : " of ") + Num(cap)
                                 : Num(slots) + (de ? (slots == 1 ? " Platz belegt" : " Plätze belegt")
                                                    : (slots == 1 ? " space used" : " spaces used")));
    o_bag.I("pk.b.stor.m", meter ? 1 : 0);
    o_bag.I("pk.b.stor.b", meter ? static_cast<int>(std::min<int64_t>(1000, int64_t{slots} * 1000 / cap)) : 0);
    o_bag.T("pk.b.stor.s", "");
}

} // namespace acnh
