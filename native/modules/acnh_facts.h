// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace acnh::facts {

/// Hours since the game day's start at 5 AM, 0..23.
constexpr int DayHour(int h) {
    return (h + 19) % 24;
}

// WHY: the bank pays 0.05 % of the savings on the 1st, at most 9,999 Bells
constexpr std::int64_t Interest(std::int64_t bank) {
    return std::clamp<std::int64_t>(bank / 2000, 0, 9999);
}

/// The next interest day seen from the game date's month (1..12), its day and the days in that month.
struct NextFirst {
    int month, days;
};
constexpr NextFirst FirstAfter(int m, int d, int month_days) {
    return {m % 12 + 1, month_days - d + 1};
}

/// Weather as the game counts it: 0 fine, 1 sunny, 2 cloudy, 3 overcast, 4 rain, 5 heavy rain, 6 snow, 7 heavy snow.
constexpr bool Rain(int t) {
    return t == 4 || t == 5;
}
constexpr bool Snow(int t) {
    return t == 6 || t == 7;
}
constexpr bool Wet(int t) {
    return Rain(t) || Snow(t);
}
constexpr int Fallen(int t, bool snow_day) {
    return snow_day && Rain(t) ? t + 2 : t;
}

/// The rest of the game day's weather. WHY: a pattern is one game day in clock hours, so 0..4 come after 23
struct Sky {
    int now = -1;      ///< the type this hour, -1 not read
    bool fell = false; ///< rain or snow fell this game day, this hour included
    int next = -1;     ///< the clock hour it next turns wet or dry, -1 not before 5 AM
    int next_type = -1;
    bool same = false; ///< the same type every hour until 5 AM
};
inline Sky Read(const std::vector<int>& hours, int h) {
    Sky o;
    if (hours.size() != 24 || h < 0 || h > 23)
        return o;
    const auto at = [&](int k) { return hours[static_cast<std::size_t>((k + 5) % 24)]; };
    const int k0 = DayHour(h);
    o.now = at(k0);
    o.same = true;
    for (int k = 0; k <= k0; ++k)
        o.fell = o.fell || Wet(at(k));
    for (int k = k0 + 1; k < 24; ++k) {
        o.same = o.same && at(k) == o.now;
        if (o.next < 0 && Wet(at(k)) != Wet(o.now))
            o.next = (k + 5) % 24, o.next_type = at(k);
    }
    return o;
}

/// May a creature be out in this weather? need: 7 any, 3 not in rain, 4 only in rain, else not read.
enum class May { No, Yes, Unknown };
constexpr May MayAppear(int need, int type) {
    if (need == 7)
        return May::Yes;
    // WHY: the game's tables name rain only; what a weather-bound creature does in snow is said nowhere
    if (type < 0 || Snow(type) || (need != 3 && need != 4))
        return May::Unknown;
    return Rain(type) == (need == 4) ? May::Yes : May::No;
}

/// The turnip price that runs, 0-11 = Mon AM .. Sat PM; -1 on Sunday. `weekday` (0 Sunday) is the game day's.
constexpr int TurnipHalf(int weekday, int h) {
    return weekday == 0 ? -1 : (weekday - 1) * 2 + (DayHour(h) >= 7 ? 1 : 0);
}

/// An event's part of its game day, from the calendar table's hours (end at or before begin = after midnight).
enum class Part { Before, On, Over };
constexpr Part PartOf(int begin, int end, int h) {
    const int b = DayHour(begin), e = end == 5 ? 24 : DayHour(end), k = DayHour(h);
    return k < b ? Part::Before : k < e ? Part::On : Part::Over;
}

} // namespace acnh::facts
