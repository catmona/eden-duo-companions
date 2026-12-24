// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_diy_panel.h"

#include <cstdio>

static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL %s:%d %s (facts %d materials %d)\n", __FILE__, __LINE__, #__VA_ARGS__, facts, n); \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    using namespace acnh::diy;
    for (int facts = 1; facts <= 4; ++facts)
        for (int n = 1; n <= Most; ++n)
            for (const int second : {1, 2})
                for (const bool lack : {false, true}) {
                    std::array<int, Most> lines{1, 1, 1, 1, 1, 1};
                    lines[static_cast<size_t>(n - 1)] = second;
                    const Panel p = Place(facts, n, lines, lack);
                    const Form& f = FormOf(n);
                    const int top = PlatesBase + p.down, facts_end = FactsY + FactDy * (FactRows(facts) - 1) + FactH;
                    CHECK(p.tiles + p.tall + p.rows == n);
                    CHECK(LabelBase + p.down - facts_end == LabelAir);
                    CHECK(top + p.high == Foot && p.high <= Canvas);
                    const int foot = (lack ? f.pill : 0) + f.below;
                    for (int k = 0; k < n; ++k) {
                        const Cell c = p.cell[static_cast<size_t>(k)];
                        const int row = k / p.cols, plate = top + row * (p.plate + Gap);
                        const int name = CellY + c.name + f.icon + IconAir, below = CellY + c.below + f.icon + IconAir + f.line;
                        CHECK(CellY + c.y >= plate + 10);
                        CHECK(name >= CellY + c.y + f.icon + IconAir);
                        CHECK(name + f.line * lines[static_cast<size_t>(k)] <= below);
                        CHECK(below + foot <= plate + p.plate - 10);
                        CHECK(k % p.cols == 0 || (c.y == p.cell[static_cast<size_t>(k - 1)].y && c.below == p.cell[static_cast<size_t>(k - 1)].below));
                        const int wide = (Width - (p.cols - 1) * Gap) / p.cols;
                        CHECK(CellX + c.x - wide / 2 >= Left && CellX + c.x + wide / 2 <= Left + Width);
                        CHECK(f.room + 16 <= wide);
                    }
                }
    const Panel five = Place(4, 5, {1, 1, 1, 1, 1}, true);
    int facts = 4, n = 5;
    CHECK(five.cell[3].x + five.cell[4].x == five.cell[0].x + five.cell[2].x);
    std::printf(fails ? "FAIL %d\n" : "PASS acnh_diy_panel\n", fails);
    return fails != 0;
}
