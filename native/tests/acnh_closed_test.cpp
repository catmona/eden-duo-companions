// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>

#include "acnh_closed.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    constexpr uint32_t Shop = 1u << 12, Label = 1u << 10;
    {
        acnh::ClosedPages c;
        c.Step(Shop);
        c.Close();
        CHECK(c.Is(12) && !c.Is(10));
        c.Step(Shop | Label);
        CHECK(c.Is(12) && !c.Is(10));
        c.Step(Shop);
        CHECK(c.Is(12));
        c.Step(0);
        c.Step(Shop);
        CHECK(!c.Is(12));
    }
    {
        acnh::ClosedPages c;
        c.Step(Shop | Label);
        c.Close();
        CHECK(c.Is(12) && c.Is(10));
        c.Step(Shop);
        CHECK(c.Is(12) && !c.Is(10));
        c.Step(Shop | Label);
        CHECK(!c.Is(10));
    }
    {
        acnh::ClosedPages c;
        c.Step(Shop, false);
        c.Close();
        CHECK(c.Is(12));
        c.Step(0, false);
        CHECK(c.Is(12));
        c.Step(Shop);
        CHECK(c.Is(12));
        c.Step(0);
        CHECK(!c.Is(12));
    }
    std::printf(fails ? "closed: %d FAIL\n" : "closed: ok\n", fails);
    return fails ? 1 : 0;
}
