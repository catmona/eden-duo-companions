// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "acnh_chk_pop.h"
#include "acnh_motion.h"

namespace acnh::ev_new {

inline constexpr int64_t None = -1000000000;

struct Reads {
    bool clock = false;
    bool plaza = false;
    bool extra = false;
    bool kk = false;
    bool online = false;
    bool away = false;
    bool place = false;
    bool residents = false;
};

inline bool Complete(const Reads& r) {
    return r.clock && r.plaza && r.extra && r.kk && r.residents && !r.online && !r.away && !r.place;
}

inline std::string Key(int row, const std::string& who, bool by_talk) {
    if (row == 8 || row == 11 || row == 12 || (row == 10 && by_talk))
        return {};
    return std::to_string(row) + ':' + who;
}

inline std::string Id(int row, const std::string& who, bool by_talk) {
    const std::string k = Key(row, who, by_talk);
    return k.empty() ? std::to_string(row) + '#' : k;
}

struct NewLead {
    std::set<std::string> listed;
    bool seeded = false;
    std::string top;
    int64_t ms = None;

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
        return !head.empty() && head == top && now - ms < motion::BreatheMs ? ms : None;
    }
    uint64_t Key(int64_t now) const {
        return chk_pop::Key(ms != None && now - ms < motion::BreatheMs, static_cast<uint64_t>(now));
    }
};

/// Counts up when an event or a visitor joins the island's day. Rows that only come and go (the airport, the
/// weather, the place you are in: an empty Key) and one that ends or returns do not count.
struct Arrivals {
    std::set<std::string> seen;
    int64_t day = -1;
    uint64_t n = 0;

    void Step(const std::vector<std::string>& keys, int64_t today) {
        if (today != day) {
            seen.clear();
            day = today;
            ++n;
        }
        for (const auto& k : keys)
            if (!k.empty() && seen.insert(k).second)
                ++n;
    }
};

} // namespace acnh::ev_new
