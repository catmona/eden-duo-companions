// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_turnip_page.h"

#include <cstdio>
#include <string>

using namespace acnh::turnips;

static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #__VA_ARGS__);                      \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

static std::string Price(int now, int close, bool de) {
    PageInput in;
    in.now = now;
    in.price[static_cast<size_t>(now)] = 104;
    in.hour = now % 2 ? 15 : 9;
    in.close = close;
    in.de = de;
    Page p;
    p.Set(in, 0, true);
    p.Facts(0);
    for (const auto& [k, v] : p.texts)
        if (k == "turn.f.b")
            return v;
    return "none";
}

int main() {
    CHECK(Price(0, 22, false) == "104 each till noon");
    CHECK(Price(1, 22, false) == "104 each till 10 PM");
    CHECK(Price(1, 23, false) == "104 each till 11 PM");
    CHECK(Price(1, 0, false) == "Shop closed, last price 104");
    CHECK(Price(1, -1, false) == "104 each this afternoon");
    CHECK(Price(11, 23, true) == "104 pro St\xC3\xBC" "ck bis 23 Uhr");
    CHECK(Price(11, 0, true) == "Laden zu, letzter Preis 104");
    CHECK(Price(11, -1, true) == "104 pro St\xC3\xBC" "ck am Nachmittag");
    std::printf("%s\n", fails ? "FAIL" : "acnh_turnip_page_test ok");
    return fails ? 1 : 0;
}
