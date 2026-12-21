// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>

#include "acnh_chk_pop.h"

using acnh::chk_pop::Once;
using acnh::chk_pop::Wrap;

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

static constexpr uint64_t Dur = 267;

struct Page {
    Once pop{Dur};
    uint64_t key = 0;
    int64_t ms = 0;

    void Tick(uint64_t now) {
        if (pop.Key(now) == key)
            return;
        key = pop.Key(now);
        ms = pop.Ms(now);
    }
    void Open(bool go, uint64_t now) {
        Tick(now);
        pop.Start(go, now);
        key = pop.Key(now);
        ms = pop.Ms(now);
    }
};

static bool Pops(int64_t ms, uint64_t now) {
    const int64_t age = static_cast<int64_t>(now % Wrap) - ms;
    return age >= 0 && age < static_cast<int64_t>(Dur);
}

static void OpenPopsThenStops() {
    Page p;
    const uint64_t t = 5000;
    p.Open(true, t);
    CHECK(Pops(p.ms, t));
    p.Tick(t + 100);
    CHECK(Pops(p.ms, t + 100));
    p.Tick(t + Dur);
    CHECK(!Pops(p.ms, t + Dur));
}

static void PopNeverReplaysAfterTheWrap() {
    Page p;
    const uint64_t t = 5000;
    p.Open(true, t);
    for (uint64_t n : {t + Dur, t + 5000, t + Wrap, t + Wrap + 100, t + 3 * Wrap + 1}) {
        p.Tick(n);
        CHECK(!Pops(p.ms, n));
    }
}

static void PopAcrossTheWrapKeepsItsAge() {
    Page p;
    const uint64_t t = 7 * Wrap - 100;
    p.Open(true, t);
    p.Tick(t + 200);
    CHECK(static_cast<int64_t>((t + 200) % Wrap) - p.ms == 200);
}

static void ClosedDoesNotPop() {
    Page p;
    p.Open(false, 5000);
    CHECK(!Pops(p.ms, 5000));
    CHECK(!Pops(p.ms, 5000 + Wrap));
}

int main() {
    OpenPopsThenStops();
    PopNeverReplaysAfterTheWrap();
    PopAcrossTheWrapKeepsItsAge();
    ClosedDoesNotPop();
    if (fails)
        return 1;
    std::printf("acnh_diy_pop_test: ok\n");
    return 0;
}
