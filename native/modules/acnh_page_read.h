// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "acnh_live.h"

namespace acnh::page_read {
using live::LiveSnapshot;

inline live::Need Wanted(int page, bool home_drawn) {
    live::Need n;
    n.pockets = n.money = n.critters = n.recipes = n.chest = n.today = n.kabu = n.profile = true;
    n.residents = n.museum = n.wish = n.scene = n.villagers = true;
    // WHY: the phone's app (cExecContent) is told by the home grid's cursor
    n.phone = true;
    // WHY: LandMaking is 150,528 bytes of the save, and only Home draws the ground
    n.island = page == 1 || page == 5 || home_drawn;
    return n;
}

inline bool Pockets(const LiveSnapshot& s) {
    return s.pocket_slots > 0;
}
inline bool Wallet(const LiveSnapshot& s) {
    return s.wallet >= 0;
}
inline bool Cranny(const LiveSnapshot& s) {
    return Pockets(s) || Wallet(s) || s.kabu_ok || s.cranny_ok;
}
inline bool Office(const LiveSnapshot& s) {
    return Wallet(s) || s.bank >= 0 || s.house_level >= 1;
}
inline bool Savings(const LiveSnapshot& s) {
    return Wallet(s) || s.bank >= 0 || s.miles >= 0;
}
enum ShopId { NookStop = 1, DaisyMae, Cj, Flick, Redd, Leif, Kicks, Saharah, Label, AbleSisters = 12 };
inline bool ShopTalk(int id, const LiveSnapshot& s, int stop_miles) {
    switch (id) {
    case NookStop:
        return s.miles >= 0 || s.stock_ok || Wallet(s) || stop_miles >= 0;
    case DaisyMae:
        return s.kabu_ok || Wallet(s) || Pockets(s);
    case Cj:
    case Flick:
        return Pockets(s);
    case Redd:
    case Leif:
    case AbleSisters:
        return s.stock_ok || Wallet(s);
    case Kicks:
        return Wallet(s);
    case Saharah:
        return Wallet(s) || Pockets(s);
    case Label:
        return Pockets(s);
    default:
        return true;
    }
}

}
