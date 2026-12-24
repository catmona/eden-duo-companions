// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>

#include "acnh_live.h"

namespace acnh {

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

private:
    int target = -1;
    bool pressed_a = false, last_dpad = false;
    int settle = 0, waiting = 0, steps = 0;
    uint64_t start_ms = 0, home_ms = 0, press_ms = 0, may_ms = 0;
    std::string seen;
};

}
