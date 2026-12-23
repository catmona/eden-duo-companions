// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>

namespace acnh::ward {

template <class Snapshot>
bool Keeps(uint16_t id, const Snapshot& s) {
    if (id == 0xFFFE || !s.pockets_ok || s.chest.empty())
        return id != 0xFFFE;
    const auto held = [id](const auto& list) { return std::any_of(list.begin(), list.end(), [id](const auto& it) { return it.id == id; }); };
    return held(s.pockets) || held(s.worn) || held(s.chest);
}

}
