// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_field.h"

#include <bitset>

namespace acnh::field {
namespace {

constexpr uint16_t MessageBottle = 0x16A1;
constexpr uint16_t GyroidFragment = 14546;
constexpr int First = 60015, Last = 60521;

// FgMainParam rows named PltFlw* (first id, last id). The ids between them are other plants. Left out:
// 60609, the lily of the valley, so the row cannot get stuck on it.
constexpr uint16_t Flowers[][2] = {
    {60015, 60020}, {60041, 60043}, {60151, 60159}, {60221, 60259}, {60260, 60286}, {60296, 60313},
    {60378, 60386}, {60388, 60405}, {60420, 60431}, {60433, 60447}, {60466, 60468}, {60472, 60472},
    {60474, 60475}, {60479, 60479}, {60482, 60483}, {60487, 60490}, {60496, 60498}, {60502, 60504},
    {60507, 60507}, {60512, 60517}, {60521, 60521}};

using Set = std::bitset<Last - First + 1>;
const Set& FlowerIds() {
    static const Set ids = [] {
        Set b;
        for (const auto& r : Flowers)
            for (int i = r[0]; i <= r[1]; ++i)
                b.set(i - First);
        return b;
    }();
    return ids;
}

} // namespace

void Scan(const uint8_t* p, size_t bytes, bool flowers, Count& c) {
    const Set& ids = FlowerIds();
    for (const uint8_t* end = p + bytes / 8 * 8; p != end; p += 8) {
        const uint16_t id = static_cast<uint16_t>(p[0] | p[1] << 8);
        if (id == 0xFFFE)
            continue;
        if (id >= First && id <= Last) {
            if (flowers && ids[id - First]) {
                ++c.flowers;
                c.watered += p[6] >> 7; // bytes 5-6: days watered, one bit per visitor, today
                c.island.Add(id, p[4]);
            }
        } else if (id == MessageBottle) {
            c.bottles += !(p[2] & 0x20); // 0x20: put down by a player
        } else if (id == GyroidFragment) {
            c.gyroids += (p[2] & 0x24) == 0x04; // 0x04: in the ground
        } else {
            c.turnips += Turnips(id);
        }
    }
}

bool Bottle::Update(int64_t game_day, uint64_t save, bool read_ok, int bottles) {
    if (game_day <= 0 || !save)
        return false;
    if (game_day != day || save != of) {
        day = game_day;
        of = save;
        seen = done = false;
        gone = 0;
    }
    if (!read_ok)
        return done;
    if (bottles > 0) {
        seen = true;
        gone = 0;
    } else if (seen && ++gone >= 2) {
        done = true;
    }
    return done;
}

bool Rise::Update(int64_t game_day, uint64_t save, int value) {
    if (game_day <= 0 || !save)
        return false;
    if (game_day != day || save != of) {
        day = game_day;
        of = save;
        low = -1;
        done = false;
    }
    if (value < 0)
        return done;
    if (low < 0 || value < low)
        low = value;
    done = done || value > low;
    return done;
}

} // namespace acnh::field
