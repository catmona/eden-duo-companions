// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include <set>
#include <string>

#include "acnh_ahead.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

using namespace acnh::ahead;

int main() {
    CHECK(Target("ui_open", 42) == Pockets && Target("ui_open", 3) == Critters && Target("ui_open", 44) == Diy);
    CHECK(Target("ui_open", 25) == None && Target("ui_open", 1) == None && Target("cal_close", 0) == None);
    CHECK(Target("pr_f", 131000) == Check && Target("pr_f", 431000) == Turnips && Target("pr_f", 21000) == None);
    CHECK(Asks("") && Asks("main") && Asks("check") && !Asks("pockets") && !Asks("diy") && !Asks("critters"));
    CHECK(Target("coll_open", 14) == Art && Target("coll_open", 15) == Flowers && Target("coll_open", 16) == None);
    CHECK(Target("cal_open", 0) == Calendar && Target("note_open", 1) == Note);

    CHECK(Look(0, 0, false) == 0 && Look(0, 0, true) == 3 && Look(1, 0, true) == 0 && Look(2, 0, false) == 1 &&
          Look(3, 0, false) == 2 && Look(0, 21, true) == 1 && Look(0, 22, false) == 2 && Look(1, 22, false) == 0);

    CHECK(InLook("ui/card?w=10&th=@&rows=0-4", 2) == "ui/card?w=10&th=2&rows=0-4" && InLook("bg/0/all", 3) == "bg/0/all");
    CHECK(InLook("2|bg/22/all", 2) == "bg/22/all" && InLook("2|bg/22/all", 1).empty());
    for (const auto& keys : Fixed)
        for (int look = 0; look < Looks; ++look) {
            const auto list = List(static_cast<int>(&keys - Fixed.data()), look);
            CHECK(!list.empty() && list.size() <= Most && std::set<std::string>(list.begin(), list.end()).size() == list.size());
            for (const auto& k : list)
                CHECK(k.find('@') == std::string::npos && k.find('|') == std::string::npos);
        }

    CHECK(List(None, 0).empty() && List(Pages, 0).empty());
    // the last tap keeps its whole dip; the same tile again and again opens two dips after the first tap
    CHECK(OpensAt(1000, 1000) == 1133 && OpensAt(1000, 1060) == 1193 && OpensAt(1000, 1133) == 1266 && OpensAt(1000, 1900) == 1266);
    std::printf("%s\n", fails ? "FAILED" : "PASS");
    return fails ? 1 : 0;
}
