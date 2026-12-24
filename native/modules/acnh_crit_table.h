// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>

#include "acnh_bcsv.h"

namespace acnh::critday {

constexpr std::array<const char*, 2> Tables(int kind) {
    if (kind == 0)
        return {"InsectAppearParam", nullptr};
    if (kind == 1)
        return {"FishAppearRiverParam", "FishAppearSeaParam"};
    return {"SeafoodAppearParam", nullptr};
}

struct Slot {
    const char* name;
    uint32_t hours;
};
// WHY: the game's own hour borders, insects 0x18558e0, fish 0x12f65d8, sea creatures 0x2856784 of version 3.0.3
inline constexpr Slot InsectSlots[] = {{"Morning", 0x0000f0},  {"Daytime", 0x00ff00}, {"Evening1", 0x010000},
                                       {"Evening2", 0x060000}, {"Night", 0x780000},   {"Midnight", 0x80000f}};
inline constexpr Slot WaterSlots[] = {{"MorningAndEvening", 0x1f01f0}, {"Daytime", 0x00fe00}, {"Night", 0xe0000f}};

inline uint32_t TableHours(const Bcsv& t, int kind, uint16_t item, int mo, int hemi) {
    // WHY: "Februay" is how the game's insect table spells it
    static constexpr const char* Long[] = {"January", "Februay", "March",     "April",   "May",      "June",
                                           "July",    "August",  "September", "October", "November", "December"};
    static constexpr const char* Short[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    if (mo < 1 || mo > 12)
        return 0;
    const std::string month = std::string{"Prob"} + (kind == 0 ? Long : Short)[mo - 1];
    const std::span<const Slot> slots = kind == 0 ? std::span<const Slot>{InsectSlots} : std::span<const Slot>{WaterSlots};
    // WHY: the area is a number in some tables, in the others the hash of its word under a key whose name is unknown
    constexpr uint32_t AreaWord = 0x64330cb0;
    const uint32_t area = Bcsv::Key("AppearArea", "u8"), id = Bcsv::Key("ItemID", "u16");
    uint32_t out = 0;
    for (size_t r = 0; r < t.Rows(); ++r) {
        if (t.U(r, id) != item)
            continue;
        if (t.Has(area) ? static_cast<int>(t.U(r, area)) != hemi
                        : t.Has(AreaWord) && t.U(r, AreaWord) != Crc32(hemi ? "South" : "North"))
            continue;
        for (const Slot& slot : slots) {
            const uint32_t key = Bcsv::Key(month + slot.name, "u16");
            if (t.Has(key) && t.U(r, key) > 0)
                out |= slot.hours;
        }
    }
    return out;
}

} // namespace acnh::critday
