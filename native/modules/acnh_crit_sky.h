// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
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
    bool all_day = false, by_sky = false, any = false;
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
    s.any = m.any;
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
enum class Mark { None, RainEnds, Snow, Rain, LastMonth };
inline Mark Label(const Months& m, bool next_month, int need, const std::vector<int>& sky, int h, bool here) {
    switch (here ? Wait::None : Look(m.any ? 0xffffffu : m.is, need, sky, h).wait) {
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

inline const char* AnyDay(bool de) {
    return de ? "Jeden Tag" : "Any day";
}

/// How long a creature of its last month is still there, by the days after today; empty while that is more than a week off.
inline std::string LastDays(int left, bool de) {
    if (left < 0 || left > 6)
        return {};
    if (left == 0)
        return de ? "Heute letzter Tag" : "Last day today";
    return (de ? "noch " : "") + std::to_string(left) + (de ? (left == 1 ? " Tag" : " Tage") : left == 1 ? " day left" : " days left");
}

struct Lead {
    std::string full, brief;
};
inline Lead LeadWord(Mark mark, int at, bool de) {
    const std::string clock = ClockWord(at, de), from = (de ? "Ab " : "From ") + clock;
    return {mark == Mark::RainEnds ? (de ? "Wenn der Regen aufhört, " : "When the rain stops, ") + clock
            : mark == Mark::Rain   ? (de ? "Wenn der Regen beginnt, " : "When the rain starts, ") + clock
            : mark == Mark::Snow   ? from + (de ? ", bei Schnee evtl. früher" : ", maybe sooner in snow")
                                   : from,
            from};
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

enum class When { Today, Clock, Weather, Month };
struct Soon {
    int i = 0;
    When when = When::Month;
    int at = 0, month = 0;
    uint32_t hours = 0;
    Stay stay;
};
struct Lists {
    std::vector<int> now;
    std::vector<Soon> soon;
    int this_month = 0, unsure = 0, dry = 0, wet = 0, rained_out = 0;
    bool AllDry(int left) const {
        return left > 0 && rained_out == left;
    }
};
template <class MonthsOf, class Need, class HoursIn>
Lists Sort(const std::vector<int>& todo, int mo, int h, const std::vector<int>& sky, MonthsOf months, Need need, HoursIn hours) {
    Lists o;
    for (const int i : todo) {
        const Months m = months(i);
        const int n = need(i);
        const facts::May now = At(m, n, sky, h, h);
        o.this_month += m.any || (m.is & 0xffffffu) != 0;
        if (now == facts::May::Yes) {
            o.now.push_back(i);
            continue;
        }
        Soon c;
        c.i = i;
        c.stay = Next(m, n, sky, h, h, 24);
        o.unsure += now == facts::May::Unknown;
        o.rained_out += now == facts::May::No && n == 3 && m.Out(h);
        if (c.stay) {
            c.when = When::Today, c.at = c.stay.from, c.hours = m.is;
            o.soon.push_back(c);
            continue;
        }
        if (m.Out(h) && now == facts::May::No)
            ++(n == 4 ? o.wet : o.dry);
        int at = h;
        while (at < 48 && At(m, n, sky, h, at) == facts::May::No)
            ++at;
        if (at < 48) {
            c.at = at, c.hours = m.On(at);
            c.stay = Next(m, n, sky, h, at, at + 1);
            c.when = c.stay ? When::Clock : When::Weather;
            o.soon.push_back(c);
            continue;
        }
        for (int d = 1; d <= 12 && !c.month; ++d)
            if (const int x = (mo - 1 + d) % 12 + 1; (c.hours = hours(i, x)) != 0)
                c.month = x, c.at = 1000 * d;
        if (c.month)
            o.soon.push_back(c);
    }
    std::stable_sort(o.soon.begin(), o.soon.end(), [](const Soon& a, const Soon& b) { return a.at < b.at; });
    return o;
}

inline std::string SoonWord(const Soon& c, const Months& m, int need, const std::vector<int>& sky, int h, const std::string& month, Been been, bool de) {
    const bool midnight = c.at % 24 == 0;
    switch (c.when) {
    case When::Clock:
        return midnight ? (de ? "Ab Mitternacht" : "From midnight") : (de ? "Morgen " : "Tomorrow ") + ClockWord(c.at, de);
    case When::Weather:
        if (c.at < 24 && sky.size() == 24 && m.Out(h) && facts::Snow(sky[static_cast<std::size_t>(h)]))
            return de ? "Bei Schnee vielleicht" : "Maybe in snow";
        if (!(m.is & 0xffffffu))
            return need == 4 ? (de ? "Morgen, nur bei Regen" : "Tomorrow, only in rain") : de ? "Morgen, nur ohne Regen" : "Tomorrow, only when dry";
        return need == 4 ? (de ? "Nur bei Regen" : "Only in rain") : de ? "Nur ohne Regen" : "Only when dry";
    case When::Month:
        return (been == Been::Yes ? (de ? "Wieder ab " : "Back in ") : been == Been::No ? (de ? "Neu ab " : "New in ") : de ? "Ab " : "From ") + month;
    case When::Today:
        break;
    }
    return {};
}

} // namespace acnh::critday
