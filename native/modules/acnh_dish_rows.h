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
constexpr int DishReadyGap = 28, DishThingGap = 22, DishPicGap = 14;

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

struct DishLack {
    int makes = 0, units = 0;
    size_t kinds = 0;

    bool Before(const DishLack& o) const {
        return makes != o.makes ? makes > o.makes : units != o.units ? units < o.units : kinds < o.kinds;
    }
};

struct DishThing {
    int full = 0, bare = 0;
    bool first = false;
};

struct DishThings {
    std::vector<size_t> named, bare;
    size_t left = 0;
};

inline DishThings ThingsOfDish(const std::vector<DishThing>& things, int room, int more) {
    size_t shown = things.size();
    std::vector<char> named(shown, 0);
    const auto wide = [&] {
        int x = shown < things.size() ? more : 0, end = 0;
        for (size_t k = 0; k < shown; ++k) {
            const int gap = named[k] ? DishThingGap : DishPicGap;
            x += (named[k] ? things[k].full : things[k].bare) + gap;
            end = named[k] ? end : DishPicGap;
        }
        return x - (shown < things.size() || shown == 0 ? 0 : end ? end : DishThingGap);
    };
    while (shown > 0 && wide() > room)
        --shown;
    std::vector<size_t> order(shown);
    std::iota(order.begin(), order.end(), size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return things[a].first != things[b].first ? things[a].first : things[a].full - things[a].bare < things[b].full - things[b].bare;
    });
    for (const size_t k : order)
        if (named[k] = 1; wide() > room)
            named[k] = 0;
    DishThings out;
    out.left = things.size() - shown;
    for (size_t k = 0; k < shown; ++k)
        (named[k] ? out.named : out.bare).push_back(k);
    return out;
}

}
