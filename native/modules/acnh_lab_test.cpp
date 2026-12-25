// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

#include "acnh_lab.h"

namespace acnh::live {
std::atomic<int64_t> now_offset_ms{0}, now_held_ms{0};

uint64_t NowMs() {
    const int64_t held = now_held_ms.load();
    return static_cast<uint64_t>((held ? held
                                       : std::chrono::duration_cast<std::chrono::milliseconds>(
                                             std::chrono::steady_clock::now().time_since_epoch())
                                             .count()) +
                                 now_offset_ms.load());
}
}

static int fails = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                    \
            ++fails;                                                                                                   \
        }                                                                                                              \
    } while (0)

int main() {
    using acnh::lab::Parse;
    using acnh::lab::Scenario;
    std::string why;
    {
        Scenario s;
        const char* j = R"({"id":"pockets","settle_ms":1500,"props":{"debug.acnh.shop":"1","debug.acnh.res":2},
            "f64":{"@view_zoom:acnh_map":1.5},"kept":{"2":20796112,"17":"x"},"actions":[["ui_open",5],["bag_sel",3],["diag_off"]],
            "snap":{"save_ok":true,"clock_ok":true,"h":21,"mi":7,"wallet":98000,"island_name":"Kōhaku",
                    "residents":[{"species":3,"variant":7,"personality":2,"born":[2020,3,20]}],
                    "pockets":[2612,[2297,3],{"id":4321,"n":7,"fav":1}],"unknown_key":1},
            "extra":{"daily":[1,2,3],"nope":true}})";
        CHECK(Parse(j, s, why));
        CHECK(s.id == "pockets");
        CHECK(s.settle_ms == 1500);
        CHECK(s.later_ms == -1 && s.later_props.empty());
        CHECK(s.props["debug.acnh.shop"] == "1" && s.props["debug.acnh.res"] == "2");
        CHECK(s.f64["@view_zoom:acnh_map"] == 1.5);
        CHECK(s.kept == (std::map<int, int64_t>{{2, 20796112}}));
        CHECK(s.actions.size() == 3 && s.actions[0].first == "ui_open" && s.actions[0].second == 5 &&
              s.actions[2].first == "diag_off" && s.actions[2].second == 0);
        CHECK(s.own == -1 && s.Openings() == 1);
        CHECK(s.snap.save_ok && s.snap.clock_ok && s.snap.h == 21 && s.snap.mi == 7 && s.snap.wallet == 98000);
        CHECK(s.snap.island_name.size() == 6 && s.snap.island_name[1] == u'\u014D');
        CHECK(s.snap.residents[0].present && s.snap.residents[0].species == 3 && s.snap.residents[0].born_ok &&
              s.snap.residents[0].born_m == 3 && s.snap.residents[0].born_d == 20);
        CHECK(!s.snap.residents[1].present);
        CHECK(s.snap.pockets[0].id == 2612 && s.snap.pockets[1].id == 2297 && s.snap.pockets[2].id == 4321 &&
              s.snap.pockets[2].fav == 1);
        CHECK(s.snap.pockets[3].Empty());
        CHECK(s.xs.daily[0] == 1 && s.xs.daily[2] == 3);
    }
    {
        Scenario s;
        Scenario l;
        CHECK(Parse(R"({"later":{"ms":1500,"props":{"debug.acnh.stale":"1","debug.acnh.res":2}}})", l, why));
        CHECK(l.later_ms == 1500 && l.later_props["debug.acnh.stale"] == "1" && l.later_props["debug.acnh.res"] == "2");
        CHECK(l.later_actions.empty());
        Scenario la;
        Scenario tapped;
        CHECK(Parse(R"({"own":1,"actions":[["ui_open",4],["diy_sel",3],["ui_open",5],["ui_open",4]]})", tapped, why));
        CHECK(tapped.own == 1 && tapped.actions.size() == 4 && tapped.Openings() == 1);
        CHECK(Parse(R"({"own":0,"actions":[["ui_open",4]]})", tapped, why) && tapped.Openings() == 0);
        CHECK(Parse(R"({"later":{"ms":3000,"actions":[["crit_kind",2],["cal_month"]]}})", la, why));
        CHECK(la.later_ms == 3000 && la.later_actions.size() == 2 && la.later_actions[0].first == "crit_kind" &&
              la.later_actions[0].second == 2 && la.later_actions[1].first == "cal_month" && la.later_actions[1].second == 0);
        Scenario tp;
        CHECK(Parse(R"({"tap":{"ms":2000,"actions":[["ev_bar_close",0]]},"later":{"ms":3000}})", tp, why));
        CHECK(tp.tap_ms == 2000 && tp.tap_actions.size() == 1 && tp.tap_actions[0].first == "ev_bar_close" &&
              tp.later_ms == 3000 && tp.later_actions.empty());
        Scenario st;
        CHECK(Parse(R"({"snap":{"wallet":5},"steps":[{"ms":500,"actions":[["rp_close",0]]},{"ms":900,"snap":{"wallet":-1}}]})", st, why));
        CHECK(st.steps.size() == 2 && st.steps[0].ms == 500 && st.steps[0].snap.wallet == 5 &&
              st.steps[0].actions.size() == 1 && st.steps[0].actions[0].first == "rp_close");
        CHECK(st.steps[1].ms == 900 && st.steps[1].snap.wallet == -1 && st.steps[1].actions.empty());
        CHECK(Parse(R"({"steps":[{"ms":500,"taps":[["cal_open",0]]}]})", st = {}, why) && st.steps[0].actions.empty() && st.steps[0].taps.size() == 1 &&
              st.steps[0].taps[0].first == "cal_open");
        Scenario f;
        CHECK(Parse(R"({"force":{"ui.phone.pg":3,"acnh.build_ok":0,"ui.phone.app.txt":"Nook Miles+"}})", f, why));
        CHECK(f.force.size() == 3 && f.force["ui.phone.pg"] == "3" && f.force["acnh.build_ok"] == "0" &&
              f.force["ui.phone.app.txt"] == "Nook Miles+");
        CHECK(!Parse(R"({"id":"x",)", s, why) && !why.empty());
        why.clear();
        CHECK(!Parse("[1,2]", s, why) && !why.empty());
        CHECK(!Parse("", s, why));
        Scenario t;
        CHECK(Parse(R"({"snap":{"wallet":"lots","h":true}})", t, why));
        CHECK(t.settle_ms == 3000 && t.actions.empty());
    }
    {
        Scenario t;
        CHECK(Parse(R"({"step_ms":17,"settle_ms":3400,"tap":{"ms":2600,"actions":[["ui_open",5]]},"steps":[{"ms":0},{"ms":3399}]})", t, why));
        CHECK(!t.Due(2600, 2584) && t.Due(2600, 2601) && !t.Due(2600, 2618) && t.Due(0, 0) && !t.Due(0, 17) && !t.Due(-1, 0));
        CHECK(t.NeverRan(3400).empty());
        CHECK(t.NeverRan(3383) == std::vector<std::string>{"the step at 3399 ms never ran: the last tick is at 3383 ms"});
        CHECK(t.NeverRan(2500).size() == 2 && t.NeverRan(2500)[0] == "the tap at 2600 ms never ran: the last tick is at 2500 ms");
        Scenario l;
        CHECK(Parse(R"({"later":{"ms":3000,"snap":{"wallet":1}}})", l, why));
        CHECK(l.NeverRan(2900).size() == 1 && l.NeverRan(3000).empty());
        CHECK(Parse(R"({"later":{"actions":[["ui_open",5]]}})", l = {}, why) && l.NeverRan(2900)[0].starts_with("the later change has no time"));
        CHECK(Parse(R"({"pages":[[0,"waiting"],[3000,"main"]],"finger":[2100,3100]})", l = {}, why) && l.NeverRan(3100).empty());
        CHECK((l.NeverRan(2900) == std::vector<std::string>{"the page's turn at 3000 ms never ran: the last tick is at 2900 ms",
                                                           "the finger at 3100 ms never ran: the last tick is at 2900 ms"}));
    }
    {
        acnh::lab::AdvanceMs(250);
        CHECK(acnh::live::now_offset_ms.load() == 250);
        acnh::lab::HoldMs(1000);
        CHECK(acnh::live::now_held_ms.load() == 750);
        acnh::lab::HoldMs(0);
        CHECK(acnh::live::now_held_ms.load() == 0);
        for (const bool held : {false, true}) {
            const int64_t clock0 = static_cast<int64_t>(acnh::live::NowMs());
            acnh::lab::HoldMs(held ? clock0 : 0);
            int64_t ms = 0;
            for (const int dt : {17, 50, 17, 33}) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                const auto from = std::chrono::steady_clock::now();
                const int64_t before = static_cast<int64_t>(acnh::live::NowMs());
                acnh::lab::AdvanceTo(clock0 + ms + dt);
                ms += dt;
                CHECK(!held || before < clock0 + ms);
                const int64_t off = static_cast<int64_t>(acnh::live::NowMs()) - std::max(clock0 + ms, before);
                const auto ran = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from);
                CHECK(off >= 0 && off <= (held ? 0 : ran.count() + 1));
            }
            const int64_t past = static_cast<int64_t>(acnh::live::NowMs());
            acnh::lab::AdvanceTo(past - 100);
            CHECK(static_cast<int64_t>(acnh::live::NowMs()) >= past);
        }
        acnh::lab::HoldMs(0);
        CHECK(acnh::lab::SwitchDir().empty() && acnh::lab::StepProp() == -1);
    }
    std::printf("%s acnh_lab_test (%d fail)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
