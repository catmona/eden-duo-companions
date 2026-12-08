// SPDX-License-Identifier: GPL-2.0-or-later
// motion12a: the press stamp. The v5 Clock's press, generalised: every tap stamps a key, the publish
// gives that key the game's button dip (LCmnDecideBtnPlus_Decide: 1, .9, .962, 1 over 4 frames of 33 ms)
// and a page change runs 133 ms later, after the dip, so the dip is in the snapshot the page fade starts
// from. The package binds a button plate's scale_bind to its tap's key (patch_v5motion12a.py makes the
// same key from the tap's action name and argument).
#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace acnh::press {

inline constexpr uint64_t DownMs = 133; ///< the dip's 4 frames; a deferred page change runs at this point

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
    h %= 1679616u; // 36^4
    std::string k = "p.0000";
    for (int i = 5; i >= 2; --i, h /= 36)
        k[i] = "0123456789abcdefghijklmnopqrstuvwxyz"[h % 36];
    return k;
}

/// The dip, x1000, at t ms after the press (1000 from 100 ms on)
inline int Dip(uint64_t t) {
    static constexpr int dip[] = {1000, 900, 962, 1000};
    const double f = static_cast<double>(t) / 33.333;
    if (f >= 3)
        return 1000;
    const int i = static_cast<int>(f);
    return static_cast<int>(std::lround(dip[i] + (dip[i + 1] - dip[i]) * (f - i)));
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

} // namespace acnh::press
