// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>

namespace acnh::diy {

inline constexpr int FactsY = 566, FactDy = 46, FactH = 38, FactsPerRow = 2, FactRoom = 198;
inline constexpr int Foot = 1036, Left = 706, Width = 492, Most = 6, Gap = 8;
inline constexpr int Air = 10, IconAir = 8, LabelAir = 18, LabelBase = 680, PlatesBase = 712, CellX = 952, CellY = 800, Canvas = 384;

struct Size {
    int px, line, lines;
};
struct Form {
    int icon, tight, room, below;
    int have_px, have_room;
    Size name, small;
};
inline constexpr Form Solo{130, 130, 460, 98, 26, 268, {44, 52, 1}, {34, 40, 2}};
inline constexpr Form Wide{128, 128, 226, 72, 20, 198, {34, 40, 2}, {26, 30, 3}};
inline constexpr Form Tall{116, 116, 142, 70, 20, 138, {26, 30, 2}, {20, 22, 3}};
inline constexpr Form SmallWide{56, 56, 226, 32, 20, 92, {20, 22, 2}, {0, 0, 0}};
inline constexpr Form Small{56, 38, 142, 32, 20, 92, {20, 22, 2}, {20, 22, 3}};
// WHY: the workbench page draws the names and "You have" of one to six materials this wide (the third column of five and six is narrower), a name as small as this before it is cut
inline constexpr std::array<int, Most> BenchRoom{1132, 520, 345, 247, 253, 253}, BenchName{34, 26, 34, 26, 26, 26};
inline constexpr int BenchThird = 235;

constexpr int BenchRoomAt(int materials, int place) {
    return materials > 4 && place % 3 == 2 ? BenchThird : BenchRoom[static_cast<size_t>(std::clamp(materials, 1, Most) - 1)];
}

constexpr const Form& FormOf(int materials) {
    return materials <= 1 ? Solo : materials == 2 ? Wide : materials == 3 ? Tall : materials == 4 ? SmallWide : Small;
}

struct Cell {
    int x = 0, y = 0;
    int name = 0, below = 0;
};
struct Panel {
    int down = 0, high = 0;
    int cols = 1, plate = 0, icon = 0;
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
    const auto longest = [&](int from, int to) { return *std::max_element(names.begin() + from, names.begin() + to); };
    p.icon = f.icon + IconAir + longest(0, n) + f.below + 2 * Air <= p.plate ? f.icon : f.tight;
    for (int k = 0; k < n; ++k) {
        const int row = k / p.cols, first = row * p.cols, in_row = std::min(p.cols, n - first);
        const int most = longest(first, first + in_row), stack = p.icon + IconAir + most + f.below;
        const int left = Left + (Width - in_row * wide - (in_row - 1) * Gap) / 2;
        Cell& c = p.cell[static_cast<size_t>(k)];
        c.x = left + k % p.cols * (wide + Gap) + wide / 2 - CellX;
        c.y = top + row * (p.plate + Gap) + (p.plate - stack) / 2 - CellY;
        c.below = c.y + p.icon - f.icon + most;
        c.name = c.below - names[static_cast<size_t>(k)];
    }
    return p;
}

}
