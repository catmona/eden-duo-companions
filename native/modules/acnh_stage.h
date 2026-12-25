// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string_view>

namespace acnh::stage {

inline bool NookTour(std::string_view name) {
    return name.starts_with("MysteryTour");
}

inline bool BoatTour(std::string_view name) {
    return name.starts_with("KappeiIsland");
}

inline bool OnTour(std::string_view name) {
    return NookTour(name) || BoatTour(name);
}

inline bool TourRead(int id, int month, int hour) {
    return id >= 0 && month >= 1 && hour >= 0;
}

}
