// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Small pictures drawn from signed distances: one coverage sample per pixel, so an edge is equally
// sharp at every size. A distance is negative inside; std::min joins shapes, std::max cuts them.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "acnh_types.h"
#include "acnh_ui_theme.h"

namespace acnh::shape {

constexpr Rgba C(int r, int g, int b) {
    return {static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b), 255};
}

/// Source-over of colour c on every pixel, coverage from the signed distance `sd(x, y)` in units
/// of `k` pixels (straight alpha).
template <class F>
void Shape(Image& dst, double k, Rgba c, F sd) {
    c = theme::Draw(c);
    for (int y = 0; y < dst.h; ++y)
        for (int x = 0; x < dst.w; ++x) {
            const double cov = std::clamp(0.5 - sd((x + 0.5) / k, (y + 0.5) / k) * k, 0.0, 1.0);
            if (cov <= 0)
                continue;
            uint8_t* p = dst.At(x, y);
            const double a = c.a / 255.0 * cov, b = p[3] / 255.0 * (1 - a), o = a + b;
            p[0] = static_cast<uint8_t>(std::lround((c.r * a + p[0] * b) / o));
            p[1] = static_cast<uint8_t>(std::lround((c.g * a + p[1] * b) / o));
            p[2] = static_cast<uint8_t>(std::lround((c.b * a + p[2] * b) / o));
            p[3] = static_cast<uint8_t>(std::lround(o * 255));
        }
}
inline double Circle(double x, double y, double cx, double cy, double r) {
    return std::hypot(x - cx, y - cy) - r;
}
inline double Ellipse(double x, double y, double cx, double cy, double rx, double ry) {
    const double u = x - cx, v = y - cy, k1 = std::hypot(u / (rx * rx), v / (ry * ry));
    const double k0 = std::hypot(u / rx, v / ry);
    return k1 > 0 ? k0 * (k0 - 1) / k1 : -std::min(rx, ry);
}
inline double Box(double x, double y, double x0, double y0, double x1, double y1, double r) {
    const double dx = std::max({x0 + r - x, x - x1 + r, 0.0}), dy = std::max({y0 + r - y, y - y1 + r, 0.0});
    return std::hypot(dx, dy) - r;
}
inline double Seg(double x, double y, double ax, double ay, double bx, double by, double r) {
    const double vx = bx - ax, vy = by - ay,
                 t = std::clamp(((x - ax) * vx + (y - ay) * vy) / (vx * vx + vy * vy), 0.0, 1.0);
    return std::hypot(x - ax - vx * t, y - ay - vy * t) - r;
}
/// A triangle; the corners run clockwise on the screen.
inline double Tri(double x, double y, double ax, double ay, double bx, double by, double cx, double cy) {
    const auto side = [&](double px, double py, double qx, double qy) {
        return -((qx - px) * (y - py) - (qy - py) * (x - px)) / std::hypot(qx - px, qy - py);
    };
    return std::max({side(ax, ay, bx, by), side(bx, by, cx, cy), side(cx, cy, ax, ay)});
}

} // namespace acnh::shape
