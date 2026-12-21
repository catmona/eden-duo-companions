// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "acnh_motion.h"

namespace acnh::slide {

/// whether a page's new content may show `since` ms after it was published: its pictures loaded (activity moved past
/// act0 and went quiet), or nothing to load (drawn PicsAskMs ago with no load), or SlideWaitMs at the latest
inline bool Go(uint64_t since, bool busy, uint64_t act, uint64_t act0, uint64_t now) {
    if (since >= static_cast<uint64_t>(motion::SlideWaitMs))
        return true;
    if (busy)
        return false;
    if (act != act0)
        return now - act >= static_cast<uint64_t>(motion::CoverQuietMs);
    return since >= static_cast<uint64_t>(motion::PicsAskMs);
}

}
