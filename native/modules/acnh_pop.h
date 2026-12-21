// SPDX-License-Identifier: GPL-2.0-or-later
// WHY: the runtime's group anims only fade or slide (cubic easings); the game's open
// (LItemBalloon_In) and close (CmnDialog_Out) scale about the panel's centre, so the module
// publishes that scale and h/patch_a1221open.py binds the panel's pieces to it
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "acnh_motion.h"

namespace acnh::pop {

/// the open's scale x1000 at t ms after the gate opened: 950 -> 1020 at frame 5 -> 1000 at frame 8
inline int Open(double t) {
    return motion::Curve(motion::PopInCurve, t);
}

/// the close's scale x1000 at t ms after the gate closed: holds 2 frames, grows to 1040 by frame 8
inline int Close(double t) {
    return motion::Curve(motion::CloseCurve, t);
}

/// "op.<kind>" (scale x1000) and "op.<kind>.d" (scale - 1000, for pieces moved with x_bind /
/// y_bind) for each panel whose gate flipped less than the curve's length ago; nothing otherwise
/// (unpublished reads as 1x and no offset)
class Panels {
public:
    /// a gate seen this tick; `quiet` (the page changed, or it is first seen) takes the state with
    /// no motion
    void See(std::string_view kind, bool on, uint64_t now, bool quiet) {
        auto it = m.find(kind);
        if (it == m.end()) {
            m.emplace(std::string{kind}, State{on, 0});
            return;
        }
        if (it->second.on != on)
            it->second = {on, quiet ? 0 : now};
    }
    /// a gate the module flips itself (a flag tap routed through it)
    void Flip(std::string_view kind, bool on, uint64_t now) {
        auto it = m.find(kind);
        if (it == m.end())
            m.emplace(std::string{kind}, State{on, now});
        else if (it->second.on != on)
            it->second = {on, now};
    }
    std::vector<std::pair<std::string, int64_t>> Values(uint64_t now) const {
        std::vector<std::pair<std::string, int64_t>> out;
        for (const auto& [k, s] : m) {
            if (!s.t || now < s.t)
                continue;
            const double age = static_cast<double>(now - s.t);
            if (age >= (s.on ? motion::PopInCurveMs : motion::CloseCurveMs))
                continue;
            const int v = s.on ? Open(age) : Close(age);
            out.emplace_back("op." + k, v);
            out.emplace_back("op." + k + ".d", v - 1000);
        }
        return out;
    }

private:
    struct State {
        bool on;
        uint64_t t; ///< when it flipped with motion (0 = at rest)
    };
    std::map<std::string, State, std::less<>> m;
};

} // namespace acnh::pop
