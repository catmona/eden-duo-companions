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
    for (int facts = 2; facts <= 5; ++facts)
        for (int n = 1; n <= Most; ++n) {
            const Panel p = Place(facts, n);
            const int top = PlatesBase + p.down;
            CHECK(p.tiles + p.tall + p.rows == n);
            CHECK(top - 32 >= FactsY + facts * FactDy);
            CHECK(top + p.high == Foot && p.high <= Canvas);
            const Cell last = p.cell[static_cast<size_t>(n - 1)];
            const int end = CellY + last.y + p.plate / 2;
            CHECK(end <= Foot && end >= Foot - 8);
            CHECK(CellY + p.cell[0].y - p.plate / 2 >= top);
            CHECK(p.plate >= (p.tiles ? 250 : p.tall ? RowOfTwoLines : 36));
            for (int k = 1; k < n; ++k) {
                const Cell a = p.cell[static_cast<size_t>(k - 1)], b = p.cell[static_cast<size_t>(k)];
                CHECK(p.tiles ? b.x > a.x && b.y == a.y : b.x == a.x && b.y - a.y == p.plate + p.gap);
            }
        }
    std::printf(fails ? "FAIL %d\n" : "PASS acnh_diy_panel\n", fails);
    return fails != 0;
}
