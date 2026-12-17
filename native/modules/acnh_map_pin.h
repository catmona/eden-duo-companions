// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>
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
// WHY: the game's player state table (Thor probe "table T1 n=329", 12-07) names the surface states cEnterInWater, cJumpInWater, cSwim*, cDemoSwimSpeak and the dive states cDive*, cDemoDiveSpeak
inline constexpr int kWaterDry = 0, kWaterSwim = 1, kWaterDive = 2;
inline int WaterOf(std::string_view sm) {
    if (sm.starts_with("cDive") || sm == "cDemoDiveSpeak")
        return kWaterDive;
    if (sm.starts_with("cSwim") || sm == "cEnterInWater" || sm == "cJumpInWater" || sm == "cDemoSwimSpeak")
        return kWaterSwim;
    return kWaterDry;
}
/// World units past the drawn map before the pin takes its edge form, and back inside it before it leaves it.
inline constexpr double kEdgeIn = 12.0, kEdgeOut = 8.0;
/// A new water state shows once it has held this long; dry to wet shows at once.
inline constexpr uint64_t kWaterHold = 400;
/// The player's pin off the drawn map and in the water: edge (the true spot is past the map, with hysteresis),
/// angle (screen degrees from the map to the true spot, 0 right, 90 up, in 5 degree steps) and water (held).
struct SwimPin {
    bool edge = false;
    int angle = 0;
    int water = kWaterDry;
    int seen = kWaterDry;
    uint64_t seen_at = 0;
    void Update(double x, double z, int now_water, uint64_t now) {
        if (x > -9000.0 && z > -9000.0) {
            const double x0 = kZoomX0, x1 = kZoomX0 + kZoomW, z0 = kZoomZ0, z1 = kZoomZ0 + kZoomH;
            const double nx = std::clamp(x, x0, x1), nz = std::clamp(z, z0, z1);
            const double past = std::hypot(x - nx, z - nz);
            const double inside = std::min({x - x0, x1 - x, z - z0, z1 - z});
            if (!edge && past > kEdgeIn)
                edge = true;
            else if (edge && past == 0.0 && inside > kEdgeOut)
                edge = false;
            if (past > 0.0) {
                const double deg = std::atan2(-(z - nz), x - nx) * 180.0 / 3.14159265358979323846;
                angle = (static_cast<int>(std::lround(deg / 5.0)) * 5 + 360) % 360;
            }
        }
        if (now_water != seen)
            seen = now_water, seen_at = now;
        if (seen != water && (water == kWaterDry || now - seen_at >= kWaterHold))
            water = seen;
    }
};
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
