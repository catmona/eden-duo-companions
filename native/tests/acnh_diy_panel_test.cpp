// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_diy_panel.h"

#include <cstdio>
#include <utility>
#include <vector>

static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL %s:%d %s (facts %d materials %d)\n", __FILE__, __LINE__, #__VA_ARGS__, facts, n); \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

static std::vector<std::pair<acnh::diy::Size, int>> Heights(const acnh::diy::Form& f) {
    std::vector<std::pair<acnh::diy::Size, int>> out;
    for (const acnh::diy::Size& s : {f.name, f.small})
        for (int k = 1; k <= s.lines; ++k)
            out.emplace_back(s, k);
    return out;
}

int main() {
    using namespace acnh::diy;
    for (int facts = 1; facts <= 4; ++facts)
        for (int n = 1; n <= Most; ++n)
            for (const auto& [size, second] : Heights(FormOf(n))) {
                const Form& f = FormOf(n);
                std::array<int, Most> names;
                names.fill(f.name.line);
                names[static_cast<size_t>(n - 1)] = second * size.line;
                const Panel p = Place(facts, n, names);
                const int top = PlatesBase + p.down, facts_end = FactsY + FactDy * (FactRows(facts) - 1) + FactH;
                CHECK(p.solo + p.tiles + p.tall + p.rows == n);
                CHECK(LabelBase + p.down - facts_end == LabelAir);
                CHECK(top + p.high == Foot && p.high <= Canvas);
                for (int k = 0; k < n; ++k) {
                    const Cell c = p.cell[static_cast<size_t>(k)];
                    const int row = k / p.cols, plate = top + row * (p.plate + Gap);
                    const int own = names[static_cast<size_t>(k)], name = CellY + c.name + f.icon + IconAir, below = CellY + c.below + f.icon + IconAir;
                    CHECK(CellY + c.y >= plate + 10);
                    CHECK(name >= CellY + c.y + p.icon + IconAir);
                    CHECK(name + own == below);
                    CHECK(below + f.below <= plate + p.plate - 10);
                    CHECK(k % p.cols == 0 || (c.y == p.cell[static_cast<size_t>(k - 1)].y && c.below == p.cell[static_cast<size_t>(k - 1)].below));
                    CHECK(p.icon == f.icon || f.icon + IconAir + second * size.line + f.below > p.plate - 20);
                    const int above = CellY + c.y - plate, under = plate + p.plate - below - f.below;
                    CHECK(above == under || above + 1 == under);
                    const int wide = (Width - (p.cols - 1) * Gap) / p.cols;
                    CHECK(CellX + c.x - wide / 2 >= Left && CellX + c.x + wide / 2 <= Left + Width);
                    CHECK(f.room + 16 <= wide);
                }
            }
    const Panel five = Place(4, 5, {22, 22, 22, 22, 22});
    int facts = 4, n = 5;
    CHECK(five.cell[3].x + five.cell[4].x == five.cell[0].x + five.cell[2].x);
    std::printf(fails ? "FAIL %d\n" : "PASS acnh_diy_panel\n", fails);
    return fails != 0;
}
