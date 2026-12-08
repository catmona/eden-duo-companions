// SPDX-License-Identifier: GPL-3.0-or-later
// The time on the right of a Home bar line (acnh_publish_events.cpp BuildEvents): when a line counts down, and when
// that countdown is urgent (the bar paints it orange, beside the stopwatch, so colour is never the only sign).
#pragma once

namespace acnh::bar_time {

constexpr int ShowMin = 6 * 60; ///< a line counts down in its last 6 h (mock pilot3 BAR "2 h 50 min left")
constexpr int UrgentMin = 60;   ///< the last hour: the time turns orange (mock r2-bar-states)

/// The line shows "<time> left": the clock is good, the line has an end, and it is within ShowMin.
/// `no_left`: the label already says when (weather, Gulliver, K.K. before the show).
constexpr bool Timed(bool clock_ok, bool no_left, int left_min) {
    return !no_left && clock_ok && left_min > 0 && left_min <= ShowMin;
}

/// The countdown is in its last hour (ev.live.<i>.urg).
constexpr bool Urgent(bool clock_ok, bool no_left, int left_min) {
    return Timed(clock_ok, no_left, left_min) && left_min <= UrgentMin;
}

} // namespace acnh::bar_time
