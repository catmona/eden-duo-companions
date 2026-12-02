// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// What lies on the island, counted from the field item layers of main.dat, and the two dailies that
// follow from it: flowers watered today and the message bottle. No game memory in here.
#pragma once

#include <cstddef>
#include <cstdint>

#include "acnh_flowers.h"

namespace acnh::field {

constexpr size_t LayerSize = 0x6C000; ///< 288 x 192 items of 8 bytes

struct Count {
    int flowers = 0, watered = 0; ///< flower plants, and those with today's water bit
    int bottles = 0;              ///< message bottles that washed ashore
    int turnips = 0;              ///< good turnips
    int gyroids = 0;              ///< gyroid fragments still in the ground
    flowers::Island island;       ///< the flowers by colour and genes
};
/// Adds a run of 8-byte items. `flowers`: plants only grow in the first layer.
void Scan(const uint8_t* items, size_t bytes, bool flowers, Count& c);
/// Turnips in one item id: bundles of 10 to 100 (2632-2641), 0 for anything else, spoiled ones too.
constexpr int Turnips(uint16_t id) {
    return id >= 2632 && id <= 2641 ? (id - 2631) * 10 : 0;
}

/// The bottle is done when it lay on the beach on this game day and two good reads no longer find it.
/// A failed read, another save or a new day never ticks it.
class Bottle {
public:
    bool Update(int64_t game_day, uint64_t save, bool read_ok, int bottles);

private:
    int64_t day = 0;
    uint64_t of = 0;
    bool seen = false, done = false;
    int gone = 0;
};

/// Done when a number the game only counts up is higher than the lowest one seen on this game day.
/// -1 = not read: changes nothing. Another save or a new day starts over.
class Rise {
public:
    bool Update(int64_t game_day, uint64_t save, int value);

private:
    int64_t day = 0;
    uint64_t of = 0;
    int low = -1;
    bool done = false;
};

/// All flowers have their water: counted on the plants, or it rained since 5 AM.
constexpr bool Watered(bool read_ok, const Count& c, bool rained) {
    return read_ok && c.flowers > 0 && (rained || c.watered >= c.flowers);
}

} // namespace acnh::field
