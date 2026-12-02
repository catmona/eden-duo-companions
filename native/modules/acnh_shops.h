// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Opening hours for the Map page's Shops panel. Fixed wiki hours of the two shops and Harv's plaza, counted on
// the game day, which starts at 5 AM: 24 = midnight, 25 = 1 AM of the same game day. Harriet's and Katrina's
// hours are not confirmed, so they have no row.
#pragma once

#include <array>
#include <cstddef>

namespace acnh::shops {

/// The island's ordinance as far as it moves hours. Not read from the game yet: kOrdinance is the one place a
/// later reading replaces.
enum class Ordinance { None, EarlyBird, NightOwl };
inline constexpr Ordinance kOrdinance = Ordinance::None;

struct Hours {
    int open, close; ///< hours from midnight of the game day, 5..29
};
/// Nook's Cranny, Able Sisters, Kicks, Saharah, Cyrus and Reese, Leif, Tortimer, Redd (until 1 AM: Nookipedia, Harv's Island)
inline constexpr std::array<Hours, 8> kHours{
    {{8, 22}, {9, 21}, {5, 24}, {5, 24}, {5, 24}, {5, 23}, {5, 23}, {5, 25}}};

/// Early bird opens the two shops an hour earlier, night owl closes them an hour later; Harv's plaza never moves.
constexpr Hours HoursOf(int shop, Ordinance o) {
    Hours h = kHours[static_cast<std::size_t>(shop)];
    if (shop < 2) {
        h.open -= o == Ordinance::EarlyBird;
        h.close += o == Ordinance::NightOwl;
    }
    return h;
}

/// Minutes since the game day's start at 5 AM, 0..1439.
constexpr int DayMinute(int h, int mi) {
    return (h + 19) % 24 * 60 + mi;
}

struct State {
    bool open;
    int left; ///< open: minutes until it closes
    int hour; ///< the hour it closes (open) or opens next (closed), 1..24 on the clock
    int a, b; ///< opening and closing as minutes of the game day, for the bar
};
constexpr State At(Hours w, int h, int mi) {
    const int t = DayMinute(h, mi), a = (w.open - 5) * 60, b = (w.close - 5) * 60;
    const bool open = t >= a && t < b;
    const int hr = open ? w.close : w.open;
    return {open, open ? b - t : 0, hr > 24 ? hr - 24 : hr, a, b};
}

} // namespace acnh::shops
