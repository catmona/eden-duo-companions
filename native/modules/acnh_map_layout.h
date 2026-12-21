// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "acnh_map_pin.h"

namespace acnh {

inline constexpr float kMarkerGlide = 240.f;
inline constexpr uint64_t kMarkerFresh = 500;
inline void Glide(float& ox, float& oz, float tx, float tz, float most) {
    const float dx = tx - ox, dz = tz - oz, d = std::hypot(dx, dz);
    if (d <= most) {
        ox = tx, oz = tz;
        return;
    }
    ox += dx * most / d, oz += dz * most / d;
}
inline float GlideStep(uint64_t was, uint64_t now) {
    return was && now >= was && now - was <= kMarkerFresh
               ? kMarkerGlide * static_cast<float>(now - was) / 1000.f
               : 1e9f;
}
inline constexpr double kEdgeIn = 12.0, kEdgeOut = 8.0;
inline constexpr uint64_t kWaterHold = 400;
inline constexpr int kEdgeLeft = 1, kEdgeRight = 2, kEdgeTop = 3, kEdgeBottom = 4, kCornerTL = 5, kCornerTR = 6,
                     kCornerBL = 7, kCornerBR = 8;
// WHY: a straight edge's 35 px arrow sits 18 px clear of the edge; its glow keeps its centre 26 px in, on the edge
inline constexpr double kArrowInsetPx = 38.0, kGlowInsetPx = 26.0, kCornerArrowInsetPx = 34.0;
inline constexpr double kFar1 = 80.0, kFar2 = 200.0, kFarBand = 6.0;
inline constexpr float kEdgeArrowScale[3] = {1.0f, 0.92f, 0.86f}, kEdgeGlowScale[3] = {1.0f, 0.82f, 0.66f};
// WHY: the Main page's map widget is 747 x 802 px at y 138 + home.mapdy and fits the island area by width; its card's sea runs from y 22 down to the event bar's card under the map (y 952 / 880 / 808 for 1 / 2 / 3+ live events, none with 0: the card's own bottom, y 1056), drawn over the map (patch_swimmark asserts these)
inline constexpr double kMapX0Px = 22.0, kMapWPx = 747.0, kMapHPx = 802.0, kMapTopPx = 138.0;
inline constexpr double kHomePpu = kMapWPx / kZoomW;
inline constexpr double kFrameX0 = kZoomX0, kFrameX1 = kZoomX0 + kZoomW;
inline constexpr double kCardTopPx = 22.0, kCardBottomPx = 1056.0, kMapMidPx = kMapTopPx + kMapHPx / 2;
// WHY: the island-name ribbon (rib.w px wide, centred at x 396 on the card) covers the card's top: its plate ends at y 114 px and its 80 px tails at y 145; there its bottom is the edge
inline constexpr double kRibbonMidPx = 396.0, kRibbonTailPx = 80.0, kRibbonPlateBottomPx = 114.0, kRibbonTailBottomPx = 145.0;
inline constexpr int kEdgeRibbon = 9;
inline double EdgeUnits(double px) {
    return px / kHomePpu;
}
inline double BarTopPx(int live_events) {
    return live_events <= 0 ? kCardBottomPx : live_events == 1 ? 952.0 : live_events == 2 ? 880.0 : 808.0;
}
// WHY: the island's land (north rocks to south beach) sits this far below the middle of the zoom area at kHomePpu: 16 px on the lab island (Marlowe, lab 12-21), 13.5 px on the Thor's (run-1221m s3-bottom.jpg); the outer ring's beach is wider in the south
inline constexpr double kLandMidPx = 15.0;
inline int HomeRestDy(double bottom_px) {
    return static_cast<int>(std::lround((kRibbonTailBottomPx + bottom_px) / 2 - kLandMidPx - kMapMidPx));
}
inline int HomeMapDy(int live_events) {
    return HomeRestDy(BarTopPx(live_events));
}
inline double HomeZ(double page_y, int dy) {
    return (kZoomZ0 + kZoomH / 2) + (page_y - kMapMidPx - dy) / kHomePpu;
}
struct EdgeFrame {
    double x0 = kFrameX0, x1 = kFrameX1, z0 = 0, z1 = 0, card_z1 = 0, rib_w = 360.0;
};
inline EdgeFrame CardFrameAt(int live_events, double rib_w, int dy) {
    return {kFrameX0, kFrameX1, HomeZ(kCardTopPx, dy), HomeZ(BarTopPx(live_events), dy), HomeZ(kCardBottomPx, dy), rib_w};
}
inline EdgeFrame CardFrame(int live_events, double rib_w = 360.0) {
    return CardFrameAt(live_events, rib_w, HomeMapDy(live_events));
}
struct SelView {
    double cx = 0, cz = 0, ppw = 1, mid_y = kMapMidPx;
    double PxX(double x) const { return kMapX0Px + kMapWPx / 2 + (x - cx) * ppw; }
    double PxY(double z) const { return mid_y + (z - cz) * ppw; }
    double X(double px) const { return cx + (px - kMapX0Px - kMapWPx / 2) / ppw; }
    double Z(double py) const { return cz + (py - mid_y) / ppw; }
};
// WHY: a tapped resident moves the map to the rect mres.<e>.rx0..ry1 around (x, z); the runtime fits it into the widget and keeps the window on the island (eden-duo mod_map_view_rect.h FitWorldRect, mod_ui_map_widget.cpp clamp_view)
inline SelView ResSelView(double x, double z, int live_events) {
    const double x0 = static_cast<double>(std::lround(x - kZoomTile)), x1 = static_cast<double>(std::lround(x + kZoomTile));
    const double y0 = -static_cast<double>(std::lround(z + kZoomH / 4.0)), y1 = -static_cast<double>(std::lround(z - kZoomH / 4.0));
    SelView v;
    v.ppw = std::min(kMapWPx / (x1 - x0), kMapHPx / (y1 - y0));
    const double hw = kMapWPx / 2 / v.ppw, hh = kMapHPx / 2 / v.ppw;
    v.cx = std::clamp((x0 + x1) / 2, kZoomX0 + hw, kZoomX0 + kZoomW - hw);
    v.cz = -std::clamp((y0 + y1) / 2, -(kZoomZ0 + kZoomH) + hh, -kZoomZ0 - hh);
    v.mid_y = kMapMidPx + HomeMapDy(live_events);
    return v;
}
// WHY: NamePlate (acnh_map_icons.cpp) draws the plate kPlateHPx tall with its shadow kPlateShadowPx under it; the brief's gap is 6 px and the card inset DESIGN.md's 18 px
inline constexpr double kPlateHPx = 60.0, kPlateShadowPx = 4.0, kPlateGapPx = 6.0, kCardInsetPx = 18.0;
inline constexpr double kPlateHoldPx = 24.0;
// WHY: the plate marker's picture box (patch_r1221plate2 sets its manifest size to this): a plate wider than the box would be cut
inline constexpr double kPlateBoxPx = 480.0;
inline SelView HomeView(int live_events) {
    SelView v;
    v.cx = kZoomX0 + kZoomW / 2;
    v.cz = kZoomZ0 + kZoomH / 2;
    v.ppw = kHomePpu;
    v.mid_y = kMapMidPx + HomeMapDy(live_events);
    return v;
}
inline constexpr double kPlateDropPx = 90.0;
inline std::array<double, 2> PlateSpotPx(double x, double below, double above, double pw, int live_events,
                                         const std::vector<std::array<double, 5>>& keep = {}, bool centred = false) {
    const double top_px = kMapTopPx + HomeMapDy(live_events);
    const double l = kMapX0Px + kCardInsetPx, r = kMapX0Px + kMapWPx - kCardInsetPx;
    const double t = top_px + kCardInsetPx, b = std::min(top_px + kMapHPx, BarTopPx(live_events)) - kCardInsetPx;
    const double h = kPlateHPx + kPlateShadowPx;
    double top = below + kPlateGapPx;
    if (top + h > b)
        top = above - kPlateGapPx - h;
    const bool under = top == below + kPlateGapPx;
    top = std::max(t, std::min(top, b - h));
    const double lo = l + pw / 2, hi = r - pw / 2, cx0 = std::max(lo, std::min(x, hi));
    const double reach = std::max(std::abs(cx0 - x), pw / 2 - kPlateHoldPx);
    const auto cost = [&](double cx, double top) {
        double c = 0;
        for (const auto& k : keep) {
            const double ox = std::min(cx + pw / 2 + kPlateGapPx, k[2]) - std::max(cx - pw / 2 - kPlateGapPx, k[0]);
            const double oy = std::min(top + h + kPlateGapPx, k[3]) - std::max(top - kPlateGapPx, k[1]);
            if (ox > 0 && oy > 0)
                c += k[4] * ox * oy;
        }
        return c;
    };
    if (centred && under && cost(cx0, top) > 0)
        for (double d = 0; d <= pw / 6; d += 2)
            for (double down = 0; down <= kPlateDropPx && top + down + h <= b; down += 2)
                for (const double cx : {cx0 - d, cx0 + d})
                    if (cx >= lo && cx <= hi && std::abs(cx - x) <= pw / 6 && cost(cx, top + down) == 0)
                        return {cx, top + down + kPlateHPx / 2};
    double best = cx0, least = cost(cx0, top);
    for (double d = 2; least > 0 && d <= 2 * pw; d += 2)
        for (const double cx : {cx0 - d, cx0 + d})
            if (cx >= lo && cx <= hi && std::abs(cx - x) <= reach)
                if (const double c = cost(cx, top); c < least)
                    least = c, best = cx;
    return {best, top + kPlateHPx / 2};
}
inline double RibbonOffPx(const EdgeFrame& f, double x) {
    return std::fabs(kCardTopPx + (x - f.x0) * kHomePpu - kRibbonMidPx);
}
inline double TopAt(const EdgeFrame& f, double x) {
    const double off = RibbonOffPx(f, std::clamp(x, f.x0, f.x1));
    if (off >= f.rib_w / 2)
        return f.z0;
    const double line = off < f.rib_w / 2 - kRibbonTailPx ? kRibbonPlateBottomPx : kRibbonTailBottomPx;
    return f.z0 + EdgeUnits(line - kCardTopPx);
}
inline std::array<double, 2> PlayerHomeSpot(double x, double z, const EdgeFrame& f) {
    if (x <= -9000.0 || z <= -9000.0)
        return {x, z};
    const double cx = std::clamp(x, f.x0 + kPinPlayer.half / kHomePpu, f.x1 - kPinPlayer.half / kHomePpu);
    return {cx, std::clamp(z, TopAt(f, cx) + kPinPlayer.up / kHomePpu, f.z1 - kPinPlayer.down / kHomePpu)};
}
struct SwimPin {
    bool edge = false, ribbon = false;
    int angle = 0, dir = 0, far = 0, side = 0;
    double tgx = 0, tgz = 0, tax = 0, taz = 0, gx = 0, gz = 0;
    int water = kWaterDry;
    int seen = kWaterDry;
    uint64_t seen_at = 0, moved_at = 0;
    void Update(double x, double z, int now_water, uint64_t now, const EdgeFrame& f = CardFrame(1)) {
        if (x > -9000.0 && z > -9000.0) {
            const double x0 = f.x0, x1 = f.x1, z1 = f.z1;
            const double nx = std::clamp(x, x0, x1), z0 = TopAt(f, nx), nz = std::clamp(z, z0, z1);
            const double past = std::hypot(x - nx, z - nz);
            const double inside = std::min({x - x0, x1 - x, z - z0, z1 - z});
            const bool was = edge;
            if (!edge && past > kEdgeIn)
                edge = true;
            else if (edge && past == 0.0 && inside > kEdgeOut)
                edge = false;
            if (past > 0.0) {
                const double deg = std::atan2(-(z - nz), x - nx) * 180.0 / 3.14159265358979323846;
                angle = (static_cast<int>(std::lround(deg / 5.0)) * 5 + 360) % 360;
                dir = static_cast<int>(std::lround(angle / 22.5)) % 16;
                const bool ox = x != nx, oz = z != nz;
                side = ox && oz ? (z < z0 ? (x < x0 ? kCornerTL : kCornerTR) : (x < x0 ? kCornerBL : kCornerBR))
                       : ox     ? (x < x0 ? kEdgeLeft : kEdgeRight)
                                : (z < z0 ? kEdgeTop : kEdgeBottom);
                const double up1 = far >= 1 ? kFar1 - kFarBand : kFar1 + kFarBand;
                const double up2 = far >= 2 ? kFar2 - kFarBand : kFar2 + kFarBand;
                far = past > up2 ? 2 : past > up1 ? 1 : 0;
            }
            if (edge) {
                const bool corner = side >= kCornerTL;
                const double a = EdgeUnits(corner ? kCornerArrowInsetPx : kArrowInsetPx);
                const bool lo_x = side == kEdgeLeft || side == kCornerTL || side == kCornerBL;
                const bool hi_x = side == kEdgeRight || side == kCornerTR || side == kCornerBR;
                const bool lo_z = side == kEdgeTop || side == kCornerTL || side == kCornerTR;
                const bool hi_z = side == kEdgeBottom || side == kCornerBL || side == kCornerBR;
                const double ax = std::clamp(nx, x0 + a, x1 - a), az = std::clamp(nz, z0 + a, z1 - a);
                ribbon = side == kEdgeTop && z0 != f.z0;
                tax = lo_x ? x0 + a : hi_x ? x1 - a : ax;
                taz = lo_z ? z0 + a : hi_z ? z1 - a : az;
                tgx = tax, tgz = taz;
                if (!was || !moved_at)
                    gx = tgx, gz = tgz;
                else {
                    float fx = static_cast<float>(gx), fz = static_cast<float>(gz);
                    Glide(fx, fz, static_cast<float>(tgx), static_cast<float>(tgz), GlideStep(moved_at, now));
                    gx = fx, gz = fz;
                }
                moved_at = now;
            } else {
                moved_at = 0;
            }
        }
        if (now_water != seen)
            seen = now_water, seen_at = now;
        if (seen != water && (water == kWaterDry || now - seen_at >= kWaterHold))
            water = seen;
    }
    double ArrowX() const {
        return gx + (tax - tgx);
    }
    double ArrowZ() const {
        return gz + (taz - tgz);
    }
};
inline std::array<double, 2> PlayerPinSpot(double x, double z) {
    return PinOnMap(x, z, kPinPlayer);
}
// WHY: DESIGN.md rule (owner 12-20): a badge stands on its resident and may overlap others; only two on almost one spot part sideways, each by at most `most`, the lower label to the left so the pair keeps its order as they pass
template <class B>
inline void NudgeApart(std::vector<B>& b, float most) {
    std::vector<float> dx(b.size(), 0.f);
    for (size_t i = 0; i < b.size(); ++i)
        for (size_t j = 0; j < b.size(); ++j) {
            if (i == j || b[i].cat == 2 || b[j].cat == 2)
                continue;
            const float d = std::hypot(b[i].x - b[j].x, b[i].z - b[j].z);
            if (d < 2.f * most)
                dx[i] += (b[i].label < b[j].label ? -1.f : 1.f) * most * (1.f - d / (2.f * most));
        }
    for (size_t i = 0; i < b.size(); ++i) {
        if (b[i].cat == 2)
            continue;
        const auto on = PinOnMap(b[i].x + std::clamp(dx[i], -most, most), b[i].z, kPinBadge);
        b[i].x = static_cast<float>(on[0]), b[i].z = static_cast<float>(on[1]);
    }
}

} // namespace acnh
