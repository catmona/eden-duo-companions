// Host test for acnh_statelog.h: g++ -std=c++17 -O2 acnh_statelog_test.cpp && ./a.out
#include "acnh_statelog.h"

#include <chrono>
#include <cstdio>
#include <vector>

using namespace acnh::statelog;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main() {
    Inputs i;
    CHECK(Decide(i).n == 0);                          // nothing ready: waiting
    i.kwait = 0; i.ever = 0; i.font = 1;
    CHECK(Decide(i).n == 140);                        // first boot welcome
    i.ever = 1; i.title = 1;
    CHECK(Decide(i).n == 9);
    i.title = 0; i.ready = 1; i.page = 5;
    CHECK(Decide(i).n == 5 && std::string(Decide(i).why) == "tab");
    i.page = 1; CHECK(Decide(i).n == 5);
    i.page = 3; CHECK(Decide(i).n == 3);
    i.pg2 = 1; CHECK(Decide(i).n == 110);             // own house
    i.m2 = 1;  CHECK(Decide(i).n == 110);            // the chain: pg2.on is above m2.on
    i.pg2 = 0; CHECK(Decide(i).n == 70); i.m2 = 0;
    i.shop = 1; i.ward = 1; CHECK(Decide(i).n == 21);
    i.tailor = 1; CHECK(Decide(i).n == 130);
    i.tailor = 0; i.ready = 0; i.title = 0; i.shop = 0; i.ward = 0; i.ever = 1; CHECK(Decide(i).n == 0);
    // Watch
    Watch w;
    w.Note("tk.on", 2); w.Note("acnh.ready", 1); w.Note("ui.page", 5); w.Note("chk.ms", 99); w.Note("boot.kwait", 1);
    CHECK(w.in.tk == 2 && w.in.ready == 1 && w.in.page == 5 && w.in.kwait == 1);
    // Logger: line on first call, none while unchanged, rate limit, held change written after the gap
    Logger lg; Scene sc; sc.stage = "Field"; sc.player = "cNormalField"; sc.talk = "Isabelle X";
    std::string line;
    CHECK(lg.Step(w.in, sc, 1000, line));
    std::printf("%s\n", line.c_str());
    CHECK(line.find("talk=Isabelle_X") != std::string::npos);
    CHECK(!lg.Step(w.in, sc, 1010, line));
    sc.player = "cRun";
    CHECK(!lg.Step(w.in, sc, 1100, line));           // inside the gap: held
    CHECK(lg.Step(w.in, sc, 1260, line) && line.find("player=cRun") != std::string::npos);
    CHECK(!lg.Step(w.in, sc, 1270, line));
    // cost: 20000 names per tick through Note, then Step unchanged
    std::vector<std::string> names;
    for (int k = 0; k < 20000; ++k) names.push_back(k % 7 == 0 ? "tab.d" + std::to_string(k) : "txt.bag." + std::to_string(k));
    names.push_back("pmo.on");
    auto t0 = std::chrono::steady_clock::now();
    const int T = 200;
    for (int t = 0; t < T; ++t) for (auto& n : names) w.Note(n, t);
    auto t1 = std::chrono::steady_clock::now();
    for (int t = 0; t < 100000; ++t) lg.Step(w.in, sc, 5000 + t, line);
    auto t2 = std::chrono::steady_clock::now();
    using us = std::chrono::duration<double, std::micro>;
    std::printf("Note: %.3f us per tick of 20001 names; Step unchanged: %.4f us per tick\n",
                us(t1 - t0).count() / T, us(t2 - t1).count() / 100000);
    std::printf(fails ? "FAILED %d\n" : "PASS\n", fails);
    return fails;
}
