// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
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
        return need == 7 ? Under{hours & 0xffffffu, 0} : Under{0, hours & 0xffffffu};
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
        return facts::MayAppear(need, -1);
    // WHY: the weather turns at 5 AM and only one day of it is read
    return facts::MayAppear(need, x < (h < 5 ? 5 : 29) ? sky[static_cast<std::size_t>(x % 24)] : -1);
}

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
struct Morrow {
    Stay stay;
    uint32_t hours = 0;
    bool night = false;
};
inline Morrow NextDay(const Months& m, int need, const std::vector<int>& sky, int h) {
    Morrow o{Next(m, need, sky, h, 24, 48)};
    if (o.stay) {
        o.hours = m.next;
        o.night = !o.stay.all_day && !o.stay.by_sky && o.stay.to <= 29;
    }
    return o;
}

enum class Mark { None, RainEnds, Snow, Rain, LastMonth };
inline Mark Label(const Months& m, bool next_month, int need, const std::vector<int>& sky, int h, bool here) {
    switch (here ? Wait::None : Look(m.is, need, sky, h).wait) {
    case Wait::RainEnds:
        return Mark::RainEnds;
    case Wait::Snow:
        return Mark::Snow;
    case Wait::Rain:
        return Mark::Rain;
    case Wait::None:
        break;
    }
    return next_month ? Mark::None : Mark::LastMonth;
}

inline std::string ClockWord(int h, bool de) {
    h %= 24;
    return de ? std::to_string(h) + " Uhr" : std::to_string(h % 12 ? h % 12 : 12) + (h < 12 ? " AM" : " PM");
}

inline std::string HoursWord(uint32_t m, bool de) {
    m &= 0xffffff;
    if (m == 0xffffff)
        return de ? "Ganztägig" : "All day";
    int start = 0;
    while ((m >> start) & 1)
        ++start;
    std::string out;
    for (int i = 0; i < 24;) {
        const int a = (start + i) % 24;
        int n = 0;
        while (n < 24 && ((m >> ((a + n) % 24)) & 1))
            ++n;
        if (n) {
            out += out.empty() ? "" : ", ";
            out += de ? std::to_string(a) + " - " + std::to_string((a + n) % 24) : ClockWord(a, de) + " - " + ClockWord(a + n, de);
        }
        i += std::max(n, 1);
    }
    return de && !out.empty() ? out + " Uhr" : out;
}

inline const char* WhileText(int need, bool de) {
    return need == 4 ? (de ? "nur bei Regen" : "while it rains") : de ? "nur ohne Regen" : "while it stays dry";
}

struct Waits {
    int dry = 0, wet = 0, unsure = 0, open = 0;
    int sure_at = -1, maybe_at = -1;
    int All() const {
        return dry + wet;
    }
};
template <class Need>
Waits UnderSky(Split& sp, const std::vector<int>& sky, int h, Need need) {
    Waits w;
    const uint32_t ahead = 0xffffffu & ~((2u << h) - 1);
    std::vector<std::pair<int, Months>> now, later, tomorrow;
    const auto sooner = [](int& at, int x) { at = at < 0 || x < at ? x : at; };
    const auto next_day = [&](const std::pair<int, Months>& c) {
        const int n = need(c.first);
        int maybe = h + 1;
        while (maybe < 48 && At(c.second, n, sky, h, maybe) != facts::May::Unknown)
            ++maybe;
        if (maybe < 48)
            sooner(w.maybe_at, maybe);
        const Stay s = Next(c.second, n, sky, h, 24, 48);
        if (s) {
            tomorrow.push_back(c);
            sooner(w.sure_at, s.from);
        }
        if (!c.second.is || (maybe == 48 && !s))
            sp.absent.push_back(c.first);
    };
    const auto put = [&](const std::pair<int, Months>& c) {
        const int n = need(c.first);
        const Under u = Weather(c.second.is, n, sky, h);
        const bool hour = c.second.Out(h), maybe = (u.maybe >> h) & 1;
        if ((u.yes >> h) & 1) {
            now.push_back(c);
            return;
        }
        w.unsure += maybe;
        if (u.yes & ahead) {
            later.push_back(c);
            return;
        }
        if (hour && !maybe)
            ++(n == 4 ? w.wet : w.dry);
        w.open += (u.maybe & ahead) != 0;
        next_day(c);
    };
    for (const auto& c : sp.now)
        put(c);
    for (const auto& c : sp.later)
        put(c);
    for (const auto& c : sp.tomorrow)
        next_day(c);
    const auto page = [&](int i) { return std::find(sp.order.begin(), sp.order.end(), i) - sp.order.begin(); };
    std::stable_sort(sp.absent.begin(), sp.absent.end(), [&](int a, int b) { return page(a) < page(b); });
    std::stable_sort(tomorrow.begin(), tomorrow.end(), [&](const auto& a, const auto& b) { return page(a.first) < page(b.first); });
    sp.now = std::move(now), sp.later = std::move(later), sp.tomorrow = std::move(tomorrow);
    return w;
}

enum class Then { Nothing, Later, Tomorrow, AtLatest, MaybeToday, MaybeTomorrow };
inline Then Ahead(const Split& sp, const Waits& w) {
    if (!sp.later.empty())
        return Then::Later;
    if (w.sure_at >= 0)
        return w.maybe_at >= 0 && w.maybe_at < w.sure_at ? Then::AtLatest : Then::Tomorrow;
    return w.maybe_at < 0 ? Then::Nothing : w.maybe_at < 24 ? Then::MaybeToday : Then::MaybeTomorrow;
}

} // namespace acnh::critday
