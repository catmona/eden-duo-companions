// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>

namespace acnh::diy {

inline constexpr int FactsY = 566, FactDy = 46, FactH = 38, FactsPerRow = 2, FactRoom = 198;
inline constexpr int Foot = 1036, Left = 706, Width = 492, Most = 6, Gap = 8;
inline constexpr int IconAir = 8, LabelAir = 18, LabelBase = 680, PlatesBase = 712, CellX = 952, CellY = 800, Canvas = 384;

struct Size {
    int px, line, lines;
};
struct Form {
    int icon, room, below;
    int have_px, have_room;
    Size name, small;
};
inline constexpr Form Solo{130, 460, 98, 26, 268, {44, 52, 1}, {34, 40, 2}}, Wide{128, 226, 72, 20, 198, {34, 40, 2}, {26, 30, 3}},
    Tall{116, 142, 70, 20, 138, {26, 30, 2}, {20, 22, 3}}, SmallWide{56, 226, 32, 0, 0, {20, 22, 2}, {}}, Small{56, 150, 32, 0, 0, {20, 22, 2}, {20, 22, 3}};

constexpr const Form& FormOf(int materials) {
    return materials <= 1 ? Solo : materials == 2 ? Wide : materials == 3 ? Tall : materials == 4 ? SmallWide : Small;
}

/// y: the icon's place; below: the end of the name (names holds the height of each).
struct Cell {
    int x = 0, y = 0;
    int below = 0;
};
struct Panel {
    int down = 0, high = 0;
    int cols = 1, plate = 0;
    int solo = 0, tiles = 0, tall = 0, rows = 0;
    std::array<Cell, Most> cell{};
};

constexpr int FactRows(int slots) {
    return (std::max(slots, 1) + FactsPerRow - 1) / FactsPerRow;
}

constexpr Panel Place(int slots, int materials, const std::array<int, Most>& names) {
    Panel p;
    const int n = std::clamp(materials, 0, Most);
    p.down = FactsY + FactDy * (FactRows(slots) - 1) + FactH + LabelAir - LabelBase;
    const int top = PlatesBase + p.down;
    p.high = Foot - top;
    if (n == 0)
        return p;
    p.cols = n <= 3 ? n : n == 4 ? 2 : 3;
    const int rows = (n + p.cols - 1) / p.cols;
    p.plate = (p.high - (rows - 1) * Gap) / rows;
    (n == 1 ? p.solo : n == 2 ? p.tiles : n == 3 ? p.tall : p.rows) = n;
    const Form& f = FormOf(n);
    const int wide = (Width - (p.cols - 1) * Gap) / p.cols;
    for (int k = 0; k < n; ++k) {
        const int row = k / p.cols, in_row = std::min(p.cols, n - row * p.cols);
        const int name = names[static_cast<size_t>(k)], stack = f.icon + IconAir + name + f.below;
        const int left = Left + (Width - in_row * wide - (in_row - 1) * Gap) / 2;
        Cell& c = p.cell[static_cast<size_t>(k)];
        c.x = left + k % p.cols * (wide + Gap) + wide / 2 - CellX;
        c.y = top + row * (p.plate + Gap) + (p.plate - stack) / 2 - CellY;
        c.below = c.y + name;
    }
    return p;
}

}
