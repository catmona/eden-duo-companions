// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace acnh {

struct PhotoKeep {
    std::vector<uint8_t> jpeg;
    uint64_t rev = 0, hash = 0, owner = 0, last_ms = 0;

    void For(uint64_t who) {
        if (who == owner)
            return;
        Drop();
        owner = who;
    }
    void Drop() {
        owner = last_ms = hash = 0;
        if (!jpeg.empty())
            jpeg.clear(), ++rev;
    }
    bool Due(uint64_t now) {
        if (last_ms && now - last_ms <= 5000)
            return false;
        last_ms = now;
        return true;
    }
    void Take(std::vector<uint8_t> j, uint64_t h) {
        if (h == hash)
            return;
        hash = h;
        jpeg = std::move(j);
        ++rev;
    }
};

}
