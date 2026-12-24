// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <functional>
#include <vector>

namespace acnh::tourlist {

/// One kind's creatures as rows of cells: how tall each row is and how many names stand in it.
struct Kind {
    std::vector<int> height, names;
    int all = 0;
};

struct Sizes {
    int head = 72, band = 31, gap = 18, gap_min = 14, gap_max = 26;
    int room = 0;     ///< the height all kinds share, or each has for itself side by side
    int pool = 0;     ///< the slots of the page
    int per = 2;      ///< cells in a row
    int below = 0;    ///< what stands under the lists, with its own space above it
    int slack = 80;   ///< a page with less than this free is as tall as its room
    bool side = false;
};

struct Fill {
    int rows[3] = {};
    int gap = 0;
    int tall = 0;
};

inline int RowsH(const Kind& k, int rows, int gap) {
    int h = 0;
    for (int r = 0; r < rows; ++r)
        h += k.height[static_cast<size_t>(r)] + (r ? gap : 0);
    return h;
}

inline int NamesIn(const Kind& k, int rows) {
    int n = 0;
    for (int r = 0; r < rows; ++r)
        n += k.names[static_cast<size_t>(r)];
    return n;
}

/// `under(k, rows)` is the height of the line under a kind's rows, 0 without one. A row that shows a kind's last names goes first, then the kind with
/// the most hidden names gets the next one.
inline Fill Fit(const Kind (&kinds)[3], const Sizes& z, const std::function<int(int, int)>& under) {
    const auto tall = [&](const int (&rows)[3], int gap) {
        int sum = 0, most = 0, n = 0;
        for (int k = 0; k < 3; ++k)
            if (rows[k]) {
                const int h = z.head + RowsH(kinds[k], rows[k], gap) + under(k, rows[k]);
                sum += h, most = std::max(most, h), ++n;
            }
        const int lists = z.side ? most : sum + z.band * std::max(0, n - 1);
        return lists + (n && z.below ? z.band : 0) + z.below;
    };
    const auto names = [&](const int (&rows)[3]) { return NamesIn(kinds[0], rows[0]) + NamesIn(kinds[1], rows[1]) + NamesIn(kinds[2], rows[2]); };
    Fill best;
    int shown = -1;
    for (int gap = z.gap; gap >= z.gap_min; --gap) {
        Fill f;
        f.gap = gap;
        for (int k = 0; k < 3; ++k)
            f.rows[k] = kinds[k].height.empty() ? 0 : 1;
        for (;;) {
            int next = -1, hidden = 0;
            bool last = false;
            for (int k = 0; k < 3; ++k) {
                const int left = kinds[k].all - NamesIn(kinds[k], f.rows[k]);
                if (!f.rows[k] || f.rows[k] >= static_cast<int>(kinds[k].height.size()))
                    continue;
                const bool ends = left == kinds[k].names[static_cast<size_t>(f.rows[k])];
                if (next >= 0 && (ends != last ? last : left <= hidden))
                    continue;
                ++f.rows[k];
                if (tall(f.rows, gap) <= z.room && (f.rows[0] + f.rows[1] + f.rows[2]) * z.per <= z.pool)
                    next = k, hidden = left, last = ends;
                --f.rows[k];
            }
            if (next < 0)
                break;
            ++f.rows[next];
        }
        if (names(f.rows) > shown)
            shown = names(f.rows), best = f;
    }
    const bool all = shown == kinds[0].all + kinds[1].all + kinds[2].all;
    while ((!all || tall(best.rows, best.gap) > z.room - z.slack) && best.gap < z.gap_max && tall(best.rows, best.gap + 1) <= z.room)
        ++best.gap;
    best.tall = tall(best.rows, best.gap);
    return best;
}

}
