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
        std::memcpy(in.land_making.data() + (size_t(kAtX + x) * 96 + kAtZ) * 0xE, b.data() + at + size_t(x) * kSide * 0xE,
                    size_t(kSide) * 0xE);
    in.structures.assign(kStructureSize, 0);
    in.field_blocks.assign(kFieldBlockSize, 0);
    return true;
}

bool TourMapImage(Romfs& rf, std::string_view key, Image& out) {
    ArtKey q;
    if (!ArtKey::Parse(key, q))
        return false;
    int field = -1;
    if (std::from_chars(q.path.data(), q.path.data() + q.path.size(), field).ec != std::errc{})
        return false;
    const int w = q.Int("w", 0), h = q.Int("h", 0);
    if (w <= 0 || h <= 0 || w > 2048 || h > 2048)
        return false;
    IslandInput in;
    if (!TourPresetInput(rf, field, in))
        return false;
    // WHY: the preset stores no coast: its units outside 12..35 (the cliffs, rivers and ponds of all 41 presets but one unit of Preset37 lie inside) are plain ground the game's beach acres cover, so the map keeps that square and rings it with its own sand
    constexpr float kL0 = 12.f * kTile, kL1 = 36.f * kTile, kRim = 2.5f * kTile, kRound = 4.f * kTile,
                    kPad = 3.f * kTile;
    MapView v;
    v.px_per_unit = std::min(w, h) / (kL1 - kL0 + 2 * (kRim + kPad));
    v.w = w, v.h = h;
    v.x0 = kX0 + (kL0 + kL1) / 2 - w / 2.f / v.px_per_unit;
    v.z0 = kZ0 + (kL0 + kL1) / 2 - h / 2.f / v.px_per_unit;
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
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = &out.rgba[(size_t(y) * w + x) * 4];
            const float wx = v.x0 + (x + 0.5f) / v.px_per_unit - kX0, wz = v.z0 + (y + 0.5f) / v.px_per_unit - kZ0;
            const float cx = std::clamp(wx, kL0 + kRound, kL1 - kRound), cz = std::clamp(wz, kL0 + kRound, kL1 - kRound);
            const float d = std::hypot(wx - cx, wz - cz) - kRound;
            const bool out_x = wx < kL0 || wx > kL1, out_z = wz < kL0 || wz > kL1;
            bool mouth = false;
            if (d > 0 && out_x != out_z) {
                const float mid = kTile / 2;
                const float ux = out_x ? std::clamp(wx, kL0 + mid, kL1 - mid) : (std::floor(wx / kTile) + 0.5f) * kTile;
                const float uz = out_z ? std::clamp(wz, kL0 + mid, kL1 - mid) : (std::floor(wz / kTile) + 0.5f) * kTile;
                mouth = alpha[size_t(to_px(uz + kZ0, v.z0, h)) * w + to_px(ux + kX0, v.x0, w)] < 255;
            }
            if (d > kRim) {
                std::memset(p, 0, 4);
            } else if (mouth) {
                p[0] = 0x7f, p[1] = 0xd8, p[2] = 0xc1, p[3] = 255;
            } else if (d > 0) {
                p[0] = 0xf2, p[1] = 0xe6, p[2] = 0xb0, p[3] = 255;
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
