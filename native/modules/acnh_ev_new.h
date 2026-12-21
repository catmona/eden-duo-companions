// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace acnh::ev_new {

inline constexpr int64_t None = -1000000000;

/// Which row of Home's event list is new (its icon breathes, ev.new.ms). An event is new when its
/// key was not in the list at the read before: the first read seeds every key, a key that leaves
/// the list is forgotten (a visitor back another day, K.K. next Saturday is new again), and only a
/// new event that lands on the top row is stamped.
struct NewLead {
    std::set<std::string> listed;
    bool seeded = false;
    std::string top;
    int64_t ms = None;

    /// keys: the list's rows in order, "" for a row that is status, not an event (weather, the
    /// place bar); real: a true read of the list (the game's clock is up, not the waiting list);
    /// now: the stamp to give. Returns ev.new.ms for the top row.
    int64_t Step(const std::vector<std::string>& keys, bool real, int64_t now) {
        const std::string head = keys.empty() ? std::string{} : keys[0];
        if (real) {
            if (seeded && !head.empty() && !listed.contains(head)) {
                top = head;
                ms = now;
            }
            std::set<std::string> next;
            for (const auto& k : keys)
                if (!k.empty())
                    next.insert(k);
            listed = std::move(next);
            seeded = true;
        }
        return !head.empty() && head == top ? ms : None;
    }
};

} // namespace acnh::ev_new
