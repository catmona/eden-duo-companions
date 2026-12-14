// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: thor/goto.py parses these log lines: "ACNH pos x= z= face= stage=" and "ACNH place <kind> x= z= door_face= [owner= sp= var=]"

#pragma once

#include "acnh_live.h"

namespace acnh::nav {

/// Call once per sample, after the reader ran. Logs a pos line when the player moved more than
/// kMoveUnits (or turned, or the stage changed) and at least kMinGapMs passed; the place lines
/// once the structure list is read, again whenever the stage changes and every kPlaceEveryMs.
void Log(const EdenDsmodHostApi& host, const live::LiveSnapshot& snap);

}
