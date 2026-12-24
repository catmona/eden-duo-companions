// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace acnh::critday {

/// Critters still to catch: out now, out later today, or first out tomorrow; hours(i, mo) is
/// critter i's 24-bit mask. WHY: on a month's last day tomorrow is in the next month, so its list
/// takes next month's hours (none: left out)
struct Split {
    std::vector<std::pair<int, uint32_t>> now, later, tomorrow;
    int this_month = 0;
};

template <class Hours>
Split Classify(const std::vector<int>& todo, int mo, int h, bool last_day, Hours hours) {
    Split out;
    const int next = mo % 12 + 1;
    for (const int i : todo) {
        const uint32_t m = hours(i, mo);
        if (m) {
            ++out.this_month;
            if ((m >> h) & 1) {
                out.now.push_back({i, m});
                continue;
            }
            if ((m & 0xffffff) >> (h + 1)) {
                out.later.push_back({i, m});
                continue;
            }
        }
        const uint32_t t = last_day ? hours(i, next) : m;
        if (t)
            out.tomorrow.push_back({i, t});
    }
    return out;
}

struct Card {
    static constexpr int Rows = 7;
    int at = -1, asked = -1;
    bool listed = false;
    int rows[Rows] = {-1, -1, -1, -1, -1, -1, -1};

    void Open(int row) {
        const bool some = row >= 0 && row < Rows;
        at = some && listed ? rows[row] : -1;
        asked = some && !listed ? row : -1;
    }
    void NewList() {
        *this = {};
    }
    void Listed() {
        listed = true;
        if (asked >= 0)
            at = rows[asked];
        asked = -1;
    }

    void Step(const std::vector<int>& todo) {
        if (at >= 0 && std::find(todo.begin(), todo.end(), at) == todo.end())
            at = -1;
    }
};

constexpr double DotAt(int h, int i) {
    return 4 + (h - 8) / 4.0 * (1.5 + 1.5 * i);
}

constexpr unsigned UnderNow(double x, double wide, int h) {
    unsigned bits = 0;
    for (int i = 0; i < 3; ++i) {
        const double l = x - DotAt(h, i), r = wide - x - DotAt(h, i);
        bits |= (l > -5 && l < 5 ? 1u : 0u) << i | (r > -5 && r < 5 ? 1u : 0u) << (3 + i);
    }
    return bits;
}

} // namespace acnh::critday
