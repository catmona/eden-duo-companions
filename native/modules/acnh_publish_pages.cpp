// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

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
#include <utility>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_crit_caught.h"
#include "acnh_critters.h"
#include "acnh_diy_panel.h"
#include "acnh_goods.h"
#include "acnh_help.h"
#include "acnh_lang.h"
#include "acnh_lang_grammar.h"
#include "acnh_map.h"
#include "acnh_msbt.h"
#include "acnh_romfs.h"
#include "acnh_stack_key.h"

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

// WHY: the icon index is core's RecipeCatIcons (= gen_manifest.py RECIPE_CATS); UI categories are ItemParam.ItemUICategory, the game's predicates test the result item's enum 0x49e85xx..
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
constexpr std::string_view PlacedUi[] = {"Floor", "Upper", "Wall", "Ceiling", "Ceiling_Rug"};
// WHY: the DIY app's category list: MenuRecipe table main+0x55cb9c8, 17 x 0x70, static init 0x2e94240, enable rules from the jump table 0x4081598 at 0x2e9e448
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

}

uint32_t CritterHours(Catalog& cat, int kind, uint16_t item, int mo, int hemi) {
    return ActiveHours(cat, kind, item, mo, hemi);
}

void Publisher::BuildBag(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    uint64_t key = Mix(0xba9, static_cast<uint64_t>(lang + 1));
    key = MixItems(key, s.pockets);
    key = Mix(key, static_cast<uint64_t>(s.pocket_slots));
    key = Mix(key, static_cast<uint64_t>(s.miles + 2));
    key = Mix(key, static_cast<uint64_t>(s.bank + 2));
    key = Mix(key, static_cast<uint64_t>(s.wallet + 2));
    key = Mix(key, static_cast<uint64_t>(bag_sel + 1));
    key = Mix(key, s.personal_ok);
    key = Mix(key, s.case_table != nullptr);
    key = Mix(key, static_cast<uint64_t>(s.chest_hash) ^ (s.chest.empty() ? 0 : 1));
    key = MixBytes(key, s.recipe_collect.data(), 0x100);
    key = Mix(key, StorageServes(s) ? 1 : 0);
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
        if (count > 0)
            ++used;
        o_bag.T(p + "icon", count > 0
                                ? std::string{Key} + "icon/item/" + std::to_string(it.id) + "?s=96&trim=1"
                                : "");
        // WHY: the pocket balloon is LayoutMsg/MainScreen 0101 ("{50:3}{item}"); a stack shows the plural form (LEAD: the tag's count rule)
        names[i] = count > 0 ? ItemTitle(s, it.id, it.free, count > 1) : "";
        o_bag.T(p + "name", names[i]);
        o_bag.T(p + "num", count >= 2
                               ? std::string{Key} + "num/outline/" + std::to_string(count) + "?h=33"
                               : "");
        o_bag.T(p + "x", count >= 2 ? "x" + std::to_string(count) : "");
    }
    o_bag.I("bag.slots", slots);
    o_bag.I("bag.used", used);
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
    const int name_w = bag_sel >= 0 ? widths.Measure(names[bag_sel]) : 0;
    const int col = std::max(bag_sel, 0) % 10;
    const int body = std::clamp((name_w / 2 + 40 + 7 + 7) / 8 * 8, 120, 324), middle = 152 + 104 * col;
    const int left = std::clamp(middle - body / 2, 104, 1136 - body);
    o_bag.T("bag.sel.name", bag_sel >= 0 ? names[bag_sel] : "");
    o_bag.T("bag.sel.img", bag_sel >= 0 ? std::string{Key} + "ui/paper/balloon?w=" + std::to_string(body) +
                                              "&h=66&tip=" + std::to_string(middle - left)
                                        : "");
    if (s.bank >= 0)
        o_bag.T("bank.txt", Num(s.bank));
    if (s.wallet >= 0)
        o_bag.T("wallet.txt", Num(s.wallet));
    BagRows(s, *cat);
    PocketsV5(s, *cat);
}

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
        // WHY: sell price is ItemParam.Price / 4; the island's own fruit sells for a fifth of the foreign price (LEAD)
        const auto* ci = cat.FindItem(it.id);
        if (ci && ci->price > 0) {
            const int64_t v = it.id == s.fruit ? ci->price / 20 : ci->price / 4;
            if (v > 0)
                row("d", nd, "sell", Num(v) + bells);
        }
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
    const int dc = bag_sel >= 0 ? StackCount(cat, s.pockets[bag_sel]) : 0;
    o_bag.I("bag.d.count", dc);
    o_bag.T("bag.d.num",
            dc >= 2 ? std::string{Key} + "num/outline/" + std::to_string(dc) + "?h=33" : "");
    o_bag.I("bag.de", de ? 1 : 0);
    if (s.wallet >= 0)
        row("s", ns, "wallet", Num(s.wallet));
    if (s.bank >= 0)
        row("s", ns, "bank", Num(s.bank));
    int stored = 0;
    for (const auto& c : s.chest)
        stored += c.Empty() ? 0 : 1;
    if (!s.chest.empty())
        row("s", ns, "storage", Num(stored));
    if (s.clock_ok) {
        const int64_t v = s.wday == 0 ? s.kabu_sun
                          : s.wday >= 1 && s.wday <= 6
                              ? s.kabu[2 + (s.wday - 1) * 2 + (s.h >= 12 ? 1 : 0)]
                              : 0;
        if (v > 0)
            row("s", ns, "turnip", Num(v) + bells);
    }
    o_bag.I("bag.s.n", ns);
    std::unordered_map<uint16_t, int> have_p, have_s;
    for (int i = 0; i < s.pocket_slots && i < 40; ++i)
        if (!s.pockets[i].Empty())
            have_p[s.pockets[i].id] += StackCount(cat, s.pockets[i]);
    for (const auto& it : s.chest)
        if (!it.Empty())
            have_s[it.id] += StackCount(cat, it);
    const bool storage = StorageServes(s);
    int n = 0;
    for (const auto& r : cat.Recipes())
        if (r.uid < 2048 && (s.recipe_collect[r.uid >> 3] >> (r.uid & 7)) & 1 &&
            CanCraft(r, have_p, have_s, storage))
            ++n;
    o_bag.I("bag.craft.n", n);
    o_bag.T("bag.craft.txt", Msg("String/STR_Common", "999", "DIY") + " " + std::to_string(n));
}

// WHY: the game's "can craft": the pockets (+ storage when the app's storage flag is set) reach every material amount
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

constexpr int CritCellW = 142, CritCellH = 84;

void Publisher::PublishCritSlide(const EdenDsmodHostApi& host) {
    constexpr uint64_t SlideMs = motion::CritSlideMs;
    int64_t x = 0;
    if (crit_slide_ms) {
        const uint64_t gone = live::NowMs() - crit_slide_ms;
        if (gone < SlideMs) {
            const double left = 1.0 - static_cast<double>(gone) / SlideMs;
            x = std::lround(crit_slide_from * left * left * left);
        } else if (gone < SlideMs + motion::SettleCurveMs) {
            x = motion::Settle(crit_slide_from > 0 ? -1 : 1, static_cast<double>(gone - SlideMs));
        } else {
            crit_slide_ms = 0;
        }
    }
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
    o_slide.Clear();
    o_slide.I("crit.slide", x);
    o_slide.I("crit.hand.x", x + std::lround(crit_hand_dx * left));
    o_slide.I("crit.hand.y", std::lround(crit_hand_dy * left));
    o_slide.I("crit.pop", std::lround(pop * 1000));
    o_slide.I("crit.pop.tile", std::lround(tile * 1000));
    Emit(host, o_slide);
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
    const int k = std::clamp(crit_kind, 0, 2);
    uint64_t key = Mix(0xc417, static_cast<uint64_t>(lang + 1));
    key = Mix(key, static_cast<uint64_t>(k * 16 + crit_filter));
    for (const auto& v : s.caught)
        key = MixBytes(key, v.data(), v.size() * 2);
    key = Mix(key, xs.collect_ok);
    key = MixBytes(key, xs.collect_bits.data(), xs.collect_bits.size());
    key = Mix(MixBytes(key, s.donated.data(), s.donated.size() * 2), static_cast<uint64_t>(MuseumDesk()));
    key = Mix(key, static_cast<uint64_t>(crit_sel + 1));
    key = Mix(key, static_cast<uint64_t>(crit_card.at + 2));
    key = Mix(key, static_cast<uint64_t>(crit_list));
    key = Mix(key, (uint64_t(s.mo) << 8) | uint64_t(s.hemi + 1));
    key = Mix(key, s.order_ok);
    key = Mix(key, s.case_table != nullptr);
    key = Mix(key, static_cast<uint64_t>(s.h));
    key = Mix(key, s.clock_ok);
    key = Mix(key, crit_caught::Key(crit_caught_ms, live::NowMs()));
    key = Mix(key, crit_band_off && live::NowMs() - crit_band_off >= motion::PageTailMs);
    if (o_crit.key == key)
        return;
    o_crit.Clear();
    o_crit.key = key;
    if (!cat || !s.personal_ok) {
        static const std::pair<const char*, int> Full[] = {{"crit.v5.hf0", 399}, {"crit.v5.hf1", 402},
                                                           {"crit.v5.hf2", 412}, {"crit.v5.lf0", 261},
                                                           {"crit.v5.lf1", 260}, {"crit.v5.lf2", 266}};
        for (const auto& [n, v] : Full)
            o_crit.I(n, v);
        return;
    }
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const auto& all = cat->Critters(k);
    // WHY: caught = the game's Critterpedia rule, the item's ItemCollectBit; the per-kind catch lists only while the bits are not read
    std::unordered_set<uint16_t> caught;
    if (xs.collect_ok) {
        for (const auto& c : all)
            if (xs.Collected(c.item))
                caught.insert(c.item);
    } else {
        caught.insert(s.caught[k].begin(), s.caught[k].end());
    }
    std::unordered_set<uint16_t> donated(s.donated.begin(), s.donated.end());
    // WHY: the Critterpedia's own list and order is the PictureBook BYML; when the book code is not the pinned one, rows with a book illustration in table order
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
                from_game = false;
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
    // WHY: AppearArea 0 = north / 1 = south (LEAD)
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
    // WHY: the game's Critterpedia lays its list out column-major, 5 rows high, scrolling sideways; display cell d = book entry 40 (d / 40) + 5 (d % 8) + (d % 40) / 8 matches one screen of it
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
    // WHY: patch_r1223fu31.critter_tabs: the tabs' own room for words; one name that does not fit gives all three the wide tabs
    constexpr std::array<int, 3> TabWrap{114, 76, 209};
    bool wide_tabs = false;
    for (int t = 0; t < 3; ++t) {
        std::snprintf(lab, sizeof lab, "%04d", 1001 + t);
        wide_tabs = wide_tabs || DrawnW(widths, Msg("String/STR_CategoryName", lab), 26) > NameFits(TabWrap[static_cast<size_t>(t)]);
    }
    o_crit.I("crit.tabw", wide_tabs ? 1 : 0);
    for (size_t j = 0; j < crit_rows.size(); ++j) {
        const auto& c = all[crit_rows[j]];
        const std::string p = "crit." + std::to_string(j) + ".";
        const int state = donated.contains(c.item) && caught.contains(c.item) ? 2
                          : caught.contains(c.item)                           ? 1
                                                                              : 0;
        o_crit.I(p + "state", state);
        o_crit.T(p + "icon", std::string{Key} + "ui/crit/pic/" + std::to_string(k) + "/" +
                                 std::to_string(c.uid) +
                                 (state == 2   ? "?w=116&h=76"
                                  : state == 1 ? "?w=128&h=76"
                                               : "?w=128&h=76&shade=1"));
    }
    if (crit_sel < 0 || crit_sel >= static_cast<int>(crit_rows.size()))
        crit_sel = crit_rows.empty() ? -1 : 0;
    o_crit.I("crit.sel", crit_sel);
    if (crit_sel != crit_par_sel || crit_list != crit_par_list) {
        crit_par ^= 1;
        const bool travels = crit_list == crit_par_list && crit_sel >= 0 && crit_par_sel >= 0;
        if (!cpedia_up) {
            crit_hand_dx = travels ? (crit_par_sel % 8 - crit_sel % 8) * CritCellW : 0;
            crit_hand_dy = travels ? (crit_par_sel / 8 - crit_sel / 8) * CritCellH : 0;
            crit_pop_ms = crit_quiet || crit_sel < 0 ? 0 : live::NowMs();
        }
        crit_par_sel = crit_sel;
        crit_par_list = crit_list;
    }
    o_crit.I("crit.sel.par", crit_par);
    const bool moves = !crit_quiet && crit_was_n && !crit_rows.empty();
    if (k != crit_was_kind) {
        crit_slide_from = k > crit_was_kind ? motion::CritSlidePx : -motion::CritSlidePx;
        crit_slide_ms = moves ? live::NowMs() : 0;
    } else if (crit_filter != crit_was_filter && moves) {
        crit_flt_par ^= 1;
    }
    crit_was_kind = k;
    crit_was_filter = crit_filter;
    crit_was_n = crit_rows.size();
    crit_quiet = false;
    o_crit.I("crit.flt.par", crit_flt_par);
    // WHY: slot -> hours = the detail layout's bar panes (romfs Layout/LBookDetail W_InsectBar_* / W_FishBar_* and TimeOnOff groups, code 0x2e3bed0)
    {
        uint32_t hours = 0;
        if (crit_sel >= 0 && s.clock_ok && s.hemi >= 0)
            for (int i = 0; i < 12 && !hours; ++i)
                hours = ActiveHours(*cat, k, all[crit_rows[crit_sel]].item, (s.mo - 1 + i) % 12 + 1, s.hemi);
        for (int h = 0; h < 24; ++h)
            o_crit.I("crit.sel.hr." + std::to_string(h), (hours >> h) & 1);
        // WHY: ArtKey reads numbers only up to 1 << 20, so the hour mask goes as hex text
        char mask[8];
        std::snprintf(mask, sizeof mask, "%06x", static_cast<unsigned>(hours & 0xffffff));
        o_crit.T("crit.sel.bar", std::string{Key} + "ui/crit/hours?m=" + mask + "&w=1056&h=28&wrap=1");
        o_crit.I("crit.now.h", s.clock_ok ? s.h : -1);
        o_crit.I("crit.now.mo", s.clock_ok ? s.mo : 0);
        // WHY: the game's short month names are MenuBookDetail 0201..0212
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
    CritterInfo info;
    std::string name, pic, price;
    if (crit_sel >= 0) {
        const auto& c = all[crit_rows[crit_sel]];
        info = FindCritterInfo(*cat, k, c.item);
        // WHY: the name window part's rule (Parts/PARTS_NameWindow 001 "{50:3}{item}") (LEAD)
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

void Publisher::BuildDiy(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    uint64_t key = Mix(0xd1, static_cast<uint64_t>(lang + 1));
    key = MixBytes(key, s.recipe_collect.data(), 0x100);
    key = MixBytes(key, s.recipe_made.data(), 0x100);
    key = MixBytes(key, s.recipe_new.data(), 0x100);
    key = MixBytes(key, s.recipe_fav.data(), 0x100);
    key = MixItems(key, s.pockets);
    key = Mix(key, static_cast<uint64_t>(s.chest_hash));
    key = Mix(key, (uint64_t(diy_cat + 1) << 32) | (uint64_t(diy_filter + 1) << 16) | uint64_t(bench_filter + 1));
    key = Mix(key, (uint64_t(diy_pick.now.id + 1) << 32) | (uint64_t(diy_pick.tap + 1) << 16) | uint64_t(diy_pick.now.place + 1));
    for (const char* f :
         {"MainmenuRecipe_v2", "OpenDIYRecipeEtcCategory", "OpenDIYRecipeSeasonCategory",
          "HotelUnlockDIYTrade"})
        key = Mix(key, static_cast<uint64_t>(PlayerFlag(s, f) + 2));
    key = Mix(key, StorageServes(s) ? 1 : 0);
    key = Mix(key, (uint64_t(s.y) << 24) | (uint64_t(s.mo) << 16) | (uint64_t(s.d) << 8) |
                       uint64_t(s.hemi + 1));
    key = Mix(key, s.case_table != nullptr);
    const bool game_list = craft_pg.up || diy_app;
    const int filter = diy_pick.bench ? bench_filter : diy_filter;
    key = Mix(Mix(key, game_list), diy_pick.bench);
    const uint64_t base = key;
    key = Mix(base, diy_pop.Key(live::NowMs()));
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
    // WHY: the game's craftable byte (+0x25) is set by 0x251fb40 -> 0x2529c40: each material's count in the two pocket holders (+ storage when the app's flag is set) must reach the amount; storage flag 0x32ffc10 (DIY app ctor 0x2e9aa64) = player flag HasLookMyHouseExplain != 0 plus unread scene conditions (LEAD); special-counter kinds (0x19f3520 -> 0x257f5b0) are counted as stacks (LEAD)
    const bool storage = StorageServes(s);
    const auto can = [&](const Catalog::Recipe& r, bool with_storage) {
        return CanCraft(r, have_p, have_s, with_storage && storage);
    };
    // WHY: the v2 app (DIY Recipes+, player flag MainmenuRecipe_v2) swaps Craftable for Craftable + storage and adds the cooking categories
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
        case DiyRule::Craftable: // WHY: both entry table types read the craftable byte at +0x25
            return can(r, true);
        case DiyRule::CraftableBoth:
            return can(r, true);
        case DiyRule::Favorites:
            return bit(s.recipe_fav, r.uid);
        case DiyRule::Requests:    // WHY: 0x2e9fccc + ImmQuest checks are not decoded (LEAD)
        case DiyRule::DiyRequests: // WHY: the hotel trade requests are not decoded (LEAD)
            return false;
        }
        return false;
    };
    const auto count = [&](const DiyCatDef& c) {
        return std::count_if(known.begin(), known.end(),
                             [&](int i) { return in_cat(c, recipes[i]); });
    };
    const int cat_was = diy_cat >= 0 && diy_cat < static_cast<int>(diy_cats.size()) ? diy_cats[diy_cat] : -1;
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
        case DiyRule::Other: // WHY: the game sets the flag itself once the category has a recipe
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
            on = false; // WHY: not decoded (LEAD)
            break;
        }
        if (on)
            diy_cats.push_back(static_cast<int>(c));
    }
    if (cat_was >= 0)
        diy_cat = static_cast<int>(std::ranges::find(diy_cats, cat_was) - diy_cats.begin());
    if (diy_cat < 0 || diy_cat >= static_cast<int>(diy_cats.size()))
        diy_cat = 0;
    const DiyCatDef& cdef = DiyCats[diy_cats[diy_cat]];
    if (const int tap = std::exchange(diy_pick.tap, -1); tap >= 0) {
        diy_pick.now = {tap < static_cast<int>(diy_rows.size()) ? int64_t{recipes[diy_rows[tap]].uid} : -1, tap};
    }
    diy_rows.clear();
    for (const int i : known) {
        const auto& r = recipes[i];
        if (!in_cat(cdef, r))
            continue;
        if (filter == 1 && !can(r, true))
            continue;
        if (filter == 2 && !bit(s.recipe_fav, r.uid))
            continue;
        if (filter == 3 && bit(s.recipe_made, r.uid))
            continue;
        diy_rows.push_back(i);
    }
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
    // WHY: the app's own empty-list messages: MenuRecipe 0901 favourites, 0902 craftable, 0905 seasonal, 0904 any other category
    const bool chip = cat_known > 0 && cdef.rule != DiyRule::Seasonal;
    const char* empty = cdef.rule == DiyRule::Favorites || (chip && filter == 2) ? "0901"
                        : cdef.rule == DiyRule::Craftable || cdef.rule == DiyRule::CraftableBoth ||
                                (chip && filter == 1)
                            ? "0902"
                        : cdef.rule == DiyRule::Seasonal ? "0905"
                                                         : "0904";
    const bool no_fav = diy_rows.empty() && std::string_view{empty} == "0901";
    // WHY: the German message 0901 says "no recipes", not "no favourites"
    o_diy.T("diy.empty.txt", !diy_rows.empty() ? ""
                             : no_fav && lang == static_cast<int>(Lang::EUde) ? "Du hast noch keine Favoriten"
                                                                             : Msg("LayoutMsg/MenuRecipe", empty));
    // WHY: the DIY app's tutorial (Dialog/DIALOG_Msg 5031) and its key guide's word (LayoutMsg/KeyGuide 3001)
    o_diy.T("diy.empty.how",
            !no_fav ? std::string{}
            : lang == static_cast<int>(Lang::EUde)
                ? "Öffne auf deinem NookPhone die Bastelanleitungen, wähle eine Anleitung und drücke die Taste, bei der „" +
                      Msg("LayoutMsg/KeyGuide", "3001", "Favorit") + "“ steht."
                : "Open DIY Recipes on your NookPhone, choose a recipe and press the button marked \"" +
                      Msg("LayoutMsg/KeyGuide", "3001", "Favorite") + "\".");
    o_diy.I("diy.empty.dy", no_fav ? -58 : 0);
    o_diy.T("diy.empty.icon", diy_rows.empty() ? std::string{Key} + "icon/menu/BookRecipe?s=132" : "");
    const std::string cname = Msg("String/STR_CategoryName", cdef.label);
    o_diy.T("diy.cat.sel.name", cname);
    o_diy.I("diy.cat.sel.w", widths.Measure(cname));
    o_diy.I("diy.filter", filter);
    std::vector<int64_t> uids;
    for (const int i : diy_rows)
        uids.push_back(recipes[i].uid);
    diy_sel = pick::Row(uids, diy_pick.now.id, diy_pick.now.place);
    if (diy_sel >= 0)
        diy_pick.now = {uids[diy_sel], diy_sel};
    o_diy.I("diy.sel", diy_sel);
    for (size_t j = 0; j < diy_rows.size(); ++j) {
        const auto& r = recipes[diy_rows[j]];
        std::string card = std::string{Key} + "ui/diy/card/" + std::to_string(r.uid) + "?w=144";
        if (bit(s.recipe_fav, r.uid))
            card += "&fav=1";
        if (bit(s.recipe_made, r.uid))
            card += "&made=1";
        // WHY: the hammer badge is LRecipeBtn N_CanMake_00 = IconCatCanMake_64
        if (can(r, true))
            card += "&can=1";
        // WHY: pockets before storage is a guess (LEAD)
        if (have_p.contains(r.item))
            card += "&pocket=1";
        else if (have_s.contains(r.item))
            card += "&stor=1";
        if (bit(s.recipe_new, r.uid))
            card += "&new=1&l=" + std::to_string(lang);
        if (static_cast<int>(j) == diy_sel)
            card += "&sel=1";
        o_diy.T("diy." + std::to_string(j) + ".card", card);
    }
    diy_shown = diy_sel >= 0 ? diy_rows[diy_sel] : -1;
    const bool listed = !game_list && diy_shown >= 0;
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
        // WHY: a tap sends diy_fav with uid * 2 + the wanted state; the bag writer re-reads RecipeFavoriteBit and writes one byte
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
            // WHY: MenuRecipe 0201, not the app's 1201: capitalised like the panel's title
            o_diy.T(p + "name", ItemTitle(s, m));
            o_diy.I(p + "have", have_p.contains(m) ? have_p[m] : 0);
            o_diy.I(p + "need", need);
            o_diy.I(p + "stor", storage && have_s.contains(m) ? have_s[m] : 0);
        }
        // WHY: MenuRecipe 1702 / 1704 + 1703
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
    const bool de = lang == static_cast<int>(Lang::EUde);
    const auto num = [](int64_t v) { return std::to_string(v); };
    for (int f = 0; f < 3; ++f) {
        const int64_t n = std::count_if(known.begin(), known.end(), [&](int i) {
            const auto& r = recipes[i];
            return in_cat(cdef, r) && (f != 1 || can(r, true)) && (f != 2 || bit(s.recipe_fav, r.uid));
        });
        static const char* const lab[] = {"3101", "0902", "0903"};
        static const char* const fb[] = {"All", "Craftable", "Favorites"};
        const std::string name = f == 1 ? std::string{de ? "Jetzt machbar" : "Can make now"}
                                        : Msg("String/STR_CategoryName", lab[f], fb[f]);
        o_diy.T("diy.v5.c" + num(f), name + " " + num(n));
    }
    o_diy.T("diy.v5.sec", filter == 1 ? std::string{de ? "Jetzt machbar" : "Can make now"}
                                          : Msg("String/STR_CategoryName", filter == 2 ? "0903" : "3101",
                                                filter == 2 ? "Favorites" : "All"));
    const std::string dsub = de ? Num(cat_known) + " von " + Num(cat_total) + " Rezepten bekannt"
                                : Num(cat_known) + " of " + Num(cat_total) + " recipes known";
    o_diy.T("diy.v5.sub", dsub);
    o_diy.I("diy.v5.sub.w", widths.Measure(dsub));
    o_diy.I("diy.v5.mats.w", widths.Measure(de ? "Material" : "Materials"));
    int64_t mats = 0;
    int facts = 3;
    std::array<int, diy::Most> name_high{};
    if (diy_shown >= 0) {
        const auto& r = recipes[diy_shown];
        std::string card = std::string{Key} + "ui/diy/card/" + std::to_string(r.uid) + "?w=250";
        if (bit(s.recipe_fav, r.uid))
            card += "&fav=1";
        if (can(r, true))
            card += "&can=1";
        if (have_p.contains(r.item))
            card += "&pocket=1";
        else if (have_s.contains(r.item))
            card += "&stor=1";
        if (bit(s.recipe_new, r.uid))
            card += "&new=1&l=" + std::to_string(lang);
        o_diy.T("diy.v5.big", card);
        const int c = cat_of(r);
        std::string cn;
        for (const auto& d : DiyCats)
            if ((d.rule == DiyRule::Ui || d.rule == DiyRule::Cooking || d.rule == DiyRule::Other) &&
                d.icon == c) {
                cn = Msg("String/STR_CategoryName", d.label);
                break;
            }
        o_diy.T("diy.v5.cat", cn);
        int64_t most = r.materials.empty() ? 0 : INT64_MAX;
        for (const auto& [m, need] : r.materials) {
            const int64_t have = (have_p.contains(m) ? have_p[m] : 0) +
                                 (storage && have_s.contains(m) ? have_s[m] : 0);
            most = std::min<int64_t>(most, need > 0 ? have / need : 0);
        }
        const std::string make = most > 0 ? (de ? "Du kannst " + num(most) + " machen"
                                              : "You can make " + num(most) + " now")
                                        : (de ? "Noch nicht genug Material" : "Not enough yet");
        o_diy.T("diy.v5.make", make);
        o_diy.T("diy.v5.from", storage ? (de ? "Mit dem, was du trägst und lagerst" : "With what you carry and store")
                                       : (de ? "Mit dem, was du trägst" : "With what you carry"));
        {
            const auto more = [&](const std::string& t, int px) {
                return std::clamp(help::Fit(t, [&](const std::string& v) { return DrawnW(widths, v, px); }, NameFits(314)).lines, 1, 2) - 1;
            };
            const int name = more(ItemTitle(s, r.item), 34) * 42;
            o_diy.I("diy.v5.l.ndy", name);
            o_diy.I("diy.v5.l.fdy", name + more(make, 26) * 32);
        }
        mats = static_cast<int64_t>(std::min<size_t>(r.materials.size(), 6));
        const diy::Form& form = diy::FormOf(static_cast<int>(mats));
        for (int j = 0; j < mats; ++j) {
            const auto [m, need] = r.materials[j];
            const std::string p = "diy.v5.m" + num(j) + ".";
            o_diy.I(p + "on", mats > 4 ? 2 : 1);
            o_diy.T(p + "icon", std::string{Key} + "icon/item/" + num(m) + (listed && mats <= 3 ? "?s=" + num(form.icon) + "&trim=1" : "?s=112"));
            o_diy.T(p + "line", ItemTitle(s, m) +
                                    (de ? " · braucht " : " · needs ") + num(need));
            const int64_t hp = have_p.contains(m) ? have_p[m] : 0;
            const int64_t hs = have_s.contains(m) ? have_s[m] : 0;
            const int64_t got = hp + (storage ? hs : 0);
            o_diy.I(p + "k", listed ? 0 : mats * 2 + (got < need ? 1 : 0));
            o_diy.I(p + "low", got < need ? 1 : 0);
            o_diy.I(p + "ok", got < need ? 0 : 1);
            o_diy.T(p + "num", num(got) + "/" + num(need));
            const pub::SizedName name = pub::FitSizes(widths, ItemTitle(s, m), pub::NameSizes(form), form.room);
            const bool small = name.px < form.name.px;
            name_high[static_cast<size_t>(j)] = name.lines * (small ? form.small : form.name).line;
            o_diy.T(p + "name", ItemTitle(s, m));
            o_diy.T(p + "big", listed && !small ? name.text : "");
            o_diy.T(p + "small", listed && small ? name.text : "");
            o_diy.T(p + "need", (de ? "braucht " : "needs ") + num(need));
            o_diy.T(p + "short", got < need ? (de ? "noch " + num(need - got) + " nötig" : num(need - got) + " more needed") : "");
            const diy::Form bench{.have_px = 20, .have_room = diy::BenchRoomAt(static_cast<int>(mats), j)};
            o_diy.T(p + "have", pub::HaveWords(widths, listed ? form : bench, de, num(hp), storage && hs > 0 ? num(hs) : "", num(got)));
        }
        {
            std::vector<std::pair<std::string, std::string>> f;
            const auto mark = [&](const char* k) { return std::string{Key} + "ui/diy/mark?k=" + k + "&s=44"; };
            const int64_t op = have_p.contains(r.item) ? have_p[r.item] : 0;
            const int64_t os = have_s.contains(r.item) ? have_s[r.item] : 0;
            f.emplace_back(mark(op > 0 || os == 0 ? "pocket" : "stor"),
                           op + os == 0 ? (de ? "Du hast noch keins" : "You own none yet")
                           : os == 0    ? (de ? "Du hast " : "You own ") + num(op)
                           : op == 0    ? num(os) + (de ? " im Lager" : " in storage")
                                        : (de ? "Du hast " : "You own ") + num(op) + " + " + num(os) +
                                           (de ? " im Lager" : " stored"));
            const bool made = bit(s.recipe_made, r.uid);
            f.emplace_back(mark(made ? "made" : "none"), made ? (de ? "Schon gemacht" : "Made before")
                                                              : (de ? "Noch nie gemacht" : "Not made yet"));
            const auto* it = cat->FindItem(r.item);
            if (it && it->remake >= 0)
                f.emplace_back(mark("custom"), de ? "Anpassbar" : "Can customize");
            const bool placed = it && std::any_of(std::begin(PlacedUi), std::end(PlacedUi), [&](std::string_view ui) { return it->ui == Crc32(ui); });
            if (placed && it->width2 > 0 && it->height2 > 0) {
                const auto units = [](int v) { return std::to_string(v / 2) + (v % 2 ? ".5" : ""); };
                f.emplace_back(std::string{Key} + "ui/diy/sizegrid?s=44&x=" + num(it->width2) + "&z=" +
                                   num(it->height2) + "&tile=1",
                               (de ? "Größe " : "Size ") + units(it->width2) + " × " + units(it->height2));
            }
            if (bit(s.recipe_fav, r.uid) && !listed)
                f.emplace_back(mark("fav"), de ? "Favorit" : "Favorite");
            if (listed) {
                const auto fits = [&](const std::string& t) { return DrawnW(widths, t, 26) <= diy::FactRoom; };
                f[0].second = op + os == 0 ? (de ? "Du hast keins" : "You have none")
                              : os == 0    ? (de ? "Du hast " : "You have ") + num(op)
                              : op == 0    ? num(os) + (de ? " im Lager" : " in storage")
                                           : num(op) + " + " + num(os) + (de ? " im Lager" : " stored");
                if (!fits(f[0].second))
                    f[0].second = (de ? "Du hast " : "You have ") + num(op + os);
                f[1].second = made ? (de ? "Gemacht" : "Made before") : (de ? "Nie gemacht" : "Not made yet");
                if (it && it->remake >= 0)
                    f[2].second = de ? "Anpassbar" : "Customizable";
            }
            for (int k = 0; k < 6; ++k) {
                const std::string q = "diy.v5.f" + num(k) + ".";
                const bool on = k < static_cast<int>(f.size());
                o_diy.I(q + "on", on && !listed);
                o_diy.T(q + "icon", on ? f[k].first : "");
                o_diy.T(q + "txt", on ? f[k].second : "");
            }
            facts = std::min(5, static_cast<int>(f.size()));
            o_diy.I("diy.v5.l.f", listed ? facts : 0);
        }
    } else {
        for (const char* k : {"diy.v5.big", "diy.v5.cat", "diy.v5.make", "diy.v5.from"})
            o_diy.T(k, "");
        for (int k = 0; k < 6; ++k) {
            o_diy.I("diy.v5.f" + num(k) + ".on", 0);
            o_diy.T("diy.v5.f" + num(k) + ".icon", "");
            o_diy.T("diy.v5.f" + num(k) + ".txt", "");
        }
        o_diy.I("diy.v5.l.f", 0);
    }
    for (int j = static_cast<int>(mats); j < 6; ++j) {
        const std::string p = "diy.v5.m" + num(j) + ".";
        o_diy.I(p + "on", 0);
        o_diy.T(p + "icon", "");
        o_diy.T(p + "line", "");
        o_diy.I(p + "k", 0);
        o_diy.I(p + "low", 0);
        o_diy.I(p + "ok", 0);
        o_diy.T(p + "num", "");
        for (const char* k : {"name", "big", "small"})
            o_diy.T(p + k, "");
        o_diy.T(p + "need", "");
        o_diy.T(p + "short", "");
        o_diy.T(p + "have", "");
    }
    o_diy.I("diy.v5.mn", mats);
    o_diy.I("diy.v5.any", diy_shown >= 0);
    o_diy.I("diy.v5.on", diy_shown >= 0 && !listed);
    o_diy.I("diy.v5.l.on", listed);
    o_diy.I("diy.v5.l.n", listed ? static_cast<int64_t>(diy_rows.size()) : 0);
    const diy::Panel panel = diy::Place(facts, static_cast<int>(mats), name_high);
    o_diy.I("diy.v5.l.solo", listed ? panel.solo : 0);
    o_diy.I("diy.v5.l.tile", listed ? panel.tiles : 0);
    o_diy.I("diy.v5.l.tall", listed ? panel.tall : 0);
    o_diy.I("diy.v5.l.row", listed ? panel.rows : 0);
    const bool tight = panel.rows > 0 && panel.icon < diy::FormOf(panel.rows).icon;
    o_diy.I("diy.v5.l.icon", listed && !tight ? panel.rows : 0);
    o_diy.I("diy.v5.l.tight", listed && tight ? panel.rows : 0);
    o_diy.I("diy.v5.l.four", listed && panel.rows == 4 ? 4 : 0);
    o_diy.I("diy.v5.l.six", listed && panel.rows > 4 ? panel.rows : 0);
    o_diy.I("diy.v5.l.my", panel.down);
    o_diy.T("diy.v5.l.plates", !listed || mats == 0 ? std::string{}
                                                    : std::string{Key} + "ui/paper/plates?w=" + num(diy::Width) + "&h=" + num(panel.high) + "&n=" + num(mats) + "&cols=" +
                                                          num(panel.cols) + "&g=" + num(diy::Gap) + "&c=f6efd8&r=14&ch=" + num(diy::Canvas));
    for (int j = 0; j < diy::Most; ++j) {
        const diy::Cell c = panel.cell[static_cast<size_t>(j)];
        const std::string p = "diy.v5.m" + num(j) + ".";
        o_diy.I(p + "x", c.x);
        o_diy.I(p + "y", c.y);
        o_diy.I(p + "ny", c.name);
        o_diy.I(p + "by", c.below);
    }
    if (diy_shown != diy_popped) {
        diy_pop.Start(diy_shown >= 0, live::NowMs());
        diy_popped = diy_shown;
        o_diy.key = Mix(base, diy_pop.Key(live::NowMs()));
    }
    o_diy.I("diy.v5.ms", diy_pop.Ms(live::NowMs()));
    o_diy.I("diy.v5.dense", mats > 4);
    o_diy.I("diy.v5.keyon", diy_shown >= 0 && !listed && mats <= 2);
}


void Publisher::PocketsV5(const live::LiveSnapshot& s, Catalog& cat) {
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const bool de = l == Lang::EUde;
    int used = 0;
    for (int i = 0; i < s.pocket_slots && i < 40; ++i)
        used += s.pockets[i].Empty() || StackCount(cat, s.pockets[i]) <= 0 ? 0 : 1;
    const std::string head = std::to_string(used) + (de ? " von " : " of ") + std::to_string(s.pocket_slots) +
                             (used >= s.pocket_slots && s.pocket_slots > 0 ? (de ? ", voll" : ", full") : "");
    o_bag.T("pk.v.head", head);
    o_bag.I("pk.v.head.qx", widths.Measure(head) * 4 / 10 + 28);
    const bool on = bag_sel >= 0 && bag_sel < 40;
    o_bag.I("pk.v.on", on ? 1 : 0);
    // WHY: A103: the game's own rows, ten slots each (20, 30 or 40); a short grid closes up and the page ends early
    // (critic 12-16 round 3: the card sized to what it holds, nothing stretched)
    // WHY: critic 12-20: empty pockets showed 40 empty slots; the grid card closes to one row that says so
    const int rows = used == 0 ? 1 : std::clamp((s.pocket_slots + 9) / 10, 1, 4), grow = (4 - rows) * 96;
    o_bag.I("pk.rows", rows);
    o_bag.I("pk.none", used == 0 && s.pocket_slots > 0 ? 1 : 0);
    o_bag.I("pk.none.ix", -(56 + 12 + DrawnW(widths, de ? "Deine Taschen sind leer" : "Your pockets are empty", 34)) / 2);
    // WHY: critic round 4: with nothing in the pockets the item card leaves and the grid takes its place
    const int top = on ? 0 : -318;
    o_bag.I("pk.g.top", top);
    o_bag.I("pk.g.dy", -grow + top);
    const bool chest = !s.chest.empty();
    if (on) {
        const live::Item& it = s.pockets[bag_sel];
        o_bag.T("pk.v.pic", std::string{Key} + "icon/item/" + std::to_string(it.id) + "?s=190&trim=1");
        o_bag.T("pk.v.name", ItemTitle(s, it.id, it.free, false));
        int kind = -1;
        for (int k = 0; k < 3 && kind < 0; ++k)
            for (const auto& c : cat.Critters(k))
                if (c.item == it.id) {
                    kind = k;
                    break;
                }
        static constexpr const char* KindEn[3] = {"Bug", "Fish", "Sea creature"};
        static constexpr const char* KindDe[3] = {"Insekt", "Fisch", "Meerestier"};
        // WHY: A59 (owner 12-06): a piece of clothing under the cursor shows its style; the kind words are the game's wardrobe tabs (ItemKind labels)
        std::string kicker = kind >= 0 ? (de ? KindDe[kind] : KindEn[kind]) : "";
        std::string kicon;
        Catalog::Outfit outfit;
        if (kind < 0 && cat.OutfitOf(l, it.id, outfit)) {
            static constexpr const char* Style[] = {"", "Simple", "Gorgeous", "Cool", "Cute", "Active", "Elegant"};
            const auto* ci0 = cat.FindItem(it.id);
            std::string kw;
            if (const Bcsv* ik = cat.Table("ItemKind"); ik && ci0)
                for (size_t r = 0; r < ik->Rows(); ++r) {
                    const std::string lb = ik->Str(r, Bcsv::Key("Label", "string32"));
                    if (Crc32(lb) == ci0->kind) {
                        kw = lb.starts_with("Kind_") ? lb.substr(5) : lb;
                        break;
                    }
                }
            static const std::pair<const char*, const char*> Kinds[] = {
                {"Tops", "Tops"},   {"OnePiece", "Onepiece"}, {"Bottoms", "Bottoms"}, {"Cap", "Cap"},
                {"Helmet", "Cap"},  {"Shoes", "Shoes"},       {"Socks", "Socks"},     {"Bag", "Bag"}};
            for (const auto& [k, ic] : Kinds)
                if (kw == k)
                    kicon = std::string{Key} + "icon/menu/" + ic + "?s=34";
            if (kw == "OnePiece")
                kw = de ? "Kleid" : "Dress";
            else if (kw == "Cap" || kw == "Helmet")
                kw = de ? "Kopfbedeckung" : "Headwear";
            const int s1 = ci0 ? ci0->style1 : 0, s2 = ci0 && ci0->style2 != ci0->style1 ? ci0->style2 : 0;
            std::string st = s1 > 0 && s1 < 7 ? Style[s1] : "";
            if (s2 > 0 && s2 < 7)
                st += (st.empty() ? "" : " / ") + std::string{Style[s2]};
            kicker = kw.empty() ? st : st.empty() ? kw : kw + " \xC2\xB7 " + st + (de ? "" : " style");
        }
        o_bag.T("pk.v.kind", kicker);
        o_bag.T("pk.v.kicon", kicon);
        o_bag.I("pk.v.kicon.on", kicon.empty() ? 0 : 1);
        o_bag.I("pk.v.kind.x", kind >= 0 || !kicon.empty() ? 0 : -44);
        o_bag.I("pk.v.kindn", kind + 1);
        std::string band;
        if (kind == 0) {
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
        // WHY: with no band the column closes up: the kicker and name come down, the facts go up (no empty band, DESIGN.md 12-15)
        const int gap = band.empty() ? 32 : 0;
        o_bag.I("pk.v.kind.dy", gap);
        o_bag.I("pk.v.name.dy", (kicker.empty() ? -22 : 0) + gap);
        o_bag.I("pk.v.fy", -gap);
        o_bag.I("pk.v.bandk", band.empty() ? 0 : kind == 0 ? 3 : kind > 0 ? 1 : 2);
        o_bag.I("pk.v.band.qa", kind == 0 ? 1 : 0);
        o_bag.I("pk.v.band.qx", widths.Measure(band) * 4 / 10 + 28);
        const auto* ci = cat.FindItem(it.id);
        const int64_t sell = ci && ci->price > 0 ? (it.id == s.fruit ? ci->price / 20 : ci->price / 4) : 0;
        int held = 0, stor = 0;
        const uint32_t key = KeyOf(it);
        for (int i = 0; i < s.pocket_slots && i < 40; ++i)
            if (!s.pockets[i].Empty() && KeyOf(s.pockets[i]) == key)
                held += StackCount(cat, s.pockets[i]);
        stor = StoredCount(s, key);
        FactTags(o_bag, widths, "pk.v.", std::array<const char*, 3>{"sell", "held", "stor"},
                 std::array<std::string, 3>{de ? "Verkaufspreis" : "Sells for", de ? "Dabei" : "With you", de ? "Im Lager" : "In storage"},
                 std::array<std::string, 3>{sell > 0 ? Num(sell) : "", Num(held), chest ? Num(stor) : ""});
    }
    // WHY: Nook's pays ItemParam price / 4, the island's own fruit / 20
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
        if (v > 0 && (low < 0 || v * n < low)) {
            low = v * n;
            low_id = it.id;
            low_n = n;
        }
    }
    o_bag.T("pk.b.l.free", total <= 0 ? (de ? "Verkaufswert" : "Sells for")
                           : full     ? (de ? "Voll · alles bringt" : "Full · all of it sells for")
                                      : (de ? "Alles verkauft bringt" : "All of it sells for"));
    o_bag.T("pk.b.free", s.pocket_slots <= 0 ? "" : Num(total) + (de ? " Sternis" : " Bells"));
    o_bag.I("pk.b.full", full ? 1 : 0);
    // WHY: critic 12-16: "Room 40 spaces free" repeats the header's "0 of 40": with nothing to drop the column goes
    o_bag.I("pk.b.sx", low > 0 ? 0 : -398);  // WHY: patch_r1220pages.py STOR_X - DROP_X: with nothing to drop the storage line moves to the card's left
    o_bag.I("pk.b.drop.on", low > 0 ? 1 : 0);
    o_bag.I("pk.b.drop.dx", low > 0 ? 0 : -82);
    o_bag.I("pk.b.drop.dy", (low > 0 ? 0 : 17) - grow + (on ? 0 : -318));
    o_bag.T("pk.v.tap", used > 0 ? (de ? "Tippe etwas in deinen Taschen an" : "Tap something in your pockets to look at it")
                                 : (de ? "Deine Taschen sind leer" : "Your pockets are empty"));
    o_bag.T("pk.v.tap2", "");  // WHY: critic 12-16: the hint repeated what the page shows
    o_bag.T("pk.b.drop", low > 0 ? ItemTitle(s, low_id, 0, low_n > 1) : "");
    o_bag.T("pk.b.room", "");
    // WHY: critic 12-20: with its label gone the plate no longer said why this stack is shown; its caption says it
    o_bag.T("pk.b.drop.v", low <= 0     ? ""
                           : low_n > 1  ? (de ? "Zuerst weg\n" : "Cheapest to drop\n") + Num(low) + (de ? " Sternis für alle " : " Bells for all ") + Num(low_n)
                                        : (de ? "Zuerst weg\n" : "Cheapest to drop\n") + Num(low) + (de ? " Sternis" : " Bells"));
    o_bag.T("pk.b.drop.pic", low > 0 ? std::string{Key} + "icon/item/" + std::to_string(low_id) + "?s=72&trim=1" : "");
    o_bag.T("pk.b.diy", de ? "Bauanleitungen" : "DIY recipes");
    int slots = 0;
    for (const auto& c : s.chest)
        slots += c.Empty() ? 0 : 1;
    // WHY: house::Cap takes the save's capacity only when the level allows it
    const int cap = chest ? house::Cap(s) : -1;
    const bool meter = chest && cap > 0;
    // WHY: the storage is read on every page, so an empty list is a failed read
    o_bag.T("pk.b.stor", !chest  ? "-"
                         : meter ? (de ? "Lager " : "Storage ") + Num(slots) + (de ? " von " : " of ") + Num(cap)
                                 : Num(slots) + (de ? (slots == 1 ? " Platz belegt" : " Plätze belegt")
                                                    : (slots == 1 ? " space used" : " spaces used")));
    o_bag.I("pk.b.stor.on", chest ? 1 : 0);
    o_bag.I("pk.b.stor.m", meter ? 1 : 0);
    o_bag.I("pk.b.stor.b", meter ? static_cast<int>(std::min<int64_t>(1000, int64_t{slots} * 1000 / cap)) : 0);
}

}
