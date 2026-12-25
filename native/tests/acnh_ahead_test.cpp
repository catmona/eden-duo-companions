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
    CHECK(Target("coll_open", 14) == Art && Target("coll_open", 15) == Flowers && Target("coll_open", 17) == Pg2);
    CHECK(Target("cal_open", 0) == Calendar && Target("note_open", 1) == Note);

    CHECK(Look(0, 0, false) == 0 && Look(0, 0, true) == 3 && Look(1, 0, true) == 0 && Look(2, 0, false) == 1 &&
          Look(3, 0, false) == 2 && Look(0, 21, true) == 1 && Look(0, 22, false) == 2 && Look(1, 22, false) == 0);

    CHECK(InLook("ui/card?w=10&th=@&rows=0-4", 2) == "ui/card?w=10&th=2&rows=0-4" && InLook("bg/0/all", 3) == "bg/0/all");
    CHECK(InLook("2|bg/22/all", 2) == "bg/22/all" && InLook("2|bg/22/all", 1).empty());
    CHECK(NoLook("ui/x?a=1&th=3") == "ui/x?a=1&th=@" && NoLook("ui/x?width=3").empty() && NoLook("ui/x").empty());
    for (const auto& keys : Fixed)
        for (int look = 0; look < Looks; ++look) {
            const auto list = List(static_cast<int>(&keys - Fixed.data()), look, {});
            CHECK(!list.empty() && list.size() < Most);
            for (const auto& k : list)
                CHECK(k.find('@') == std::string::npos && k.find('|') == std::string::npos);
        }

    {
        Learned own;
        own.Saw("ui/x?th=1");
        own.At(Calendar);
        own.Saw("ui/x?th=1");
        own.Saw("ui/x?th=2");
        own.Saw("icon/y");
        CHECK(own.Of(Calendar).size() == 1 && own.Of(Art).empty());
        CHECK(List(Calendar, 3, own.Of(Calendar)).back() == "ui/x?th=3");
        for (int i = 0; i < 200; ++i)
            own.Saw("ui/z?n=" + std::to_string(i) + "&th=0");
        CHECK(own.Of(Calendar).size() == Kept);
    }
    CHECK(Shown(2, 0, false, false, false, false) == Pockets && Shown(2, 14, false, false, false, false) == Art &&
          Shown(5, 0, true, false, false, false) == Calendar && Shown(5, 0, false, false, true, true) == Turnips &&
          Shown(5, 0, false, false, false, false) == Rest && Shown(1, 14, false, false, false, false) == Rest);
    {
        Learned own;
        Queue q;
        own.At(Rest);
        for (int i = 0; i < 200; ++i)
            own.Saw("ui/shop?n=" + std::to_string(i) + "&th=0");
        CHECK(own.Of(Rest).size() == 200 && List(Rest, 2, own.Of(Rest)).size() == 200);
        uint64_t ms = 10000;
        std::set<std::string> asked;
        const auto run = [&](int look, bool rest) {
            asked.clear();
            for (int i = 0; i < 9000; ++i, ms += 50) {
                q.Idle(look, ms, true, false, 0, own);
                asked.insert(q.now.begin(), q.now.end());
                if (rest && q.Done(Rest)) {
                    CHECK(!q.Done(Pockets));
                    return;
                }
            }
        };
        run(0, false);
        CHECK(!asked.empty() && !asked.contains("ui/shop?n=5&th=0"));
        run(2, true);
        CHECK(asked.contains("ui/shop?n=0&th=2") && asked.contains("ui/shop?n=199&th=2"));
    }
    {
        Queue q;
        CHECK(q.Ready(1000, true, 1000));
        q.Press(Calendar, 1, 1000, {});
        CHECK(q.now.size() > 40 && !q.Ready(1020, false, 0));
        CHECK(!q.Ready(1100, true, 1090) && !q.Ready(1100, false, 1090) && q.Ready(1100, false, 1050));
        CHECK(!q.Stale(1) && q.Stale(3));
        q.Press(Calendar, 3, 1100, {});
        CHECK(!q.Stale(3) && q.now == List(Calendar, 3, {}) && !q.Ready(1120, false, 0));
        q.Opened();
        CHECK(q.now.empty() && q.Seen(Calendar) && !q.Seen(Art) && !q.Pressed() && !q.Stale(0));
    }
    {
        Queue q;
        Learned own;
        q.Press(Art, 0, 0, {});
        q.Opened();
        std::set<std::string> asked;
        uint64_t ms = 10000;
        const auto run = [&](int look, int page) {
            q.Idle(look, ms += 300, true, false, 0, own);
            asked.insert(q.now.begin(), q.now.end());
            for (int i = 0; i < 9000 && !q.Done(page); ++i, ms += 50) {
                q.Idle(look, ms, true, false, 0, own);
                CHECK(q.now.size() <= Batch);
                asked.insert(q.now.begin(), q.now.end());
            }
            CHECK(q.Done(page));
        };
        run(0, Art);
        CHECK(!q.Done(Pockets));
        for (const auto& k : List(Art, 0, {}))
            CHECK(asked.contains(k));
        const auto was = q.now;
        q.Idle(0, ms += 300, false, false, 0, own);
        q.Idle(0, ms += 300, true, true, 0, own);
        CHECK(q.now == was);
        run(0, Pg2);
        q.Idle(0, ms += 300, true, false, 0, own);
        CHECK(q.now.empty());
        asked.clear();
        run(2, Art);
        for (const auto& k : List(Art, 2, {}))
            CHECK(asked.contains(k));
    }
    std::printf("%s\n", fails ? "FAILED" : "PASS");
    return fails ? 1 : 0;
}
