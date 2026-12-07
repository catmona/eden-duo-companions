// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Navigation log lines for the PC tool thor/goto.py: the player's world position and the building
// list, published into logcat through the host log (no page, no state, no per-tick work beyond a
// few float compares).
//   ACNH pos x=<world x> z=<world z> face=<degrees 0..359 or -1> stage=<stage name>
//   ACNH place <kind> x=<world x> z=<world z> door_face=<0..3> [owner=<slot> sp=<n> var=<n>]

#pragma once

#include "acnh_live.h"

namespace acnh::nav {

/// Call once per sample, after the reader ran. Logs a pos line when the player moved more than
/// kMoveUnits (or turned, or the stage changed) and at least kMinGapMs passed; the place lines
/// once the structure list is read, again whenever the stage changes and every kPlaceEveryMs.
void Log(const EdenDsmodHostApi& host, const live::LiveSnapshot& snap);

} // namespace acnh::nav
