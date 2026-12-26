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

/// Whether a page whose paper has lifted shows its pictures (pg.pics; Pockets' paper itself waits for it).
/// capped: the paper lifted at its limit, not because the pictures were in; asked_ahead: they were asked for before it opened, so they may all be in when its first frame has asked for the rest.
inline constexpr bool Shows(int64_t since_ms, bool capped, bool asked_ahead, bool quiet) {
    // WHY: a fade still going when the page has grown blinks for a frame on the Thor (Peanuts 0.2.2.1)
    return since_ms < 0 || (!capped && !asked_ahead) || (quiet && since_ms >= motion::CoverHoldMs) ||
           (quiet && asked_ahead && since_ms >= motion::CoverQuietMs && since_ms <= motion::PicsEarlyMs) || since_ms >= motion::PicsMaxMs;
}

} // namespace acnh::cover
