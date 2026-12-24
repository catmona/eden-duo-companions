// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include "acnh_stack_key.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    using acnh::StackKey;
    CHECK(StackKey(100, 7, "DIYRecipe") != StackKey(100, 9, "DIYRecipe"));
    CHECK(StackKey(100, 7, "DIYRecipe") == StackKey(100, 0x50007, "DIYRecipe"));
    CHECK(StackKey(100, 7, "Apple") == StackKey(100, 9, "Apple"));
    CHECK(StackKey(100, 7, "Apple") != StackKey(101, 7, "Apple"));
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
