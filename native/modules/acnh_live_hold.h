// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace acnh::hold {

inline constexpr uint64_t ClockGapMs = 1000;
inline constexpr uint64_t ToolGapMs = 500;
inline constexpr uint64_t ActorGapMs = 500;
inline constexpr uint64_t PhoneGapMs = 250;

/// A value read every sample whose read can fail now and then: the last good one stands in for
/// `most` ms.
template <class T>
struct Last {
    T value{};
    uint64_t ms = 0;
    /// `ok`: this sample's read worked and gave `v`. Returns whether `value` is one to show.
    bool Step(bool ok, const T& v, uint64_t now, uint64_t most) {
        if (ok) {
            value = v;
            ms = now ? now : 1;
            return true;
        }
        return ms && now >= ms && now - ms <= most;
    }
    void Reset() {
        *this = {};
    }
};

using Seen = std::map<std::string, uint64_t, std::less<>>;

/// The actors last read live, by label. A whole read drops the ones it has not seen for `most` ms;
/// a partial read drops nobody.
template <class V>
void KeepLive(std::vector<V>& last, Seen& seen, const std::vector<V>& now, bool whole, uint64_t ms,
              uint64_t most = ActorGapMs) {
    for (const V& n : now) {
        const std::string_view l{n.label};
        const auto it = std::find_if(last.begin(), last.end(),
                                     [&](const V& v) { return std::string_view{v.label} == l; });
        if (it != last.end())
            *it = n;
        else
            last.push_back(n);
        seen.insert_or_assign(std::string{l}, ms);
    }
    if (!whole)
        return;
    std::erase_if(last, [&](const V& v) {
        const auto s = seen.find(std::string_view{v.label});
        return s == seen.end() || ms < s->second || ms - s->second > most;
    });
    std::erase_if(seen, [&](const auto& kv) {
        return std::none_of(last.begin(), last.end(),
                            [&](const V& v) { return std::string_view{v.label} == kv.first; });
    });
}

} // namespace acnh::hold
