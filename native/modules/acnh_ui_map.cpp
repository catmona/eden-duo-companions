// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ui/map/<piece>: the Map page's own pictures (push36), after the game's Map app:
//   respanel?w=&h=        the residents panel: saturated teal with a wavy edge and a faint pattern
//   restab?w=&h=          its title tab, a darker bulged plate on the panel's top edge
//   rescard?w=&h=&f=&on=  one entry's card (a list of up to 6): a cream plate with a disc behind the
//                         face, f px wide; on = the selected one, orange with the game's stripes
//   resel?w=&h=           the orange house with a cream rim behind the selected face
//   zoomframe?w=&h=&b=    the window frame over a zoomed map: a cream border b px wide whose inner
//                         edge is rounded, with a soft shadow on the map inside it
//   leaf?s=               Nook's Cranny's green leaf (Shops panel)
//   shopbar?w=&h=&a=&b=&on=  a shop's hours from a to b (minutes of the game day, 0-1440)
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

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
double Seg(double x, double y, double ax, double ay, double bx, double by, double r) {
    const double vx = bx - ax, vy = by - ay,
                 t = std::clamp(((x - ax) * vx + (y - ay) * vy) / (vx * vx + vy * vy), 0.0, 1.0);
    return std::hypot(x - ax - vx * t, y - ay - vy * t) - r;
}

/// A rounded box whose straight sides wave by `amp` px, whole waves of about `len` px per side.
double WavyBox(double x, double y, double w, double h, double inset, double r, double amp, double len) {
    const double tau = 2 * std::numbers::pi;
    const double nx = std::max(1.0, std::round((w - 2 * r) / len));
    const double ny = std::max(1.0, std::round((h - 2 * r) / len));
    const double ex = std::clamp((x - r) / (w - 2 * r), 0.0, 1.0);
    const double ey = std::clamp((y - r) / (h - 2 * r), 0.0, 1.0);
    const bool side = std::min(x, w - x) < std::min(y, h - y);
    const double wave = side ? std::sin(tau * ny * ey) : std::sin(tau * nx * ex);
    return Box(x, y, inset, inset, w - inset, h - inset, r) - amp * wave;
}

bool ResPanel(Image& out) {
    const double w = out.w, h = out.h;
    const auto sd = [=](double x, double y) { return WavyBox(x, y, w, h, 4, 30, 2.6, 46); };
    Paint(out, C(26, 122, 109), [&](double x, double y) { return 0.5 - sd(x, y); });
    // the faint pattern: staggered short waves
    Paint(out, C(21, 111, 99), [&](double x, double y) {
        if (sd(x, y) > -12)
            return 0.0;
        const int row = static_cast<int>(std::floor(y / 34));
        const double u = std::fmod(x + (row & 1) * 34, 68) - 34, v = y - row * 34 - 17;
        if (std::abs(u) > 15)
            return 0.0;
        return 2.2 - std::abs(v - 4 * std::sin(u / 15 * std::numbers::pi));
    });
    Paint(out, C(15, 95, 87), [&](double x, double y) { return 2.0 - std::abs(sd(x, y) + 2); });
    return true;
}

bool ResTab(Image& out) {
    const double w = out.w, h = out.h;
    // the plate: top and bottom edges bulge towards the middle, the ends are round
    const auto sd = [=](double x, double y) {
        const double u = (x - w / 2) / (w / 2), half = h / 2 - 9, bulge = 5 * (1 - u * u);
        const double yy = h / 2 + (y - h / 2) * half / (half + bulge);
        return Box(x, yy, 3, h / 2 - half, w - 3, h / 2 + half, half);
    };
    Paint(out, C(6, 60, 55, 90), [&](double x, double y) { return 0.5 - sd(x, y - 3) / 3; });
    Paint(out, C(13, 88, 80), [&](double x, double y) { return 0.5 - sd(x, y); });
    Paint(out, C(95, 190, 172), [&](double x, double y) { return 1.25 - std::abs(sd(x, y) + 5); });
    return true;
}

bool ResHouse(Image& out) {
    const double w = out.w, h = out.h, k = std::min(1.0, h / 100.0);
    const double cx = w / 2, top = 9 * k + 2, eave = h * 0.42, half = w / 2 - 9 * k - 2;
    const double rr = 5.5 * k, len = std::hypot(half, eave - top);
    // both halves are one shape mirrored at the middle
    const auto roof = [=](double x, double y, double r) {
        return Seg(std::abs(x - cx), y, 0, top, half, eave, r);
    };
    const auto body = [=](double x, double y, double grow) {
        const double b = Box(x, y, cx - half + 8 * k - grow, top, cx + half - 8 * k + grow, h - 7 + grow, 12 * k);
        const double above = ((eave - top) * std::abs(x - cx) - half * (y - top)) / len;
        return std::max(b, above); // cut off above the roof line
    };
    const auto all = [&](double x, double y) { return std::min(body(x, y, 3.5), roof(x, y, rr + 3.5)); };
    Paint(out, C(4, 50, 46, 120), [&](double x, double y) { return 0.5 - all(x - 1, y - 2.5) / 2; });
    Paint(out, C(255, 246, 216), [&](double x, double y) { return 0.5 - all(x, y); });
    Paint(out, C(242, 140, 34), [&](double x, double y) { return 0.5 - body(x, y, 0); });
    Paint(out, C(214, 92, 10), [&](double x, double y) { return 0.5 - roof(x, y, rr); });
    return true;
}

bool ResCard(const ArtKey& key, Image& out) {
    const double w = out.w, h = out.h - 4, r = std::min(30.0, h / 4), f = key.Num("f", 112);
    const double cx = 6 + f / 2, disc = std::min(f / 2 + 2, h / 2 - 7);
    const auto plate = [=](double x, double y, double in) {
        return Box(x, y, in, in, w - in, h - in, r - in);
    };
    const auto behind = [=](double x, double y) { return disc - std::hypot(x - cx, y - h / 2) + 0.5; };
    Paint(out, C(7, 66, 60, 150), [&](double x, double y) { return 0.5 - plate(x, y - 4, 0); });
    const bool on = key.Flag("on"); // the selected one is orange in every theme, with its cream rim
    Paint(out, on ? C(255, 248, 227) : theme::Fill(C(255, 248, 227)), [&](double x, double y) { return 0.5 - plate(x, y, 0); });
    if (!on) {
        Paint(out, theme::Fill(C(205, 232, 214)), behind);
        return true;
    }
    Paint(out, C(236, 130, 26), [&](double x, double y) { return 0.5 - plate(x, y, 5); });
    Paint(out, C(245, 149, 50), [&](double x, double y) {
        const double u = std::fmod(x + y, 34.0);
        return std::min({0.5 - plate(x, y, 5), u, 17.0 - u});
    });
    Paint(out, C(255, 246, 216), behind);
    return true;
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

namespace {
bool Leaf(Image& out) {
    const double s = out.w;
    const auto body = [&](double x, double y) { // along the leaf's axis, stalk at the lower left
        const double u = x / s - 0.5, v = y / s - 0.5, a = (u - v) * 0.7071, b = (u + v) * 0.7071;
        // two arcs meeting in the tip, a round bite in the upper edge
        const double d = std::max(std::hypot(a - 0.06, b - 0.17) - 0.47, std::hypot(a - 0.06, b + 0.17) - 0.47);
        return std::max(d, 0.085 - std::hypot(a + 0.02, b + 0.27));
    };
    Paint(out, C(63, 154, 90), [&](double x, double y) { return 0.5 - body(x, y) * s; });
    Paint(out, C(45, 118, 66), [&](double x, double y) {
        const double u = x / s - 0.5, v = y / s - 0.5, a = (u - v) * 0.7071, b = (u + v) * 0.7071;
        return 0.5 - std::min(Seg(a, b, -0.46, 0, 0.3, 0, 0.026), Seg(a, b, 0.02, 0, 0.15, 0.15, 0.02)) * s;
    });
    return true;
}

bool ShopBar(const ArtKey& key, Image& out) {
    const double w = out.w, h = out.h, a = key.Int("a", 0) * w / 1440, b = key.Int("b", 0) * w / 1440;
    Paint(out, C(9, 50, 45), [&](double x, double y) { return 0.5 - Box(x, y, 0, 0, w, h, h / 2); });
    if (b > a)
        Paint(out, key.Int("on", 0) ? C(169, 213, 110) : C(111, 148, 133),
              [&](double x, double y) { return 0.5 - Box(x, y, a, 0, b, h, h / 2); });
    return true;
}

void Arrow(Image& out, double cx, double m, double r, bool down) {
    const double f = r / 19, d = down ? 1 : -1;
    Paint(out, down ? C(196, 71, 42) : C(63, 154, 90),
          [&](double x, double y) { return 0.5 - (std::hypot(x - cx, y - m) - r); });
    Paint(out, C(255, 255, 255), [&](double x, double y) {
        return 0.5 - std::min({Seg(x, y, cx, m - 9 * f * d, cx, m + 8 * f * d, 2.4 * f),
                               Seg(x, y, cx, m + 9 * f * d, cx - 8 * f, m + f * d, 2.4 * f),
                               Seg(x, y, cx, m + 9 * f * d, cx + 8 * f, m + f * d, 2.4 * f)});
    });
}

} // namespace

bool BuildMapArt(const ArtKey& key, const std::string& piece, Image& out) {
    out = Image{std::clamp(key.Int("w", 100), 8, 1240), std::clamp(key.Int("h", 100), 8, 1080)};
    if (piece == "respanel")
        return ResPanel(out);
    if (piece == "restab")
        return ResTab(out);
    if (piece == "rescard")
        return ResCard(key, out);
    if (piece == "resel")
        return ResHouse(out);
    if (piece == "leaf") {
        const int s = std::clamp(key.Int("s", 44), 8, 256);
        out = Image{s, s};
        return Leaf(out);
    }
    if (piece == "shopbar")
        return ShopBar(key, out);
    if (piece == "zoomframe")
        return ZoomFrame(key, out);
    return false;
}

} // namespace acnh
