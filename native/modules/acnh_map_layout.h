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
/// World units past the drawn map before the pin takes its edge form, and back inside it before it leaves it.
inline constexpr double kEdgeIn = 12.0, kEdgeOut = 8.0;
/// A new water state shows once it has held this long; dry to wet shows at once.
inline constexpr uint64_t kWaterHold = 400;
/// The edge form (owner 12-17: a glow on the map's edge and an arrow, no label): which edge or corner, the glow's
/// centre (on the frame's edge line, so the map card clips it to a half) and the arrow's centre, in world units.
inline constexpr int kEdgeLeft = 1, kEdgeRight = 2, kEdgeTop = 3, kEdgeBottom = 4, kCornerTL = 5, kCornerTR = 6,
                     kCornerBL = 7, kCornerBR = 8;
inline constexpr double kArrowInsetPx = 26.0, kCornerArrowInsetPx = 34.0;
/// Past the frame by more than kFar1 / kFar2 units, the arrow and the glow shrink a step; kFarBand either side.
inline constexpr double kFar1 = 80.0, kFar2 = 200.0, kFarBand = 6.0;
inline constexpr float kEdgeArrowScale[3] = {1.0f, 0.92f, 0.86f}, kEdgeGlowScale[3] = {1.0f, 0.82f, 0.66f};
// WHY: the Main page's map widget is 747 x 802 px at y 138 + v5.h14.mapdy and fits the island area by width; its card's sea runs from y 22 to the bar under the map at y 952 + mapdy (patch_swimmark asserts the sizes and the mapdy expression)
inline constexpr double kHomePpu = 747.0 / kZoomW;
inline constexpr double kFrameX0 = kZoomX0, kFrameX1 = kZoomX0 + kZoomW;
inline constexpr double kFrameZ0 = kZoomZ0 - (802.0 / kHomePpu - kZoomH) / 2, kFrameZ1 = kZoomZ0 + kZoomH + (802.0 / kHomePpu - kZoomH) / 2;
inline constexpr double kCardTopPx = 22.0, kCardBottomPx = 1056.0, kBarTopPx = 952.0, kMapMidPx = 138.0 + 401.0;
// WHY: the island-name ribbon (rib.w px wide, centred at x 396 on the card) covers the card's top: its plate ends at y 114 px and its 80 px tails at y 145; there its bottom is the edge the glow sits on
inline constexpr double kRibbonMidPx = 396.0, kRibbonTailPx = 80.0, kRibbonPlateBottomPx = 114.0, kRibbonTailBottomPx = 145.0, kRibbonArrowPx = 14.0;
inline constexpr int kEdgeRibbon = 9;
inline double EdgeUnits(double px) {
    return px / kHomePpu;
}
/// v5.h14.mapdy: how far the map widget moves down for the live events above it.
inline int HomeMapDy(int live_events) {
    return live_events > 2 ? -11 : live_events > 0 ? 0 : 47;
}
/// The card's sea in world units at the Main page's whole-island scale: the frame the edge form sits on.
struct EdgeFrame {
    double x0 = kFrameX0, x1 = kFrameX1, z0 = 0, z1 = 0, card_z1 = 0, rib_w = 360.0;
};
inline double HomeZ(double page_y, int dy) {
    return (kZoomZ0 + kZoomH / 2) + (page_y - kMapMidPx - dy) / kHomePpu;
}
inline EdgeFrame CardFrame(int dy, double rib_w = 360.0) {
    return {kFrameX0, kFrameX1, HomeZ(kCardTopPx, dy), HomeZ(kBarTopPx + dy, dy), HomeZ(kCardBottomPx, dy), rib_w};
}
/// The player's pin in the whole-island view: the true spot, or the nearest one inside the map widget where the whole pin shows.
inline std::array<double, 2> PlayerHomeSpot(double x, double z) {
    if (x <= -9000.0 || z <= -9000.0)
        return {x, z};
    return {std::clamp(x, kFrameX0 + kPinPlayer.half / kHomePpu, kFrameX1 - kPinPlayer.half / kHomePpu),
            std::clamp(z, kFrameZ0 + kPinPlayer.up / kHomePpu, kFrameZ1 - kPinPlayer.down / kHomePpu)};
}
/// The player's pin off the map card and in the water: edge (the true spot is past the frame, with hysteresis),
/// angle (screen degrees from the frame to the true spot, 0 right, 90 up, in 5 degree steps), dir (the arrow's
/// 22.5 degree step), far (distance step), the glow and arrow targets (tg*, ta*) and the glow's glided centre
/// (g*; the arrow keeps its offset from it), and water (held).
struct SwimPin {
    bool edge = false, ribbon = false;
    int angle = 0, dir = 0, far = 0, side = 0;
    double tgx = 0, tgz = 0, tax = 0, taz = 0, gx = 0, gz = 0;
    int water = kWaterDry;
    int seen = kWaterDry;
    uint64_t seen_at = 0, moved_at = 0;
    void Update(double x, double z, int now_water, uint64_t now, const EdgeFrame& f = CardFrame(0)) {
        if (x > -9000.0 && z > -9000.0) {
            const double x0 = f.x0, x1 = f.x1, z0 = f.z0, z1 = f.z1;
            const double nx = std::clamp(x, x0, x1), nz = std::clamp(z, z0, z1);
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
                tgx = lo_x ? x0 : hi_x ? x1 : nx;
                tgz = lo_z ? z0 : hi_z ? z1 : nz;
                tax = lo_x ? x0 + a : hi_x ? x1 - a : ax;
                taz = lo_z ? z0 + a : hi_z ? z1 - a : az;
                if (corner)
                    tgx = tax, tgz = taz;
                const double off = std::fabs(kCardTopPx + (nx - x0) * kHomePpu - kRibbonMidPx);
                ribbon = side == kEdgeTop && off < f.rib_w / 2;
                if (ribbon) {
                    const double line = off < f.rib_w / 2 - kRibbonTailPx ? kRibbonPlateBottomPx : kRibbonTailBottomPx;
                    tgz = z0 + EdgeUnits(line - kCardTopPx);
                    taz = tgz + EdgeUnits(kRibbonArrowPx);
                }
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
struct MapRow {
    struct Aside {
        float ox = 0, oz = 0;
        float tx = NAN;
        long row = 0;
        uint64_t seen = 0;
    };
    std::vector<std::string> order;
    std::map<std::string, Aside, std::less<>> aside;
    std::vector<std::pair<float, float>> fixed;
    float fixed_gap = 0;
    std::vector<std::array<float, 4>> icons;
    float icon_gap = 0, icon_up = 0;
};
struct Spot {
    float x = 0;
    bool ok = false;
};
inline Spot PickSpot(const std::vector<std::pair<float, float>>& no, float lo, float hi, float at,
                     float was, float home, float limit) {
    const auto free = [&](float x) {
        return x >= lo && x <= hi &&
               std::none_of(no.begin(), no.end(), [&](const std::pair<float, float>& n) {
                   return x > n.first + 0.01f && x < n.second - 0.01f;
               });
    };
    const auto cost = [&](float c) {
        return std::abs(c - at) + (std::isnan(was) ? 0.f : 0.5f * std::abs(c - was));
    };
    Spot s;
    float least = 1e30f;
    const auto take = [&](float c) {
        if (free(c) && std::abs(c - home) < limit && cost(c) < least)
            s.x = c, least = cost(c), s.ok = true;
    };
    take(at);
    take(home);
    for (const auto& [a, b2] : no)
        for (const float c : {a, b2})
            take(c);
    return s;
}
template <class B>
inline void SideBySide(MapRow& r, std::vector<B>& b, float gap, uint64_t now) {
    std::vector<B*> p;
    for (const std::string& l : r.order)
        for (B& x : b)
            if (x.label == l && x.cat != 2)
                p.push_back(&x);
    for (B& x : b)
        if (x.cat != 2 && std::find(p.begin(), p.end(), &x) == p.end())
            p.push_back(&x);
    const auto passed = [&](const B& l, const B& n) {
        return l.x - n.x > (std::abs(l.z - n.z) < gap ? 0.6f * gap : 0.f);
    };
    for (size_t k = 0; k < p.size(); ++k)
        for (size_t i = 0; i + 1 < p.size(); ++i)
            if (passed(*p[i], *p[i + 1]))
                std::swap(p[i], p[i + 1]);
    std::vector<float> at, was_x, was_row, raw_z;
    for (B* x : p) {
        at.push_back(x->x);
        raw_z.push_back(x->z);
        const auto a = r.aside.find(x->label);
        const bool known =
            a != r.aside.end() && now >= a->second.seen && now - a->second.seen <= kMarkerFresh;
        was_x.push_back(known ? a->second.tx : NAN);
        was_row.push_back(known ? static_cast<float>(a->second.row) * gap : 0.f);
        x->z += was_row.back();
    }
    const auto cost = [&](size_t i, float c) {
        return std::abs(c - at[i]) + (std::isnan(was_x[i]) ? 0.f : 0.5f * std::abs(c - was_x[i]));
    };
    for (int pass = 0; pass < 60; ++pass) {
        for (size_t i = 0; i < p.size(); ++i)
            for (size_t j = i + 1; j < p.size(); ++j) {
                const float dz = p[i]->z - p[j]->z;
                if (std::abs(dz) >= gap)
                    continue;
                const float lack = std::sqrt(gap * gap - dz * dz) - (at[j] - at[i]);
                if (lack > 0)
                    at[i] -= lack / 2, at[j] += lack / 2;
            }
        for (size_t i = 0; i < p.size(); ++i)
            for (const auto& [fx, fz] : r.fixed) {
                const float dz = p[i]->z - fz, g = r.fixed_gap;
                if (std::isnan(fx) || std::abs(dz) >= g)
                    continue;
                const float need = std::sqrt(g * g - dz * dz), d = at[i] - fx;
                if (std::abs(d) < need)
                    at[i] = fx + (d >= 0 ? need : -need);
            }
        for (size_t i = 0; i < p.size(); ++i) {
            std::vector<std::pair<float, float>> no;
            for (const auto& ic : r.icons)
                if (std::abs(p[i]->z - r.icon_up - ic[1]) < ic[3] + r.icon_gap)
                    no.emplace_back(ic[0] - ic[2] - r.icon_gap, ic[0] + ic[2] + r.icon_gap);
            std::sort(no.begin(), no.end());
            for (size_t j = 0; j < no.size(); ++j) {
                float lo = no[j].first, hi = no[j].second;
                while (j + 1 < no.size() && no[j + 1].first <= hi)
                    hi = std::max(hi, no[++j].second);
                if (at[i] > lo && at[i] < hi)
                    at[i] = cost(i, lo) <= cost(i, hi) ? lo : hi;
            }
            at[i] = std::clamp(at[i], std::min(p[i]->x, 200.f), std::max(p[i]->x, 1240.f));
        }
    }
    for (size_t i = 0; i < p.size(); ++i) {
        const float lo = std::min(p[i]->x, 200.f), hi = std::max(p[i]->x, 1240.f);
        // WHY: a crowd wider than the island (ten residents on one street) cannot stand in one row
        const float z0 = raw_z[i];
        const float zlo = kZoomZ0 + kPinBadge.up / kZoomPpu,
                    zhi = kZoomZ0 + kZoomH - kPinBadge.down / kZoomPpu;
        bool placed = false;
        const std::array<float, 7> steps{0.f, was_row[i], -gap, gap, -2.f * gap, 2.f * gap, 0.f};
        for (size_t t = 0; t < steps.size() && !placed; ++t) {
            const float step = steps[t], z = z0 + step;
            if (step != 0.f && (z < zlo || z > zhi))
                continue;
            const float limit = t + 1 < steps.size() ? 2.f * gap : 1e30f;
            std::vector<std::pair<float, float>> no;
            const auto keep_off = [&](float cx, float dz, float g) {
                if (std::abs(dz) < g) {
                    const float w = std::sqrt(g * g - dz * dz);
                    no.emplace_back(cx - w, cx + w);
                }
            };
            for (size_t j = 0; j < i; ++j)
                keep_off(at[j], z - p[j]->z, gap);
            for (const auto& [fx, fz] : r.fixed)
                if (!std::isnan(fx))
                    keep_off(fx, z - fz, r.fixed_gap);
            for (const auto& ic : r.icons)
                if (std::abs(z - r.icon_up - ic[1]) < ic[3] + r.icon_gap)
                    no.emplace_back(ic[0] - ic[2] - r.icon_gap, ic[0] + ic[2] + r.icon_gap);
            const Spot sp = PickSpot(no, lo, hi, at[i], was_x[i], p[i]->x, limit);
            if (sp.ok) {
                at[i] = sp.x;
                p[i]->z = z;
                placed = true;
            }
        }
        if (!placed)
            at[i] = p[i]->x, p[i]->z = z0;
    }
    r.order.clear();
    std::map<std::string, MapRow::Aside, std::less<>> aside;
    for (const auto& [l, a] : r.aside)
        if (now >= a.seen && now - a.seen <= kMarkerFresh)
            aside.emplace(l, a);
    for (size_t i = 0; i < p.size(); ++i) {
        const auto was = aside.find(p[i]->label);
        const bool known = was != aside.end();
        MapRow::Aside a = known ? was->second : MapRow::Aside{at[i] - p[i]->x, p[i]->z - raw_z[i]};
        Glide(a.ox, a.oz, at[i] - p[i]->x, p[i]->z - raw_z[i],
              known ? GlideStep(a.seen, now) : 1e9f);
        a.tx = at[i], a.row = std::lround((p[i]->z - raw_z[i]) / gap), a.seen = now;
        r.order.push_back(p[i]->label);
        aside[p[i]->label] = a;
        const auto on = PinOnMap(p[i]->x + a.ox, raw_z[i] + a.oz, kPinBadge);
        p[i]->x = static_cast<float>(on[0]), p[i]->z = static_cast<float>(on[1]);
    }
    r.aside = std::move(aside);
}

} // namespace acnh
