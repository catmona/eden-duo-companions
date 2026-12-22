// SPDX-License-Identifier: GPL-2.0-or-later
// WHY: the game's button dip is LCmnDecideBtnPlus_Decide: 1, .9, .962, 1 over 4 frames of 33 ms; patch_v5motion12a.py makes the same key from the tap's action name and argument
#pragma once

#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

#include "acnh_motion.h"

namespace acnh::press {

/// the dip's 4 frames (133 ms); a deferred page change runs at this point
inline constexpr uint64_t DownMs =
    static_cast<uint64_t>((std::size(acnh::motion::PressCurve)) * acnh::motion::FrameMs);

/// "p." + 4 base-36 digits of FNV-1a 32 over "<action>:<argument>" (the manifest's scale_bind name)
inline std::string Key(std::string_view action, int64_t argument) {
    uint32_t h = 2166136261u;
    const auto mix = [&h](char c) {
        h ^= static_cast<uint8_t>(c);
        h *= 16777619u;
    };
    for (const char c : action)
        mix(c);
    mix(':');
    for (const char c : std::to_string(argument))
        mix(c);
    h %= 1679616u;
    std::string k = "p.0000";
    for (int i = 5; i >= 2; --i, h /= 36)
        k[i] = "0123456789abcdefghijklmnopqrstuvwxyz"[h % 36];
    return k;
}

/// The dip, x1000, at t ms after the press (1000 from 100 ms on)
inline int Dip(uint64_t t) {
    return motion::Curve(motion::PressCurve, static_cast<double>(t));
}

inline int Dip(uint64_t t, std::string_view action) {
    return action == "ev_bar_close" ? motion::Curve(motion::TakeBackCurve, static_cast<double>(t)) : Dip(t);
}

/// the ring's alpha as an index 0..8 into the manifest's tint_colors
inline constexpr int RingSteps = 8;

/// The wooden button's ring, x1000, at t ms after the press: grows to 1.2 by frame 2
inline int RingScale(uint64_t t) {
    return motion::Curve(motion::RingScaleCurve, static_cast<double>(t));
}

/// ... and fades: RingSteps (opaque) at the press, 0 by frame 8
inline int RingAlpha(uint64_t t) {
    return static_cast<int>(
        std::lround(motion::Curve(motion::RingAlphaCurve, static_cast<double>(t)) * RingSteps / 1000.0));
}

// WHY: LBoardToolUndoBtn_Decide and LBoardToolEraseBtn_Decide, which the X's dip is from, have no ring fx
inline int RingAlpha(uint64_t t, std::string_view action) {
    return action == "ev_bar_close" ? 0 : RingAlpha(t);
}

/// A flag tap routed through the module ("pr_f"): argument = group * 100000 + (nav + 2 * page) * 10000
/// + value + 1000. The package's enforce rule "pr.f<group>" writes the flag on the publish that names it.
struct Flag {
    int group = 0, value = 0;
    bool nav = false;  ///< the flag action had enabled_bind ui.nav: refused while ui.nav is 0
    bool page = false; ///< it changes the page: runs after the dip
};
inline Flag FlagArg(int64_t a) {
    const int d = static_cast<int>(a / 10000 % 10);
    return {static_cast<int>(a / 100000), static_cast<int>(a % 10000) - 1000, (d & 1) != 0, (d & 2) != 0};
}

/// The module actions that change the page: they run after the dip
inline bool PageChange(std::string_view n, int64_t a) {
    if (n == "pr_f")
        return FlagArg(a).page;
    return n == "ui_open" || n == "coll_open" || n == "coll_close" || n == "note_open" || n == "cal_open" ||
           n == "cal_close" || n == "ward_open" || n == "cpedia_close" || n == "abd_close" || n == "s2_close" ||
           n == "shop_close" || n == "tailor_close" || n == "pg2_close" || n == "m2_close";
}

inline bool LandStamp(std::string_view n, int64_t a, int page, bool open) {
    if (n == "pr_f") {
        const Flag f = FlagArg(a);
        return f.page && f.nav;
    }
    if (n == "ui_open") {
        const int64_t v = a >= 21 && a <= 26 ? a - 20 : a;
        return v >= 2 && v <= 4 && v != page;
    }
    return (n == "note_open" || n == "cal_open" || n == "coll_open") && !open;
}

}
