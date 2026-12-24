// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string_view>

#include "acnh_facts.h"

namespace acnh::visit {

enum class Where { Unknown, Plaza, Island, Beach, Night, Boat };

// WHY: until is -1 where the game's tables and texts name no hour
struct Stay {
    std::string_view lab;
    Where where;
    int from, until;
};
inline constexpr Stay Stays[] = {
    {"hgh", Where::Plaza, 5, 22},  {"skk", Where::Plaza, 5, 22},  {"slo", Where::Plaza, 5, 22},
    {"hgc", Where::Plaza, 5, -1},  {"cml", Where::Island, 5, -1}, {"bey", Where::Island, 5, 5},
    {"chy", Where::Island, 5, 5},  {"boc", Where::Island, 5, 12}, {"gul", Where::Beach, 5, 5},
    {"gst", Where::Night, 20, 5},  {"ows", Where::Night, -1, -1}, {"fox", Where::Boat, 5, 5},
};

constexpr Stay Of(std::string_view label) {
    for (const Stay& s : Stays)
        if (label.substr(0, 3) == s.lab)
            return s;
    return {label, Where::Unknown, -1, -1};
}

constexpr bool Gone(std::string_view label, int h) {
    const Stay s = Of(label);
    return s.until >= 0 && s.from >= 0 && facts::PartOf(s.from, s.until, h) == facts::Part::Over;
}

// WHY: Daisy Mae comes on Sundays only, and the save keeps her name past noon
constexpr bool Here(std::string_view label, int weekday, int h) {
    return (label.substr(0, 3) != "boc" || weekday == 0) && !Gone(label, h);
}

struct Words {
    const char *en, *de;
};
constexpr Words Today(Where w) {
    switch (w) {
    case Where::Plaza: return {"On the plaza today", "Heute auf dem Platz"};
    case Where::Island: return {"Around the island today", "Heute auf der Insel"};
    case Where::Beach: return {"On the beach today", "Heute am Strand"};
    case Where::Night: return {"On the island tonight", "Heute Nacht auf der Insel"};
    case Where::Boat: return {"His boat is at the beach", "Sein Boot liegt am Strand"};
    default: return {"Here today", "Heute zu Besuch"};
    }
}

} // namespace acnh::visit
