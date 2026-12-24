// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <string_view>

namespace acnh {

inline uint32_t StackKey(uint16_t id, uint32_t free, std::string_view label) {
    return uint32_t{id} << 16 | (label == "DIYRecipe" ? free & 0xFFFF : 0);
}

}
