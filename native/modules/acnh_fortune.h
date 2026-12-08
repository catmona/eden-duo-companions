// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Katrina's fortune guide: her words (facts txt.kat.*), when it shows, and the picture of the whole card.
// The card is event sheet 10; the single rows for another screen are ui/map/fortunerow (acnh_ui_map.cpp).
#pragma once

#include <string>

namespace acnh::fortune {

struct Word {
    const char* key;
    const char* en;
    const char* de;
};
/// f / p = fortune and purification, fp / pp their prices; 0..3 = the four kinds: n name, g good, b bad luck.
inline constexpr Word Words[] = {
    {"kat.f", "Fortune", "Wahrsagung"},
    {"kat.fp", "1,000", "1.000"},
    {"kat.p", "Purification", "Reinigung"},
    {"kat.pp", "10,000", "10.000"},
    {"kat.0.n", "Belongings", "Besitz"},
    {"kat.0.g", "Tools don't break", "Werkzeug hält ewig"},
    {"kat.0.b", "Tools break sooner", "Werkzeug bricht früher"},
    {"kat.1.n", "Money", "Geld"},
    {"kat.1.g", "More Bells", "Mehr Sternis"},
    {"kat.1.b", "Fewer Bells", "Weniger Sternis"},
    {"kat.2.n", "Health", "Gesundheit"},
    {"kat.2.g", "Food counts double", "Essen zählt doppelt"},
    {"kat.2.b", "Food counts half", "Essen zählt halb"},
    {"kat.3.n", "Friendship", "Freundschaft"},
    {"kat.3.g", "A friend gets closer", "Freund rückt näher"},
    {"kat.3.b", "A friend drifts away", "Freund geht auf Abstand"},
};

/// She is today's visitor, or the player talks to her (Harv's plaza). kat = her label in STR_SNpcName.
inline bool Here(const std::string& kat, const std::string& visitor, const std::string& partner) {
    return !kat.empty() && (visitor == kat || partner == kat);
}

} // namespace acnh::fortune
