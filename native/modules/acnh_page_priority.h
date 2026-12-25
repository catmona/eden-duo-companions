// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// One order for every page the module raises over the player's own tab (v5 fix7).
//
// Rule (owner, Dec 7): a moment the player opened right now (a game menu, a piece of furniture, a phone app, a talk, a
// shop) outranks a standing page (the own house, the hotel, Able Sisters, Resident Services, a villager's house, the
// pockets resting); a forced/diagnostic page (the debug.acnh.* properties) outranks all and never yields.
//
// Two bugs of the same kind came from this order being implied by the manifest's ui.pg chain plus ad-hoc checks (fix6: the
// own-house page hid the workbench craft list, the pockets page hid Customize). Each builder now says which Pg it is
// and asks Yields(self, claims) against the pages that want the screen this tick (a page that yields publishes its .on as
// 0). THIS TABLE IS THE ONE ORDER: the manifest's ui.pg chain is not kept by hand, h/patch_v5prio2.py rebuilds its moment
// and standing picks from the enum below on every build (which published value means which page lives in that patch's
// PAGES table, a new Pg without an entry stops the build), and h/check_pages.py proves chain and table agree.
//
//   rank  Pg           the page                                         who yields to it (code)
//   ----  -----------  -----------------------------------------------  ---------------------------------------
//    0    Craft        workbench craft list (DIY page, ui.page 4)       every other (acnh_publish.cpp craft_pg)
//    1    MenuMoment   storage / cooking / customize (m2 1, 2, 3)       pockets, own house, tailor, talk-at-home
//    2    NookStop     Nook Stop terminal, Nook Shopping (s2.on, id 1)  pockets, every standing page
//    3    Pockets      pockets moment (pmo.on, bag_open)                own house, tailor, talk-at-home
//    4    ShopIn       Nook's Cranny shop page (shop.on)                (none: the pockets open over it to sell)
//    5    ShopTalk     Daisy, C.J., Flick, Redd, Label ... (s2.on)      own house, tailor
//    6    TalkMoment   Airport, Resident Services, K.K., Gulliver (m2)  own house, tailor
//    7    Cpedia       phone Critterpedia app (cpedia.on)               own house, tailor, talk-at-home
//    8    Wardrobe     wardrobe furniture, Pages tile (ward.on)         own house, tailor
//    9    TalkLive     a talk or a villager's card (tk.on, up)          own house, tailor
//    -- moments above, standing pages below --
//   10    Tailor       Able Sisters (tailor.on)                         every above
//   11    TalkHouse    a villager's house, "At home on" (tk.on)         every above
//   12    OwnHouse     own house, hotel (pg2.on)                        every above
//   13    Abd          Resident Services stage (abd.on)                 every above
//   14    TalkPanel    a talk panel over Home (tk.on 2)                 every above
//
// Not in the table (manifest only, acnh_publish.cpp / h/patch_v5map.py): v5.mappg (the museum page the player opened
// on the companion, the mystery island, the new-day and event pages) stays above everything, as the player picked it
// there. The title page (scene.title) and the Turnip page (the player's own tabs) are the manifest's own.
// Within one rank class two pages do not coexist, so ties never matter.

#include <cstdint>

namespace acnh::page_priority {

enum class Pg : uint8_t {
    Craft,
    MenuMoment,
    NookStop,
    Pockets,
    ShopIn, // below the pockets (owner 12-07): selling at the counter opens the bag, each item's sell price
    ShopTalk,
    TalkMoment,
    Cpedia,
    Wardrobe,
    TalkLive,
    // standing pages from here
    Tailor,
    TalkHouse,
    OwnHouse,
    Abd,
    TalkPanel,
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
    const uint32_t higher = Bit(self) - 1; // every page ranked above self
    return (claims & higher) != 0;
}

/// A moment of the game that was not up `before` wants the screen now.
constexpr bool TookOver(uint32_t before, uint32_t now) {
    return (now & ~before & (Bit(Pg::Tailor) - 1)) != 0;
}

/// The page that shows for a claims mask, or Count when empty.
constexpr Pg Winner(uint32_t claims) {
    for (unsigned i = 0; i < static_cast<unsigned>(Pg::Count); ++i)
        if (claims & (uint32_t{1} << i))
            return static_cast<Pg>(i);
    return Pg::Count;
}

struct Gate {
    const char* name;
    bool every_value;
    const char* closed_flag = nullptr;
    const char* visit = nullptr;
    const char* unless_gate = nullptr;
};

// WHY: h/patch_r1223fu26.py stops the build when these are not the names ui.pg turns away from Home by
inline constexpr Gate HomeGates[] = {
    {"m2.on", true},    {"s2.on", true},      {"pmo.on", false}, {"shop.on", true},   {"cpedia.on", true},
    {"ward.on", false}, {"tk.on", false},     {"tailor.on", false}, {"pg2.on", true}, {"abd.on", true},
    {"rp.on", true},
    {"nd.on", false, "@flag:v5.ndoff", "nd.visit", "mz.on"},
    {"mz.on", false, "@flag:v5.mzoff", "mz.visit"},
    {"mm.here", false, "@flag:v5.musoff", "mm.visit"},
};

} // namespace acnh::page_priority
