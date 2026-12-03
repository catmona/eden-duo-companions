// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ui/map/<piece>: the Map page's own pictures (the board beside the map: acnh_ui_board.cpp):
//   zoomframe?w=&h=&b=    the window frame over a zoomed map: a cream border b px wide whose inner
//                         edge is rounded, with a soft shadow on the map inside it
#include <algorithm>
#include <cmath>

#include "acnh_draw.h"
#include "acnh_ui_art.h"
#include "acnh_ui_theme.h"

namespace acnh {
namespace {
constexpr Rgba C(int r, int g, int b, int a = 255) {
    return {static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b),
            static_cast<uint8_t>(a)};
}

/// Source-over of colour c on every pixel, coverage from `cov(x, y)` (straight alpha).
template <class F>
void Paint(Image& dst, Rgba c, F cov) {
    for (int y = 0; y < dst.h; ++y)
        for (int x = 0; x < dst.w; ++x) {
            const double a = c.a / 255.0 * std::clamp<double>(cov(x + 0.5, y + 0.5), 0.0, 1.0);
            if (a <= 0)
                continue;
            uint8_t* p = dst.At(x, y);
            const double b = p[3] / 255.0 * (1 - a), o = a + b;
            p[0] = static_cast<uint8_t>(std::lround((c.r * a + p[0] * b) / o));
            p[1] = static_cast<uint8_t>(std::lround((c.g * a + p[1] * b) / o));
            p[2] = static_cast<uint8_t>(std::lround((c.b * a + p[2] * b) / o));
            p[3] = static_cast<uint8_t>(std::lround(o * 255));
        }
}
/// Signed distances, negative inside.
double Box(double x, double y, double x0, double y0, double x1, double y1, double r) {
    const double dx = std::max(x0 + r - x, x - x1 + r), dy = std::max(y0 + r - y, y - y1 + r);
    return std::hypot(std::max(dx, 0.0), std::max(dy, 0.0)) + std::min(std::max(dx, dy), 0.0) - r;
}

bool ZoomFrame(const ArtKey& key, Image& out) {
    const double w = out.w, h = out.h, b = std::clamp(key.Int("b", 6), 2, 40);
    const auto hole = [=](double x, double y) { return Box(x, y, b, b, w - b, h - b, 24); };
    // the border's own radius: its arc passes just outside the clip's square corner at (b, b)
    const auto rim = [=](double x, double y) { return Box(x, y, 0, 0, w, h, b * 3.2); };
    Paint(out, C(10, 70, 64, 120), [&](double x, double y) {
        const double d = 1 + hole(x, y) / 16; // 0 at 16 px inside the edge, 1 on it
        return d > 0 && rim(x, y) < -1 ? d * d : 0.0;
    });
    Paint(out, theme::Fill(C(255, 248, 227)), [&](double x, double y) {
        return std::min(0.5 - rim(x, y), 0.5 + hole(x, y));
    });
    return true;
}
} // namespace

bool BuildMapArt(const ArtKey& key, const std::string& piece, Image& out) {
    out = Image{std::clamp(key.Int("w", 100), 8, 1240), std::clamp(key.Int("h", 100), 8, 1080)};
    if (piece == "zoomframe")
        return ZoomFrame(key, out);
    return false;
}

} // namespace acnh
