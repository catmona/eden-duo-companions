// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <vector>

#include "acnh_crit_day.h"
#include "acnh_facts.h"

namespace acnh::critday {

/// The clock's calendar day over a month's start. WHY: the game day turns at 5 AM, so hours 0-4 of the 1st keep
/// the old month's creatures
constexpr uint32_t OverFirst(uint32_t old_month, uint32_t new_month) {
    return (old_month & 0x1fu) | (new_month & ~0x1fu);
}

/// The hours of `hours` a creature is out in this weather, and those it may be out in (snow says nothing).
struct Under {
    uint32_t yes = 0, maybe = 0;
};
/// `sky`: the game day's 24 types by clock hour, empty = not read (then the hours alone count).
inline Under Weather(uint32_t hours, int need, const std::vector<int>& sky, int h) {
    if (sky.size() != 24 || need == 7)
        return {hours & 0xffffffu, 0};
    Under o;
    for (int x = 0; x < 24; ++x) {
        if (!((hours >> x) & 1))
            continue;
        // WHY: before 5 AM the pattern read is still yesterday's, the hours from 5 on belong to the next one
        const facts::May m = facts::MayAppear(need, h < 5 && x >= 5 ? -1 : sky[static_cast<std::size_t>(x)]);
        if (m == facts::May::Yes)
            o.yes |= 1u << x;
        else if (m == facts::May::Unknown)
            o.maybe |= 1u << x;
    }
    return o;
}

/// A day's split put under the sky: what the weather keeps in leaves the lists. dry / wet / unsure count the ones
/// whose hour it is and that wait for dry weather, for rain, or for a word on snow.
struct Waits {
    int dry = 0, wet = 0, unsure = 0;
};
template <class Need>
Waits UnderSky(Split& sp, const std::vector<int>& sky, int h, Need need) {
    Waits w;
    if (sky.size() != 24)
        return w;
    std::vector<std::pair<int, uint32_t>> now, later, tomorrow;
    const auto put = [&](const std::pair<int, uint32_t>& c, bool hour) {
        const int n = need(c.first);
        const Under u = Weather(c.second, n, sky, h);
        if ((u.yes >> h) & 1)
            now.push_back(c);
        else if ((u.yes & 0xffffffu) >> (h + 1))
            later.push_back(c);
        else if (hour && ((u.maybe >> h) & 1))
            ++w.unsure;
        else if (hour)
            ++(n == 4 ? w.wet : w.dry);
    };
    for (const auto& c : sp.now)
        put(c, true);
    for (const auto& c : sp.later)
        put(c, false);
    for (const auto& c : sp.tomorrow)
        if (need(c.first) == 7) // WHY: tomorrow's weather is not read
            tomorrow.push_back(c);
    sp.now = std::move(now), sp.later = std::move(later), sp.tomorrow = std::move(tomorrow);
    return w;
}

} // namespace acnh::critday
