// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <vector>

namespace acnh::pub {

// WHY: the package's manifest draws these places: a row is DishRowH high, the next one DishRowDy lower, a second line of ready dishes DishLineDy lower
constexpr int DishRowH = 66, DishRowDy = 76, DishLineDy = 52, DishRowsMax = 3, DishReadyMax = 12, DishThingsMax = 6;
constexpr int DishReadyGap = 28, DishThingGap = 22;

struct DishSpot {
    size_t k = 0;
    int x = 0, line = 0;
};

struct DishRows {
    std::vector<DishSpot> ready;
    int lines = 0, ready_end = 0;
    size_t missing = 0, ready_left = 0, missing_left = 0;

    int ReadyH() const {
        return lines > 0 ? DishRowH + (lines - 1) * DishLineDy : 0;
    }
    int MissingY() const {
        return lines > 0 ? ReadyH() + DishRowDy - DishRowH : 0;
    }
    int Height() const {
        return missing > 0 ? MissingY() + DishRowH + (static_cast<int>(missing) - 1) * DishRowDy : ReadyH();
    }
};

inline std::vector<int> DishColumns(const std::vector<int>& ready, size_t shown, size_t cols) {
    std::vector<int> at(cols, 0), wide(cols, 0);
    for (size_t k = 0; k < shown; ++k)
        wide[k % cols] = std::max(wide[k % cols], ready[k]);
    for (size_t c = 1; c < cols; ++c)
        at[c] = at[c - 1] + wide[c - 1] + DishReadyGap;
    at.push_back(at.back() + wide.back());
    return at;
}

inline DishRows RowsOfDishes(const std::vector<int>& ready, size_t missing, int room, int more) {
    DishRows out;
    const size_t lines = static_cast<size_t>(DishRowsMax) - std::min<size_t>(missing, DishRowsMax - 1);
    const size_t most = std::min(ready.size(), static_cast<size_t>(DishReadyMax));
    for (size_t cols = most; cols > 0; --cols) {
        size_t shown = std::min(most, cols * lines);
        const auto at = DishColumns(ready, shown, cols);
        if (cols > 1 && at.back() > room)
            continue;
        const auto end = [&] { return at[(shown - 1) % cols] + ready[shown - 1]; };
        while (shown > 1 && shown < ready.size() && end() + DishReadyGap + more > room)
            --shown;
        for (size_t k = 0; k < shown; ++k)
            out.ready.push_back({k, at[k % cols], static_cast<int>(k / cols)});
        out.lines = static_cast<int>((shown - 1) / cols) + 1;
        out.ready_end = end();
        break;
    }
    out.missing = std::min(missing, static_cast<size_t>(DishRowsMax - out.lines));
    out.ready_left = ready.size() - out.ready.size();
    out.missing_left = missing - out.missing;
    return out;
}

inline std::vector<size_t> ThingsThatFit(const std::vector<int>& things, int room, int more) {
    std::vector<size_t> out(things.size());
    std::iota(out.begin(), out.end(), size_t{0});
    int all = 0;
    for (const int w : things)
        all += w + DishThingGap;
    if (all - DishThingGap <= room)
        return out;
    std::stable_sort(out.begin(), out.end(), [&](size_t a, size_t b) { return things[a] < things[b]; });
    size_t n = 0;
    for (int x = 0; n < out.size() && x + things[out[n]] + DishThingGap + more <= room; ++n)
        x += things[out[n]] + DishThingGap;
    out.resize(n);
    std::sort(out.begin(), out.end());
    return out;
}

}
