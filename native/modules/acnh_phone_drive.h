// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "acnh_live.h"

namespace acnh {

inline constexpr std::pair<std::string_view, const char*> PressPoints[] = {
    {"a", "pdrv.a"},   {"b", "pdrv.b"},       {"x", "pdrv.x"},       {"zl", "pdrv.zl"},
    {"up", "pdrv.up"}, {"down", "pdrv.down"}, {"left", "pdrv.left"}, {"right", "pdrv.right"},
    {"l", "pdrv.l"},   {"r", "pdrv.r"}};

// WHY: the manifest's enforce_gate reads pdrv.pending alone, so a button sent without it in the same tick is never pressed
template <class Send>
void SendPress(std::string_view press, const Send& send) {
    send("pdrv.pending", press.empty() ? 0 : 1);
    for (const auto& [button, point] : PressPoints)
        send(point, press == button ? 1 : 0);
}

class PhoneDrive {
public:
    bool Busy() const {
        return target >= 0;
    }
    void Start(int app, uint64_t now);
    void Drop() {
        target = -1;
    }
    std::string Step(const live::Now& s, bool may_press, uint64_t now);
    // WHY: the manifest's enforce_gate reads pdrv.pending near its front and a missing value hides the rest of it (mod_expr.cpp Op::Or), so the caller sends this answer in every tick, also in one without the save
    std::string Press(const live::Now& s, bool data_ready, bool phone_available, uint64_t now) {
        if (!data_ready)
            return {};
        if (!phone_available)
            Drop();
        return Step(s, s.MayPressPhone(phone_available), now);
    }

private:
    int target = -1;
    bool pressed_a = false, last_dpad = false;
    int settle = 0, waiting = 0, steps = 0;
    uint64_t start_ms = 0, home_ms = 0, press_ms = 0, may_ms = 0;
    std::string seen;
};

}
