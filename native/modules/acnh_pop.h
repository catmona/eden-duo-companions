// SPDX-License-Identifier: GPL-2.0-or-later
// WHY: runtime group anims only fade or slide; the game's open and close scale (published here)
#pragma once

#include <cmath>
#include <cstddef>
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

template <std::size_t N>
constexpr int HoldMs(const motion::Key (&k)[N]) {
    int f = k[0].frame;
    for (const motion::Key& x : k)
        if (x.value == k[0].value)
            f = x.frame;
    return static_cast<int>(f * 100 + 2) / 3;
}
inline constexpr int CloseHoldMs = HoldMs(motion::CloseAlphaCurve);
static_assert(CloseHoldMs > 0 && CloseHoldMs < motion::CloseCurveMs, "the close holds, then fades");

inline constexpr int64_t StampDay = 100000000;
/// A to-do tick's flag value (td.N.ck): the tick writes day * StampDay + ms (chk.stamp, 0 with no day).
inline int64_t Stamp(int64_t day, int64_t ms) {
    return day > 0 ? day * StampDay + ms : 0;
}
/// The untick writes the stamp negated (chk.unstamp): floor(ck / StampDay) is then no day, so the tick reads off, and
/// the manifest's td.N.off reads the time since the untick.
inline int64_t Unstamp(int64_t day, int64_t ms) {
    return -Stamp(day, ms);
}
/// td.N.off as the manifest derives it: ms since the untick, -1 when the flag is not an untick.
inline int64_t OffAge(int64_t ck, int64_t day, int64_t ms) {
    return ck < 0 ? ms + ck + day * StampDay : -1;
}

/// A layer that grows over the one under it (a widget:<id> group: the notebook out of the to-dos page's Notes card)
/// keeps the one under it up until the grow is done (its gate is `!under`); it closes at once, under the shrink.
inline bool UnderGrow(bool under, int64_t grow_ms, int64_t ms) {
    return under || ms < grow_ms + motion::GrowMs;
}

/// A panel on a fade group that opens with the pop and closes with the game's close. `shown` (its need_bind) snaps on
/// at the pop's frame 1 and stays through the close; `gate` (its group's bind) is down only from the end of the
/// close's hold to the end of the close, so the group fades out but never fades in (the runtime fades both ways).
struct SnapFade {
    bool shown;
    bool gate;
};
inline SnapFade Gates(bool open, double open_age, double close_age) {
    if (open)
        return {motion::Curve(motion::PopInAlphaCurve, open_age) >= 1000, true};
    const bool closing = close_age < motion::CloseCurveMs;
    return {closing, !closing || close_age < CloseHoldMs};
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

} // namespace acnh::pop
