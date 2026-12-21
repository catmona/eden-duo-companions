// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

#include "acnh_chk_pop.h"
#include "acnh_motion.h"

namespace acnh::crit_caught {

inline int Phase(uint64_t at, uint64_t now) {
    if (!at)
        return 0;
    const uint64_t age = now - at;
    return age < motion::ListOutMs ? 1 : age < motion::ListOutMs + motion::CaughtBandMs ? 2 : 0;
}

inline uint64_t Key(uint64_t at, uint64_t now) {
    const int p = Phase(at, now);
    return static_cast<uint64_t>(p + 1) | chk_pop::Key(p != 0, now) << 2;
}

} // namespace acnh::crit_caught
