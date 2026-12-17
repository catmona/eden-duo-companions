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

/// The player's pin as published: off the building icons (PinOffIcons) and on the map (PinOnMap).
struct PinFollow {
    std::array<double, 2> Step(double x, double z, const std::vector<std::array<float, 4>>& boxes, uint64_t now) {
        (void)now;
        const auto off = PinOffIcons(x, z, boxes, kPinPlayer);
        return PinOnMap(off[0], off[1], kPinPlayer);
    }
};
/// the badges' order from left to right and how far each stands beside its spot (SideBySide)
struct MapRow {
    std::vector<std::string> order;
    std::map<std::string, float, std::less<>> shift;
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
    std::vector<float> at;
    for (const B* x : p)
        at.push_back(x->x);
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
                    at[i] = at[i] - lo < hi - at[i] ? lo : hi;
            }
            at[i] = std::clamp(at[i], std::min(p[i]->x, 200.f), std::max(p[i]->x, 1240.f));
        }
    }
    for (size_t i = 0; i < p.size(); ++i) {
        const float lo = std::min(p[i]->x, 200.f), hi = std::max(p[i]->x, 1240.f);
        // WHY: a crowd wider than the island (ten residents on one street) cannot stand in one row; the badge then steps up or down one badge height into the next free row instead of covering a neighbour
        const float z0 = p[i]->z;
        bool placed = false;
        for (const float step : {0.f, -gap, gap, -2.f * gap, 2.f * gap}) {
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
            const auto free = [&](float x) {
                return x >= lo && x <= hi && std::none_of(no.begin(), no.end(), [&](const std::pair<float, float>& n) {
                           return x > n.first + 0.01f && x < n.second - 0.01f;
                       });
            };
            float best = at[i], dist = free(at[i]) ? 0.f : 1e9f;
            for (const auto& [a, b2] : no)
                for (const float c : {a, b2})
                    if (free(c) && std::abs(c - at[i]) < dist)
                        best = c, dist = std::abs(c - at[i]);
            if (dist < 1e9f && (step == 0.f || dist < 2.f * gap)) {
                at[i] = best;
                p[i]->z = z;
                placed = true;
                break;
            }
        }
        if (!placed)
            p[i]->z = z0;
    }
    const float k = now - r.ms > 500 ? 1.f : 1.f - std::exp(-static_cast<float>(now - r.ms) / 90.f);
    r.ms = now;
    r.order.clear();
    std::map<std::string, float, std::less<>> shift;
    for (size_t i = 0; i < p.size(); ++i) {
        const float to = at[i] - p[i]->x;
        const auto was = r.shift.find(p[i]->label);
        const float s = was == r.shift.end() ? to : was->second + (to - was->second) * k;
        r.order.push_back(p[i]->label);
        shift[p[i]->label] = s;
        p[i]->x = static_cast<float>(PinOnMap(p[i]->x + s, p[i]->z, kPinBadge)[0]);
    }
    r.shift = std::move(shift);
}

}
