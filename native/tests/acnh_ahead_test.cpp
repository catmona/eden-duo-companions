// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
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
        q.Press(Calendar, 1, 1000, {}, {});
        CHECK(q.now.size() > 40 && !q.Ready(1020, false, 0));
        CHECK(!q.Ready(1100, true, 1090) && !q.Ready(1100, false, 1090) && q.Ready(1100, false, 1050));
        CHECK(!q.Stale(1) && q.Stale(3));
        q.Press(Calendar, 3, 1100, {}, {});
        CHECK(!q.Stale(3) && q.now == List(Calendar, 3, {}) && !q.Ready(1120, false, 0));
        q.Opened(Calendar);
        CHECK(q.now.empty() && q.Seen(Calendar) && !q.Seen(Art) && !q.Pressed() && !q.Stale(0));
    }
    {
        Queue q;
        Learned own;
        q.Press(Art, 0, 0, {}, own);
        q.Opened(Art);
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
        run(0, Flowers);
        q.Idle(0, ms += 300, true, false, 0, own);
        CHECK(q.now.empty());
        asked.clear();
        run(2, Art);
        for (const auto& k : List(Art, 2, {}))
            CHECK(asked.contains(k));
    }
    {
        // a second tap on another tile while the first waits
        Queue q;
        q.Press(Calendar, 0, 1000, {}, {});
        q.Turn(Calendar);
        CHECK(q.Pressed());
        q.Turn(Diy);
        CHECK(!q.Pressed() && !q.Seen(Calendar) && q.now.empty());
        q.Press(Diy, 0, 1060, {}, {});
        CHECK(q.now == List(Diy, 0, {}) && !q.Ready(1080, false, 0));
        q.Turn(None);
        q.Opened(None);
        CHECK(q.now.empty() && !q.Seen(Diy));
        CHECK(OpensAt(1000, 1000, false) == 1133 && OpensAt(1000, 1000, true) == 1213);
        CHECK(OpensAt(1000, 1060, false) == 1193 && OpensAt(1000, 1060, true) == 1266 && OpensAt(1000, 1900, false) == 1266 && OpensAt(1000, 1130, false) == 1263);
    }
    {
        // the wait is only for pictures that will be in: at the device's pace (one in 4 ms) a page not seen yet does not wait, one with its last few does; a full store says nothing
        const auto waits = [](size_t lack, uint64_t each, bool full) {
            Learned own;
            Queue q;
            const auto keys = List(Calendar, 0, {});
            for (size_t i = lack; i < keys.size(); ++i)
                own.Gave(keys[i], 1000);
            if (full)
                own.Gave("bg/start", StoreBytes);
            q.Press(Calendar, 0, 1000, {}, own);
            CHECK(q.now == keys && own.Missing(q.now) == lack);
            for (size_t i = 0; i < lack && (i + 1) * each <= 133; ++i)
                own.Gave(keys[i], 1000);
            return q.Soon(1133, OpensAt(1000, 1000, true), own);
        };
        const size_t all = List(Calendar, 0, {}).size();
        CHECK(!waits(all, 8, false) && !waits(all, 200, false) && !waits(1, 200, false) && !waits(30, 8, false));
        CHECK(!waits(all, 4, false) && !waits(60, 4, false) && waits(40, 4, false) && !waits(40, 4, true));
        CHECK(waits(all, 1, false) && waits(20, 8, false) && waits(0, 8, false));
        CHECK(!waits(all, 8, true) && !waits(20, 8, true) && !waits(0, 8, true));
        CHECK(!Queue{}.Soon(1133, 1213, {}));
    }
    {
        // a whole quiet round on Home, every picture told back as the host loads it: the shops' pictures stay learned
        Learned own;
        Queue q;
        own.At(Rest);
        for (int i = 0; i < 300; ++i)
            own.Saw("ui/shop?n=" + std::to_string(i) + "&th=0");
        own.At(Art);
        own.Saw("ui/own?th=0");
        std::set<std::string> store;
        for (const int home : {int{Rest}, int{Check}}) {
            own.At(home);
            uint64_t ms = 10000;
            for (int i = 0; i < 9000; ++i, ms += 50) {
                q.Idle(home == Rest ? 0 : 1, ms, true, false, 0, own);
                for (const auto& k : q.now)
                    if (store.insert(k).second) {
                        own.Saw(k);
                        own.Gave(k, 1000);
                    }
            }
            CHECK(q.now.empty() && !q.Full());
            for (int p = 0; p < Pages; ++p)
                for (const auto& k : List(p, home == Rest ? 0 : 1, {}))
                    CHECK(q.Done(p) && store.contains(k));
        }
        const auto rest = own.Of(Rest);
        CHECK(rest.size() == 300 && rest.front() == "ui/shop?n=0&th=@" && own.Of(Check).empty() && own.Of(Art).size() == 1);
    }
    {
        // the store is full: a picture it had is asked for again, and nothing more is asked, in no look: the old look's pictures are still in it
        Learned own;
        Queue q;
        own.At(Rest);
        q.Idle(0, 1000, true, false, 0, own);
        own.Saw("bg/home");
        own.Gave("bg/home", 1000);
        own.Saw("font/a?p=1");
        own.Gave("font/a?p=1", 1000);
        own.Saw("font/a?p=1");
        q.Idle(0, 1300, true, false, 0, own);
        CHECK(!q.now.empty() && !q.Full());
        own.Saw("bg/home");
        q.Idle(0, 1600, true, false, 0, own);
        CHECK(q.now.empty() && q.Full());
        q.Idle(0, 9000, true, false, 0, own);
        CHECK(q.now.empty());
        q.Press(Diy, 0, 9100, {}, own);
        CHECK(q.now == List(Diy, 0, {}));
        q.Opened(Diy);
        q.Idle(2, 9500, true, false, 0, own);
        CHECK(q.Full() && q.now.empty());
        // an opening counts when nothing was asked for it, too
        CHECK(!q.Seen(Critters));
        q.Turn(None);
        q.Opened(Critters);
        CHECK(q.Seen(Critters) && q.Opens(Critters) == 1);
    }
    {
        // Home and a full page of paper take 50 MiB, each picture asked ahead 1 MiB: asking ends when the store has no room, not when the lists end
        constexpr size_t Mib = size_t{1} << 20;
        Learned own;
        Queue q;
        q.Press(Turnips, 0, 0, {}, own);
        q.Opened(Turnips);
        uint64_t ms = 1000;
        q.Idle(0, ms, false, false, 0, own);
        own.Gave("bg/paper", 30 * Mib);
        own.Gave("bg/paper", 30 * Mib);
        own.Gave("ui/home?th=0", 20 * Mib);
        CHECK(!own.Full());
        std::vector<std::string> store;
        const auto run = [&](int look, size_t one) {
            store.clear();
            for (int i = 0; i < 900; ++i, ms += 300) {
                q.Idle(look, ms, true, false, 0, own);
                for (const auto& k : q.now)
                    if (std::find(store.begin(), store.end(), k) == store.end()) {
                        store.push_back(k);
                        if (one)
                            own.Gave(k, one);
                    }
            }
        };
        run(0, Mib);
        const auto first = List(Turnips, 0, {});
        CHECK(q.Full() && store.size() >= 10 && store.size() < 10 + Batch && std::equal(store.begin(), store.begin() + 8, first.begin()));
        // the other look: the old look's pictures still fill the store
        run(1, Mib);
        CHECK(q.Full() && store.empty());
    }
    {
        // a store with room when the look changes: the old look's 40 MiB still count, 20 of the new one fit
        constexpr size_t Mib = size_t{1} << 20;
        Learned own;
        Queue q;
        q.Idle(0, 1000, false, false, 0, own);
        own.Gave("ui/home?th=0", 40 * Mib);
        CHECK(own.Missing(std::vector<std::string>{"ui/home?th=0"}) == 0);
        std::set<std::string> store;
        for (uint64_t ms = 2000; ms < 300000; ms += 300) {
            q.Idle(1, ms, true, false, 0, own);
            for (const auto& k : q.now)
                if (store.insert(k).second)
                    own.Gave(k, Mib);
        }
        CHECK(q.Full() && store.size() >= 20 && store.size() < 20 + Batch && own.Missing(std::vector<std::string>{"ui/home?th=0"}) == 1);
        // the same picture again takes no more room, a font takes none
        Learned one;
        one.Gave("ui/home?th=0", 40 * Mib);
        one.Gave("ui/home?th=0", 40 * Mib);
        one.Gave("font/a?p=1", 40 * Mib);
        CHECK(!one.Full());
        one.Gave("ui/home?th=0", 60 * Mib);
        CHECK(one.Full());
    }
    {
        // a batch that never comes to rest: asked for once more after 2 s, then no more; off the asking pages it is asked for again later
        Learned own;
        Queue q;
        q.Idle(0, 1000, true, false, 0, own);
        const auto first = q.now;
        CHECK(first.size() == Batch);
        q.Idle(0, 2900, true, true, 2900, own);
        CHECK(q.now == first);
        q.Idle(0, 3000, true, true, 3000, own);
        CHECK(q.now.empty() && !q.Full());
        q.Idle(0, 3300, true, false, 3000, own);
        CHECK(q.now == first);
        q.Idle(0, 3400, false, false, 3000, own);
        q.Idle(0, 3700, true, false, 3000, own);
        CHECK(q.now == first);
        q.Idle(0, 4000, true, false, 3000, own);
        CHECK(q.now != first && !q.now.empty());
        q.Idle(0, 6100, true, true, 6100, own);
        CHECK(!q.Full());
        q.Idle(0, 6300, true, false, 6100, own);
        q.Idle(0, 8400, true, true, 8400, own);
        CHECK(q.Full() && q.now.empty());
    }
    {
        // the page opened most is asked for first
        Learned own;
        Queue q;
        for (const int p : {int{Art}, int{Turnips}, int{Turnips}, int{Pockets}}) {
            q.Press(p, 0, 0, {}, own);
            q.Opened(p);
        }
        std::vector<int> order;
        uint64_t ms = 1000;
        q.Idle(0, ms, true, false, 0, own);
        q.Idle(1, ms, true, false, 0, own);
        for (int i = 0; i < 9000; ++i, ms += 300) {
            q.Idle(1, ms, true, false, 0, own);
            for (int p = 0; p < Lists; ++p)
                if (q.Done(p) && std::find(order.begin(), order.end(), p) == order.end())
                    order.push_back(p);
        }
        CHECK(order.size() == size_t{Lists} && order[0] == Turnips && order[1] == Pockets && order[2] == Art && order[3] == Rest && order[4] == Critters);
    }
    std::printf("%s\n", fails ? "FAILED" : "PASS");
    return fails ? 1 : 0;
}
