// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <string_view>

namespace acnh::on_hand {

// WHY: DIY benches and kitchens take from home storage, except on another island (game text DIALOG_Msg 10101)
inline bool AnotherIsland(std::string_view stage) {
    return stage.starts_with("MysteryTour") || stage.find("KappeiIsland") != std::string_view::npos;
}

inline bool StorageHere(std::string_view stage, int home) {
    return home != 0 && !AnotherIsland(stage);
}

/// The player walks his own island: no tour, no photo studio, no resort and not the hotel's rooms.
inline bool OnHomeIsland(std::string_view stage, int home) {
    return StorageHere(stage, home) && !stage.starts_with("Hotel") && !stage.starts_with("IdrHotel") &&
           stage.find("PhotoStudio") == std::string_view::npos && stage.find("Paradise") == std::string_view::npos;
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
