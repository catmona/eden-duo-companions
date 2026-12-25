// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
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
/// The fullest of these words that stands on the row's one line.
template <class Fits>
std::string Joined(const std::vector<Guest>& guests, bool de, const Fits& fits) {
    const size_t n = guests.size();
    const auto list = [&](size_t take, const char* last) {
        std::string t;
        for (size_t i = 0; i < take; ++i)
            t += (i == 0 ? "" : i + 1 < take ? ", " : last) + guests[i].name;
        return t;
    };
    const std::string names = list(n, de ? " und " : " and ");
    std::vector<std::string> forms;
    if (n > 0 && std::all_of(guests.begin(), guests.end(), [](const Guest& g) { return g.buy; }))
        forms = {de ? "Bei " + names + " einkaufen" : "Shop with " + names, (de ? "Einkauf: " : "Shop: ") + names};
    else
        forms = {(de ? "Zu erledigen: " : "Errands: ") + names};
    forms.push_back((de ? "Zu " : "See ") + names);
    forms.push_back(list(n, ", "));
    for (size_t take = n; take > 1; --take)
        forms.push_back(list(take - 1, ", ") + " +" + std::to_string(n - take + 1));
    const auto it = std::find_if(forms.begin(), forms.end(), fits);
    return it == forms.end() ? forms.back() : *it;
}

template <class Fits>
std::string Gift(const std::string& name, bool de, const Fits& fits) {
    const std::array<std::string, 4> forms{de ? "Geschenk für " + name : name + "'s birthday gift", (de ? "Geschenk: " : "Gift for ") + name,
                                           (de ? "Für " : "Gift: ") + name, name};
    const auto it = std::find_if(forms.begin(), forms.end(), fits);
    return it == forms.end() ? forms.back() : *it;
}

}
