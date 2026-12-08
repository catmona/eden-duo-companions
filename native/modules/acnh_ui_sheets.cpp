// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Event sheets: the whole card of one sheet in one picture, so its parts can never arrive apart.
// Texts, the event's picture and the name plate are widgets on top (ev.*).
//   ui/sheet/wait?w&h      the waiting page's cream card with its seam
#include "acnh_draw.h"
#include "acnh_types.h"
#include "acnh_ui_art.h"
#include "acnh_ui_theme.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace acnh {

namespace {
constexpr Rgba C(int r, int g, int b) {
    return {static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b), 255};
}
constexpr Rgba Cream = C(255, 251, 232), White = C(255, 255, 255), Edge = C(226, 204, 160), Track = C(234, 222, 190),
               Gold = C(245, 190, 60), GoldEdge = C(206, 146, 30), Done = C(255, 148, 0);
constexpr double Pi = 3.14159265358979;

struct Area {
    double x0, y0, x1, y1;
};

/// Source-over of colour c inside `a`, coverage from the signed distance `sd(x, y)` in pixels.
template <class F>
void Fill(Image& dst, Area a, Rgba c, F sd) {
    for (int y = std::max(0, static_cast<int>(a.y0) - 1); y < std::min(dst.h, static_cast<int>(a.y1) + 2); ++y)
        for (int x = std::max(0, static_cast<int>(a.x0) - 1); x < std::min(dst.w, static_cast<int>(a.x1) + 2); ++x) {
            const double cov = std::clamp(0.5 - sd(x + 0.5, y + 0.5), 0.0, 1.0);
            if (cov <= 0)
                continue;
            uint8_t* p = dst.At(x, y);
            const double q = c.a / 255.0 * cov, b = p[3] / 255.0 * (1 - q), o = q + b;
            p[0] = static_cast<uint8_t>(std::lround((c.r * q + p[0] * b) / o));
            p[1] = static_cast<uint8_t>(std::lround((c.g * q + p[1] * b) / o));
            p[2] = static_cast<uint8_t>(std::lround((c.b * q + p[2] * b) / o));
            p[3] = static_cast<uint8_t>(std::lround(o * 255));
        }
}
double BoxSd(double x, double y, Area a, double r) {
    const double dx = std::max(a.x0 + r - x, x - a.x1 + r), dy = std::max(a.y0 + r - y, y - a.y1 + r);
    return std::hypot(std::max(dx, 0.0), std::max(dy, 0.0)) + std::min(std::max(dx, dy), 0.0) - r;
}
void Box(Image& o, Area a, double r, Rgba c) {
    Fill(o, a, c, [&](double x, double y) { return BoxSd(x, y, a, r); });
}
/// A straight seam of dashes, as on the talk card.
void Seam(Image& o, double x0, double y0, double x1, double y1, Rgba c) {
    const double len = std::max(x1 - x0, y1 - y0);
    const int n = static_cast<int>(std::lround((len + 12) / 30));
    const double pitch = (len + 12) / n;
    for (int i = 0; i < n; ++i)
        if (x1 - x0 > y1 - y0)
            Box(o, {x0 + i * pitch, y0 - 2, x0 + i * pitch + pitch - 12, y0 + 2}, 2, c);
        else
            Box(o, {x0 - 2, y0 + i * pitch, x0 + 2, y0 + i * pitch + pitch - 12}, 2, c);
}

} // namespace

bool BuildSheetArt(const ArtKey& key, const std::string& piece, Image& out) {
    if (piece == "wait") {
        const int w = std::clamp(key.Int("w", 1000), 200, 1240), t = std::clamp(key.Int("h", 320), 200, 1080);
        out = Image(w, t);
        Box(out, {0, 0, double(w), double(t)}, 64, Cream);
        Seam(out, 70, 20, w - 70, 20, Edge);
        Seam(out, 70, t - 20, w - 70, t - 20, Edge);
        Seam(out, 20, 70, 20, t - 70, Edge);
        Seam(out, w - 20, 70, w - 20, t - 70, Edge);
        return true;
    }
    return false;
}

} // namespace acnh
