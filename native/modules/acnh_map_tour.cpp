// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "acnh_map.h"
#include "acnh_romfs.h"
#include "acnh_ui_art.h"

namespace acnh {

namespace {

uint32_t U24(const std::vector<uint8_t>& b, size_t at) {
    return b[at] | b[at + 1] << 8 | b[at + 2] << 16;
}
uint32_t U32(const std::vector<uint8_t>& b, size_t at) {
    return b[at] | b[at + 1] << 8 | b[at + 2] << 16 | static_cast<uint32_t>(b[at + 3]) << 24;
}

/// The first binary value under nested hashes of a little-endian BYML: the presets hold one
/// (root hash -> hash -> binary of the land-making units).
bool FirstBinary(const std::vector<uint8_t>& b, size_t node, int depth, size_t& at, size_t& size) {
    if (depth > 4 || node + 4 > b.size() || b[node] != 0xC1)
        return false;
    const uint32_t n = U24(b, node + 1);
    for (uint32_t i = 0; i < n; ++i) {
        const size_t e = node + 4 + size_t(i) * 8;
        if (e + 8 > b.size())
            return false;
        const uint8_t type = b[e + 3];
        const uint32_t v = U32(b, e + 4);
        if (type == 0xA1 && size_t(v) + 4 <= b.size()) {
            size = U32(b, v);
            at = size_t(v) + 4;
            return at + size <= b.size();
        }
        if (type == 0xC1 && FirstBinary(b, v, depth + 1, at, size))
            return true;
    }
    return false;
}

constexpr int kSide = 48;                          // WHY: Preset<n>_Field.byml holds 48 x 48 land-making units (32256 bytes)
constexpr int kAtX = 32, kAtZ = 24;
constexpr float kTile = 10.f, kAcre = 160.f;
constexpr float kX0 = kAcre + kAtX * kTile, kZ0 = kAcre + kAtZ * kTile;

// WHY: the preset stores no coast: its units outside 12..35 (the cliffs, rivers and ponds of all 41 presets but one unit of Preset37 lie inside) are plain ground that the game's own beach covers, and which coast models a tour island uses is not known, so the map keeps that square of land and draws a coast of its own in the home map's colours (sand e6e3a0, rocks 7a7e8f), shaped by a noise seeded from the field id
constexpr float kL0 = 12.f * kTile, kL1 = 36.f * kTile, kMid = (kL0 + kL1) / 2, kHalf = (kL1 - kL0) / 2,
                kRound = 4.f * kTile, kGrassOut = 1.2f * kTile, kSand = 2.4f * kTile, kSandVar = 1.2f * kTile,
                kPad = 3.f * kTile;
// WHY: assumed as on the home field: the land-making grid starts one acre (160 world units) in from the field's corner (acnh_map.cpp kAcre + x * kTile); unverified for the tour field until the Thor test (report-tour-markers)
constexpr float kTourGrid0 = kAcre;

MapView TourView(int w, int h) {
    MapView v;
    v.px_per_unit = std::min(w, h) / (kL1 - kL0 + 2 * (kSand + kSandVar + kPad));
    v.w = w, v.h = h;
    v.x0 = kX0 + kMid - w / 2.f / v.px_per_unit;
    v.z0 = kZ0 + kMid - h / 2.f / v.px_per_unit;
    return v;
}

}

bool TourPresetInput(Romfs& rf, int field, IslandInput& in) {
    std::vector<uint8_t> b;
    if (field < 0 || field > 9999 ||
        !rf.Read("Param/Field/MysteryTourIslandPreset/Preset" + std::to_string(field) + "_Field.byml", b) ||
        b.size() < 16 || b[0] != 'Y' || b[1] != 'B')
        return false;
    size_t at = 0, size = 0;
    if (!FirstBinary(b, U32(b, 12), 0, at, size) || size != size_t(kSide) * kSide * 0xE)
        return false;
    in = {};
    in.land_making.assign(kLandMakingSize, 0xFF);
    for (int x = 0; x < kSide; ++x)
        for (int z = 0; z < kSide; ++z)
            std::memcpy(in.land_making.data() + (size_t(kAtX + x) * 96 + kAtZ + z) * 0xE,
                        b.data() + at + (size_t(z) * kSide + x) * 0xE, 0xE);
    in.structures.assign(kStructureSize, 0);
    in.field_blocks.assign(kFieldBlockSize, 0);
    return true;
}

bool TourMapPx(float wx, float wz, int w, int h, float& px, float& py) {
    const MapView v = TourView(w, h);
    const float gx = wx - kTourGrid0 + kX0, gz = wz - kTourGrid0 + kZ0;
    px = (gx - v.x0) * v.px_per_unit, py = (gz - v.z0) * v.px_per_unit;
    return std::isfinite(px) && std::isfinite(py) && px >= 0 && py >= 0 && px < w && py < h;
}

bool TourMapImage(Romfs& rf, std::string_view key, Image& out) {
    ArtKey q;
    if (!ArtKey::Parse(key, q))
        return false;
    int field = -1;
    if (std::from_chars(q.path.data(), q.path.data() + q.path.size(), field).ec != std::errc{})
        return false;
    const int frame_w = q.Int("w", 0), frame_h = q.Int("h", 0), cx = q.Int("cx", 0), cy = q.Int("cy", 0);
    if (frame_w <= 0 || frame_h <= 0 || frame_w > 2048 || frame_h > 2048 || cx < 0 || cy < 0 || cx * 2 >= frame_w || cy * 2 >= frame_h)
        return false;
    const int w = frame_w - 2 * cx, h = frame_h - 2 * cy;
    IslandInput in;
    if (!TourPresetInput(rf, field, in))
        return false;
    MapView v = TourView(frame_w, frame_h);
    v.w = w, v.h = h;
    v.x0 += cx / v.px_per_unit;
    v.z0 += cy / v.px_per_unit;
    static IslandMapGenerator gen;
    static std::mutex mu;
    std::lock_guard lk{mu};
    if (!gen.GenerateOnce(rf, in, out, v) || out.w != w || out.h != h)
        return false;
    std::vector<uint8_t> alpha(size_t(w) * h);
    for (size_t i = 0; i < alpha.size(); ++i)
        alpha[i] = out.rgba[i * 4 + 3];
    auto to_px = [&](float world, float o, int n) {
        return std::clamp(static_cast<int>((world - o) * v.px_per_unit), 0, n - 1);
    };
    uint32_t seed = 0x9e3779b9u ^ static_cast<uint32_t>(field) * 0x85ebca6bu;
    auto rnd = [&] {
        seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
        return (seed & 0xffffff) / float(0x1000000);
    };
    float ph[6];
    for (float& f : ph)
        f = rnd() * 6.2831853f;
    auto wave = [&](float t, int k) {
        return 0.55f * std::sin(3 * t + ph[k]) + 0.3f * std::sin(7 * t + ph[k + 1]) + 0.15f * std::sin(13 * t + ph[k + 2]);
    };
    struct Rock {
        float x, z, r;
    };
    std::vector<Rock> rocks;
    const int clusters = 4 + static_cast<int>(rnd() * 3);
    for (int c = 0; c < clusters; ++c) {
        const float t = (c + rnd() * 0.6f) * 6.2831853f / clusters;
        const float reach = kHalf + kSand + 0.6f * kTile;
        float bx = std::cos(t), bz = std::sin(t);
        const float m = std::max(std::abs(bx), std::abs(bz));
        bx = kMid + bx / m * reach, bz = kMid + bz / m * reach;
        const float tx = -std::sin(t), tz = std::cos(t);
        const int n = 4 + static_cast<int>(rnd() * 4);
        for (int i = 0; i < n; ++i) {
            const float a = (rnd() - 0.5f) * 4.f * kTile, o = (rnd() - 0.3f) * 1.2f * kTile;
            rocks.push_back({bx + tx * a + (bx - kMid) / reach * o, bz + tz * a + (bz - kMid) / reach * o,
                             (0.5f + rnd() * 0.5f) * kTile});
        }
    }
    // WHY: the preset's rivers stop about two tiles in from the coast with a wavy, half clear edge, so where a river meets a side is read at three depths, without the holes and hairlines of that edge
    const auto far_off = [&](int side) {
        const bool across = side < 2, first = side % 2 == 0;
        const int n = across ? h : w;
        std::vector<uint8_t> open(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            int wet = 0;
            for (const float in : {1.5f, 2.5f, 4.f}) {
                const float deep = first ? kL0 + in * kTile : kL1 - in * kTile;
                const int px = across ? to_px(deep + kX0, v.x0, w) : i, py = across ? i : to_px(deep + kZ0, v.z0, h);
                wet += alpha[size_t(py) * w + px] < 128;
            }
            open[static_cast<size_t>(i)] = wet >= 2;
        }
        const auto drop = [&](uint8_t what, float least) {
            for (int a = 0, b = 0; a < n; a = b) {
                for (b = a; b < n && open[static_cast<size_t>(b)] == open[static_cast<size_t>(a)];)
                    ++b;
                if (open[static_cast<size_t>(a)] == what && a > 0 && b < n && (b - a) / v.px_per_unit < least)
                    std::fill(open.begin() + a, open.begin() + b, static_cast<uint8_t>(!what));
            }
        };
        drop(0, kTile / 2);
        drop(1, kTile);
        std::vector<float> off(static_cast<size_t>(n), 1e9f);
        for (int i = 0, last = -1; i < n; ++i) {
            last = open[static_cast<size_t>(i)] ? i : last;
            off[static_cast<size_t>(i)] = last < 0 ? 1e9f : (i - last) / v.px_per_unit;
        }
        for (int i = n - 1, last = -1; i >= 0; --i) {
            last = open[static_cast<size_t>(i)] ? i : last;
            off[static_cast<size_t>(i)] = std::min(off[static_cast<size_t>(i)], last < 0 ? 1e9f : (last - i) / v.px_per_unit);
        }
        return off;
    };
    const std::vector<float> river[4] = {far_off(0), far_off(1), far_off(2), far_off(3)};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = &out.rgba[(size_t(y) * w + x) * 4];
            const float wx = v.x0 + (x + 0.5f) / v.px_per_unit - kX0, wz = v.z0 + (y + 0.5f) / v.px_per_unit - kZ0;
            const float qx = std::max(std::abs(wx - kMid) - (kHalf - kRound), 0.f),
                        qz = std::max(std::abs(wz - kMid) - (kHalf - kRound), 0.f);
            const float d = std::hypot(qx, qz) - kRound;
            const float t = std::atan2(wz - kMid, wx - kMid);
            const float grass = d - kGrassOut * (0.5f + 0.5f * wave(t, 0));
            const float sea = d - kSand - kSandVar * wave(t, 3);
            auto set = [&](uint32_t c) {
                p[0] = uint8_t(c >> 16), p[1] = uint8_t(c >> 8), p[2] = uint8_t(c), p[3] = 255;
            };
            bool rock = false, lit = false;
            for (const Rock& r : rocks) {
                const float rr = std::hypot(wx - r.x, wz - r.z);
                if (rr < r.r) {
                    rock = true;
                    lit = lit || std::hypot(wx - r.x + 0.3f * r.r, wz - r.z + 0.3f * r.r) < 0.45f * r.r;
                }
            }
            bool mouth = false;
            const float ex = std::min(wx - kL0, kL1 - wx), ez = std::min(wz - kL0, kL1 - wz);
            if (sea <= 0 && std::min(ex, ez) < 2.5f * kTile && (ex < ez) != (ez < ex)) {
                // WHY: the mouth widens as it crosses the sand, so its banks meet the coast in a curve, not a square cut
                const float out_d = std::max(0.f, -std::min(ex, ez)), fan = 0.7f * out_d * out_d / (out_d + kTile);
                mouth = river[ex < ez ? (wx < kMid ? 0 : 1) : wz < kMid ? 2 : 3][static_cast<size_t>(ex < ez ? y : x)] <= fan;
            }
            if (rock && grass > 0) {
                set(lit ? 0x878b9c : 0x7a7e8f);
            } else if (mouth) {
                set(0x7fd8c1);
            } else if (sea > 0) {
                std::memset(p, 0, 4);
            } else if (grass > 0) {
                const int fx = x + cx, fy = y + cy;
                const bool dot = (fx / 6 + fy / 6) % 2 == 0 && fx % 6 == 2 && fy % 6 == 2;
                set(dot ? 0xdcd893 : 0xe6e3a0);
            } else if (p[3] < 255) {
                const int a = p[3];
                p[0] = static_cast<uint8_t>((p[0] * a + 0x7f * (255 - a) + 127) / 255);
                p[1] = static_cast<uint8_t>((p[1] * a + 0xd8 * (255 - a) + 127) / 255);
                p[2] = static_cast<uint8_t>((p[2] * a + 0xc1 * (255 - a) + 127) / 255);
                p[3] = 255;
            }
        }
    if (const int night = q.Int("n", 0))
        NightIsland(out, night);
    return true;
}

}
