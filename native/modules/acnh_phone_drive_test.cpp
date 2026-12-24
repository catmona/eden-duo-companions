// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#include "acnh_phone_drive.h"

#include <map>

#include "acnh_test_world.h"

using namespace acnh;

namespace {
constexpr int App = 7;

live::LiveSnapshot Closed() {
    live::LiveSnapshot s;
    s.save_ok = s.personal_ok = s.flags_ok = true;
    s.stage_name = "MainField", s.stage_ok = true;
    s.scene_ok = s.phone_ok = s.player_ok = s.camera_ok = true;
    s.player = {0, "cWait"}, s.camera = {0, "cNormalField"}, s.phone = {0, "cIdle"};
    s.free = true;
    return s;
}

live::LiveSnapshot Grid(int cursor) {
    live::LiveSnapshot s = Closed();
    s.phone = {1, "cExecDevice"}, s.phone_open = true, s.free = false;
    s.phone_ui.ok = true;
    s.phone_ui.ids = {1, 2, App};
    s.phone_ui.count = 3;
    s.phone_ui.cursor = cursor;
    return s;
}

struct Drive {
    PhoneDrive drive;
    uint64_t now = 1000;
    bool flag = true;

    Drive() {
        drive.Start(App, now);
    }
    std::string Tick(const live::LiveSnapshot& s) {
        now += 100;
        const live::Now read{s};
        return drive.Step(read, read.MayPressPhone(flag), now);
    }
    std::string Ticks(const live::LiveSnapshot& s, int n) {
        std::string all;
        for (int i = 0; i < n; ++i)
            all += Tick(s);
        return all;
    }
};

void AReadTickPresses() {
    Drive a;
    CHECK(a.Ticks(Closed(), 5) == "zl");
    CHECK(a.Ticks(Grid(0), 12) == "right");
    CHECK(a.Ticks(Grid(2), 12) == "a");
    a.Tick(Closed());
    CHECK(a.drive.Busy());
    a.Ticks(Closed(), 20);
    CHECK(!a.drive.Busy());
}

const struct {
    const char* what;
    void (*make)(Drive&, live::LiveSnapshot&);
} Gates[] = {
    {"menu flag", [](Drive& d, live::LiveSnapshot&) { d.flag = false; }},
    {"flags", [](Drive&, live::LiveSnapshot& s) { s.flags_ok = false; }},
    {"save", [](Drive&, live::LiveSnapshot& s) { s.save_ok = false; }},
    {"player's save", [](Drive&, live::LiveSnapshot& s) { s.personal_ok = false; }},
    {"place", [](Drive&, live::LiveSnapshot& s) { s.stage_name.clear(); }},
    {"player", [](Drive&, live::LiveSnapshot& s) { s.player_ok = false, s.loading = true, s.free = false; }},
    {"player alone", [](Drive&, live::LiveSnapshot& s) { s.player_ok = false; }},
    {"loading", [](Drive&, live::LiveSnapshot& s) { s.loading = true, s.free = false; }},
    {"phone", [](Drive&, live::LiveSnapshot& s) { s.phone_ok = s.phone_open = false, s.phone = {}; }},
    {"scene", [](Drive&, live::LiveSnapshot& s) { s.scene_ok = false; }},
    {"torn grid", [](Drive&, live::LiveSnapshot& s) { s.phone_ui_torn = true; }},
};

void NoPressWhileAGateIsUnread() {
    for (const auto& gate : Gates)
        for (const int cursor : {-1, 0, 2}) {
            Drive a;
            const live::LiveSnapshot good = cursor < 0 ? Closed() : Grid(cursor);
            a.Ticks(good, 2);
            live::LiveSnapshot bad = good;
            gate.make(a, bad);
            const std::string pressed = a.Ticks(bad, 30);
            if (!pressed.empty()) {
                std::printf("FAIL with the %s unread, cursor %d: pressed %s\n", gate.what, cursor, pressed.c_str());
                ++fails;
            }
        }
}

void ATapThatCannotPressIsDropped() {
    for (const auto& gate : Gates) {
        Drive a;
        live::LiveSnapshot bad = Closed();
        gate.make(a, bad);
        if (live::Now{bad}.MayPressPhone(a.flag) && !bad.phone_ui_torn)
            continue;
        a.Ticks(bad, 18);
        CHECK(a.drive.Busy());
        a.Ticks(bad, 5);
        a.flag = true;
        const std::string late = a.Ticks(Closed(), 10);
        if (a.drive.Busy() || !late.empty()) {
            std::printf("FAIL a tap waited 2 s with the %s unread, then: pressed %s\n", gate.what, late.c_str());
            ++fails;
        }
    }
    Drive b;
    CHECK(b.Ticks(Closed(), 5) == "zl");
    live::LiveSnapshot bad = Closed();
    bad.player_ok = false;
    b.Ticks(bad, 30);
    CHECK(b.drive.Busy() && b.Ticks(Grid(2), 12) == "a");
}

void ATornTickHoldsThePressBack() {
    for (const auto& gate : Gates) {
        Drive a;
        a.Ticks(Grid(2), 7);
        live::LiveSnapshot bad = Grid(2);
        gate.make(a, bad);
        const std::string pressed = a.Tick(bad);
        a.flag = true;
        if (!pressed.empty()) {
            std::printf("FAIL one tick with the %s unread, the cursor on the app: pressed %s\n", gate.what, pressed.c_str());
            ++fails;
        }
    }
}
}

int Buttons(const std::string& press) {
    std::map<std::string, int64_t> sent;
    SendPress(press, [&](const char* point, int64_t x) { sent[point] = x; });
    int on = 0;
    for (const auto& [point, x] : sent)
        on += point != "pdrv.pending" && x > 0;
    CHECK(sent.size() == 11 && sent.count("pdrv.pending") == 1);
    CHECK(on == 0 || sent["pdrv.pending"] == 1);
    CHECK(sent["pdrv.pending"] == (press.empty() ? 0 : 1));
    return on;
}

void AButtonIsSentWithPending() {
    CHECK(Buttons("") == 0);
    for (const auto& [button, point] : PressPoints)
        CHECK(Buttons(std::string{button}) == 1);
    Drive a;
    int pressed = 0;
    for (int i = 0; i < 5; ++i)
        pressed += Buttons(a.Tick(Closed()));
    for (const int cursor : {0, 2})
        for (int i = 0; i < 12; ++i)
            pressed += Buttons(a.Tick(Grid(cursor)));
    CHECK(pressed == 3);
}

void EveryTickHasAnAnswer() {
    Drive a;
    const auto tick = [&](const live::LiveSnapshot& s, bool ready, bool available) {
        a.now += 100;
        const std::string press = a.drive.Press(live::Now{s}, ready, available, a.now);
        Buttons(press);
        return press;
    };
    for (int i = 0; i < 4; ++i)
        tick(Closed(), true, true);
    for (int i = 0; i < 10; ++i)
        CHECK(tick(Grid(2), false, false).empty());
    CHECK(a.drive.Busy());
    std::string after;
    for (int i = 0; i < 12; ++i)
        after += tick(Grid(2), true, true);
    CHECK(after == "a");
    a.drive.Start(App, a.now);
    CHECK(tick(Grid(2), true, false).empty() && !a.drive.Busy());
}

int main() {
    EveryTickHasAnAnswer();
    AReadTickPresses();
    AButtonIsSentWithPending();
    NoPressWhileAGateIsUnread();
    ATapThatCannotPressIsDropped();
    ATornTickHoldsThePressBack();
    std::printf(fails ? "%d checks failed\n" : "acnh_phone_drive_test: all passed\n", fails);
    return fails != 0;
}
