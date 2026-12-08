// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
// acnh_remake.h: the STR_Remake_BodyColor labels of one item. Build: cl /std:c++20 /EHsc /I native/modules
//   native/modules/acnh_remake_test.cpp

#include <cstdio>

#include "acnh_remake.h"

static int fails = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                    \
            ++fails;                                                                                                   \
        }                                                                                                              \
    } while (0)

int main() {
    using acnh::RemakeColourIndex;
    CHECK(RemakeColourIndex("Basket_14542_0", 14542) == 0);
    CHECK(RemakeColourIndex("Basket_14542_3", 14542) == 3);
    CHECK(RemakeColourIndex("Bromide_06426_7", 6426) == 7);
    CHECK(RemakeColourIndex("Bromide_06426_7", 14542) == -1); // another item
    CHECK(RemakeColourIndex("Bromide_06426_7", 642) == -1);   // id is 5 digits, not a substring
    CHECK(RemakeColourIndex("Bromide_06426_x", 6426) == -1);
    CHECK(RemakeColourIndex("Bromide_06426_", 6426) == -1);
    CHECK(RemakeColourIndex("_06426_1", 6426) == -1);         // no kind before the id
    CHECK(RemakeColourIndex("0000_01", 0) == -1);             // BodyColorCommon labels are not per item
    std::printf("remake %s\n", fails ? "FAIL" : "ok");
    return fails ? 1 : 0;
}
