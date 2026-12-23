// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace acnh::todo {

/// A to-do the player added: what (1 to 12, txt.chk.td.<what>) and how often (0 every day, 1 once, 2 every week).
struct Own {
    int what = 0;
    int repeat = 0;
    bool operator==(const Own&) const = default;
};

inline constexpr int Slots = 3;
inline constexpr const char* Icons[] = {"icon/menu/Rose7",       "icon/menu/Leaf",        "icon/menu/cml",         "icon/menu/StarPiece",
                                        "icon/menu/Fishingrod",  "icon/item/3082",        "icon/menu/Seedling",    "icon/menu/GoldenRose",
                                        "icon/menu/PlaneTicket", "icon/menu/RollanTicket", "icon/menu/Present",    "icon/menu/BookRecipe"};

/// The list, in the order the Daily checklist shows it. A slot is day * 10000 + repeat * 100 + what in the kept flag td.<k>
/// and day * 100000000 + time in td.<k>.ck once ticked; the manifest's td.<k>.live says the same thing for the taps.
inline std::vector<Own> List(const std::array<int64_t, Slots>& slot, const std::array<int64_t, Slots>& tick, int64_t today) {
    std::vector<Own> out;
    for (int k = 0; k < Slots; ++k) {
        const Own own{static_cast<int>(slot[k] % 100), static_cast<int>(slot[k] / 100 % 100)};
        const int64_t ticked = tick[k] >= 0 ? tick[k] / 100000000 : -1;
        const bool since = ticked >= slot[k] / 10000;
        if (slot[k] > 0 && own.what >= 1 && own.what <= static_cast<int>(std::size(Icons)) && (own.repeat != 1 || !since || ticked >= today))
            out.push_back(own);
    }
    return out;
}

}
