// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_field_watch.h"

#include <algorithm>

#include "acnh_field.h"

namespace acnh::field_watch {

namespace {

// One tile is 8 bytes: u16 id, u8 state, u8, u8 data[4].
constexpr uint16_t Empty = 0xFFFE;
constexpr uint16_t Fossil = 2579, Bells1000 = 2114, Bells100 = 2105, WaspNest = 3263;
constexpr uint8_t Buried = 0x04;
constexpr uint16_t RockFirst = 60178, RockLast = 60182;

constexpr int FossilsADay = 4, NestsADay = 5, FurnitureADay = 2, CoinsADay = 15;
constexpr int MostFossils = 15, MostRocks = 15; ///< what Save() has room for
/// With fewer trees the game cannot hide everything: then the day's number is the most that was seen.
constexpr int EnoughTrees = CoinsADay + NestsADay + FurnitureADay;
constexpr int SparseField = 1000; ///< an island has far more empty tiles than this

/// Grown trees without fruit: data[0..1] is the item inside, 0 when there is none or it fell out.
constexpr bool HoldsItems(uint16_t id) {
    return id == 60000 || id == 60009 ||              // broadleaf, cedar
           id == 60567 || id == 60570 || id == 61004; // decorated cedars, cherry blossom
}

void Raise(int& n, int now, int cap) {
    n = std::max(n, std::clamp(now, 0, cap));
}

} // namespace

Tiles Scan(const uint8_t* p, size_t bytes) {
    Tiles t;
    int empty = 0;
    for (const uint8_t* end = p + bytes / 8 * 8; p != end; p += 8) {
        const uint16_t id = static_cast<uint16_t>(p[0] | p[1] << 8);
        if (id == Empty) {
            ++empty;
        } else if (id == Fossil) {
            t.fossils += (p[2] & Buried) && (p[6] & 1); // one put back by a player lacks the 1
        } else if (id == Bells1000) {
            t.spot += (p[2] & Buried) && (p[6] & 1);
        } else if (id >= RockFirst && id <= RockLast) {
            const bool hit = p[5] || p[6]; // how often, and the Bells that came out
            t.rocks += hit;
            t.money |= hit && p[4] == 1;
        } else if (HoldsItems(id)) {
            ++t.trees;
            const uint16_t in = static_cast<uint16_t>(p[4] | p[5] << 8);
            t.nests += in == WaspNest;
            t.furniture += in && in != WaspNest && in != Bells100;
        } else if (id == 0) {
            return {}; // not an island (yet)
        }
    }
    t.valid = bytes == field::LayerSize && empty >= SparseField;
    return t;
}

const DayCounts& Watch::Update(int64_t game_day, int64_t made_day, uint32_t island, bool read_ok,
                               const Tiles& t) {
    if (game_day <= 0 || !island)
        return out;
    island &= 0x3FF;
    if (game_day != day || island != of) {
        *this = {};
        day = game_day;
        of = island;
    }
    // After 5 AM the tiles are yesterday's until the game has made the new day.
    if (!read_ok || !t.valid || made_day != game_day) {
        last = {};
        return out;
    }
    // map14 (rocks "Also today"): the first good read of a day is taken at once; after that a change counts
    // only when two reads in a row say the same. Waiting for the second read left a page opened in the first
    // two seconds of a sample without its daily rows (the device samples the field every 2 s).
    const bool first = !out.ok_rocks;
    if (t != last && !first) {
        last = t;
        return out;
    }
    last = t;
    Raise(most_fossils, t.fossils, MostFossils);
    Raise(most_nests, t.nests, NestsADay);
    Raise(most_trees, t.furniture, FurnitureADay);
    const bool enough = t.trees >= EnoughTrees;
    const int nests = enough ? NestsADay : most_nests;
    const int trees = enough ? FurnitureADay : most_trees;

    // Fossils of earlier days stay in the ground, so a day can start with more than four.
    Raise(out.fossils, std::max(most_fossils, FossilsADay) - t.fossils, FossilsADay);
    Raise(out.spot, t.spot == 0, 1);
    Raise(out.rocks, t.rocks, MostRocks);
    out.money |= t.money;
    out.ok_fossils = out.ok_spot = out.ok_rocks = true;
    out.ok_nests |= nests > 0;
    Raise(out.nests, nests - t.nests, NestsADay);
    // More than two: something of the season hangs in the trees too, so this row cannot be told.
    out.ok_trees = trees > 0 && t.furniture <= FurnitureADay;
    if (out.ok_trees)
        Raise(out.trees, trees - t.furniture, FurnitureADay);
    return out;
}

int64_t Watch::Save() const {
    if (!out.ok_rocks)
        return 0;
    int64_t v = 0;
    const auto put = [&](int64_t n, int bits) { v = v << bits | n; };
    put(day, 16);
    put(of, 10);
    put(most_fossils, 4);
    put(most_nests, 3);
    put(most_trees, 2);
    put(out.fossils, 3);
    put(out.spot, 1);
    put(out.rocks, 4);
    put(out.trees, 2);
    put(out.nests, 3);
    put(out.money, 1);
    put(out.ok_trees, 1);
    put(out.ok_nests, 1);
    return v;
}

void Watch::Load(int64_t v) {
    if (v <= 0 || v >> 51 || day) // a run that already has a day keeps its own
        return;
    const auto take = [&](int bits) {
        const int n = static_cast<int>(v & ((1 << bits) - 1));
        v >>= bits;
        return n;
    };
    out.ok_nests = take(1);
    out.ok_trees = take(1);
    out.money = take(1);
    out.nests = std::min(take(3), NestsADay);
    out.trees = std::min(take(2), FurnitureADay);
    out.rocks = take(4);
    out.spot = take(1);
    out.fossils = std::min(take(3), FossilsADay);
    most_trees = std::min(take(2), FurnitureADay);
    most_nests = std::min(take(3), NestsADay);
    most_fossils = take(4);
    of = static_cast<uint32_t>(take(10));
    day = take(16);
    out.ok_fossils = out.ok_spot = out.ok_rocks = true;
}

} // namespace acnh::field_watch
