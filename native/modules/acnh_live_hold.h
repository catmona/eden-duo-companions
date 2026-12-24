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
inline constexpr uint64_t SaveGapMs = 500;
inline constexpr uint64_t StageGapMs = 500;
inline constexpr uint64_t SceneGapMs = 500;
inline constexpr uint64_t GameEndMs = 100;

template <class T>
struct Last {
    T value{};
    uint64_t ms = 0;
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

struct GameEnd {
    uint64_t failed_ms = 0;
    bool Step(bool read, uint64_t now) {
        if (read)
            failed_ms = 0;
        else if (!failed_ms)
            failed_ms = now ? now : 1;
        return !read && now - failed_ms >= GameEndMs;
    }
};

template <class T>
bool Held(Last<T>& h, bool source, bool read, const T& v, uint64_t now, uint64_t most) {
    if (!source) {
        h.Reset();
        return false;
    }
    return h.Step(read, v, now, most);
}

using Seen = std::map<std::string, uint64_t, std::less<>>;

template <class V>
void Trim(const std::vector<V>& last, Seen& seen) {
    std::erase_if(seen, [&](const auto& kv) {
        return std::none_of(last.begin(), last.end(),
                            [&](const V& v) { return std::string_view{v.label} == kv.first; });
    });
}

template <class V>
void KeepLive(std::vector<V>& last, Seen& seen, const std::vector<V>& now, bool whole, uint64_t ms,
              uint64_t most = ActorGapMs) {
    const auto same = [](const V& a, const V& b) {
        return std::string_view{a.label} == std::string_view{b.label};
    };
    std::vector<V> next;
    for (const V& n : now) {
        if (std::none_of(next.begin(), next.end(), [&](const V& v) { return same(v, n); }))
            next.push_back(n);
        seen.insert_or_assign(std::string{std::string_view{n.label}}, ms);
    }
    for (const V& v : last) {
        if (std::any_of(next.begin(), next.end(), [&](const V& n) { return same(v, n); }))
            continue;
        const auto s = seen.find(std::string_view{v.label});
        if (!whole || (s != seen.end() && ms >= s->second && ms - s->second <= most))
            next.push_back(v);
    }
    last = std::move(next);
    if (whole)
        Trim(last, seen);
}

} // namespace acnh::hold
