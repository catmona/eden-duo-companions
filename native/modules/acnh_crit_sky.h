// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <vector>

#include "acnh_crit_day.h"
#include "acnh_facts.h"

namespace acnh::critday {

// WHY: the game day turns at 5 AM, so hours 0-4 of the 1st keep the old month's creatures
constexpr uint32_t OverFirst(uint32_t old_month, uint32_t new_month) {
    return (old_month & 0x1fu) | (new_month & ~0x1fu);
}

struct Under {
    uint32_t yes = 0, maybe = 0;
};
inline Under Weather(uint32_t hours, int need, const std::vector<int>& sky, int h) {
    if (sky.size() != 24)
        return need == 4 ? Under{0, hours & 0xffffffu} : Under{hours & 0xffffffu, 0};
    if (need == 7)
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

enum class Wait { None, RainEnds, Snow, Rain };
struct Outlook {
    uint32_t out = 0;
    Wait wait = Wait::None;
};
inline Outlook Look(uint32_t hours, int need, const std::vector<int>& sky, int h) {
    const Under u = Weather(hours, need, sky, h);
    Outlook o{sky.size() != 24 ? hours & 0xffffffu : u.yes | (h < 5 ? u.maybe & ~0x1fu : 0u)};
    const auto first = [h](uint32_t m) {
        int x = h;
        while (x < 24 && !((m >> x) & 1))
            ++x;
        return x;
    };
    const int own = first(hours), at = first(o.out);
    const uint32_t between = at < 24 ? (1u << at) - (1u << own) : 0;
    if (between && (hours & between) == between)
        o.wait = need == 4 ? Wait::Rain : facts::Snow(sky[static_cast<std::size_t>(at - 1)]) ? Wait::Snow : Wait::RainEnds;
    return o;
}

// WHY: the weather is read up to 5 AM; -1 is a creature that would stay on past it
// WHY: on a month's last day the next day's hours (tomorrow) are the next month's
constexpr uint32_t SameHours = 0xffffffffu;
constexpr int OutTill(uint32_t own, uint32_t out, int need, int from, uint32_t tomorrow = SameHours) {
    for (int n = 1; n < 24; ++n) {
        const int x = (from + n) % 24;
        const bool next = tomorrow != SameHours && from + n >= 24 && x >= 5;
        if (x == 5 && need != 7 && (((next ? tomorrow : own) >> 5) & 1))
            return -1;
        if (!(((next ? tomorrow : out) >> x) & 1))
            return x;
    }
    return from % 24;
}
constexpr bool AllDay(uint32_t out, uint32_t tomorrow) {
    return out == 0xffffffu && ((tomorrow >> 5) & 1);
}
inline const char* WhileText(int need, bool de) {
    return need == 4 ? (de ? "nur bei Regen" : "while it rains") : de ? "nur ohne Regen" : "while it stays dry";
}

struct Waits {
    int dry = 0, wet = 0, unsure = 0, open = 0;
    int All() const {
        return dry + wet;
    }
};
template <class Need>
Waits UnderSky(Split& sp, const std::vector<int>& sky, int h, Need need) {
    Waits w;
    const bool read = sky.size() == 24;
    const uint32_t ahead = 0xffffffu & ~((2u << h) - 1);
    std::vector<std::pair<int, uint32_t>> now, later, tomorrow;
    const auto put = [&](const std::pair<int, uint32_t>& c, bool hour) {
        const int n = need(c.first);
        const Under u = Weather(c.second, n, sky, h);
        if ((u.yes >> h) & 1)
            now.push_back(c);
        else if (u.yes & ahead) {
            later.push_back(c);
            w.unsure += hour && ((u.maybe >> h) & 1);
        } else {
            if (hour)
                ++((u.maybe >> h) & 1 ? w.unsure : n == 4 ? w.wet : w.dry);
            w.open += (u.maybe & ahead) != 0;
        }
    };
    for (const auto& c : sp.now)
        put(c, true);
    for (const auto& c : sp.later)
        put(c, false);
    for (const auto& c : sp.tomorrow)
        if (const int n = need(c.first); n == 7 || (n == 3 && !read)) // WHY: tomorrow's weather is not read
            tomorrow.push_back(c);
    sp.now = std::move(now), sp.later = std::move(later), sp.tomorrow = std::move(tomorrow);
    return w;
}

} // namespace acnh::critday
