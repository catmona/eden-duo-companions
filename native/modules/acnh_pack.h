// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Drawn pictures kept packed. The host holds 64 MB of pictures, all pages together ask for more, so
// it drops some and asks again when their page opens. Drawing one again takes tens of milliseconds,
// unpacking it takes one or two, so a page never opens without its panels. The packing is lossless
// (the QOI operations without its file frame): flat paper and flat panels shrink to a few percent.
#pragma once

#include <cstdint>
#include <cstring>
#include <list>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "acnh_types.h"

namespace acnh {

inline std::vector<uint8_t> PackPixels(const uint8_t* in, size_t pixels) {
    std::vector<uint8_t> out;
    out.reserve(pixels / 2 + 16);
    uint8_t table[64][4]{};
    uint8_t p[4]{0, 0, 0, 255};
    int run = 0;
    const auto flush = [&] {
        if (run)
            out.push_back(static_cast<uint8_t>(0xc0 | (run - 1)));
        run = 0;
    };
    for (size_t i = 0; i < pixels; ++i) {
        const uint8_t* c = in + i * 4;
        if (!std::memcmp(c, p, 4)) {
            if (++run == 62)
                flush();
            continue;
        }
        flush();
        uint8_t* t = table[(c[0] * 3 + c[1] * 5 + c[2] * 7 + c[3] * 11) % 64];
        const int at = static_cast<int>((t - table[0]) / 4);
        if (!std::memcmp(t, c, 4)) {
            out.push_back(static_cast<uint8_t>(at));
        } else {
            std::memcpy(t, c, 4);
            if (c[3] != p[3]) {
                out.insert(out.end(), {0xff, c[0], c[1], c[2], c[3]});
            } else {
                const int r = static_cast<int8_t>(c[0] - p[0]), g = static_cast<int8_t>(c[1] - p[1]),
                          b = static_cast<int8_t>(c[2] - p[2]), rg = r - g, bg = b - g;
                if (r >= -2 && r <= 1 && g >= -2 && g <= 1 && b >= -2 && b <= 1)
                    out.push_back(static_cast<uint8_t>(0x40 | (r + 2) << 4 | (g + 2) << 2 | (b + 2)));
                else if (g >= -32 && g <= 31 && rg >= -8 && rg <= 7 && bg >= -8 && bg <= 7)
                    out.insert(out.end(), {static_cast<uint8_t>(0x80 | (g + 32)),
                                           static_cast<uint8_t>((rg + 8) << 4 | (bg + 8))});
                else
                    out.insert(out.end(), {0xfe, c[0], c[1], c[2]});
            }
        }
        std::memcpy(p, c, 4);
    }
    flush();
    out.shrink_to_fit();
    return out;
}

/// False when the bytes do not fill exactly `pixels` pixels.
inline bool UnpackPixels(const std::vector<uint8_t>& in, uint8_t* out, size_t pixels) {
    uint8_t table[64][4]{};
    uint8_t p[4]{0, 0, 0, 255};
    size_t i = 0, n = 0;
    while (n < pixels) {
        if (i >= in.size())
            return false;
        const uint8_t op = in[i++];
        if (op >= 0xc0 && op < 0xfe) {
            const size_t run = (op & 0x3f) + 1;
            if (n + run > pixels)
                return false;
            for (size_t k = 0; k < run; ++k)
                std::memcpy(out + (n + k) * 4, p, 4);
            n += run;
            continue;
        }
        if (op >= 0xfe) {
            const size_t len = op == 0xff ? 4 : 3;
            if (i + len > in.size())
                return false;
            std::memcpy(p, &in[i], len);
            i += len;
        } else if (op < 0x40) {
            std::memcpy(p, table[op], 4);
        } else if (op < 0x80) {
            p[0] = static_cast<uint8_t>(p[0] + ((op >> 4) & 3) - 2);
            p[1] = static_cast<uint8_t>(p[1] + ((op >> 2) & 3) - 2);
            p[2] = static_cast<uint8_t>(p[2] + (op & 3) - 2);
        } else {
            if (i >= in.size())
                return false;
            const uint8_t b = in[i++];
            const int g = (op & 0x3f) - 32;
            p[0] = static_cast<uint8_t>(p[0] + g + (b >> 4) - 8);
            p[1] = static_cast<uint8_t>(p[1] + g);
            p[2] = static_cast<uint8_t>(p[2] + g + (b & 15) - 8);
        }
        std::memcpy(table[(p[0] * 3 + p[1] * 5 + p[2] * 7 + p[3] * 11) % 64], p, 4);
        std::memcpy(out + n++ * 4, p, 4);
    }
    return i == in.size();
}

/// The oldest go first past the budget. Safe from any thread.
class PackedPictures {
public:
    explicit PackedPictures(size_t budget_) : budget{budget_} {}

    bool Get(const std::string& key, Image& out) {
        std::scoped_lock lock{mutex};
        const auto it = at.find(key);
        if (it == at.end())
            return false;
        order.splice(order.begin(), order, it->second);
        const Entry& e = *it->second;
        out = Image{e.w, e.h};
        return UnpackPixels(e.bytes, out.rgba.data(), out.rgba.size() / 4);
    }
    void Put(const std::string& key, const Image& img) {
        Entry e{key, img.w, img.h, PackPixels(img.rgba.data(), img.rgba.size() / 4)};
        std::scoped_lock lock{mutex};
        if (e.bytes.size() > budget / 4 || at.contains(key))
            return;
        used += e.bytes.size();
        order.push_front(std::move(e));
        at.emplace(key, order.begin());
        while (used > budget) {
            used -= order.back().bytes.size();
            at.erase(order.back().key);
            order.pop_back();
        }
    }
    size_t Used() {
        std::scoped_lock lock{mutex};
        return used;
    }

private:
    struct Entry {
        std::string key;
        int w, h;
        std::vector<uint8_t> bytes;
    };
    std::mutex mutex;
    std::list<Entry> order; ///< newest first
    std::unordered_map<std::string, std::list<Entry>::iterator> at;
    size_t used = 0;
    const size_t budget;
};

} // namespace acnh
