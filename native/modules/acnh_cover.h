// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "acnh_motion.h"

namespace acnh::cover {

/// Whether a page's paper (manifest pg.cover.<page>) lifts now, since_ms after its page or
/// Collection tab came. warm: nothing loaded since it was last seen whole; quiet: its pictures are
/// in; entering: it came by a page change.
inline constexpr bool Lifts(int64_t since_ms, bool warm, bool quiet, bool entering) {
    // WHY: a transition draws covers by gate and keeps its last picture for the shrink
    // (mod_pages.cpp)
    return since_ms < 0 || warm || quiet ||
           since_ms >= (entering ? motion::CoverEarlyMs : motion::CoverHoldMs);
}

} // namespace acnh::cover
