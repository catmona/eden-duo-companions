// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Pockets page: pictures the game has no sharp copy of, drawn with analytic edge coverage (one
// sample per pixel) at the size the key asks for.
//   ui/pockets/ring?d&rim&c  the tool ring's disc with a cream rim, 2 px inside its canvas (rim=0:
//                            one colour, the shadow)
//   ui/pockets/close?d       the ring's close button: cream disc, dark X, soft shadow (d = canvas,
//                            the disc is 12 px smaller)
//   ui/pockets/sel?d&w       the chosen ring tool's dark ring, inside the edge of a game disc of
//                            the same d (its ink is 3/4 of the canvas)
//   ui/pockets/savings?s     a piggy bank with a coin: the savings row
//   ui/pockets/diy?s         a recipe card with a hammer: the pill to the DIY page
#include "acnh_draw.h"
#include "acnh_types.h"
#include "acnh_ui_art.h"
#include "acnh_ui_theme.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace acnh {

namespace {
constexpr Rgba C(int r, int g, int b) {
    return {static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b), 255};
}

/// Source-over of colour c on every pixel, coverage from the signed distance `sd(x, y)` in units
/// of `k` pixels (straight alpha).
template <class F>
void Shape(Image& dst, double k, Rgba c, F sd) {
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
double Circle(double x, double y, double cx, double cy, double r) {
    return std::hypot(x - cx, y - cy) - r;
}
double Box(double x, double y, double x0, double y0, double x1, double y1, double r) {
    const double dx = std::max({x0 + r - x, x - x1 + r, 0.0}),
                 dy = std::max({y0 + r - y, y - y1 + r, 0.0});
    return std::hypot(dx, dy) - r;
}
double Seg(double x, double y, double ax, double ay, double bx, double by, double r) {
    const double vx = bx - ax, vy = by - ay,
                 t = std::clamp(((x - ax) * vx + (y - ay) * vy) / (vx * vx + vy * vy), 0.0, 1.0);
    return std::hypot(x - ax - vx * t, y - ay - vy * t) - r;
}

// Both small pictures are laid out on a 36 x 36 grid.
void Savings(Image& o, double k) {
    constexpr Rgba Line = C(150, 74, 74), Pink = C(242, 150, 150), Light = C(252, 190, 186),
                   Gold = C(250, 200, 60), GoldLine = C(176, 118, 24);
    auto pig = [](double x, double y) {
        return std::min({Circle(x, (y - 21.5) * 1.18 + 21.5, 16.5, 21.5, 11.6), // body
                         Box(x, y, 25, 18, 33, 26, 2.6),                        // snout
                         Seg(x, y, 11.5, 29, 11.5, 32.2, 2.2), Seg(x, y, 21, 29, 21, 32.2, 2.2),
                         Seg(x, y, 22, 13.5, 24.5, 10.5, 2.0), // ear
                         Seg(x, y, 5.6, 19, 3.6, 16.6, 1.1)}); // tail
    };
    Shape(o, k, GoldLine, [](double x, double y) { return Circle(x, y, 14.5, 7.4, 6.2); });
    Shape(o, k, Gold, [](double x, double y) { return Circle(x, y, 14.5, 7.4, 4.6); });
    Shape(o, k, Line, [&](double x, double y) { return pig(x, y) - 1.4; });
    Shape(o, k, Pink, pig);
    Shape(o, k, Light, [](double x, double y) { return Seg(x, y, 9.5, 18, 14, 15.4, 1.5); });
    Shape(o, k, Line, [](double x, double y) {
        return std::min({Seg(x, y, 12, 12.6, 18, 12.6, 0.9), Circle(x, y, 23.2, 18.6, 1.3),
                         Seg(x, y, 30, 20.6, 30, 23, 0.7)});
    });
}

void Diy(Image& o, double k) {
    constexpr Rgba Line = C(122, 78, 40), Card = C(255, 246, 214), Band = C(236, 200, 130),
                   Wood = C(196, 132, 70), Steel = C(112, 128, 140);
    Shape(o, k, Line, [](double x, double y) { return Box(x, y, 3.5, 1.5, 32.5, 34.5, 5.5); });
    Shape(o, k, Card, [](double x, double y) { return Box(x, y, 5.3, 3.3, 30.7, 32.7, 3.9); });
    Shape(o, k, Band, [](double x, double y) { return Box(x, y, 7.5, 5.5, 28.5, 30.5, 2.4); });
    Shape(o, k, Card, [](double x, double y) { return Box(x, y, 9, 7, 27, 29, 1.6); });
    // the hammer: handle from the bottom left, head across its top end
    Shape(o, k, Line, [](double x, double y) {
        return std::min(Seg(x, y, 12.2, 25.4, 20, 15.8, 2.5), Seg(x, y, 15.8, 10.6, 23.6, 17, 3.9));
    });
    Shape(o, k, Wood, [](double x, double y) { return Seg(x, y, 12.2, 25.4, 20, 15.8, 1.3); });
    Shape(o, k, Steel, [](double x, double y) { return Seg(x, y, 15.8, 10.6, 23.6, 17, 2.7); });
}
} // namespace

// The game's pocket bubble with fuller top corners: the half above its widest row is stretched
// away from the bubble's centre until its edge lies on |x|^n + |y|^n = 1; the underside and the
// soft edge stay the game's.
Image FullShoulders(const Image& in, double n) {
    if (in.Empty() || in.w < 8 || in.h < 8)
        return in;
    const double cx = in.w / 2.0;
    const auto alpha = [&](double x, double y) { // bilinear, pixel centres at .5
        x -= 0.5, y -= 0.5;
        const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
        const auto at = [&](int px, int py) {
            return px < 0 || py < 0 || px >= in.w || py >= in.h ? 0.0 : in.At(px, py)[3] * 1.0;
        };
        const double fx = x - x0, fy = y - y0;
        return (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) +
               (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
    };
    const auto left = [&](int y) {
        int x = 0;
        while (x < in.w && in.At(x, y)[3] < 128)
            ++x;
        return x;
    };
    int best = in.w, mid = 0, last = 0; // the widest row: the middle of those that reach furthest
    for (int y = 0; y < in.h; ++y) {
        const int l = left(y);
        if (l < best)
            best = l, mid = last = y;
        else if (l == best)
            last = y;
    }
    if (best >= cx)
        return in;
    mid = (mid + last) / 2;
    // how far the game's edge and the fuller edge are from the centre, by the angle above that row
    constexpr int Steps = 1024;
    constexpr double Right = 1.5707963267948966;
    const double a = cx - best;
    double b = 1;
    while (b < mid && alpha(cx, mid - b) >= 128)
        b += 0.5;
    std::vector<double> scale(Steps + 2, 1.0);
    for (int i = 0; i <= Steps; ++i) {
        const double t = Right * i / Steps, ux = std::cos(t), uy = std::sin(t);
        double r = std::hypot(a, b) + 2;
        while (r > 1 && alpha(cx - ux * r, mid - uy * r) < 128)
            r -= 0.5;
        const double full =
            1 / std::pow(std::pow(std::abs(ux) / a, n) + std::pow(uy / b, n), 1 / n);
        scale[i] = std::min(1.0, r / full);
    }
    scale[Steps + 1] = scale[Steps];
    Image out = in;
    const uint8_t* ink = in.At(static_cast<int>(cx), mid);
    for (int y = 0; y < mid; ++y)
        for (int x = 0; x < in.w; ++x) {
            const double dx = x + 0.5 - cx, dy = mid - (y + 0.5);
            const double at = std::atan2(dy, std::abs(dx)) / Right * Steps;
            const int i = std::clamp(static_cast<int>(at), 0, Steps);
            const double s = scale[i] + (scale[i + 1] - scale[i]) * (at - i);
            uint8_t* p = out.At(x, y);
            p[0] = ink[0], p[1] = ink[1], p[2] = ink[2];
            p[3] = static_cast<uint8_t>(std::lround(alpha(cx + dx * s, mid - dy * s)));
        }
    return out;
}

bool BuildPocketsArt(const ArtKey& key, const std::string& piece, Image& out) {
    if (piece == "ring") {
        const int d = std::clamp(key.Int("d", 652), 16, 1024);
        const double c = d / 2.0, r = c - 2, rim = key.Num("rim", 8);
        const Rgba in = key.Col("c", C(90, 70, 48));
        out = Image{d, d};
        Shape(out, 1, rim > 0 ? C(255, 241, 195) : in,
              [&](double x, double y) { return Circle(x, y, c, c, r); });
        if (rim > 0)
            Shape(out, 1, in, [&](double x, double y) { return Circle(x, y, c, c, r - rim); });
        return true;
    }
    if (piece == "close") {
        const int d = std::clamp(key.Int("d", 84), 24, 256);
        const double c = d / 2.0, r = c - 6, y0 = c - 2, arm = r * 0.36;
        out = Image{d, d};
        Shape(out, 1, {0, 0, 0, 64},
              [&](double x, double y) { return Circle(x, y, c, y0 + 4, r); });
        Shape(out, 1, theme::Fill(C(255, 241, 195)), [&](double x, double y) { return Circle(x, y, c, y0, r); });
        Shape(out, 1, theme::Fill(C(255, 251, 232)),
              [&](double x, double y) { return Circle(x, y, c, y0, r - 4); });
        Shape(out, 1, theme::Ink(C(90, 70, 48)), [&](double x, double y) { // 6 px strokes
            return std::min(Seg(x, y, c - arm, y0 - arm, c + arm, y0 + arm, 3),
                            Seg(x, y, c - arm, y0 + arm, c + arm, y0 - arm, 3));
        });
        return true;
    }
    if (piece == "sel") {
        const int d = std::clamp(key.Int("d", 136), 16, 512);
        const double c = d / 2.0, w = key.Num("w", 4), r = d * 0.375 - w / 2;
        out = Image{d, d};
        Shape(out, 1, C(75, 67, 53), [&](double x, double y) { // the critters page's chosen cell
            return std::abs(std::hypot(x - c, y - c) - r) - w / 2;
        });
        return true;
    }
    if (piece == "savings" || piece == "diy") {
        const int s = std::clamp(key.Int("s", 36), 8, 256);
        out = Image{s, s};
        (piece == "diy" ? Diy : Savings)(out, s / 36.0);
        return true;
    }
    return false;
}

} // namespace acnh
