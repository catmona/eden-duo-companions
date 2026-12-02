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
#include <string>
#include <utility>
#include <vector>

#include "acnh_turnips.h"

namespace acnh::turnips {

struct PageInput {
    int now = -1;  ///< the half-day that runs, 0-11 = Mon AM .. Sat PM, -1 on Sunday
    int buy = 0;   ///< Daisy Mae's price, 0 = not known
    int owned = 0; ///< turnips the player carries
    std::array<int, 12> price{}; ///< the whole week as the save has it, 0 = not known
    bool de = false;
    std::string week; ///< "Week of Nov. 29"
};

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

    PageInput in;
    Values from, to;
    int64_t start = 0;
    int fresh = -1; ///< the bar that springs up
    bool moves = false;
};

} // namespace acnh::turnips
