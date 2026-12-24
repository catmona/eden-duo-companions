// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string_view>

namespace acnh::stage {

/// Orville's tours (a Nook Miles ticket).
inline bool NookTour(std::string_view name) {
    return name.starts_with("MysteryTour");
}

/// Kapp'n's boat tours.
inline bool BoatTour(std::string_view name) {
    return name.starts_with("KappeiIsland");
}

inline bool OnTour(std::string_view name) {
    return NookTour(name) || BoatTour(name);
}

/// The tour object was read whole: its id and its date of departure.
inline bool TourRead(int id, int month, int hour) {
    return id >= 0 && month >= 1 && hour >= 0;
}

}
