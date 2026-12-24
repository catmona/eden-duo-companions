// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: the game keeps no flag for these dailies: the tiles say what was done today (a hit rock is marked, a shaken tree lost its content)
#pragma once

#include <cstddef>
#include <cstdint>

namespace acnh::field_watch {

/// Done so far on this game day. A row that is not ok is not known: keep what the checklist had.
struct DayCounts {
    int fossils = 0, spot = 0, rocks = 0, trees = 0, nests = 0; ///< at most 4, 1, 15, 2, 5
    bool ok_fossils = false, ok_spot = false, ok_rocks = false, ok_trees = false, ok_nests = false;
    bool money = false; ///< the day's money rock was hit (one of `rocks` too; known with ok_rocks)
};

/// What one read of the first item layer says.
struct Tiles {
    bool valid = false;           ///< the bytes look like an island
    int fossils = 0;              ///< fossils the game buried and nobody dug up
    int spot = 0;                 ///< the glowing spot with the 1,000 Bells
    int rocks = 0;                ///< rocks hit today
    bool money = false;           ///< the money rock is one of them
    int nests = 0, furniture = 0; ///< still in the trees
    int trees = 0;                ///< grown trees that can hold something
    bool operator==(const Tiles&) const = default;
};
Tiles Scan(const uint8_t* items, size_t bytes);

class Watch {
public:
    /// `game_day`: days since 1970 by the game's clock, changing at 5 AM. `made_day`: the game day the
    /// island's tiles were made for (main.dat 0x1E3700). `island`: its id. The day's first good read
    /// counts at once; later a count changes only after two reads in a row that say the same, and never
    /// goes back on the same day.
    const DayCounts& Update(int64_t game_day, int64_t made_day, uint32_t island, bool read_ok,
                            const Tiles& t);
    // WHY: the field is read every 2 s, so for up to 2 s after 5 AM, or after another save is loaded, the counts are still those of the day or the island before; an island whose id is not read (0) is not another one
    DayCounts Counts(int64_t game_day, uint32_t island) const {
        return game_day == day && (!island || (island & 0x3FF) == of) ? out : DayCounts{};
    }

    /// The day's state as one number for a companion flag (below 2^51, 0 = nothing yet).
    int64_t Save() const;
    /// Takes back a number from Save(), before the first Update. Update drops it when it is of another
    /// day or island.
    void Load(int64_t kept);

private:
    int64_t day = 0;
    uint32_t of = 0;                                      ///< the island id's low 10 bits
    int most_fossils = 0, most_nests = 0, most_trees = 0; ///< the most of each seen today
    DayCounts out;
    Tiles last;
};

}
