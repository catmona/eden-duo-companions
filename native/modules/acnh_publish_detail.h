// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_field.h"
#include "acnh_live.h"
#include "core/mods/modules/dsmod_module_sdk.h"

namespace acnh::pub {

inline constexpr std::string_view Key = "module:acnh/";

/// The picture address of a villager's face, with a second one's beside it
inline std::string FacePic(const std::string& who, int px, const std::string& with = {}) {
    return std::string{Key} + "icon/npc/" + who + "?s=" + std::to_string(px) + (with.empty() ? "" : "&with=" + with);
}

inline uint64_t Mix(uint64_t h, uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    return h;
}

inline uint64_t MixBytes(uint64_t h, const void* p, size_t n) {
    return dsmod_sdk::Fnv1a64(static_cast<const uint8_t*>(p), n, h);
}

/// Field by field: live::Item has 3 padding bytes a copy may fill with stack bytes (a byte hash of
/// the pockets rebuilt the page on samples where nothing changed).
template <class Items>
inline uint64_t MixItems(uint64_t h, const Items& items) {
    for (const live::Item& it : items)
        h = Mix(Mix(h, (uint64_t{it.id} << 24) | (uint64_t{it.sys} << 16) |
                           (uint64_t{it.add} << 8) | static_cast<uint8_t>(it.fav)),
                it.free);
    return h;
}

inline uint64_t MixStr(uint64_t h, std::string_view s) {
    return MixBytes(h, s.data(), s.size());
}

/// A mystery tour's layout files: Param/Field/MysteryTourIslandPreset/Preset<field>_Field.byml and
/// Preset<item>_Item.byml; -1 when the tour id has no MysteryTourParam row (a starter island).
struct TourPreset {
    int field = -1, item = -1;
};
TourPreset FindTourPreset(Catalog* cat, int tour_id, bool boat);

inline const char* const MonthShort[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

// WHY: a furniture piece's own picture is Layout_FtrIcon_<name> (the _Remake_0_0 one for remakeable pieces); its ItemParam menu icon is the leaf every piece shares; the lookup is a romfs stat, so it is kept per item
inline std::string ItemArt(Catalog& cat, uint16_t id, int px) {
    static std::mutex mu;
    static std::unordered_map<uint16_t, std::string> memo;
    std::string arc;
    bool known = false;
    {
        std::scoped_lock lock{mu};
        if (const auto f = memo.find(id); f != memo.end())
            arc = f->second, known = true;
    }
    if (!known) {
        if (const auto* it = cat.FindItem(id))
            for (const std::string& n : {it->label, it->res_name})
                for (const std::string& c : {n, n + "_Remake_0_0"})
                    if (arc.empty() && !n.empty() && cat.HasModel("Layout_FtrIcon_" + c))
                        arc = c;
        std::scoped_lock lock{mu};
        memo[id] = arc;
    }
    const std::string q = "?s=" + std::to_string(px) + "&trim=1";
    return std::string{Key} + (arc.empty() ? "icon/item/" + std::to_string(id) + q : "icon/ftr/" + arc + q);
}

inline const char* StackWord(uint16_t id, int n, bool de) {
    return n <= 0 || field::Turnips(id) <= 0 ? "" : de ? " Stapel" : n == 1 ? " stack" : " stacks";
}

inline int StackCount(Catalog& cat, const live::Item& it) {
    if (it.Empty())
        return 0;
    const auto* d = cat.FindItem(it.id);
    return d && d->stack_max > 1 ? static_cast<int>(it.free & 0xFFFF) + 1 : 1;
}

/// The trip checklist's tool pick, shared by the Orville moment and the islet card: the item in the pockets
/// of this ItemKind (the axe also takes a stone axe) as `got`, else the first catalog item of the kind as `any`.
struct ToolPick {
    uint16_t got = 0, any = 0;
};
inline ToolPick PickTool(Catalog& cat, const live::LiveSnapshot& s, int slots, uint32_t kind, bool axe) {
    static const uint32_t kAxeStone = Crc32("AxeStone");
    ToolPick r;
    for (int i = 0; i < slots && !r.got; ++i)
        if (const live::Item& it = s.pockets[static_cast<size_t>(i)]; !it.Empty())
            if (const auto* ci = cat.FindItem(it.id); ci && (ci->kind == kind || (axe && ci->kind == kAxeStone)))
                r.got = it.id;
    if (!r.got)
        for (const auto& it : cat.Items())
            if (it.kind == kind) {
                r.any = it.id;
                break;
            }
    return r;
}

inline int64_t DaysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

/// The game day: the clock date, hours 0-4 belonging to the day before (the -86400 s adjustment
/// of TodayVisitor 0x27d6b0c / IsSeasonal 0x2524e04 / the event manager wrappers).
inline int64_t GameDay(const live::LiveSnapshot& s) {
    return DaysFromCivil(s.y, s.mo, s.d) - (s.h <= 4 ? 1 : 0);
}

inline int64_t ChecklistDay(const live::LiveSnapshot& s) {
    return s.clock_ok ? GameDay(s) : 0;
}

struct Ymd {
    int y = 0, m = 0, d = 0;
};
inline Ymd CivilFromDays(int64_t z) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int64_t doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    const int d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    const int m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    return {static_cast<int>(yoe + era * 400 + (m <= 2)), m, d};
}
// WHY: the game's own day turns at 5 AM; a creature's month does not, it is the clock's (s.mo), new at midnight
inline Ymd GameDate(const live::LiveSnapshot& s) {
    return CivilFromDays(GameDay(s));
}

// WHY: PlayerHouse.HouseLevel 1..8 (main.dat 0x33CBE0) and the game's fixed upgrade table: 1 tent, 2 house, 3 bigger room, 4 back room, 5 left room, 6 right room, 7 upstairs, 8 basement
namespace house {
inline constexpr int Top = 8;
/// the stage in words, without the word "house" ("With a back room")
inline const char* Stage(int lv) {
    static const char* const t[] = {"", "A tent", "One room", "A bigger room", "With a back room", "With a left room",
                                    "With a right room", "With an upstairs", "With a basement"};
    return lv >= 1 && lv <= Top ? t[lv] : "";
}
/// the room Tom Nook builds next ("A left room"), "" at the top
inline const char* Next(int lv) {
    static const char* const t[] = {"", "The house", "A bigger room", "A back room", "A left room", "A right room",
                                    "An upstairs", "A basement"};
    return lv >= 1 && lv < Top ? t[lv] : "";
}
/// the loan for the upgrade from level lv (Bells), 0 at the top
inline int64_t Loan(int lv) {
    static const int64_t t[] = {0, 98000, 198000, 348000, 548000, 758000, 1248000, 2498000};
    return lv >= 1 && lv < Top ? t[lv] : 0;
}
/// home storage at level lv before the storage expansions (slots)
inline int Storage(int lv) {
    static const int t[] = {0, 0, 80, 120, 240, 320, 400, 800, 1600};
    return lv >= 1 && lv <= Top ? t[lv] : 0;
}
/// the storage expansions Tom Nook sells after the basement (capacity after each)
inline constexpr int Expansions[] = {2400, 3200, 4000, 5000, 7000, 9000};
inline int ExpansionsDone(int cap) {
    int n = 0;
    for (const int e : Expansions)
        n += cap >= e ? 1 : 0;
    return n;
}
/// the loans the game gives up to level lv (the sum of the upgrades done)
inline int64_t TakenBy(int lv) {
    int64_t t = 0;
    for (int k = 1; k < lv && k < Top; ++k)
        t += Loan(k);
    return t;
}
/// The loan left as the house page may show it: -1 (not read) when it cannot be true for the level read. Only the
/// last upgrade's loan can be open (Tom Nook builds the next room once it is paid), so the loan left is at most
/// Loan(lv - 1).
inline int64_t LoanLeft(const live::LiveSnapshot& s) {
    const int lv = s.house_level;
    if (lv < 1 || lv > Top || s.house_loan < 0)
        return -1;
    return s.house_loan <= (lv >= 2 ? Loan(lv - 1) : 0) ? s.house_loan : -1;
}
/// Home storage capacity: the save's (PlayerOther +0x496AC) when it is the level's own or, at the top, one of the
/// expansions; else the game's table for the level read.
inline int Cap(const live::LiveSnapshot& s) {
    const int lv = s.house_level;
    const int c = s.chest_cap;
    bool ok = c > 0 && lv >= 1 && lv <= Top && c == Storage(lv);
    for (const int e : Expansions)
        ok = ok || (lv == Top && c == e);
    const int cap = ok || (c > 0 && lv < 1) ? c : lv >= 2 && lv <= Top ? Storage(lv) : -1;
    // WHY: a level read before a storage expansion would say "9,000 of 320"
    const auto held = std::count_if(s.chest.begin(), s.chest.end(), [](const live::Item& it) { return !it.Empty(); });
    return held > cap ? -1 : cap;
}
/// Bells paid on loans so far: the save's loans taken (PlayerHouse +0x18) less the loan left, else the table's
/// loans for the levels reached less the loan left; -1 when the level or the loan is not read (or not true)
inline int64_t Paid(const live::LiveSnapshot& s) {
    const int64_t left = LoanLeft(s);
    if (left < 0)
        return -1;
    const int64_t table = TakenBy(s.house_level);
    const int64_t taken = s.house_paid >= left && s.house_paid <= table ? s.house_paid : table;
    return std::max<int64_t>(0, taken - left);
}
}

}
