// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The turnips page: what its chart, its four pattern cards and the sell card show, and their motion
// when a new price is out. No game memory and no drawing in here; the forecast is acnh_turnips.h.
//
// Prices after the current half-day go into the turn.t.* facts and turn.later only ("True prices", a
// switch that starts off). Nothing else in here may depend on them.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "acnh_turnips.h"

namespace acnh::turnips {

/// One past week from the turnip book (acnh_turnip_book.h), for the Past weeks card.
struct PastWeek {
    std::string week;   ///< "Week of Nov. 29"
    int64_t count = 0;  ///< the most turnips seen in the pockets
    int buy = 0;        ///< Daisy Mae's price, 0 = not seen
    int best = 0;       ///< the best price a sale was seen at, 0 = no sale seen
    int half = -1;      ///< its half-day, 0-11
    int64_t profit = 0; ///< what the sales made over the buy price
};

struct PageInput {
    int now = -1;  ///< the half-day that runs, 0-11 = Mon AM .. Sat PM, -1 on Sunday
    int buy = 0;   ///< Daisy Mae's price, 0 = not known
    int owned = 0; ///< turnips the player carries
    int stored = -1; ///< turnips in home storage (the save's ItemChest, save11c C6), -1 = storage not read
    int Held() const { return owned + (stored > 0 ? stored : 0); } ///< pockets and storage
    std::array<int, 12> price{}; ///< the whole week as the save has it, 0 = not known
    bool de = false;
    std::string week; ///< "Week of Nov. 29"
    int hour = 0;         ///< the game's hour, 0-23
    std::string spoil;    ///< "Sun. Dec. 13, 5 AM": when the turnips bought this week spoil
    int last = -1;           ///< last week's pattern from the turnip book, -1 = not seen
    std::vector<PastWeek> past; ///< the turnip book's last weeks, newest first, at most 3
    /// width in px of a text at a text_scale (the runtime's measure); null = a guess
    std::function<int(const std::string&, int)> width;
};

/// v5 chart heights (pilot3 turnips.png): before the first price and with prices out
constexpr int ShortHigh = 150, TallHigh = 222;
/// the odds bar: its width and the space a label needs around it
constexpr int OddsW = 1092, OddsPad = 28;

class Page {
public:
    /// `still`: show the new values at once (the page was not on the screen).
    void Set(const PageInput& next, int64_t ms, bool still);
    bool Moving(int64_t ms) const;
    /// Fills `ints` and `texts` for this moment.
    void Facts(int64_t ms);

    std::vector<std::pair<std::string, int64_t>> ints;
    std::vector<std::pair<std::string, std::string>> texts;

private:
    struct Values {
        std::array<double, 12> lo{}, hi{};
        std::array<double, 4> percent{};
        double sell = 0, profit = 0, top = 600; ///< top: the chart's highest line
    };
    Values At(int64_t ms) const;
    void V5(const Values& v); ///< the v5 page's facts: turn.wk, the odds bar turn.o.*, the fact cards turn.f.*

    PageInput in;
    Values from, to;
    bool has_price = false; ///< a price of this week is out: the tall chart with bars and bands
    bool fits = true;       ///< the prices so far fit one of the four patterns (Predict ok)
    int64_t start = 0;
    int fresh = -1; ///< the bar that springs up
    bool moves = false;
};

} // namespace acnh::turnips
