// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Sliding tabs of the page "main" (h/patch_tabs.py). The runtime moves the two layers (widget
// groups, gates tab.map and tab.bag, 260 ms, ease_in_out); the selected tab is one piece whose x
// this sim publishes. It mirrors the runtime's group clock: on a gate flip pos starts from where it
// is and runs linear at 1/Ms per ms, the easing is applied on top (mod_pages.cpp UpdateGroupAnims,
// mod_redraw.cpp 2251-2267, ApplyEasing in mod_types_page.h). Header only, so a harness can reuse it.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "acnh_motion.h"

namespace acnh::tabs {

inline constexpr double Ms = motion::TabMs;         ///< layer move time, as in the manifest (h/patch_motion.py)
inline constexpr double Slot[3] = {14, 423, 832};   ///< tab slot x: Map, Today, Pockets

/// ApplyEasing(EaseInOut), cubic and symmetric: e(1-t) = 1-e(t), so two layers moving in opposite
/// roles keep touching edges (EaseOut is not symmetric and would overlap or gap by up to 0.75 W)
inline double Ease(double t) {
    return motion::EaseInOut(t);
}

struct Group {
    int target = 0;       ///< the gate: 1 = layer open
    double from = 0;      ///< pos when the gate last flipped
    double at = 0;        ///< clock (ms) of that flip
    double Pos(double now) const {
        const double d = (now - at) / Ms;
        return target ? std::min(1.0, from + d) : std::max(0.0, from - d);
    }
};

struct Sim {
    Group map, bag;
    bool init = false;
    void Snap(int tm, int tb) {
        map = {tm, double(tm), 0};
        bag = {tb, double(tb), 0};
        init = true;
    }
    void Go(int tm, int tb, double now) {
        if (tm != map.target)
            map = {tm, map.Pos(now), now};
        if (tb != bag.target)
            bag = {tb, bag.Pos(now), now};
    }
    struct Out {
        int map, bag;          ///< gates
        double em, eb;         ///< eased visible part of each layer (1 = fully on screen)
        double x;              ///< x of the selected tab piece's left edge (slot width 394)
        int sel;               ///< slot nearest the piece: 0 Map, 1 Today, 2 Pockets
        int today;             ///< Today may be seen (the layers do not cover it)
        int map_rest, bag_rest;
    };
    Out At(double now) const {
        Out o{};
        const double pm = map.Pos(now), pb = bag.Pos(now);
        o.map = map.target, o.bag = bag.target;
        o.em = Ease(pm), o.eb = Ease(pb);
        o.x = Slot[1] - (Slot[1] - Slot[0]) * o.em + (Slot[2] - Slot[1]) * o.eb;
        o.sel = o.x < (Slot[0] + Slot[1]) / 2 ? 0 : o.x > (Slot[1] + Slot[2]) / 2 ? 2 : 1;
        o.today = o.em + o.eb < 0.999 ? 1 : 0;
        o.map_rest = pm >= 1.0, o.bag_rest = pb >= 1.0;
        return o;
    }
};

} // namespace acnh::tabs
