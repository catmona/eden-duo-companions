// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_pics_log.h"

#include <cstdio>

int main() {
    int bad = 0;
    const auto is = [&](std::string_view key, std::string_view want) {
        if (const std::string got = acnh::pics::Name(key); got != want) {
            std::printf("FAIL %s: %s\n", std::string{key}.c_str(), got.c_str());
            ++bad;
        }
    };
    is("ui/diy/card/458?w=144&made=1&can=1&sel=1&th=3", "ui/diy/card/#?w=144&th=3");
    is("icon/item/3539?s=44&trim=1", "icon/item/#?s=44");
    is("icon/npc/abc?s=44&th=0", "icon/npc/#?s=44&th=0");
    is("photo/abc/x?w=10", "photo/#/#?w=10");
    is("map/house/a?s=128", "map/house/#?s=128");
    is("ui/card?w=1192&h=576&c=fefbea&r=28&th=0&rows=0-57", "ui/card?w=1192&h=576&th=0&rows=0-57");
    is("bg/0/all", "bg/#/all");
    is("ui/today/passport?m=9&d=25&w=588&h=238", "ui/today/passport?w=588&h=238");
    is("ui/arrow", "ui/arrow");
    if (acnh::pics::Line(12345, 23400, "drawn", 144, 209, "ui/diy/card/4?w=144") != "acnh pics: began 12345 took 23.4 ms drawn 144x209 ui/diy/card/#?w=144") {
        std::printf("FAIL line\n");
        ++bad;
    }
    std::printf(bad ? "PICS LOG FAIL %d\n" : "PICS LOG PASS\n", bad);
    return bad != 0;
}
