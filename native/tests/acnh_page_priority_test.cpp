// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The page-priority table (acnh_page_priority.h). Compile-time, like acnh_craft_gate_test.cpp:
// `clang++ -std=c++20 -fsyntax-only -I native/modules native/tests/acnh_page_priority_test.cpp`.
#include "acnh_page_priority.h"

using namespace acnh::page_priority;

constexpr uint32_t Only(Pg p) {
    return Bit(p);
}

// the rule: every moment outranks every standing page (all 9 x 4 pairs), none of the standing pages outranks a moment
constexpr bool Moments_beat_standing() {
    for (unsigned m = 0; m < static_cast<unsigned>(Pg::Count); ++m)
        for (unsigned p = 0; p < static_cast<unsigned>(Pg::Count); ++p) {
            const Pg a = static_cast<Pg>(m), b = static_cast<Pg>(p);
            if (!IsStanding(a) && IsStanding(b) && (!Outranks(a, b) || Outranks(b, a)))
                return false;
        }
    return true;
}
static_assert(Moments_beat_standing());
static_assert(IsStanding(Pg::Tailor) && IsStanding(Pg::TalkHouse) && IsStanding(Pg::OwnHouse) && IsStanding(Pg::Abd));
static_assert(!IsStanding(Pg::Craft) && !IsStanding(Pg::TalkLive) && !IsStanding(Pg::Cpedia));

// today's two cases (fix6): the craft list over the own house, Customize over the pockets
static_assert(Yields(Pg::OwnHouse, Only(Pg::Craft)));
static_assert(Yields(Pg::Pockets, Only(Pg::MenuMoment)));
static_assert(Yields(Pg::Pockets, Only(Pg::Craft)));
static_assert(Yields(Pg::OwnHouse, Only(Pg::MenuMoment) | Bit(Pg::Pockets)));

// the pairs fix7 changes: the own house (and Able Sisters, the villager's house) no longer hides these
static_assert(Yields(Pg::OwnHouse, Only(Pg::Cpedia)));    // phone Critterpedia at home
static_assert(Yields(Pg::OwnHouse, Only(Pg::Wardrobe)));  // the wardrobe furniture at home
static_assert(Yields(Pg::OwnHouse, Only(Pg::TalkLive)));  // a talk or a villager's card at home
static_assert(Yields(Pg::OwnHouse, Only(Pg::ShopTalk))); // a shop talk at home (visitor)
static_assert(Yields(Pg::OwnHouse, Only(Pg::TalkMoment)));
static_assert(Yields(Pg::OwnHouse, Only(Pg::Pockets)));
static_assert(Yields(Pg::Tailor, Only(Pg::ShopTalk)));    // Label / Mabel's talk in Able Sisters
static_assert(Yields(Pg::Tailor, Only(Pg::Pockets)));
static_assert(Yields(Pg::Tailor, Only(Pg::Cpedia)));
static_assert(Yields(Pg::TalkHouse, Only(Pg::Cpedia)));   // phone Critterpedia inside a villager's house
static_assert(Yields(Pg::TalkHouse, Only(Pg::Pockets)));
static_assert(Yields(Pg::Abd, Only(Pg::TalkMoment)));

// a standing page never takes the screen from a moment, and a lone claim never yields
static_assert(!Yields(Pg::Craft, Only(Pg::OwnHouse) | Bit(Pg::Tailor) | Bit(Pg::Abd) | Bit(Pg::TalkHouse)));
static_assert(!Yields(Pg::Cpedia, Only(Pg::Wardrobe) | Bit(Pg::TalkLive) | Bit(Pg::OwnHouse)));
static_assert(!Yields(Pg::OwnHouse, 0));
static_assert(!Yields(Pg::OwnHouse, Only(Pg::OwnHouse)));
static_assert(!Yields(Pg::Pockets, Only(Pg::Pockets) | Bit(Pg::ShopTalk) | Bit(Pg::TalkLive)));

// the pockets stay above the talks (opened later, on top of them) and the shop page (the sell menu opens the bag: each
// item's sell price, owner 12-07), below Customize
static_assert(!Yields(Pg::Pockets, Only(Pg::TalkMoment) | Bit(Pg::TalkLive) | Bit(Pg::ShopTalk) | Bit(Pg::Cpedia)));
static_assert(!Yields(Pg::Pockets, Only(Pg::ShopIn)) && Outranks(Pg::Pockets, Pg::ShopIn));
static_assert(Winner(Only(Pg::ShopIn) | Bit(Pg::Pockets)) == Pg::Pockets);

// the Nook Stop / Nook Shopping (shops7): beats the pockets, the talks and every standing page, yields to Customize
static_assert(Outranks(Pg::NookStop, Pg::Pockets) && Outranks(Pg::NookStop, Pg::TalkMoment) && Outranks(Pg::NookStop, Pg::ShopTalk));
static_assert(Yields(Pg::Pockets, Only(Pg::NookStop)) && Yields(Pg::TalkMoment, Only(Pg::NookStop)));
static_assert(Yields(Pg::Abd, Only(Pg::NookStop)) && Yields(Pg::OwnHouse, Only(Pg::NookStop)) && Yields(Pg::TalkLive, Only(Pg::NookStop)));
static_assert(Yields(Pg::NookStop, Only(Pg::MenuMoment)) && !Yields(Pg::NookStop, Only(Pg::ShopIn)));
static_assert(!Yields(Pg::NookStop, Only(Pg::NookStop) | Bit(Pg::Pockets) | Bit(Pg::TalkMoment) | Bit(Pg::Abd)));
static_assert(Winner(Only(Pg::Abd) | Bit(Pg::TalkMoment) | Bit(Pg::NookStop)) == Pg::NookStop);

// winner of a pile of claims
static_assert(Winner(0) == Pg::Count);
static_assert(Winner(Only(Pg::OwnHouse)) == Pg::OwnHouse);
static_assert(Winner(Only(Pg::OwnHouse) | Bit(Pg::Pockets) | Bit(Pg::MenuMoment)) == Pg::MenuMoment);
static_assert(Winner(Only(Pg::Abd) | Bit(Pg::TalkMoment)) == Pg::TalkMoment);

// a moment that comes while a tapped page waits takes the screen; one that was up at the tap, and a standing page, do not
static_assert(TookOver(0, Only(Pg::TalkLive)) && TookOver(Only(Pg::OwnHouse), Only(Pg::OwnHouse) | Bit(Pg::ShopIn)));
static_assert(!TookOver(Only(Pg::TalkLive), Only(Pg::TalkLive)) && !TookOver(Only(Pg::TalkLive), 0) && !TookOver(0, Only(Pg::Abd) | Bit(Pg::TalkPanel)));

int main() {}
