// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "acnh_live.h"

static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__);                             \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

struct World {
    std::map<uint64_t, std::array<uint8_t, 0x1000>> pages;
    std::vector<std::pair<uint64_t, uint64_t>> zeros;
    std::vector<uint64_t> broken;
    std::function<void(uint64_t)> before_read;
    std::map<std::string, int64_t> i64;
    int writes = 0;
    bool gone = false;

    uint8_t* At(uint64_t at, bool make) {
        const auto it = pages.find(at >> 12);
        if (it != pages.end())
            return it->second.data() + (at & 0xfff);
        for (const auto& [from, size] : zeros)
            make = make || (at >= from && at - from < size);
        return make ? pages[at >> 12].data() + (at & 0xfff) : nullptr;
    }
    void Put(uint64_t at, const void* v, size_t n) {
        for (size_t i = 0; i < n; ++i)
            *At(at + i, true) = static_cast<const uint8_t*>(v)[i];
    }
    template <class T>
    void Set(uint64_t at, T v) {
        Put(at, &v, sizeof v);
    }
    bool Read(uint64_t at, void* out, size_t n) {
        if (gone)
            return false;
        if (before_read)
            before_read(at);
        for (const uint64_t b : broken)
            if (b >= at && b - at < n)
                return false;
        for (size_t i = 0; i < n;) {
            const size_t part = std::min<size_t>(n - i, 0x1000 - ((at + i) & 0xfff));
            const uint8_t* p = At(at + i, false);
            if (!p)
                return false;
            std::memcpy(static_cast<uint8_t*>(out) + i, p, part);
            i += part;
        }
        return true;
    }
    template <class T>
    T Get(uint64_t at) {
        T v{};
        CHECK(Read(at, &v, sizeof v));
        return v;
    }
};

inline EdenDsmodBool WorldRead(void* w, uint64_t at, void* out, size_t n) {
    return static_cast<World*>(w)->Read(at, out, n);
}
inline void WorldI64(void* w, const char* name, int64_t v) {
    static_cast<World*>(w)->i64[name] = v;
}
