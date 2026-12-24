// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string_view>

namespace acnh {

// WHY: the Thor's item mod reuses 52 flower-bag rows of ItemMenuIcon for its own items (PltRose0 -> Durian, PltAnemone0 -> PltLemon, PltPansi2 -> SBalloon), so a flower item on a row whose picture names another thing takes the flower's own picture
inline bool OwnFlowerIcon(std::string_view item, std::string_view row, std::string_view picture) {
    return item.starts_with("Plt") && item.size() >= 7 && row.starts_with("Plt") && row.size() >= 5 && row != picture &&
           (row.substr(3, 2) == item.substr(3, 2) || row.find(item.substr(3, 4)) != std::string_view::npos) &&
           picture.find(item.substr(3, 4)) == std::string_view::npos;
}

}
