// SPDX-License-Identifier: GPL-2.0-or-later
// WHY: runtime group anims only fade or slide; the game's open and close scale (published here)
#pragma once

#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "acnh_motion.h"

namespace acnh::pop {

inline int Open(double t) {
    return motion::Curve(motion::PopInCurve, t);
}

inline int Close(double t) {
    return motion::Curve(motion::CloseCurve, t);
}

class Panels {
public:
    void See(std::string_view kind, bool on, uint64_t now, bool quiet) {
        auto it = m.find(kind);
        if (it == m.end()) {
            m.emplace(std::string{kind}, State{on, 0, 0});
            return;
        }
        if (it->second.on != on)
            Start(it->second, on, quiet ? 0 : now);
    }
    void Flip(std::string_view kind, bool on, uint64_t now) {
        auto it = m.find(kind);
        if (it == m.end())
            m.emplace(std::string{kind}, State{on, now, 0});
        else if (it->second.on != on)
            Start(it->second, on, now);
    }
    std::vector<std::pair<std::string, int64_t>> Values(uint64_t now) const {
        std::vector<std::pair<std::string, int64_t>> out;
        for (const auto& [k, s] : m) {
            const int v = Value(s, now);
            if (v == 0)
                continue;
            out.emplace_back("op." + k, v);
            out.emplace_back("op." + k + ".d", v - 1000);
        }
        return out;
    }

private:
    struct State {
        bool on;
        uint64_t t;
        int from;
    };
    static double Length(bool on) {
        return on ? motion::PopInCurveMs : motion::CloseCurveMs;
    }
    static int Value(const State& s, uint64_t now) {
        if (!s.t || now < s.t)
            return 0;
        const double age = static_cast<double>(now - s.t), len = Length(s.on);
        if (age >= len)
            return 0;
        if (s.on && s.from)
            return 1000 + static_cast<int>(
                              std::lround((s.from - 1000) * (1.0 - motion::EaseOut(age / len))));
        const int v = s.on ? Open(age) : Close(age);
        return s.from ? v + static_cast<int>(std::lround((s.from - 1000) * (1.0 - age / len))) : v;
    }
    static void Start(State& s, bool on, uint64_t now) {
        s.from = now ? Value(s, now) : 0;
        s.on = on;
        s.t = now;
    }
    std::map<std::string, State, std::less<>> m;
};

/// A page a tile grew into, `since_ms` after the tap's change ran (acnh::press::LandStamp): "pg.rock" (the app open's
/// rock, x1000 clockwise degrees, on a picture with no text over it), "pg.pop" (the title plate's balloon pop from the
/// landing) and "pg.en.<i>" (the first EnterMax items of its list pop in, EnterStepFrames apart); nothing once all have
/// ended. The manifest keeps them to the pages a tile grows into (pg.land, ui.pg)
inline std::vector<std::pair<std::string, int64_t>> Land(double since_ms) {
    std::vector<std::pair<std::string, int64_t>> out;
    if (since_ms < 0 || since_ms >= motion::EnterMs)
        return out;
    // WHY: bflan rotZ is counter-clockwise, the runtime's rotate_bind clockwise (mod_types_page.h)
    out.emplace_back("pg.rock", -motion::Curve(motion::AppRockCurve, since_ms));
    out.emplace_back("pg.pop", motion::Enter(0, since_ms));
    for (int i = 0; i < motion::EnterMax; ++i)
        out.emplace_back("pg.en." + std::to_string(i), motion::Enter(i, since_ms));
    return out;
}

} // namespace acnh::pop
