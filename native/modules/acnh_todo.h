// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace acnh::todo {

struct Own {
    int what = 0;
    int repeat = 0;
    bool operator==(const Own&) const = default;
};

inline constexpr int Slots = 3;
inline constexpr const char* Icons[] = {"icon/menu/Rose7",       "icon/menu/Leaf",        "icon/menu/Carpet",      "icon/menu/StarPiece",
                                        "icon/menu/Fishingrod",  "icon/item/3082",        "icon/menu/Seedling",    "icon/menu/GoldenRose",
                                        "icon/menu/PlaneTicket", "icon/menu/RollanTicket", "icon/menu/Present",    "icon/menu/BookRecipe"};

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

struct Guest {
    std::string name;
    bool buy = false;
};

// WHY: the game marks Redd and Saharah as done only when something was bought, the others by a talk or their errand (acnh_visit_done.h)
inline std::string Joined(const std::vector<Guest>& guests, bool de) {
    std::string names;
    bool buy = !guests.empty();
    for (size_t i = 0; i < guests.size(); ++i) {
        names += (i == 0 ? "" : i + 1 < guests.size() ? ", " : de ? " und " : " and ") + guests[i].name;
        buy = buy && guests[i].buy;
    }
    return buy ? (de ? "Bei " + names + " einkaufen" : "Shop with " + names) : (de ? "Zu erledigen: " : "Errands: ") + names;
}

}
