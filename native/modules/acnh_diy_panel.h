// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>

namespace acnh::diy {

inline constexpr int FactsY = 566, FactDy = 46, FactH = 38, FactsPerRow = 2, FactRoom = 198;
inline constexpr int Foot = 1036, Left = 706, Width = 492, Most = 6, Gap = 8;
inline constexpr int IconAir = 8, LabelAir = 18, LabelBase = 680, PlatesBase = 712, CellX = 952, CellY = 800, Canvas = 384;

struct Form {
    int icon, name_px, line, room;
    int below, pill;
};
inline constexpr Form Wide{96, 34, 38, 226, 62, 40}, Tall{96, 26, 30, 142, 62, 40}, SmallWide{56, 20, 22, 226, 32, 0}, Small{56, 20, 22, 142, 32, 0};

constexpr const Form& FormOf(int materials) {
    return materials <= 2 ? Wide : materials == 3 ? Tall : materials == 4 ? SmallWide : Small;
}

struct Cell {
    int x = 0, y = 0;
    int name = 0, below = 0;
};
struct Panel {
    int down = 0, high = 0;
    int cols = 1, plate = 0;
    int tiles = 0, tall = 0, rows = 0;
    std::array<Cell, Most> cell{};
};

constexpr int FactRows(int slots) {
    return (std::max(slots, 1) + FactsPerRow - 1) / FactsPerRow;
}

constexpr Panel Place(int slots, int materials, const std::array<int, Most>& lines, bool lack) {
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
    (n <= 2 ? p.tiles : n == 3 ? p.tall : p.rows) = n;
    const Form& f = FormOf(n);
    int most = 1;
    for (int k = 0; k < n; ++k)
        most = std::max(most, lines[static_cast<size_t>(k)]);
    const int stack = f.icon + IconAir + f.line * most + f.below + (lack ? f.pill : 0);
    const int wide = (Width - (p.cols - 1) * Gap) / p.cols;
    for (int k = 0; k < n; ++k) {
        const int row = k / p.cols, in_row = std::min(p.cols, n - row * p.cols);
        const int left = Left + (Width - in_row * wide - (in_row - 1) * Gap) / 2;
        Cell& c = p.cell[static_cast<size_t>(k)];
        c.x = left + k % p.cols * (wide + Gap) + wide / 2 - CellX;
        c.y = top + row * (p.plate + Gap) + (p.plate - stack) / 2 - CellY;
        c.name = c.y + (most - lines[static_cast<size_t>(k)]) * f.line / 2;
        c.below = c.y + (most - 1) * f.line;
    }
    return p;
}

}
