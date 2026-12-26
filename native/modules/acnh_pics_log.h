// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

namespace acnh::pics {

/// Whether debug.acnh.pics is 1; the property is read at most once a second.
inline bool On(uint64_t now_ms) {
#ifdef __ANDROID__
    static std::atomic<uint64_t> read_ms{0};
    static std::atomic<bool> on{false};
    if (const uint64_t at = read_ms.load(std::memory_order_relaxed); at == 0 || now_ms - at >= 1000) {
        read_ms.store(now_ms, std::memory_order_relaxed);
        char v[PROP_VALUE_MAX] = {};
        on.store(__system_property_get("debug.acnh.pics", v) > 0 && v[0] == '1' && !v[1], std::memory_order_relaxed);
    }
    return on.load(std::memory_order_relaxed);
#else
    static_cast<void>(now_ms);
    return false;
#endif
}

/// A picture's address with what follows the save taken out: "ui/diy/card/458?w=144&made=1" gives "ui/diy/card/#?w=144".
/// Kept: the path without its numbers, of icon, photo and map only the kind, and the parameters that are a size, a part or the look.
/// Under ui/today d is the day of a birthday, so it is left out there.
inline std::string Name(std::string_view key) {
    const size_t q = key.find('?');
    std::string_view path = key.substr(0, q), rest = q == std::string_view::npos ? std::string_view{} : key.substr(q + 1);
    const bool closed = path.starts_with("icon/") || path.starts_with("photo/") || path.starts_with("map/");
    const bool today = path.starts_with("ui/today/");
    std::string out;
    for (int part = 0; !path.empty() || part == 0; ++part) {
        const size_t cut = path.find('/');
        const std::string_view one = path.substr(0, cut);
        const bool number = std::any_of(one.begin(), one.end(), [](unsigned char c) { return std::isdigit(c); });
        const bool hide = number || (closed && part >= (key.starts_with("photo/") ? 1 : 2));
        out += part ? "/" : "";
        out += hide ? std::string_view{"#"} : one;
        path = cut == std::string_view::npos ? std::string_view{} : path.substr(cut + 1);
    }
    char with = '?';
    while (!rest.empty()) {
        const size_t cut = rest.find('&');
        const std::string_view one = rest.substr(0, cut), name = one.substr(0, one.find('='));
        if (name == "w" || name == "h" || name == "s" || (name == "d" && !today) || name == "th" || name == "rows") {
            out += with;
            out += one;
            with = '&';
        }
        rest = cut == std::string_view::npos ? std::string_view{} : rest.substr(cut + 1);
    }
    return out;
}

/// "acnh pics: began <ms> took <ms> ms <how> <w>x<h> <name>"; began is the steady clock, how is kept, drawn or FAILED.
inline std::string Line(uint64_t began_ms, uint64_t us, std::string_view how, int w, int h, std::string_view key) {
    char head[128];
    std::snprintf(head, sizeof head, "acnh pics: began %llu took %.1f ms %.*s %dx%d ", static_cast<unsigned long long>(began_ms),
                  static_cast<double>(us) / 1000.0, static_cast<int>(how.size()), how.data(), w, h);
    return head + Name(key);
}

}
