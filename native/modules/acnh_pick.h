// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace acnh::pick {

inline int Row(const std::vector<int64_t>& ids, int64_t id, int place) {
    if (ids.empty())
        return -1;
    const auto at = std::find(ids.begin(), ids.end(), id);
    return at != ids.end() ? static_cast<int>(at - ids.begin()) : std::clamp(place, 0, static_cast<int>(ids.size()) - 1);
}

struct Pick {
    int64_t id = -1;
    int place = 0;
};

struct Picks {
    Pick now, page;
    bool bench = false;
    int tap = -1;

    bool Bench(bool on) {
        if (on == bench)
            return false;
        bench = on;
        tap = -1;
        if (on)
            page = now;
        else
            now = page;
        return true;
    }
    void Opened() {
        now = page = {};
        tap = -1;
    }
};

}
