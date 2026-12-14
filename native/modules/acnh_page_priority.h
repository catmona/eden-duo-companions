// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// WHY: h/patch_v5prio2.py rebuilds the manifest's ui.pg moment and standing picks from this enum on every build (a new Pg without a PAGES entry stops the build) and h/check_pages.py proves chain and table agree

#include <cstdint>

namespace acnh::page_priority {

enum class Pg : uint8_t {
    Craft,
    MenuMoment,
    NookStop,
    Pockets,
    ShopIn, // WHY: selling at the counter opens the game's pockets over the shop
    ShopTalk,
    TalkMoment,
    Cpedia,
    Wardrobe,
    TalkLive,
    Tailor,
    TalkHouse,
    OwnHouse,
    Abd,
    Count,
};

/// The bit of a page in a claims mask (pages that want the screen this tick, before they yield).
constexpr uint32_t Bit(Pg p) {
    return uint32_t{1} << static_cast<unsigned>(p);
}

/// Rank order is the enum order: a lower value outranks a higher one.
constexpr bool Outranks(Pg a, Pg b) {
    return static_cast<uint8_t>(a) < static_cast<uint8_t>(b);
}

constexpr bool IsStanding(Pg p) {
    return static_cast<uint8_t>(p) >= static_cast<uint8_t>(Pg::Tailor);
}

/// True when some page in `claims` outranks `self` (self must then publish "off").
constexpr bool Yields(Pg self, uint32_t claims) {
    const uint32_t higher = Bit(self) - 1;
    return (claims & higher) != 0;
}

/// The page that shows for a claims mask, or Count when empty.
constexpr Pg Winner(uint32_t claims) {
    for (unsigned i = 0; i < static_cast<unsigned>(Pg::Count); ++i)
        if (claims & (uint32_t{1} << i))
            return static_cast<Pg>(i);
    return Pg::Count;
}

}
