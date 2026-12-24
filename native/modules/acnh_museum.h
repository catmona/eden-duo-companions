// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <string_view>

namespace acnh::museum {

// WHY: the three StatusParam tables also hold junk, bait, petals and the Pearl; only what the museum takes has a tank as its ItemParam ResName
constexpr bool Takes(int kind, std::string_view res) {
    constexpr std::array<std::string_view, 3> tank{"FtrInsect", "FtrFish", "FtrDiveFish"};
    return kind >= 0 && kind < 3 && res.starts_with(tank[static_cast<size_t>(kind)]);
}

} // namespace acnh::museum
