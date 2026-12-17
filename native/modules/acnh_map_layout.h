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

/// How fast a marker's step aside (off an icon, beside a neighbour, up a row) may change, in world
/// units per second: the marker follows its own spot at once and only the step aside glides, so it
/// never jumps.
inline constexpr float kMarkerGlide = 240.f;
/// A sample further apart than this starts afresh: the marker takes its new place at once.
inline constexpr uint64_t kMarkerFresh = 500;
/// Moves the step aside (ox, oz) toward (tx, tz) by at most `most`.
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
/// The player's pin as published: off the building icons (PinOffIcons, keeping the way off it took
/// last sample) and on the map (PinOnMap); the step off an icon glides.
struct PinFollow {
    uint64_t ms = 0;
    float ox = 0, oz = 0;
    std::array<double, 2> to{NAN, NAN};
    std::array<double, 2> Step(double x, double z, const std::vector<std::array<float, 4>>& boxes,
                               uint64_t now) {
        const auto off = PinOffIcons(x, z, boxes, kPinPlayer, std::isnan(to[0]) ? nullptr : &to);
        to = off;
        Glide(ox, oz, static_cast<float>(off[0] - x), static_cast<float>(off[1] - z),
              GlideStep(ms, now));
        ms = now;
        return PinOnMap(x + ox, z + oz, kPinPlayer);
    }
};
/// the badges' order from left to right and how each stands aside from its spot (SideBySide)
struct MapRow {
    struct Aside {
        float ox = 0, oz = 0; ///< the step aside as published
        float tx = NAN;       ///< where the layout put it last sample (world x)
        float row = 0;        ///< the row it stepped to last sample (world z offset)
    };
    std::vector<std::string> order;
    std::map<std::string, Aside, std::less<>> aside;
    uint64_t ms = 0;
    /// where the badges must not stand: the small faces at home and the player's pin, as tail
    /// tips in world units; set by the caller before SideBySide
    std::vector<std::pair<float, float>> fixed;
    float fixed_gap = 0;
    /// the structure icons' centres; a pin's head
    /// (icon_up above its tip) stays icon_gap from each, all in world units
    std::vector<std::array<float, 4>> icons; ///< boxes (centre x, z, half w, half h)
    float icon_gap = 0, icon_up = 0;
};
struct Spot {
    float x = 0, dist = 1e9f;
    bool ok = false;
};
inline Spot PickSpot(const std::vector<std::pair<float, float>>& no, float lo, float hi, float at, float was,
                     float limit) {
    const auto free = [&](float x) {
        return x >= lo && x <= hi && std::none_of(no.begin(), no.end(), [&](const std::pair<float, float>& n) {
                   return x > n.first + 0.01f && x < n.second - 0.01f;
               });
    };
    const auto cost = [&](float c) { return std::abs(c - at) + (std::isnan(was) ? 0.f : 0.5f * std::abs(c - was)); };
    Spot s{at, free(at) ? 0.f : 1e9f};
    float least = free(at) ? cost(at) : 1e9f;
    for (const auto& [a, b2] : no)
        for (const float c : {a, b2})
            if (free(c) && cost(c) < least)
                s.x = c, s.dist = std::abs(c - at), least = cost(c);
    s.ok = s.dist < 1e9f && s.dist < limit;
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
    for (const B* x : p) {
        at.push_back(x->x);
        raw_z.push_back(x->z);
        const auto a = r.aside.find(x->label);
        const bool known = a != r.aside.end() && now - r.ms <= kMarkerFresh;
        was_x.push_back(known ? a->second.tx : NAN);
        was_row.push_back(known ? a->second.row : 0.f);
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
        // WHY: a crowd wider than the island (ten residents on one street) cannot stand in one row;
        // the badge then steps up or down one badge height into the next free row instead of
        // covering a neighbour
        const float z0 = p[i]->z;
        bool placed = false;
        for (const float step : {0.f, was_row[i], -gap, gap, -2.f * gap, 2.f * gap}) {
            const float z = z0 + step;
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
            const Spot sp = PickSpot(no, lo, hi, at[i], was_x[i], step == 0.f ? 1e30f : 2.f * gap);
            const float best = sp.x;
            if (sp.ok) {
                at[i] = best;
                p[i]->z = z;
                placed = true;
                break;
            }
        }
        if (!placed)
            p[i]->z = z0;
    }
    const float most = GlideStep(r.ms, now);
    r.ms = now;
    r.order.clear();
    std::map<std::string, MapRow::Aside, std::less<>> aside;
    for (size_t i = 0; i < p.size(); ++i) {
        const auto was = r.aside.find(p[i]->label);
        MapRow::Aside a =
            was == r.aside.end() ? MapRow::Aside{at[i] - p[i]->x, p[i]->z - raw_z[i]} : was->second;
        Glide(a.ox, a.oz, at[i] - p[i]->x, p[i]->z - raw_z[i], most);
        a.tx = at[i], a.row = p[i]->z - raw_z[i];
        r.order.push_back(p[i]->label);
        aside[p[i]->label] = a;
        const auto on = PinOnMap(p[i]->x + a.ox, raw_z[i] + a.oz, kPinBadge);
        p[i]->x = static_cast<float>(on[0]), p[i]->z = static_cast<float>(on[1]);
    }
    r.aside = std::move(aside);
}

} // namespace acnh
