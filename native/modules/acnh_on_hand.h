// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <string_view>

namespace acnh::on_hand {

// WHY: the game's text DIALOG_Msg 10101: DIY benches and kitchens use home storage, but "stored items cannot be used while on another island"
inline bool AnotherIsland(std::string_view stage) {
    return stage.starts_with("MysteryTour") || stage.find("KappeiIsland") != std::string_view::npos;
}

// WHY: the game's own total (3.0.3 main 0x26fd4c0, read by its shops and talks through 0x257abf0) is the wallet plus every Bell bag in the pockets
template <class Items, class Value>
int64_t Cash(int64_t wallet, const Items& pockets, int slots, Value bag) {
    if (wallet < 0)
        return -1;
    int64_t n = wallet;
    int i = 0;
    for (const auto& it : pockets) {
        if (i++ >= slots)
            break;
        if (!it.Empty())
            n += bag(it.id);
    }
    return n;
}

}
