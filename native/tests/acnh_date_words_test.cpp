// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_date_words.h"

#include <cstdio>
#include <string>

static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #__VA_ARGS__);                      \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    using acnh::Lang;
    using namespace acnh::dates;
    const auto none = [](const char*, const char*, const char* en) { return std::string{en}; };
    const auto game = [](const char* path, const char* lab, const char*) { return std::string{path} == "LayoutMsg/MenuBookDetail" && std::string{lab} == "0212" ? std::string{"Déc."} : std::string{"?"}; };
    CHECK(Day(Lang::USen, none, 5, 5) == "May 5");
    CHECK(Day(Lang::EUen, none, 6, 5) == "June 5");
    CHECK(Day(Lang::USfr, game, 12, 14) == "14 déc.");
    CHECK(Day(Lang::EUfr, game, 12, 1) == "1er déc.");
    CHECK(Day(Lang::EUde, game, 12, 14) == "14. Déc.");
    CHECK(Day(Lang::JPja, game, 12, 14) == "12月14日");
    CHECK(Month(Lang::EUfr, game, 12) == "Déc." && Month(Lang::JPja, game, 7) == "7月");
    std::printf(fails ? "FAIL %d\n" : "PASS acnh_date_words\n", fails);
    return fails != 0;
}
