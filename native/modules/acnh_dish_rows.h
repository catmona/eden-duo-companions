// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace acnh::pub {

struct DishRows {
    int cols = 3;
    std::vector<size_t> shown;
};

template <class Fits>
DishRows RowsOfDishes(size_t n, const Fits& fits) {
    constexpr size_t Threes = 6, Twos = 4;
    DishRows out;
    size_t first = 0;
    for (size_t k = 0; k < n && first == k && k < Twos; ++k)
        first += fits(k) ? 1 : 0;
    if (first == std::min(n, Twos))
        for (size_t k = 0; k < n && out.shown.size() < Threes; ++k)
            if (k < first || fits(k))
                out.shown.push_back(k);
    if (out.shown.size() == n || out.shown.size() > Twos)
        return out;
    out.cols = 2;
    out.shown.clear();
    for (size_t k = 0; k < std::min(n, Twos); ++k)
        out.shown.push_back(k);
    return out;
}

}
