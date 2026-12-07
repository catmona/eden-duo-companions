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

/// `price`: Mon AM .. Sat PM, 0 = not known. `last`: last week's pattern (0-3), -1 = not known. The save keeps
/// this week's pattern only; last week's comes from the companion's own turnip book (acnh_turnip_book.h). Known,
/// the odds before the first price are the game's week-to-week table row for it; unknown, the long-run ones.
Forecast Predict(int buy, const std::array<int, 12>& price, int last = -1);

/// The game's week-to-week table (the disassembled turnip code Turnip Prophet uses): this week's odds of each
/// Pattern, in percent, after last week's pattern `last` (0-3).
const std::array<int, 4>& Transition(int last);

} // namespace acnh::turnips
