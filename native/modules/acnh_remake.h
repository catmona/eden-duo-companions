// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
// The game's colour names of an item that can be customized: String/Remake/STR_Remake_BodyColor.msbt holds one line
// per colour, labelled "<kind>_<item id, 5 digits>_<colour index>" ("Basket_14542_1" = "Yellow").
#pragma once

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <string_view>

namespace acnh {

/// the colour index a STR_Remake_BodyColor label names for this item, or -1 when the label is another item's
inline int RemakeColourIndex(std::string_view label, uint16_t id) {
    char want[8];
    std::snprintf(want, sizeof(want), "_%05u_", static_cast<unsigned>(id));
    const auto at = label.find(want);
    if (at == std::string_view::npos || at == 0)
        return -1;
    const std::string_view tail = label.substr(at + 7);
    int n = -1;
    const auto [end, ec] = std::from_chars(tail.data(), tail.data() + tail.size(), n);
    return ec == std::errc{} && end == tail.data() + tail.size() && n >= 0 ? n : -1;
}

} // namespace acnh
