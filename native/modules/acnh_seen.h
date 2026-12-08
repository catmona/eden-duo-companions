// SPDX-License-Identifier: GPL-3.0-or-later
// "A save was ever read": the one fact the first-boot page waits on. It is kept in a flag (slot 363, after the turnip
// book's 355-362; keptflags.py and Publisher::KeptIn) so it survives an app or game restart, and it only ever goes
// from not-seen to seen: nothing here resets it.
#pragma once

#include <cstdint>

namespace acnh::seen {

constexpr int Slot = 363; ///< kept-flag slot (the turnip book's 355-362 before it, the best sale's 364 after it)

struct Seen {
    bool loaded = false; ///< the companion handed over what it kept
    bool stored = false; ///< what it kept
    bool now = false;    ///< a save was read in this run

    /// The kept flag came in; returns the next slot, 0 = it was the last.
    int Load(int64_t v) {
        stored = v != 0;
        loaded = true;
        return 0;
    }
    /// Every tick: `read` is true while a save and a player's data are being read.
    void See(bool read) { now = now || read; }
    /// What is published (boot.ever) and what the kept flag is set to.
    bool Ever() const { return stored || now; }
    /// The first-boot page shows: the kept value is in and no save was ever read.
    bool First() const { return loaded && !Ever(); }
};

} // namespace acnh::seen
