// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "acnh_types.h"

namespace acnh {


// WHY: the runtime draws pictures nearest-neighbour and publishes no zoom value, so the base and the 2x / 3x tiles are rendered at the displayed resolution and shown from a min_zoom on
inline constexpr float kZoomX0 = 60.f, kZoomZ0 = 68.f, kZoomW = 1328.f, kZoomH = 1145.f;
inline constexpr int kZoomBaseW = 804, kZoomBaseH = 693;
inline constexpr float kZoomPpu = 804.f / 1328.f;
inline constexpr float kZoomTile = 332.f;
inline constexpr int kZoomTilesX = 4, kZoomTilesY = 4;
inline constexpr int kZoomMargin = 4;
/// A moving pin as it is drawn at zoom 1, in px around the spot it points at: half its width, what
/// stands above the spot and below it. Zoomed in, the pins take less of the world than at zoom 1.
struct MapPinSize {
    float half, up, down;
};
inline constexpr MapPinSize kPinPlayer{23.f, 60.f, 3.f};
inline constexpr MapPinSize kPinBadge{31.f, 71.f, 3.f};
/// The spot a moving pin is drawn at: its own, or the nearest one where the whole pin is on the map
/// (swimming, a boat, another island's coordinates). Below -9000 = an empty slot, left as it is.
inline std::array<double, 2> PinOnMap(double x, double z, const MapPinSize& pin) {
    if (x <= -9000.0 || z <= -9000.0)
        return {x, z};
    const auto in = [](double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; };
    return {in(x, kZoomX0 + pin.half / kZoomPpu, kZoomX0 + kZoomW - pin.half / kZoomPpu),
            in(z, kZoomZ0 + pin.up / kZoomPpu, kZoomZ0 + kZoomH - pin.down / kZoomPpu)};
}
/// One rule for every building icon (box: centre x, z, half w, half h, world): the pin stands ABOVE its tip, so
/// when the pin's body (tip up `pin.up` px, `pin.half` px each side) overlaps an icon, the tip steps the shortest
/// way off it: up onto the icon's top edge (the pin stands on the roof) or sideways past its side, whichever moves
/// it less and lands clear of every icon (else the roof). Zoomed in, the icons grow faster than the pin, so a pin
/// clear at zoom 1 stays clear. With `prefer` (the spot it stood on last sample) a way off that stays near it wins
/// until another is clearly shorter, so a pin walking past an icon does not flip sides at its middle.
inline std::array<double, 2> PinOffIcons(double x, double z, const std::vector<std::array<float, 4>>& boxes,
                                         const MapPinSize& pin, const std::array<double, 2>* prefer = nullptr) {
    const double hp = pin.half / kZoomPpu, up = pin.up / kZoomPpu;
    const auto hits = [&](double px, double pz, const std::array<float, 4>& b) {
        return std::abs(px - b[0]) < b[2] + hp && pz > b[1] - b[3] && pz - up < b[1] + b[3];
    };
    const auto clear = [&](double px, double pz) {
        for (const auto& b : boxes)
            if (hits(px, pz, b))
                return false;
        return true;
    };
    for (int pass = 0; pass < 3; ++pass) {
        const std::array<float, 4>* on = nullptr;
        for (const auto& b : boxes)
            if (hits(x, z, b)) {
                on = &b;
                break;
            }
        if (!on)
            break;
        const auto& b = *on;
        const std::array<std::array<double, 2>, 3> to{{{x, b[1] - b[3] - 1e-3},
                                                       {b[0] - b[2] - hp - 1e-3, z},
                                                       {b[0] + b[2] + hp + 1e-3, z}}};
        int best = 0;
        double best_d = 1e30;
        for (int k = 0; k < 3; ++k) {
            const double d =
                std::abs(to[k][0] - x) + std::abs(to[k][1] - z) +
                (prefer
                     ? 0.5 * (std::abs(to[k][0] - (*prefer)[0]) + std::abs(to[k][1] - (*prefer)[1]))
                     : 0.0);
            if (d < best_d && clear(to[k][0], to[k][1]))
                best = k, best_d = d;
        }
        x = to[best][0], z = to[best][1];
    }
    return {x, z};
}
/// One night treatment for the whole island picture, base and zoom tiles alike (key ?n=1, published while clock.night):
/// every drawn pixel takes the night shade kNightIsland (the C2 night sea 3a5a9a is the day sea 7fd8c1 at about this
/// blue-heavy dim), so the land, the beaches, the rivers and the coast water sit in the night together and keep
/// their contrast to one another.
inline constexpr float kNightIsland[3] = {0.55f, 0.62f, 0.85f};
/// The island's own water (ZoomFillWater's day sea 7fd8c1 and the RT's coast shallows) takes the page's sea of the
/// look exactly (theme.cpp C2Accent: C2 3a5a9a, dark 26465a, black 0c2230); the land takes the shade (C2) or a softer dim.
/// look: 1 C2 night, 2 dark, 3 black.
inline bool IslandWater(const uint8_t* p) {
    return p[1] >= p[0] + 40 && p[2] >= p[0] + 20 && p[1] >= 150 && p[2] >= 140;
}
inline void NightIsland(Image& im, int look = 1) {
    static constexpr uint8_t kSea[4][3] = {{0, 0, 0}, {0x3a, 0x5a, 0x9a}, {0x26, 0x46, 0x5a}, {0x0c, 0x22, 0x30}};
    static constexpr float kDim[4][3] = {{1, 1, 1}, {0.55f, 0.62f, 0.85f}, {0.78f, 0.80f, 0.86f}, {0.66f, 0.68f, 0.74f}};
    look = look < 1 || look > 3 ? 1 : look;
    for (size_t i = 0; i + 3 < im.rgba.size(); i += 4) {
        uint8_t* p = &im.rgba[i];
        if (!p[3])
            continue;
        if (IslandWater(p)) {
            p[0] = kSea[look][0], p[1] = kSea[look][1], p[2] = kSea[look][2];
            continue;
        }
        for (int c = 0; c < 3; ++c)
            p[c] = static_cast<uint8_t>(p[c] * kDim[look][c] + 0.5f);
    }
}

}
