// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <vector>

#include "acnh_crit_day.h"
#include "acnh_facts.h"

namespace acnh::critday {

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

inline facts::May At(const Months& m, int need, const std::vector<int>& sky, int h, int x) {
    if (!m.Out(x))
        return facts::May::No;
    if (sky.size() != 24)
        return need == 4 ? facts::May::Unknown : facts::May::Yes;
    // WHY: the weather is read up to the next 5 AM
    return facts::MayAppear(need, x < (h < 5 ? 5 : 29) ? sky[static_cast<std::size_t>(x % 24)] : -1);
}

/// One stay of a critter, from the first hour it is out in [from, before) at a clock of h
struct Stay {
    int from = -1, to = -1;
    bool all_day = false, by_sky = false;
    constexpr explicit operator bool() const {
        return from >= 0;
    }
};
inline Stay Next(const Months& m, int need, const std::vector<int>& sky, int h, int from, int before) {
    Stay s;
    for (int x = from; x < before && s.from < 0; ++x)
        if (At(m, need, sky, h, x) == facts::May::Yes)
            s.from = x;
    if (s.from < 0)
        return s;
    for (s.to = s.from + 1; s.to < s.from + 24; ++s.to) {
        // WHY: tomorrow's weather is not read, so a creature it can keep away has no end past 5 AM
        if (need != 7 && s.to % 24 == 5 && m.Out(s.to)) {
            s.by_sky = true;
            return s;
        }
        const facts::May at = At(m, need, sky, h, s.to);
        if (at != facts::May::Yes) {
            s.by_sky = at == facts::May::Unknown;
            return s;
        }
    }
    s.all_day = true;
    return s;
}
/// No hour is left today and none comes with this month
constexpr bool Over(const Months& m, int h) {
    return !m.is && !(h < 5 && (m.was & 0x1fu) >> h);
}
constexpr int GameDayEnd(int h) {
    return h < 5 ? 5 : 29;
}

/// The next stay that begins tomorrow; `night`: it is over by 5 AM
struct Morrow {
    Stay stay;
    uint32_t hours = 0;
    bool night = false;
};
inline Morrow NextDay(const Months& m, int need, const std::vector<int>& sky, int h) {
    Morrow o{Next(m, need, sky, h, 24, 48)};
    if (o.stay) {
        o.hours = m.On(o.stay.from);
        o.night = !o.stay.all_day && !o.stay.by_sky && o.stay.to <= 29;
    }
    return o;
}

/// What the red label of a critter that is out (`here`) or comes later today says; hour: of Gone and New
enum class Mark { None, Gone, RainEnds, Snow, Rain, New, LastMonth };
struct Sign {
    Mark mark = Mark::None;
    int hour = 0;
};
inline Sign Label(const Months& m, bool next_month, int need, const std::vector<int>& sky, int h, bool here) {
    if (h < 5 && !m.is) {
        int x = 4;
        while (x > h && !m.Out(x))
            --x;
        return {Mark::Gone, x + 1};
    }
    const Wait wait = here ? Wait::None : Look(m.Today(h), need, sky, h).wait;
    if (wait != Wait::None)
        return {wait == Wait::Rain ? Mark::Rain : wait == Wait::Snow ? Mark::Snow : Mark::RainEnds};
    if (!here && h < 5 && !m.was) {
        int x = 5;
        while (x < 24 && !m.Out(x))
            ++x;
        return {Mark::New, x};
    }
    return {next_month ? Mark::None : Mark::LastMonth};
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
    const uint32_t ahead = 0xffffffu & ~((2u << h) - 1);
    std::vector<std::pair<int, Months>> now, later, tomorrow;
    const auto next_day = [&](const std::pair<int, Months>& c) {
        if (Next(c.second, need(c.first), sky, h, 24, 48))
            tomorrow.push_back(c);
    };
    const auto put = [&](const std::pair<int, Months>& c, bool hour) {
        const int n = need(c.first);
        const Under u = Weather(c.second.Today(h), n, sky, h);
        if ((u.yes >> h) & 1)
            now.push_back(c);
        else if (u.yes & ahead) {
            later.push_back(c);
            w.unsure += hour && ((u.maybe >> h) & 1);
        } else if (hour) {
            ++((u.maybe >> h) & 1 ? w.unsure : n == 4 ? w.wet : w.dry);
            w.open += (u.maybe & ahead) != 0;
        } else if (u.maybe & ahead) {
            ++w.open;
        } else {
            next_day(c);
        }
    };
    for (const auto& c : sp.now)
        put(c, true);
    for (const auto& c : sp.later)
        put(c, false);
    for (const auto& c : sp.tomorrow)
        next_day(c);
    sp.now = std::move(now), sp.later = std::move(later), sp.tomorrow = std::move(tomorrow);
    return w;
}

} // namespace acnh::critday
