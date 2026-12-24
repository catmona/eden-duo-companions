// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_phone_drive.h"

#include <algorithm>

namespace acnh {

void PhoneDrive::Start(int app, uint64_t now) {
    *this = {};
    target = app;
    start_ms = may_ms = now;
}

std::string PhoneDrive::Step(const live::Now& s, bool may_press, uint64_t now) {
    // WHY: the phone's first open (ZL -> cChangeSmartPhone -> cExecDevice) takes well over 10 s headless and the grid ignores the D-pad while it animates, so presses are re-sent after 700 ms (A / B / ZL after 1.5 s) within a 20 s cursor budget and a 60 s guard
    constexpr int Settle = 3;
    constexpr uint64_t TotalMs = 60000, GridMs = 20000, HomeQuietMs = 700, DpadRetryMs = 700,
                       RetryMs = 1500, TapMs = 2000;
    std::string press;
    if (target >= 0) {
        const auto finish = [&] { target = -1; };
        const std::string shows = s.phone.name + "|" + std::to_string(s.phone_ui.ok) + "|" +
                                 std::to_string(s.phone_ui.cursor) + "|" +
                                 std::to_string(s.phone_ui.page) + "|" + std::to_string(s.free) +
                                 "|" + s.camera.name;
        if (may_press && !s.phone_ui_torn)
            may_ms = now;
        if (shows != seen) {
            seen = shows;
            settle = 0;
            waiting = 0;
        }
        const bool home = s.phone_ok && s.phone.name == "cExecDevice" && s.phone_ui.ok;
        if (home && !home_ms)
            home_ms = now;
        const bool in_flight =
            waiting && now - press_ms < (last_dpad ? DpadRetryMs : RetryMs);
        if (now - start_ms > TotalMs || (home_ms && now - home_ms > GridMs) ||
            steps > 60 || (steps == 0 && now - may_ms >= TapMs)) {
            finish();
        } else if (s.phone_ui_torn) {
        } else if (pressed_a && !home && s.phone_open) {
            finish();
        } else if (settle < Settle) {
            ++settle;
        } else if (in_flight || !may_press) {
        } else if (home && now - home_ms < HomeQuietMs) {
        } else if (!s.phone_ok || !s.scene_ok) {
            finish();
        } else if (!s.phone_open) {
            if (pressed_a)
                finish();
            else if (s.camera_ok && s.camera.name == "cTakePhoto")
                press = "b"; // WHY: Camera closes the phone sequence
            else if (s.free)
                press = "zl";
            else if (steps == 0)
                finish();
        } else if (!home) {
            press = "b";
        } else {
            const auto& ids = s.phone_ui.ids;
            const auto it = std::find(ids.begin(), ids.end(), target);
            if (it == ids.end()) {
            } else {
                const int t = static_cast<int>(it - ids.begin()), c = s.phone_ui.cursor;
                const int tp = t / 9, cp = c / 9, tr = t % 9 / 3, cr = c % 9 / 3, tc = t % 3,
                          cc = c % 3;
                if (c == t)
                    press = "a", pressed_a = true;
                else if (tp != cp)
                    press = tp > cp ? "right"
                                    : "left"; // WHY: right of column 3 / left of column 1 turns the page
                else if (tr != cr)
                    press = tr > cr ? "down" : "up";
                else
                    press = tc > cc ? "right" : "left";
            }
        }
        if (!press.empty()) {
            ++steps;
            waiting = 1;
            press_ms = now;
            last_dpad =
                press == "up" || press == "down" || press == "left" || press == "right";
        }
    }
    return press;
}

}
