// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

namespace acnh::miles_pill {

// WHY: the device draws text up to 6% wider than measured
inline constexpr double DeviceWide = 1.06;
inline constexpr int Plate = 168; ///< the narrowest pill (nmp.hd.k == 0)
inline constexpr int Step = 12;   ///< each tier widens the pill by this
inline constexpr int Pad = 12;    ///< room each side of the pill's word
inline constexpr int Gap = 12;    ///< room between the pill and the balance
inline constexpr int Right = 384; ///< the header's right edge, from the pill's left
inline constexpr int MaxK = 18;

/// Width in px of text measured at `w` (widths.Measure units) drawn at the header's size, as the device draws it.
inline double Drawn(int w) {
    return w * 5 / 10.0 * DeviceWide;
}

/// The pill tier (nmp.hd.k) whose plate holds a word measured at `word_w` with Pad a side.
inline int Tier(int word_w) {
    return std::clamp(static_cast<int>(std::ceil((Drawn(word_w) + 2 * Pad - Plate) / Step)), 0, MaxK);
}

/// Tier `k`'s pill leaves Gap before a balance measured at `balance_w` (0: no balance shown).
inline bool Room(int k, int balance_w) {
    return balance_w == 0 || Plate + Step * k + Gap + Drawn(balance_w) <= Right;
}

}
