// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>

namespace acnh::diy {

/// The recipe card beside the list: its facts one under the other, then the materials, which share what is left down to Foot.
inline constexpr int FactsY = 562, FactDy = 36, Foot = 1036, Left = 706, Width = 492, Most = 6;
inline constexpr int LabelBase = 680, PlatesBase = 712, CellX = 952, CellY = 800, Canvas = 364;
/// A row this high has room for "You have 5" under the name.
inline constexpr int TwoLines = 74;

struct Cell {
    int x = 0, y = 0;
};
struct Panel {
    int down = 0;   ///< how far the label and the plates stand from their place with three facts
    int high = 0;   ///< all plates together
    int cols = 1, gap = 8, plate = 0;
    int tiles = 0, tall = 0, rows = 0; ///< one of them is the number of materials
    std::array<Cell, Most> cell{};     ///< the middle of each plate, from CellX and CellY
};

constexpr Panel Place(int facts, int materials) {
    Panel p;
    const int n = std::clamp(materials, 0, Most);
    p.down = FactsY + FactDy * facts + 10 - LabelBase;
    const int top = PlatesBase + p.down;
    p.high = Foot - top;
    if (n == 0)
        return p;
    p.cols = n <= 2 ? n : 1;
    p.gap = n <= 3 ? 8 : n == 4 ? 6 : 4;
    const int rows = n <= 2 ? 1 : n;
    p.plate = (p.high - (rows - 1) * p.gap) / rows;
    (n <= 2 ? p.tiles : p.plate >= TwoLines ? p.tall : p.rows) = n;
    const int wide = (Width - (p.cols - 1) * p.gap) / p.cols;
    for (int k = 0; k < n; ++k) {
        const int col = n <= 2 ? k : 0, row = n <= 2 ? 0 : k;
        p.cell[static_cast<size_t>(k)] = {Left + col * (wide + p.gap) + wide / 2 - CellX, top + row * (p.plate + p.gap) + p.plate / 2 - CellY};
    }
    return p;
}

}
