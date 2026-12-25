// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace acnh::facts {

// WHY: the game day runs from 5 AM to 4:59 AM
constexpr int DayHour(int h) {
    return (h + 19) % 24;
}

// WHY: the bank pays 0.05 % of the savings on the 1st, at most 9,999 Bells
constexpr std::int64_t MostInterest = 9999;
constexpr std::int64_t Interest(std::int64_t bank) {
    return std::clamp<std::int64_t>(bank / 2000, 0, MostInterest);
}

struct NextFirst {
    int month, days;
};
constexpr NextFirst FirstAfter(int m, int d, int month_days) {
    return {m % 12 + 1, month_days - d + 1};
}

// WHY: the game counts weather 0 fine, 1 sunny, 2 cloudy, 3 overcast, 4 rain, 5 heavy rain, 6 snow, 7 heavy snow
constexpr bool Rain(int t) {
    return t == 4 || t == 5;
}
constexpr bool Snow(int t) {
    return t == 6 || t == 7;
}
constexpr bool Wet(int t) {
    return Rain(t) || Snow(t);
}
constexpr bool Heavier(int a, int b) {
    return Wet(a) && Wet(b) && a % 2 > b % 2;
}
constexpr int Fallen(int t, bool snow_day) {
    return snow_day && Rain(t) ? t + 2 : t;
}

// WHY: a weather pattern is one game day in clock hours, so hours 0-4 come after 23
struct Sky {
    int now = -1;
    bool fell = false;
    int next = -1;
    int next_type = -1;
    bool same = false;
    int turn = -1;
    int turn_type = -1;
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
        if (o.next < 0 && o.turn < 0 && Wet(o.now) && Wet(at(k)) && at(k) != o.now)
            o.turn = (k + 5) % 24, o.turn_type = at(k);
        if (o.next < 0 && Wet(at(k)) != Wet(o.now))
            o.next = (k + 5) % 24, o.next_type = at(k);
    }
    return o;
}

// WHY: the game's sky is dark from 7 PM to 6 AM, and its sunny and clear read alike then ("Clear")
constexpr bool Dark(int h) {
    return h < 6 || h >= 19;
}
/// `fair`: the language has one word for a clear and a sunny sky
constexpr int SkyWord(int t, int h, bool fair = false) {
    return (fair || Dark(h)) && t == 1 ? 0 : t;
}
/// What the word of hour `h` has held for, on a sky that changes no more before 5 AM. The night runs from 7 PM to the end of the game day, so 5 AM is day.
enum class Held { Day, RestOfDay, Night, RestOfNight };
inline Held HeldFor(const std::vector<int>& hours, int h, bool fair = false) {
    const bool eve = DayHour(h) >= DayHour(19);
    bool day = hours.size() == 24, night = day;
    for (int k = 0; k < 24 && day + night; ++k) {
        const int x = (k + 5) % 24;
        const bool one = SkyWord(hours[static_cast<std::size_t>(x)], x, fair) == SkyWord(hours[static_cast<std::size_t>(h)], h, fair);
        day = day && one;
        night = night && (one || k < DayHour(19));
    }
    return eve ? (night ? Held::Night : Held::RestOfNight) : day ? Held::Day : Held::RestOfDay;
}

// WHY: AppearWeather in the game reads 7 any, 3 not in rain, 4 only in rain
enum class May { No, Yes, Unknown };
constexpr May MayAppear(int need, int type) {
    if (need == 7)
        return May::Yes;
    // WHY: the game's tables name rain only; what a weather-bound creature does in snow is said nowhere
    if (type < 0 || Snow(type) || (need != 3 && need != 4))
        return May::Unknown;
    return Rain(type) == (need == 4) ? May::Yes : May::No;
}

constexpr int TurnipHalf(int weekday, int h) {
    return weekday == 0 ? -1 : (weekday - 1) * 2 + (DayHour(h) >= 7 ? 1 : 0);
}

// WHY: CalendarEventParam writes an end after midnight as an hour at or before the begin
enum class Part { Before, On, Over };
constexpr Part PartOf(int begin, int end, int h) {
    const int b = DayHour(begin), e = end == 5 ? 24 : DayHour(end), k = DayHour(h);
    return k < b ? Part::Before : k < e ? Part::On : Part::Over;
}

} // namespace acnh::facts
