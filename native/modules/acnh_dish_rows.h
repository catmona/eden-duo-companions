// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <vector>

namespace acnh::pub {

// WHY: h/patch_r1223fu31.py draws these places: a row is DishRowH high, the next one DishRowDy lower, a second line of ready dishes DishLineDy lower
constexpr int DishRowH = 64, DishRowDy = 74, DishLineDy = 52, DishRowsMax = 3, DishReadyMax = 12, DishThingsMax = 6;
constexpr int DishReadyGap = 28, DishThingGap = 22;

struct DishSpot {
    size_t k = 0;
    int x = 0, line = 0;
};

struct DishRows {
    std::vector<DishSpot> ready;
    int lines = 0;
    size_t missing = 0, left = 0;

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

/// The ready dishes (their widths) side by side in one plate, then a row for each dish that misses something: DishRowsMax lines and rows in all.
inline DishRows RowsOfDishes(const std::vector<int>& ready, size_t missing, int room) {
    DishRows out;
    const int lines = std::max(1, DishRowsMax - static_cast<int>(std::min<size_t>(missing, DishRowsMax)));
    int x = 0, line = 0;
    for (size_t k = 0; k < ready.size() && k < static_cast<size_t>(DishReadyMax); ++k) {
        if (x > 0 && x + ready[k] > room)
            x = 0, ++line;
        if (line >= lines)
            break;
        out.ready.push_back({k, x, line});
        x += ready[k] + DishReadyGap;
        out.lines = line + 1;
    }
    out.missing = std::min(missing, static_cast<size_t>(DishRowsMax - out.lines));
    out.left = ready.size() - out.ready.size() + missing - out.missing;
    return out;
}

/// Which of a row's things (their widths, picture and name) stand side by side, in their order: all, or else the shortest, as many as fit
/// beside "+2" (`more` wide).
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
