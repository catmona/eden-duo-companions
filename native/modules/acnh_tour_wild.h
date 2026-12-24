// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

#include "acnh_bcsv.h"
#include "acnh_crit_day.h"
#include "acnh_crit_table.h"

namespace acnh::tourwild {

struct Rules {
    bool read = false;
    bool none[3] = {};
    bool insects_any = true, fish_any = true;
    bool nest = false;
    std::array<uint8_t, 12> insects{};
    uint32_t shadows = 0;
};

struct Tables {
    const Bcsv* tour = nullptr;
    const Bcsv* fish = nullptr;
    const Bcsv* insect = nullptr;
    bool boat = false;
};

// WHY: MysteryTourParam (3.0.3) holds both kinds of tour in one table: TourType Kappei is Kapp'n's boat, every other value an island of Orville's
inline bool TourFits(const Bcsv& tour, size_t row, bool boat) {
    const uint32_t type = Crc32("TourType.hshCstringRef");
    return !tour.Has(type) || (tour.U(row, type) == Crc32("Kappei")) == boat;
}

// WHY: a Nook tour island gets one wasp nest in a tree (0x11045b0, 3.0.3), the bamboo island has none (0x11040ec); Kapp'n's islands and the May Day maze are built elsewhere
inline bool TourNest(const Bcsv& tour, size_t row) {
    const uint32_t type = Crc32("TourType.hshCstringRef"), items = Crc32("ItemPlacementKind.hshCstringRef");
    return tour.Has(type) && tour.Has(items) && tour.U(row, type) == Crc32("Normal") && tour.U(row, items) != Crc32("Bamboo");
}

inline bool IsWasp(const Bcsv& status, uint16_t uid) {
    const uint32_t id = Bcsv::Key("UniqueID", "u16"), kind = Crc32("Kind.hshCstringRef");
    for (size_t r = 0; status.Has(kind) && r < status.Rows(); ++r)
        if (status.U(r, id) == uid)
            return status.U(r, kind) == Crc32("Hornet");
    return false;
}

inline Rules Read(const Tables& t, int tour_id) {
    Rules out;
    const uint32_t uid = Bcsv::Key("UniqueID", "u16"), status = Bcsv::Key("StatusPattern", "u8"),
                   fish = Bcsv::Key("FishPattern", "s16"), insect = Bcsv::Key("InsectPattern", "s16"),
                   shadow = Bcsv::Key("TargetShadow", "u8"), target = Bcsv::Key("TargetInsect", "u8");
    if (tour_id < 0 || !t.tour || !t.fish || !t.insect || !t.tour->Has(uid) || !t.tour->Has(status) || !t.tour->Has(fish) ||
        !t.tour->Has(insect) || !t.fish->Has(shadow) || !t.insect->Has(target))
        return out;
    out.read = true;
    for (size_t r = 0; r < t.tour->Rows(); ++r) {
        if (static_cast<int>(t.tour->U(r, uid)) != tour_id)
            continue;
        if (!TourFits(*t.tour, r, t.boat))
            return {};
        out.nest = TourNest(*t.tour, r);
        // WHY: the game's test 0x1b5fa60 of version 3.0.3: bit 0 is no insects, bit 1 is no fish
        out.none[0] = t.tour->U(r, status) & 1;
        out.none[1] = t.tour->U(r, status) & 2;
        const int f = t.tour->S(r, fish), i = t.tour->S(r, insect);
        for (size_t q = 0; f >= 0 && q < t.fish->Rows(); ++q)
            if (static_cast<int>(t.fish->U(q, uid)) == f) {
                out.fish_any = false;
                out.shadows = t.fish->U(q, shadow);
            }
        for (size_t q = 0; i >= 0 && q < t.insect->Rows(); ++q)
            if (static_cast<int>(t.insect->U(q, uid)) == i) {
                const std::span<const uint8_t> cell = t.insect->Cell(q, target);
                out.insects_any = false;
                std::copy_n(cell.begin(), std::min(cell.size(), out.insects.size()), out.insects.begin());
            }
        break;
    }
    return out;
}

inline int ShadowBit(const Bcsv& status, uint16_t uid) {
    static constexpr const char* Types[] = {"SS", "S", "M", "L", "LL", "LLL", "U", "J", "K"};
    const uint32_t id = Bcsv::Key("UniqueID", "u16"), type = Crc32("ShadowType.hshCstringRef");
    for (size_t r = 0; r < status.Rows(); ++r)
        if (status.U(r, id) == uid)
            for (int b = 0; b < 9; ++b)
                if (status.U(r, type) == Crc32(Types[b]))
                    return b;
    return -1;
}

inline int InsectBit(const Bcsv& status, uint16_t uid) {
    const uint32_t id = Bcsv::Key("UniqueID", "u16");
    int below = 0;
    bool found = false;
    for (size_t r = 0; r < status.Rows(); ++r) {
        const uint32_t v = status.U(r, id);
        below += v < uid;
        found |= v == uid;
    }
    return found ? below : -1;
}

inline bool Allowed(const Rules& r, int kind, int bit) {
    if (!r.read || kind < 0 || kind > 2 || r.none[kind])
        return false;
    if (kind == 0 && !r.insects_any)
        return bit >= 0 && bit < static_cast<int>(r.insects.size()) * 8 && ((r.insects[static_cast<size_t>(bit / 8)] >> (bit % 8)) & 1);
    if (kind == 1 && !r.fish_any)
        return bit >= 0 && bit < 32 && ((r.shadows >> bit) & 1);
    return true;
}

// WHY: the game takes month and hour from the date of departure for the whole stay (0x1b4b3a0, 0x1b4fb20, 3.0.3)
inline critday::Months Fixed(bool out) {
    const uint32_t h = out ? 0xffffffu : 0u;
    return {h, h, h};
}

inline bool SameSlot(int a, int b) {
    const auto same = [&](std::span<const critday::Slot> slots) {
        return std::all_of(slots.begin(), slots.end(), [&](const critday::Slot& s) { return ((s.hours >> a) & 1) == ((s.hours >> b) & 1); });
    };
    return same(critday::InsectSlots) && same(critday::WaterSlots);
}

struct Clock {
    int mo = 0, h = -1;
};

struct Here {
    bool tour = false, ok = true;
    int id = -1, mo = 0, h = -1;
    Rules rules;
    bool clock = false;
    bool open = false;
};

// WHY: a Nook tour leaves with the island's own month and hour, only Kapp'n's boat writes another month over them (0x1b5bb40, 3.0.3): the caller has a clock for the first alone
inline Here Arrive(const Tables& t, int id, int mo, int h, Clock home = {}) {
    Here w{true, false, id, mo, h, Read(t, id)};
    const auto dated = [](int m, int x) { return m >= 1 && m <= 12 && x >= 0 && x <= 23; };
    w.ok = w.rules.read && dated(mo, h);
    if (w.ok || !dated(home.mo, home.h))
        return w;
    if (!dated(mo, h))
        w.clock = true, w.mo = home.mo, w.h = home.h;
    w.open = !w.rules.read;
    w.rules.nest |= w.open;
    w.rules.read = true;
    w.ok = true;
    return w;
}

// WHY: `others` is an insect still to catch that only a shaken tree, old turnips or trash brings: the line must not say there is none
inline std::string NoneLine(const bool (&none)[3], const bool (&wet)[3], bool others, bool de) {
    static constexpr const char* En[] = {"bugs", "fish", "sea creatures"};
    static constexpr const char* De[] = {"Insekten", "Fische", "Meerestiere"};
    const auto list = [&](bool rain, const char* last) {
        std::string out;
        int left = 0;
        for (int k = 0; k < 3; ++k)
            left += none[k] && wet[k] == rain;
        for (int k = 0; k < 3; ++k)
            if (none[k] && wet[k] == rain) {
                out += (out.empty() ? "" : left == 1 ? last : ", ") + std::string{(de ? De : En)[k]};
                --left;
            }
        return out;
    };
    const std::string rain = list(true, de ? " und " : " and "), dry = list(false, de ? " oder " : " or ");
    const bool first = others && none[0] && wet[0], last = others && none[0] && !wet[0];
    std::string out = rain.empty() ? "" : de ? (first ? "Andere neue " : "Neue ") + rain + " nur bei Regen" : (first ? "Other new " : "New ") + rain + " only if it rains";
    if (!dry.empty())
        out += (out.empty() ? (de ? "Gerade" : "No") : (de ? ", gerade" : ", no")) + std::string{de ? (last ? " keine anderen neuen " : " keine neuen ") : last ? " other new " : " new "} + dry + (de ? "" : " right now");
    return out;
}

} // namespace acnh::tourwild
