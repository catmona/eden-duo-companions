// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ACNH map: the zoom box, the moving pins' sizes and spots, the night shade (header only, map13: host-tested alone).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "acnh_types.h"

namespace acnh {


// ---- zoomable page view (mapzoom lane) ---------------------------------------------------------
// The Map page shows the island box world X 60..1388 x Z 68..1213 (acres 1..8 / 1..7 plus the
// coast, wide enough for the hotel on its pier on either side: its icon's centre is at about
// X 122 in the south-west and X 1324 in the south-east, so both have 62..64 units to the edge) in a
// runtime map widget of the ratio 804 x 693, pinch/drag zoomable. The runtime draws pictures
// nearest-neighbour and publishes no zoom value, so sharpness at every zoom comes from pictures
// rendered at the displayed resolution: the base (zoom 1, exactly 1:1) and square tiles of the same
// box at 2x and 3x, which the page shows from a zoom threshold on (map widget groups with
// min_zoom). World positions on the page: x = world X, y = -world Z (y up).
inline constexpr float kZoomX0 = 60.f, kZoomZ0 = 68.f, kZoomW = 1328.f, kZoomH = 1145.f;
inline constexpr int kZoomBaseW = 804, kZoomBaseH = 693; // canvas px of the box at zoom 1
inline constexpr float kZoomPpu = 804.f / 1328.f;        // canvas px per world unit, zoom 1
inline constexpr float kZoomTile = 332.f;                // world units per tile side
inline constexpr int kZoomTilesX = 4, kZoomTilesY = 4;   // tiles per level (last row overhangs)
inline constexpr int kZoomMargin = 4;                    // px rendered past each tile edge
/// A moving pin as it is drawn at zoom 1, in px around the spot it points at: half its width, what
/// stands above the spot and below it. Zoomed in, the pins take less of the world than at zoom 1.
struct MapPinSize {
    float half, up, down;
};
inline constexpr MapPinSize kPinPlayer{23.f, 60.f, 3.f}; // map/icon/player 44 x 59 and its shadow
inline constexpr MapPinSize kPinBadge{31.f, 71.f, 3.f};  // ui/map/marker, the tapped one (1.2 x 50)
/// The spot a moving pin is drawn at: its own, or the nearest one where the whole pin is on the map
/// (swimming, a boat, another island's coordinates). Below -9000 = an empty slot, left as it is.
inline std::array<double, 2> PinOnMap(double x, double z, const MapPinSize& pin) {
    if (x <= -9000.0 || z <= -9000.0)
        return {x, z};
    const auto in = [](double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; };
    return {in(x, kZoomX0 + pin.half / kZoomPpu, kZoomX0 + kZoomW - pin.half / kZoomPpu),
            in(z, kZoomZ0 + pin.up / kZoomPpu, kZoomZ0 + kZoomH - pin.down / kZoomPpu)};
}
/// map13 (judge r4: the player's pin half hid the pink house on 19 device screens). The pin stands ABOVE its tip, so
/// a tip just below a building (the player at their own door) covered the icon though the tip was outside it; the
/// map12 rule only looked at the tip. One rule for every building icon (box: centre x, z, half w, half h, world):
/// when the pin's body (tip up `pin.up` px, `pin.half` px each side) overlaps an icon, the tip steps the shortest
/// way off it: up onto the icon's top edge (the pin stands on the roof) or sideways past its side, whichever moves
/// it less and lands clear of every icon (else the roof). Zoomed in, the icons grow faster than the pin, so a pin
/// clear at zoom 1 stays clear.
inline std::array<double, 2> PinOffIcons(double x, double z, const std::vector<std::array<float, 4>>& boxes,
                                         const MapPinSize& pin) {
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
            const double d = std::abs(to[k][0] - x) + std::abs(to[k][1] - z);
            if (d < best_d && clear(to[k][0], to[k][1]))
                best = k, best_d = d;
        }
        x = to[best][0], z = to[best][1];
    }
    return {x, z};
}
/// map13 (judge r4: at night only the page's sea went dark; the island picture kept its day grass, sand and the
/// day-teal water along the coast, x 100-250 y 325-600 on Home). One night treatment for the whole island picture,
/// base and zoom tiles alike (key ?n=1, published while clock.night): every drawn pixel takes the night shade
/// kNightIsland (the C2 night sea 3a5a9a is the day sea 7fd8c1 at about this blue-heavy dim), so the land, the
/// beaches, the rivers and the coast water sit in the night together and keep their contrast to one another.
inline constexpr float kNightIsland[3] = {0.55f, 0.62f, 0.85f};
inline void NightIsland(Image& im) {
    for (size_t i = 0; i + 3 < im.rgba.size(); i += 4)
        if (im.rgba[i + 3])
            for (int c = 0; c < 3; ++c)
                im.rgba[i + c] = static_cast<uint8_t>(im.rgba[i + c] * kNightIsland[c] + 0.5f);
}

} // namespace acnh
