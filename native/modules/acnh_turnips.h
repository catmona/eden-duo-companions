// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Turnip forecast: how likely each of the four price patterns is, and how low and how high every
// half-day can still be, from the buy price and the selling prices that were already out. It is never
// given the saved pattern or a later price. No game memory and no drawing in here.
//
// Every pattern has a few shapes (where its peak or its falls lie). For each shape the known prices are
// walked from Monday to Saturday: how well they fit weighs the shape, what they leave possible for the
// price rate bounds the coming half-days. 72 shapes in all.
#pragma once

#include <array>

namespace acnh::turnips {

enum Pattern { Fluctuating = 0, LargeSpike = 1, Decreasing = 2, SmallSpike = 3 };

struct Forecast {
    /// false: no buy price, or prices that fit no pattern (a price set by hand). `percent` then holds
    /// the odds of any week and there are no ranges.
    bool ok = false;
    std::array<int, 4> percent{};   ///< by Pattern, adds up to 100; a possible pattern has at least 1
    std::array<int, 12> lo{}, hi{}; ///< Mon AM .. Sat PM, 0 = no range
};

/// `price`: Mon AM .. Sat PM, 0 = not known. The week before is not known: the save keeps one pattern
/// only, this week's, so the odds before the first price are the long-run ones.
Forecast Predict(int buy, const std::array<int, 12>& price);

} // namespace acnh::turnips
