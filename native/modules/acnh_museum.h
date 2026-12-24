// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <string_view>

namespace acnh::museum {

/// Blathers takes this row of a critter table (kind 0 insects, 1 fish, 2 sea creatures); res = the item's
/// ItemParam ResName. WHY: the three StatusParam tables also hold the snowflakes, petals, leaves, feathers and
/// a wisp piece, the rod's junk and bait, the Pearl and the communicator part; only the museum's 80, 80 and 40
/// have a cage or tank of their own as furniture
constexpr bool Takes(int kind, std::string_view res) {
    constexpr std::array<std::string_view, 3> tank{"FtrInsect", "FtrFish", "FtrDiveFish"};
    return kind >= 0 && kind < 3 && res.starts_with(tank[static_cast<size_t>(kind)]);
}

} // namespace acnh::museum
