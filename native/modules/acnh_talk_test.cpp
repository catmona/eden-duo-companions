// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_event_card.h"
#include "acnh_talk.h"

#include <cstdio>

using acnh::TalkSample;
using acnh::TalkSession;
static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__);                             \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

namespace {
TalkSample Idle(uint64_t now, std::string_view scene = "Main") {
    TalkSample s;
    s.player = "Wait";
    s.free = true;
    s.scene = scene;
    s.now = now;
    return s;
}

void RunTo(TalkSession& t, uint64_t from, uint64_t to, std::string_view scene = "Main") {
    for (uint64_t ms = from; ms <= to; ms += 16)
        t.Step(Idle(ms, scene));
}

void TapStaysOpen() {
    TalkSession t;
    t.Step(Idle(1000));
    t.Tap("gul", 1000);
    RunTo(t, 1016, 10000);
    CHECK(t.Shown());
    CHECK(t.phase == TalkSession::Phase::Tap);
    RunTo(t, 10016, 61000);
    CHECK(t.Shown());
    CHECK(t.who == "gul");
}

void TapClosesOnClose() {
    TalkSession t;
    t.Step(Idle(1000));
    t.Tap("gul", 1000);
    RunTo(t, 1016, 3000);
    t.Dismiss();
    CHECK(!t.Shown());
    RunTo(t, 3016, 4000);
    CHECK(!t.Shown());
}

void TapClosesOnScene() {
    TalkSession t;
    t.Step(Idle(1000));
    t.Tap("gul", 1000);
    RunTo(t, 1016, 3000);
    CHECK(t.Shown());
    t.Step(Idle(3016, "Hotel"));
    CHECK(!t.Shown());
}

void TapClosesOnLoading() {
    TalkSession t;
    t.Tap("gul", 1000);
    RunTo(t, 1016, 3000);
    TalkSample s = Idle(3016);
    s.away = true;
    t.Step(s);
    CHECK(!t.Shown());
}

void WorldTalkReplacesTap() {
    TalkSession t;
    t.Step(Idle(1000));
    t.Tap("gul", 1000);
    TalkSample s = Idle(2000);
    s.player = "Talk";
    s.free = false;
    s.talker = "cat01";
    t.Step(s);
    CHECK(t.phase == TalkSession::Phase::Talk);
    CHECK(t.who == "cat01");
}

void WorldTalkEndsAsBefore() {
    TalkSession t;
    TalkSample s = Idle(1000);
    s.player = "Talk";
    s.free = false;
    s.talker = "cat01";
    t.Step(s);
    CHECK(t.phase == TalkSession::Phase::Talk);
    s.now = 60000;
    t.Step(s);
    CHECK(t.Shown());
    t.Step(Idle(60016));
    CHECK(t.Shown());
    t.Step(Idle(60016 + TalkSession::OverMs - 16));
    CHECK(t.Shown());
    t.Step(Idle(60016 + TalkSession::OverMs));
    CHECK(!t.Shown());
    CHECK(t.phase == TalkSession::Phase::None);
}

void WorldTalkDismissKeepsSession() {
    TalkSession t;
    TalkSample s = Idle(1000);
    s.player = "Talk";
    s.free = false;
    s.talker = "cat01";
    t.Step(s);
    t.Dismiss();
    CHECK(!t.Shown());
    CHECK(t.phase == TalkSession::Phase::Talk);
}
void CelesteTapClosesAt4() {
    TalkSession t;
    const uint64_t at = (3 * 60 + 55) * 60000ull;
    t.Step(Idle(at));
    t.Tap("ows", at);
    for (uint64_t ms = at; ms <= at + 10 * 60000ull; ms += 1000) {
        t.Step(Idle(ms));
        const int min = static_cast<int>(ms / 60000);
        t.Keep(acnh::evcard::CelesteListed(min / 60));
        if (min < 4 * 60)
            CHECK(t.Shown());
    }
    CHECK(!t.Shown());
}

void KeepLeavesWorldTalk() {
    TalkSession t;
    TalkSample s = Idle(1000);
    s.player = "Talk";
    s.free = false;
    s.talker = "cat01";
    t.Step(s);
    t.Keep(false);
    CHECK(t.Shown());
    CHECK(t.phase == TalkSession::Phase::Talk);
}
} // namespace

int main() {
    TapStaysOpen();
    TapClosesOnClose();
    TapClosesOnScene();
    TapClosesOnLoading();
    WorldTalkReplacesTap();
    WorldTalkEndsAsBefore();
    WorldTalkDismissKeepsSession();
    CelesteTapClosesAt4();
    KeepLeavesWorldTalk();
    std::printf(fails ? "acnh_talk_test: %d FAIL\n" : "acnh_talk_test: PASS\n", fails);
    return fails ? 1 : 0;
}
