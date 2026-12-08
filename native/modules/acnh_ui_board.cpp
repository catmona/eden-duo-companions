// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ui/board/<piece>: the Map page's board (acnh_board.h)
//   a?k=<0..20>&c=<content>   the whole board at an angle, Width(k) x CanvasH
//   ring?w=&h=                the mark around the chosen resident
#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <numbers>
#include <utility>

#include "acnh_board.h"
#include "acnh_draw.h"
#ifndef ACNH_BOARD_HOST
#include "acnh_font.h"
#include "acnh_live.h"
#include "acnh_romfs.h"
#include "acnh_tex.h"
#include "acnh_ui_art.h"
#include "acnh_ui_theme.h"
#endif

namespace acnh::board {
namespace {
constexpr double Deg = std::numbers::pi / 180;
constexpr double Cam = 2800;  ///< eye to board, px
constexpr double Thick = 30;  ///< the board's thickness
constexpr double Corner = 26; ///< its round corners
constexpr int KnobW = 112, KnobH = 48, KnobY = BoardY + BoardH + 13;

// plain colours: the theme's colour map (draw::Fill...) must not touch the wood
constexpr Rgba C(int r, int g, int b, int a = 255) {
    return {static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b), static_cast<uint8_t>(a)};
}
Rgba Mix(Rgba a, Rgba b, double k) {
    const auto m = [k](int x, int y) {
        return static_cast<uint8_t>(std::clamp(x + (y - x) * k, 0.0, 255.0) + 0.5);
    };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), a.a};
}
Rgba Lit(Rgba c, double k) {
    return k <= 1 ? Mix(C(0, 0, 0), c, k) : Mix(c, C(255, 255, 255), k - 1);
}
void Over(uint8_t* p, Rgba c, double cov) {
    const double a = c.a / 255.0 * std::clamp(cov, 0.0, 1.0);
    if (a <= 0)
        return;
    const double b = p[3] / 255.0 * (1 - a), o = a + b;
    p[0] = static_cast<uint8_t>((c.r * a + p[0] * b) / o + 0.5);
    p[1] = static_cast<uint8_t>((c.g * a + p[1] * b) / o + 0.5);
    p[2] = static_cast<uint8_t>((c.b * a + p[2] * b) / o + 0.5);
    p[3] = static_cast<uint8_t>(o * 255 + 0.5);
}
/// cov(x, y) at pixel centres, inside a box only
template <class F>
void Paint(Image& dst, double x0, double y0, double x1, double y1, Rgba c, F cov) {
    const int ax = std::max(0, static_cast<int>(std::floor(x0)));
    const int bx = std::min(dst.w, static_cast<int>(std::ceil(x1)));
    const int ay = std::max(0, static_cast<int>(std::floor(y0)));
    const int by = std::min(dst.h, static_cast<int>(std::ceil(y1)));
    for (int y = ay; y < by; ++y)
        for (int x = ax; x < bx; ++x)
            if (const double v = cov(x + 0.5, y + 0.5); v > 0)
                Over(dst.At(x, y), c, v);
}
double Box(double x, double y, double x0, double y0, double x1, double y1, double r) {
    const double dx = std::max(x0 + r - x, x - x1 + r), dy = std::max(y0 + r - y, y - y1 + r);
    if (dx <= 0 || dy <= 0)
        return std::max(dx, dy) - r;
    return std::sqrt(dx * dx + dy * dy) - r;
}
double Seg(double x, double y, double ax, double ay, double bx, double by, double r) {
    const double vx = bx - ax, vy = by - ay;
    const double t = std::clamp(((x - ax) * vx + (y - ay) * vy) / (vx * vx + vy * vy), 0.0, 1.0);
    return std::hypot(x - ax - vx * t, y - ay - vy * t) - r;
}

// ---- wood ------------------------------------------------------------------------------------------
double Hash(int x, int y) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xffff) / 65535.0;
}
double Noise(double x, double y) {
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    double fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
    const double a = Hash(ix, iy), b = Hash(ix + 1, iy), c = Hash(ix, iy + 1), d = Hash(ix + 1, iy + 1);
    return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy;
}

struct Wood {
    std::array<Rgba, 3> plank;
    Rgba grain, seam, shine, rim, side, peg;
    Rgba text, soft, open, soon;               ///< writing
    Rgba bar, bar_on, bar_soon, bar_off, now;  ///< hours
    Rgba lip, hollow, wall, far; ///< cuts: the lit lip below, the dark inside, a letter's near and far walls
    double wall_k, far_k, floor; ///< floor: how dark a sunken field is
};
const Wood& WoodOf(int mode) {
    static const Wood light{{C(234, 213, 174), C(229, 206, 165), C(240, 221, 185)},
                            C(214, 186, 142), C(188, 154, 108), C(250, 238, 212), C(200, 170, 124), C(206, 178, 134),
                            C(246, 230, 198),
                            C(90, 56, 28), C(100, 63, 32), C(20, 82, 42), C(124, 24, 8),
                            C(160, 112, 66), C(74, 152, 78), C(214, 92, 44), C(206, 166, 118), C(74, 45, 22),
                            C(255, 250, 234, 130), C(150, 112, 68), C(60, 36, 14), C(176, 138, 92), 0.35, 0.3, 0.07};
    static const Wood dark{{C(99, 69, 48), C(92, 63, 43), C(106, 75, 53)},
                           C(70, 46, 30), C(52, 33, 21), C(133, 98, 70), C(58, 38, 25), C(72, 48, 32),
                           C(150, 110, 76),
                           C(255, 246, 226), C(244, 226, 198), C(183, 232, 150), C(255, 212, 178),
                           C(52, 33, 21), C(139, 204, 108), C(245, 142, 84), C(128, 98, 74), C(255, 246, 226),
                           C(150, 112, 80, 170), C(26, 15, 8), C(120, 92, 66), C(255, 255, 250), 0.60, 0.0, 0.34};
    static const Wood black = [] {
        Wood w = dark;
        for (Rgba& p : w.plank)
            p = Mix(p, C(0, 0, 0), 0.2);
        return w;
    }();
    return mode == 0 ? light : mode == 1 ? dark : black;
}

/// The workbench's three planks; their two seams go to the nearest gap between entries. The dark themes keep
/// the grain and take their own brown.
void Bench(Image& o, const Image& t, int from, const std::vector<int>& gaps, int mode, const Wood& w) {
    const std::array<double, 4> is{0, t.h / 3.0, t.h * 2 / 3.0, static_cast<double>(t.h)};
    std::array<double, 4> at{0, o.h / 3.0, o.h * 2 / 3.0, static_cast<double>(o.h)};
    for (size_t i = 1; i < 3; ++i) {
        const double want = at[i];
        const auto g = std::min_element(gaps.begin(), gaps.end(), [&](int a, int b) { return std::abs(a - want) < std::abs(b - want); });
        if (g != gaps.end() && std::abs(*g - want) < o.h / 7.0)
            at[i] = *g;
    }
    constexpr double Mean[3] = {235, 175.4, 112.5};
    const uint8_t own[3] = {w.plank[0].r, w.plank[0].g, w.plank[0].b};
    for (int y = 0; y < o.h; ++y) {
        const size_t i = y + 0.5 < at[1] ? 0 : y + 0.5 < at[2] ? 1 : 2;
        const int ty = static_cast<int>(is[i] + (y + 0.5 - at[i]) * (is[i + 1] - is[i]) / (at[i + 1] - at[i]));
        for (int x = 0; x < o.w; ++x) {
            const uint8_t* q = t.At((x + from) % t.w, std::clamp(ty, 0, t.h - 1));
            uint8_t* p = o.At(x, y);
            if (mode) {
                const double k = (q[0] + q[1] + q[2]) / (Mean[0] + Mean[1] + Mean[2]);
                for (int c = 0; c < 3; ++c)
                    p[c] = static_cast<uint8_t>(std::clamp(own[c] * (1 + (k - 1) * 1.8), 0.0, 255.0) + 0.5);
            } else {
                const double k = (q[0] + q[1] + q[2]) / (Mean[0] + Mean[1] + Mean[2]);
                for (int c = 0; c < 3; ++c)
                    p[c] = static_cast<uint8_t>(std::clamp(own[c] * (1 + (k - 1) * 0.55), 0.0, 255.0) + 0.5);
            }
            p[3] = 255;
        }
    }
}

/// One plank's rows y0..y1: soft long grain, a knot on some.
void Plank(Image& o, int y0, int y1, int no, const Wood& w) {
    const Rgba base = w.plank[static_cast<size_t>(no * 7 % 3)];
    const bool knot = no % 3 == 1;
    const double kx = 40 + Hash(no, 91) * (o.w - 80), ky = y0 + (y1 - y0) * (0.3 + 0.4 * Hash(no, 17));
    for (int y = y0; y < y1; ++y)
        for (int x = 0; x < o.w; ++x) {
            const double ux = x + no * 431.0;
            double v = y + 5 * Noise(ux / 70, y / 46.0 + no * 9);
            if (knot) { // the grain runs round it
                const double dx = (x - kx) / 46, dy = (y - ky) / 13;
                v += 11 * (dy > 0 ? 1 : -1) * std::exp(-(dx * dx + dy * dy));
            }
            const double line = Noise(ux / 150, v / 4.6 + no * 31);
            const double fine = Noise(ux / 60, v / 1.7 + no * 57);
            const double broad = Noise(ux / 190, v / 21 + no * 13);
            double k = std::clamp((line - 0.60) * 2.4, 0.0, 1.0) * 0.34 + (fine - 0.5) * 0.10 + (broad - 0.5) * 0.22;
            if (knot)
                k += std::clamp(1.3 - std::hypot((x - kx) / 11, (y - ky) / 5.5), 0.0, 0.55);
            const Rgba c = k >= 0 ? Mix(base, w.grain, k) : Mix(base, w.shine, -k);
            uint8_t* p = o.At(x, y);
            p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = 255;
        }
}

void Peg(Image& o, double x, double y, double r, const Wood& w, const Image* pin) {
    if (pin) { // the bulletin board's pin, in the wood's colours
        const int s = static_cast<int>(2 * r + 6);
        const Image i = draw::Resize(*pin, s, s);
        const int x0 = static_cast<int>(x) - s / 2, y0 = static_cast<int>(y) - s / 2;
        const double cx = x0 + s / 2.0, cy = y0 + s / 2.0;
        Paint(o, x0 - 2, y0, x0 + s + 6, y0 + s + 7, w.hollow, [&](double u, double v) {
            return 0.4 * std::clamp((s / 2.0 + 2.5 - std::hypot(u - cx - 1.5, v - cy - 3)) / 4, 0.0, 1.0);
        });
        for (int v = 0; v < s; ++v)
            for (int u = 0; u < s; ++u) {
                const uint8_t* q = i.At(u, v);
                Over(o.At(x0 + u, y0 + v), Mix(w.peg, w.seam, q[0] / 255.0 * 0.6), q[3] / 255.0);
            }
        return;
    }
    const auto disc = [](double u, double v, double cx, double cy, double q) { return 0.5 - std::hypot(u - cx, v - cy) + q; };
    Paint(o, x - r - 3, y - r - 3, x + r + 3, y + r + 4, w.seam,
          [&](double u, double v) { return 0.8 * std::min(1.0, disc(u, v, x, y + 1, r + 1)); });
    Paint(o, x - r, y - r, x + r, y + r, w.peg, [&](double u, double v) { return disc(u, v, x, y, r); });
    Paint(o, x - r, y - r, x + r, y + r, w.shine, [&](double u, double v) {
        return 0.55 * std::clamp(std::min(disc(u, v, x, y, r - 1.5), 1 - disc(u, v, x + 1.5, y + 2, r - 2)), 0.0, 1.0);
    });
}

Image Wooden(const std::vector<int>& seams, const Wood& w, const Image* bench, int from, int mode) {
    Image o{BoardW, BoardH};
    int y0 = 0, no = 0;
    if (bench)
        Bench(o, *bench, from, seams, mode, w);
    for (size_t i = 0; !bench && i <= seams.size(); ++i) {
        const int y1 = i < seams.size() ? seams[i] : BoardH;
        Plank(o, y0, y1, no++, w);
        if (i == 1) { // under the title; the rows are told apart by their fields
            Paint(o, 0, y0 - 3, BoardW, y0 + 3, w.seam, [&](double x, double y) {
                return 0.85 * std::clamp(1.4 - std::abs(y - y0 - 0.8 * (Noise(x / 24, no) - 0.5)), 0.0, 1.0);
            });
            Paint(o, 0, y0 + 1, BoardW, y0 + 4, w.shine,
                  [&](double, double y) { return 0.5 * (1.0 - std::abs(y - y0 - 2.5)); });
        }
        y0 = y1;
    }
    for (int y = 0; y < BoardH; ++y)
        for (int x = 0; x < BoardW; ++x) {
            if (x > 30 && x < BoardW - 30 && y > 30 && y < BoardH - 30)
                continue;
            uint8_t* p = o.At(x, y);
            const double d = Box(x + 0.5, y + 0.5, 0, 0, BoardW, BoardH, Corner);
            Over(p, w.shine, (1.4 - std::abs(d + 5.4)) * (y < BoardH / 2 ? 0.75 : 0.25)); // the rounded-off edge
            Over(p, w.rim, 4.2 + d);
            p[3] = static_cast<uint8_t>(255 * std::clamp(0.5 - d, 0.0, 1.0) + 0.5);
        }
    return o;
}

// ---- cutting into the wood ------------------------------------------------------------------------
/// A shape cut out of the wood, the light coming from the top left: in(x, y) is how much of a pixel is in it.
/// The floor is the same wood, darker; the near walls throw a shadow on it and the far lip catches the light.
template <class F>
void Cut(Image& o, double x0, double y0, double x1, double y1, double floor, double deep, const Wood& w, F in) {
    Paint(o, x0 - 2, y0 - 2, x1 + 3, y1 + 4, w.lip, [&](double x, double y) { // the lit lip, outside
        return std::min(1 - in(x, y), std::max(in(x - 0.8, y - 1.6), 0.5 * in(x - 1.2, y - 2.6)));
    });
    Paint(o, x0, y0, x1, y1, w.hollow, [&](double x, double y) {
        const double v = in(x, y);
        if (v <= 0)
            return 0.0;
        double shade = 0;
        for (int i = 1; i <= 4; ++i)
            shade += 0.25 * (1 - in(x - deep * 0.45 * i / 4, y - deep * i / 4));
        return v * std::min(1.0, floor + (0.92 - floor) * shade);
    });
}

// ---- writing ---------------------------------------------------------------------------------------
/// Text on a shared baseline: the pictures are tight to their ink, so a fixed pair of tall letters is
/// drawn before each text and cut off again.
class Pen {
public:
    Pen(const Env& env_, Image& out_, const Wood& w_) : env{env_}, out{out_}, w{w_} {}

    double Width(std::string_view t, double em) const {
        return env.width(t, em);
    }
    /// Height of a capital letter.
    int Cap(double em) {
        return Of(em).cap;
    }
    /// `base` is the row the letters stand on; middle: around x, else from x on.
    void Write(std::string_view t, double em, Rgba c, double x, int base, bool middle, double room) {
        if (t.empty())
            return;
        const Metric& m = Of(em);
        Image img = env.text(std::string{Guard} + std::string{t}, em, C(255, 255, 255));
        if (img.w <= m.guard)
            return;
        const int h = img.h;
        int x0 = img.w, x1 = -1;
        for (int y = 0; y < h; ++y)
            for (int u = m.guard; u < img.w; ++u)
                if (img.At(u, y)[3] > 8)
                    x0 = std::min(x0, u), x1 = std::max(x1, u);
        if (x1 < x0)
            return;
        img = draw::Crop(img, x0, 0, x1 + 1, h);
        if (img.w > room)
            img = draw::Resize(img, static_cast<int>(room), h);
        const int px = static_cast<int>(std::lround(middle ? x - img.w / 2.0 : x));
        const int py = base - (h - m.below);
        Engrave(img, c, px, py, em);
    }

    /// Letters or a sign cut into the wood and painted: the upper left walls are in the dark, the lower right
    /// ones and the lip below catch the light.
    void Engrave(const Image& mask, Rgba c, int px, int py, double em);

private:
    static constexpr const char* Guard = "\xC3\x85j"; // A-ring and j: as tall and as deep as letters get
    struct Metric {
        int guard, below, cap;
    };
    const Metric& Of(double em) {
        const int k = static_cast<int>(std::lround(em * 4));
        if (const auto it = metrics.find(k); it != metrics.end())
            return it->second;
        const Image h = env.text("H", em, C(255, 255, 255)), g = env.text(Guard, em, C(255, 255, 255)),
                    a = env.text("\xC3\x85", em, C(255, 255, 255));
        return metrics[k] = {g.w, g.h - a.h, h.h};
    }
    const Env& env;
    Image& out;
    const Wood& w;
    std::map<int, Metric> metrics;
};

void Pen::Engrave(const Image& mask, Rgba c, int px, int py, double em) {
    const auto at = [&](int x, int y) {
        return x < 0 || y < 0 || x >= mask.w || y >= mask.h ? 0.0 : mask.At(x, y)[3] / 255.0;
    };
    const auto in = [&](double x, double y) {
        const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
        const double fx = x - ix, fy = y - iy;
        return (at(ix, iy) * (1 - fx) + at(ix + 1, iy) * fx) * (1 - fy) +
               (at(ix, iy + 1) * (1 - fx) + at(ix + 1, iy + 1) * fx) * fy;
    };
    const double d = std::clamp(em / 22, 1.2, 2.2);
    for (int y = -1; y < mask.h + 4; ++y)
        for (int x = -1; x < mask.w + 3; ++x) {
            if (px + x < 0 || px + x >= out.w || py + y < 0 || py + y >= out.h)
                continue;
            uint8_t* p = out.At(px + x, py + y);
            const double m = in(x, y);
            if (const double lip = std::min(1 - m, in(x - d * 0.5, y - d)); lip > 0)
                Over(p, w.lip, lip);
            if (m <= 0)
                continue;
            const double dark = 1 - in(x - d * 0.6, y - d), lit = 1 - in(x + d * 0.6, y + d);
            Rgba q = Mix(c, w.wall, w.wall_k * dark);
            q = Mix(q, w.far, w.far_k * lit * (1 - dark));
            Over(p, q, m);
        }
}

void Leaf(Image& o, double x0, double y0, double s, Rgba body, Rgba vein) {
    const auto at = [=](double x, double y, double& a, double& b) {
        const double u = (x - x0) / s - 0.5, v = (y - y0) / s - 0.5;
        a = (u - v) * 0.7071, b = (u + v) * 0.7071;
    };
    Paint(o, x0, y0, x0 + s, y0 + s, body, [&](double x, double y) {
        double a, b;
        at(x, y, a, b);
        const double d = std::max(std::hypot(a - 0.06, b - 0.17) - 0.47, std::hypot(a - 0.06, b + 0.17) - 0.47);
        return 0.5 - std::max(d, 0.085 - std::hypot(a + 0.02, b + 0.27)) * s;
    });
    Paint(o, x0, y0, x0 + s, y0 + s, vein, [&](double x, double y) {
        double a, b;
        at(x, y, a, b);
        return 0.5 - std::min(Seg(a, b, -0.46, 0, 0.3, 0, 0.026), Seg(a, b, 0.02, 0, 0.15, 0.15, 0.02)) * s;
    });
}
void House(Image& o, double x0, double y0, double s, Rgba c) {
    Paint(o, x0, y0, x0 + s, y0 + s, c, [&](double x, double y) {
        const double u = (x - x0) / s, v = (y - y0) / s;
        const double roof = std::max((std::abs(u - 0.5) * 0.80 - (v - 0.10) * 0.94) * 0.8, v - 0.54);
        const double wall = std::max({0.20 - u, u - 0.80, 0.45 - v, v - 0.90});
        const double door = std::max({0.41 - u, u - 0.59, 0.62 - v});
        return 0.5 - std::max(std::min(roof, wall), -door) * s;
    });
}

/// A white sign of the game in a colour, fitted into s x s.
Image Sign(const Image& t, int s, Rgba c) {
    const Image i = draw::Fit(draw::CropAlpha(t), s, s);
    Image o{s, s};
    for (int y = 0; y < std::min(s, i.h); ++y)
        for (int x = 0; x < std::min(s, i.w); ++x) {
            uint8_t* p = o.At(x + std::max(0, s - i.w) / 2, y + std::max(0, s - i.h) / 2);
            p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = i.At(x, y)[3];
        }
    return o;
}

void Stick(Image& o, const Image& i, double cx, double cy, double alpha = 1) {
    const int px = static_cast<int>(std::lround(cx - i.w / 2.0)), py = static_cast<int>(std::lround(cy - i.h / 2.0));
    for (int y = 0; y < i.h; ++y)
        for (int x = 0; x < i.w; ++x)
            if (px + x >= 0 && px + x < o.w && py + y >= 0 && py + y < o.h) {
                const uint8_t* p = i.At(x, y);
                Over(o.At(px + x, py + y), C(p[0], p[1], p[2], p[3]), alpha);
            }
}

void Home(const Env& env, Pen& pen, double x, double y, int size, Rgba c) {
    Image sign{size, size};
    if (env.game && !env.game->home.Empty())
        sign = Sign(env.game->home, size, C(255, 255, 255));
    else
        House(sign, 0, 0, size, C(255, 255, 255));
    pen.Engrave(sign, c, static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)), 34);
}

/// A picture let into the wood: its outline is cut a little wider than it is.
void Inlay(Image& o, const Image& i, double cx, double cy, const Wood& w, double alpha = 1) {
    const int px = static_cast<int>(std::lround(cx - i.w / 2.0)), py = static_cast<int>(std::lround(cy - i.h / 2.0));
    constexpr int G = 3;
    std::vector<float> wide(static_cast<size_t>((i.w + 2 * G) * (i.h + 2 * G)));
    for (int y = 0; y < i.h; ++y)
        for (int x = 0; x < i.w; ++x)
            if (const float a = i.At(x, y)[3] / 255.f; a > 0)
                for (int v = -G; v <= G; ++v)
                    for (int u = -G; u <= G; ++u) {
                        float& q = wide[static_cast<size_t>((y + G + v) * (i.w + 2 * G) + x + G + u)];
                        q = std::max(q, a * std::clamp(2.9f - std::hypot(static_cast<float>(u), static_cast<float>(v)), 0.f, 1.f));
                    }
    const auto in = [&](double x, double y) {
        const int u = static_cast<int>(std::floor(x)) - px + G, v = static_cast<int>(std::floor(y)) - py + G;
        return u < 0 || v < 0 || u >= i.w + 2 * G || v >= i.h + 2 * G
                   ? 0.0
                   : static_cast<double>(wide[static_cast<size_t>(v * (i.w + 2 * G) + u)]);
    };
    Cut(o, px - G, py - G, px + i.w + G, py + i.h + G, 0.55, 4, w, in);
    Stick(o, i, cx, cy, alpha);
}

/// The sunken field of one entry.
void Field(Image& o, double x0, double y0, double x1, double y1, const Wood& w) {
    if (y0 > RowsTop + 8) // one groove between two rows, no box round each (its side ran 8 px beside the edge of the board)
        Cut(o, x0 + 10, y0 - 4.5, x1 - 10, y0 - 1.5, 0.3, 2, w, [&](double x, double y) { return std::clamp(0.5 - Box(x, y, x0 + 10, y0 - 4.5, x1 - 10, y0 - 1.5, 1.5), 0.0, 1.0); });
}

void Residents(const Env& env, const Side& s, Image& o, Pen& pen, const Wood& w) {
    const int n = static_cast<int>(s.rows.size()), cls = Class(n);
    if (!n)
        return;
    const auto fit = [&](double em, double room, double least) { // one size for the whole list
        for (; em > least; em -= 0.5)
            if (std::all_of(s.rows.begin(), s.rows.end(), [&](const Row& r) { return pen.Width(r.name, em) <= room; }))
                break;
        return em;
    };
    for (int i = 0; i < n; ++i) {
        const Row& r = s.rows[static_cast<size_t>(i)];
        const Cell c = CellOf(n, i);
        const double mid = c.y + c.h / 2.0;
        Field(o, c.x + 2, c.y + 3, c.x + c.w - 2, c.y + c.h - 3, w);
        if (cls == 0) { // face over name
            const double em = fit(46, c.w - 24, 34), pm = 36;
            const int gap = 14, cap = pen.Cap(em), pc = pen.Cap(pm), line = r.line.empty() ? 0 : pc + 16;
            const int face = std::min(168, c.h - cap - line - gap - 26);
            const double top = mid - (face + gap + cap + line) / 2.0, cx = c.x + c.w / 2.0;
            const int base = static_cast<int>(std::lround(top + face + gap + cap));
            Inlay(o, env.icon(r.icon, face), cx, top + face / 2.0, w);
            pen.Write(r.name, em, w.text, cx, base, true, c.w - 16);
            if (line) {
                const double tw = pen.Width(r.line, pm);
                Home(env, pen, std::round(cx - (tw + 42) / 2), base + line - pc / 2.0 - 16, 32, w.soft);
                pen.Write(r.line, pm, w.soft, cx - tw / 2 + 21, base + line, false, 220);
            }
        } else if (cls == 1) { // name over house
            const int face = std::min(c.h - 18, 100);
            const double x = c.x + 14 + face + 16, room = c.x + c.w - 14 - x;
            const double em = fit(44, room, 34), pm = 36;
            const int cap = pen.Cap(em), pc = pen.Cap(pm), gap = 18, all = r.line.empty() ? cap : cap + gap + pc;
            const int base = static_cast<int>(std::lround(mid - all / 2.0)) + cap;
            Inlay(o, env.icon(r.icon, face), c.x + 14 + face / 2.0, mid, w);
            pen.Write(r.name, em, w.text, x, base, false, room);
            if (!r.line.empty()) {
                Home(env, pen, x - 3, std::round(base + gap + pc / 2.0 - 16), 32, w.soft);
                pen.Write(r.line, pm, w.soft, x + 36, base + gap + pc, false, 140);
            }
        } else { // one line: face, name and, in the single column, the house at the right
            const bool one = cls == 2;
            const int face = std::min(c.h - 12, one ? 64 : 62);
            const double pm = 34, side = one ? 114 : 0; // the widest place name and the house
            const double x = c.x + (one ? 14 : 8) + face + (one ? 14 : 8), room = c.x + c.w - 8 - side - x;
            double em = one ? fit(42, room, 30) : 34;
            while (!one && em > 24 && pen.Width(r.name, em) > room) // two columns: each name as large as it can be
                em -= 0.5;
            Inlay(o, env.icon(r.icon, face), c.x + (one ? 14 : 8) + face / 2.0, mid, w);
            pen.Write(r.name, em, w.text, x, static_cast<int>(std::lround(mid + pen.Cap(em) / 2.0)), false, room);
            if (one && !r.line.empty()) {
                const double hx = c.x + c.w - side;
                Home(env, pen, hx, std::round(mid - 16), 30, w.soft);
                pen.Write(r.line, pm, w.soft, hx + 37, static_cast<int>(std::lround(mid + pen.Cap(pm) / 2.0)), false, 66);
            }
        }
    }
}

void Shops(const Env& env, const Side& s, Image& o, Pen& pen, const Wood& w) {
    const double pitch = RowsH / std::max<double>(1, static_cast<double>(s.rows.size()));
    constexpr int Pic = 74;
    const double x = 8 + 14 + Pic + 16, room = BoardW - 8 - 18 - x;
    double em = 42, pm = 35;
    for (const Row& r : s.rows) {
        while (em > 30 && pen.Width(r.name, em) > room)
            em -= 0.5;
        while (pm > 28 && pen.Width(r.line, pm) > room)
            pm -= 0.5;
    }
    for (size_t i = 0; i < s.rows.size(); ++i) {
        const Row& r = s.rows[i];
        const double at = RowsTop + pitch * static_cast<double>(i), mid = at + pitch / 2;
        Field(o, 10, std::round(at + 3), BoardW - 10, std::round(at + pitch - 3), w);
        constexpr int BarH = 10;
        const int cap = pen.Cap(em), pc = pen.Cap(pm);
        const int gap = std::clamp(static_cast<int>((pitch - 6 - cap - pc - BarH) / 4), 8, 15);
        const int base = static_cast<int>(std::lround(mid - (cap + pc + BarH + 2 * gap) / 2.0)) + cap;
        Image pic;
        if (r.icon == "leaf") {
            pic = Image{Pic, Pic};
            if (env.game && !env.game->leaf.Empty())
                Stick(pic, Sign(env.game->leaf, Pic - 8, C(63, 154, 90)), Pic / 2.0, Pic / 2.0);
            else
                Leaf(pic, 3, 3, Pic - 6, C(63, 154, 90), C(45, 118, 66));
        } else
            pic = env.icon(r.icon, Pic);
        Inlay(o, pic, 22 + Pic / 2.0, mid, w, r.tone ? 1 : 0.55);
        pen.Write(r.name, em, w.text, x, base, false, room);
        pen.Write(r.line, pm, r.tone == 1 ? w.open : r.tone == 2 ? w.soon : w.soft, x, base + gap + pc, false, room);
        const double by = base + gap + pc + gap, bx = x, bw = room;
        const auto bar = [&](double a, double b) {
            return [=](double u, double v) { return std::clamp(0.5 - Box(u, v, a, by, b, by + BarH, BarH / 2.0), 0.0, 1.0); };
        };
        Cut(o, bx, by, bx + bw, by + BarH, 0.42, 3, w, bar(bx, bx + bw)); // the day, a groove
        if (r.b > r.a) {
            const double a = bx + bw * r.a / 1440, b = bx + bw * r.b / 1440;
            Paint(o, a, by, b, by + BarH, r.tone == 1 ? w.bar_on : r.tone == 2 ? w.bar_soon : w.bar_off, bar(a, b));
        }
        if (s.now >= 0) {
            const double nx = std::round(bx + 2 + (bw - 4) * s.now / 1440);
            Paint(o, nx - 3, by - 5, nx + 3, by + BarH + 5, w.now,
                  [&](double u, double v) { return 0.5 - Box(u, v, nx - 2, by - 4, nx + 2, by + BarH + 4, 2); });
        }
    }
}

// ---- store -----------------------------------------------------------------------------------------
struct Store {
    std::mutex mutex;
    int last = 0;
    std::deque<std::pair<int, Side>> sides;
    std::map<std::pair<int, int>, uint64_t> drawn; ///< {content, angle}; the edge has content 0
    struct Flat {
        int content, mode;
        std::shared_ptr<const Image> img;
    };
    std::deque<Flat> flats;
};
Store& Kept() {
    static Store s;
    return s;
}
} // namespace

int Put(const Side& s) {
    Store& k = Kept();
    const std::scoped_lock lock{k.mutex};
    for (auto it = k.sides.rbegin(); it != k.sides.rend(); ++it)
        if (it->second.shops == s.shops) { // the newest of this side
            if (it->second == s)
                return it->first;
            break;
        }
    k.sides.emplace_back(++k.last, s);
    while (k.sides.size() > 48) {
        std::erase_if(k.drawn, [&](const auto& d) { return d.first.first == k.sides.front().first; });
        k.sides.pop_front();
    }
    return k.last;
}

bool Drawn(int a, int content, uint64_t now) {
    Store& k = Kept();
    const std::scoped_lock lock{k.mutex};
    const auto it = k.drawn.find({a == Edge ? 0 : content, a});
    return it != k.drawn.end() && now >= it->second + 34;
}

int Width(int k) {
    const double d = std::abs(Angles[static_cast<size_t>(k)]) * Deg;
    const double half =
        (BoardW / 2.0 * std::abs(std::cos(d)) + Thick * std::abs(std::sin(d))) * (1 + BoardW / 2.0 / Cam) + 14;
    return std::min(CanvasW, std::max(KnobW + 40, 2 * static_cast<int>(std::ceil(half))));
}

int Nearest(double a) {
    int best = 0;
    for (int k = 1; k < Steps; ++k)
        if (std::abs(Angles[static_cast<size_t>(k)] - a) < std::abs(Angles[static_cast<size_t>(best)] - a))
            best = k;
    return best;
}

double Turn::At(uint64_t now) const {
    const double t = static_cast<double>(now - t0), way = to - from;
    if (way == 0 || t >= RunMs + SwingMs)
        return to;
    const double past = std::copysign(Over * std::min(1.0, std::abs(way) / 90), way);
    if (t < RunMs)
        return from + (way + past) * (1 - std::pow(1 - t / RunMs, 1.9));
    return to + past * 0.5 * (1 + std::cos((t - RunMs) / SwingMs * std::numbers::pi));
}

void Turn::Go(bool shops, uint64_t now) {
    const double want = shops ? 180 : 0;
    if (want == to)
        return;
    from = At(now);
    to = want;
    t0 = now;
}

std::string Key(int k, int residents, int shops) {
    std::string s = "ui/board/a?k=" + std::to_string(k);
    if (k != Edge)
        s += "&c=" + std::to_string(k < Edge ? residents : shops);
    return s;
}

Cell CellOf(int n, int i) {
    if (Class(n) == 3) {
        const int rows = (n + 1) / 2, r = i / 2, y0 = RowsTop + RowsH * r / rows;
        return {i % 2 ? BoardW - 8 - CellW[3] : 8, y0, CellW[3], RowsTop + RowsH * (r + 1) / rows - y0};
    }
    const int pitch = std::min(RowsH / n, Class(n) == 0 ? 290 : 130), top = RowsTop + (RowsH - pitch * n) / 2;
    return {8, top + pitch * i, CellW[0], pitch};
}

Image Face(const Env& env, const Side& s) {
    const Wood& w = WoodOf(env.mode);
    const bool bench = env.game && !env.game->wood.Empty();
    std::vector<int> seams{RowsTop - 2};
    const int n = static_cast<int>(s.rows.size());
    const int rows = s.shops ? std::max(1, n) : n <= 3 ? 6 : Class(n) == 3 ? (n + 1) / 2 : n;
    if (bench) { // where one entry ends and the next begins
        for (int r = 0; r <= rows && n; ++r)
            seams.push_back(s.shops || Class(n) == 3 ? RowsTop + RowsH * r / rows
                                                     : CellOf(n, std::min(r, n - 1)).y + (r >= n ? CellOf(n, 0).h : 0));
    } else {
        for (int r = 1; r < rows; ++r) // a plank for each row
            seams.push_back(!s.shops && n > 3 && n <= 10 ? CellOf(n, r).y : RowsTop + RowsH * r / rows);
    }
    const bool pin = env.game && !env.game->pin.Empty();
    Image o = Wooden(seams, w, bench ? &env.game->wood : nullptr, s.shops ? 700 : 60, env.mode);
    Pen pen{env, o, w};
    double em = 48;
    while (em > 30 && pen.Width(s.title, em) > BoardW - 88)
        em -= 1;
    pen.Write(s.title, em, w.text, BoardW / 2.0, 37 + (pen.Cap(em) + 1) / 2, true, BoardW - 88);
    Peg(o, 25, 37, 8, w, pin ? &env.game->pin : nullptr);
    Peg(o, BoardW - 25, 37, 8, w, pin ? &env.game->pin : nullptr);
    if (s.shops)
        Shops(env, s, o, pen, w);
    else
        Residents(env, s, o, pen, w);
    return o;
}

namespace {
/// The knob the board is turned by: a barrel with grip grooves and, in front, what is on the other side.
void Knob(Image& o, double ax, double th, int mode, const Wood& w, Rgba shade, const Game& g) {
    const double ky = KnobY + KnobH / 2.0, R = KnobW / 2.0;
    const int neck = BoardY + BoardH - 10;
    Paint(o, ax - 18, neck, ax + 18, KnobY + 6, w.side, [&](double x, double) { return 17.5 - std::abs(x - ax); });
    Paint(o, ax - 18, neck, ax + 18, KnobY + 6, w.seam,
          [&](double x, double) { return std::clamp(0.9 * (std::abs((x - ax - 3) / 17) - 0.3), 0.0, 1.0) * std::clamp(17.5 - std::abs(x - ax), 0.0, 1.0); });
    const auto barrel = [&](double x, double y) { // wider in the middle
        const double u = (y - ky) / (KnobH / 2.0), half = R - 7 * u * u;
        return Box(x, y, ax - half, KnobY, ax + half, KnobY + KnobH, 15);
    };
    Paint(o, 0, KnobY - 4, o.w, CanvasH, shade,
          [&](double x, double y) { return 1 - std::clamp(barrel(x, y - 4) / 8 + 0.4, 0.0, 1.0); });
    // the board's own wood: a quiet part of it, not a button on top
    const Rgba base = w.plank[1], deep = w.rim, high = w.plank[2];
    Paint(o, ax - R - 1, KnobY, ax + R + 1, KnobY + KnobH, deep, [&](double x, double y) { return 0.5 - barrel(x, y); });
    for (int y = KnobY; y < KnobY + KnobH; ++y)
        for (int x = 0; x < o.w; ++x) {
            const double in = barrel(x + 0.5, y + 0.5) + 3, u = (x + 0.5 - ax) / (R - 3);
            if (in > 0.5 || std::abs(u) >= 1)
                continue;
            const double v = (y + 0.5 - ky) / (KnobH / 2.0), phi = std::asin(u); // the angle round the knob, from you
            const double light = std::cos(phi + 0.35) * (0.96 - 0.16 * v);
            Rgba c = light > 0.72 ? Mix(base, high, (light - 0.72) * 1.9)
                                  : Mix(deep, base, std::clamp(0.18 + light * 1.14, 0.0, 1.0));
            // faint grooves every 18 degrees, none in the two smooth fields that carry the pictures
            const double on = std::remainder((phi + th) / Deg, 180.0); // 0 = middle of a field
            if (std::abs(on) > 29) {
                const double g = std::remainder(on - 9, 18.0) * Deg * R * std::cos(phi);
                const double ends = std::clamp((0.80 - std::abs(v)) * KnobH / 4, 0.0, 1.0);
                c = Mix(c, deep, 0.5 * ends * std::clamp(1.6 - std::abs(g), 0.0, 1.0));
                c = Mix(c, w.shine, 0.3 * ends * std::clamp(1.2 - std::abs(g - 2.1), 0.0, 1.0));
            }
            Over(o.At(x, y), c, 0.5 - in);
        }
    constexpr int P = 36; // leaf (to the shops) in front at 0 degrees, house (to the residents) at 180
    for (int f = 0; f < 2; ++f) {
        const double at = (f ? 180.0 : 0.0) * Deg - th;
        if (std::cos(at) < 0.12)
            continue;
        const double front = std::remainder(at, 2 * std::numbers::pi);
        Image pic{P, P};
        const Rgba ink = mode ? Mix(w.plank[1], w.soft, 0.55) : Mix(w.plank[1], w.soft, 0.62); // burnt in, softer than the names
        if (const Image& own = f ? g.home : g.leaf; !own.Empty())
            Stick(pic, Sign(own, 32, ink), P / 2.0, P / 2.0);
        else if (f)
            House(pic, 1, 0, 34, ink);
        else
            Leaf(pic, 1, 1, 34, ink, w.plank[1]);
        for (int y = 0; y < P; ++y)
            for (int x = 0; x < o.w; ++x) {
                const double u = (x + 0.5 - ax) / R;
                if (std::abs(u) >= 1)
                    continue;
                const double px = (std::asin(u) - front) * R + P / 2.0 - 0.5;
                const int i = static_cast<int>(std::floor(px));
                if (i < 0 || i + 1 >= P)
                    continue;
                const uint8_t *p = pic.At(i, y), *q = pic.At(i + 1, y);
                const double fr = px - i, a = p[3] * (1 - fr) + q[3] * fr;
                if (p[3] < q[3])
                    p = q;
                const int py = KnobY + (KnobH - P) / 2 + y;
                Over(o.At(x, py), C(p[0], p[1], p[2]), a / 255 * std::clamp(-3 - barrel(x + 0.5, py + 0.5), 0.0, 1.0));
            }
    }
}

/// The pin at the top, wound with rope.
void Pin(Image& o, double ax, double th, int mode, const Wood& w, const Image& own) {
    const double r = 14;
    const auto in = [&](double x) { return std::clamp(r + 0.5 - std::abs(x - ax), 0.0, 1.0); };
    Paint(o, ax - r - 1, 0, ax + r + 1, BoardY + 6, w.side, [&](double x, double) { return in(x); });
    Paint(o, ax - r - 1, 0, ax + r + 1, BoardY + 6, w.seam,
          [&](double x, double) { return in(x) * std::clamp(0.9 * (std::abs((x - ax - 3) / r) - 0.45), 0.0, 1.0); });
    const Rgba rope = mode ? C(196, 168, 122) : C(247, 226, 178), twist = mode ? C(120, 92, 58) : C(190, 148, 92);
    for (int i = 0; i < 3; ++i) {
        const int y0 = 6 + i * 8;
        const auto d = [&](double x, double y) { return Seg(x, y, ax - 18, y0 + 1.2, ax + 18, y0 - 1.2, 4.6); };
        if (!own.Empty()) { // one repeat of the fence's rope is half a turn of the pin
            constexpr double Turn = 18, Along = Turn * std::numbers::pi;
            const double k = own.w / Along;
            for (int y = std::max(0, y0 - 8); y < y0 + 8; ++y)
                for (int x = static_cast<int>(ax) - 26; x < ax + 26; ++x) {
                    const double in = std::clamp(0.5 - d(x + 0.5, y + 0.5), 0.0, 1.0);
                    if (in <= 0)
                        continue;
                    const double across = (y + 0.5 - y0 + (x + 0.5 - ax) / 15) / 9.2 + 0.5;
                    const double c = std::clamp((x + 0.5 - ax) / 23, -1.0, 1.0);
                    const int v = std::clamp(static_cast<int>(across * own.h), 0, own.h - 1);
                    double sum[3] = {};
                    const int n = std::max(1, static_cast<int>(k)), at = static_cast<int>(std::floor((x - ax - th * Turn + 4 * Along + i * 9) * k));
                    for (int q = 0; q < n; ++q) {
                        const uint8_t* p = own.At(((at + q) % own.w + own.w) % own.w, v);
                        for (int e = 0; e < 3; ++e)
                            sum[e] += p[e];
                    }
                    const double light = (mode ? 0.95 : 1.28) * (1 - 0.45 * c * c * std::abs(c)) / n;
                    const auto b = [&](int e) { return static_cast<uint8_t>(std::min(255.0, sum[e] * light)); };
                    Over(o.At(x, y), C(b(0), b(1), b(2)), in);
                }
            continue;
        }
        Paint(o, ax - 26, y0 - 8, ax + 26, y0 + 8, twist, [&](double x, double y) { return 0.5 - d(x, y); });
        Paint(o, ax - 26, y0 - 8, ax + 26, y0 + 8, rope, [&](double x, double y) {
            return std::min(-0.8 - d(x, y), 2.8 - std::abs(std::remainder(x + y * 0.8 + 80 - th * 18, 8.0)));
        });
    }
}

/// The board's thickness: for every column of the picture, all the depths of the board it looks through.
void EdgeBand(Image& o, double ax, double cy, double sn, double cs, const Wood& w) {
    const double S = BoardW / 2.0, H = BoardH / 2.0;
    const double dir = sn >= 0 ? -1 : 1; // the edge you see is the one that comes towards you
    const double light = 0.72 + 0.42 * std::abs(sn) * (dir < 0 ? 1.0 : 0.82);
    constexpr int Slices = 24, Sub = 4;
    std::vector<float> cov(static_cast<size_t>(o.h));
    for (int x = 0; x < o.w; ++x) {
        if (std::abs(cs) > 0.1) { // the side in front covers it, but for its round corners
            const double X = x + 0.5 - ax, s = (Cam * Thick / 2 * sn - X * (Cam - Thick / 2 * cs + Thick / 2)) / (X * sn - Cam * cs);
            if (std::abs(s) < S - Corner - 4 / std::abs(cs))
                continue;
        }
        std::fill(cov.begin(), cov.end(), 0.f);
        double depth = 0;
        int hits = 0, first = o.h, last = -1;
        for (int q = 0; q < Sub; ++q) {
            const double X = x + (q + 0.5) / Sub - ax, den = X * sn - Cam * cs;
            if (std::abs(den) < 1e-6)
                continue;
            double top = 1e9, bottom = -1e9;
            const auto at = [&](double s, double t) {
                if (std::abs(s) > S || std::abs(t) > Thick / 2)
                    return;
                const double in = std::max(0.0, std::abs(s) - (S - Corner));
                const double half = H - Corner + std::sqrt(std::max(0.0, Corner * Corner - in * in));
                const double f = Cam / (Cam - (t * cs - s * sn) + Thick / 2);
                top = std::min(top, cy - half * f), bottom = std::max(bottom, cy + half * f);
                depth += t, ++hits;
            };
            for (int j = 0; j <= Slices; ++j) { // by depth, and by place along the board for the edge-on views
                const double t = Thick * (static_cast<double>(j) / Slices - 0.5);
                at((Cam * t * sn - X * (Cam - t * cs + Thick / 2)) / den, t);
                const double s = dir * S * (1 - 2.0 * j / Slices);
                at(s, (X * (Cam + s * sn + Thick / 2) - Cam * s * cs) / (Cam * sn + X * cs));
            }
            if (top > bottom)
                continue;
            const int y0 = std::max(0, static_cast<int>(top)), y1 = std::min(o.h - 1, static_cast<int>(bottom));
            first = std::min(first, y0), last = std::max(last, y1);
            for (int y = y0; y <= y1; ++y)
                cov[static_cast<size_t>(y)] +=
                    static_cast<float>(std::clamp(std::min(y + 1 - top, bottom - y), 0.0, 1.0) / Sub);
        }
        // how deep in the board this column is, -0.5 back .. 0.5 front, only true near edge on
        const double t = hits ? depth / hits / Thick : 0, rim = std::clamp((std::abs(t) - 0.38) * 9, 0.0, 1.0);
        for (int y = first; y <= last; ++y) {
            const double g = Noise(t * 9 + 40, y / 90.0) - 0.5;
            const bool end = y < BoardY + 12 || y > BoardY + BoardH - 12;
            const Rgba p = Mix(w.side, w.seam, std::clamp(0.12 + g * 0.7 + rim * 0.45 + (end ? 0.25 : 0), 0.0, 1.0));
            Over(o.At(x, y), Lit(p, light), cov[static_cast<size_t>(y)]);
        }
    }
}

/// The side you see, column by column.
void Front(Image& o, const Image& face, double ax, double cy, double sn, double cs) {
    const double S = BoardW / 2.0, H = BoardH / 2.0;
    const double light = sn == 0 ? 1.0 : std::clamp(0.50 + 0.50 * (cs - 0.30 * sn), 0.35, 1.06);
    const auto source = [&](double X) { // the board's column under a column of the picture
        return (Cam * Thick / 2 * sn - X * (Cam - Thick / 2 * cs + Thick / 2)) / (X * sn - Cam * cs) + S;
    };
    std::vector<uint8_t> flip(face.rgba.size()); // column after column
    for (int y0 = 0; y0 < face.h; y0 += 16)
        for (int x = 0; x < face.w; ++x)
            for (int y = y0; y < std::min(face.h, y0 + 16); ++y)
                std::copy_n(face.At(x, y), 4, &flip[(static_cast<size_t>(x) * face.h + y) * 4]);
    std::vector<float> col(static_cast<size_t>(face.h) * 4);
    const float gain = static_cast<float>(std::min(light, 1.0)), lift = static_cast<float>(std::max(light - 1, 0.0) * 255);
    for (int x = 0; x < o.w; ++x) {
        const double s0 = source(x - ax), s1 = source(x + 1 - ax);
        if (s1 <= 0 || s0 >= face.w || s1 <= s0)
            continue;
        std::fill(col.begin(), col.end(), 0.f);
        const int last = static_cast<int>(std::min<double>(face.w, std::ceil(s1)));
        for (int i = std::max(0, static_cast<int>(std::floor(s0))); i < last; ++i) {
            const double part = (std::min(s1, i + 1.0) - std::max(s0, static_cast<double>(i))) / (s1 - s0);
            if (part <= 1e-5)
                continue;
            const uint8_t* p = &flip[static_cast<size_t>(i) * face.h * 4];
            for (int y = 0; y < face.h; ++y, p += 4) {
                float* c = &col[static_cast<size_t>(y) * 4];
                const float a = static_cast<float>(part) * p[3];
                c[0] += p[0] * a, c[1] += p[1] * a, c[2] += p[2] * a, c[3] += a;
            }
        }
        const double f = Cam / (Cam - (Thick / 2 * cs - ((s0 + s1) / 2 - S) * sn) + Thick / 2);
        const int y0 = std::max(0, static_cast<int>(std::floor(cy - H * f)));
        const int y1 = std::min(o.h, static_cast<int>(std::ceil(cy + H * f)));
        const float step = static_cast<float>(1 / f), from = static_cast<float>((0.5 - cy) / f + H - 0.5);
        for (int y = y0; y < y1; ++y) {
            const float v = std::max(-1.f, static_cast<float>(y) * step + from), fl = v < 0 ? -1.f : static_cast<float>(static_cast<int>(v));
            const int i = static_cast<int>(fl);
            const float fr = v - fl;
            static constexpr float None[4] = {};
            const float* a = i >= 0 && i < face.h ? &col[static_cast<size_t>(i) * 4] : None;
            const float* b = i + 1 < face.h ? &col[static_cast<size_t>(i + 1) * 4] : None;
            float m[4];
            for (int c = 0; c < 4; ++c)
                m[c] = a[c] + (b[c] - a[c]) * fr;
            if (m[3] < 0.5f)
                continue;
            const float q = gain / m[3];
            float rgb[3];
            for (int c = 0; c < 3; ++c)
                rgb[c] = std::min(255.f, m[c] * q + lift * (1 - m[c] / m[3] / 255) + 0.5f);
            const Rgba c = C(static_cast<int>(rgb[0]), static_cast<int>(rgb[1]), static_cast<int>(rgb[2]));
            uint8_t* p = o.At(x, y);
            if (m[3] > 254.5f)
                p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = 255;
            else
                Over(p, c, m[3] / 255);
        }
    }
}
} // namespace

Image Draw(const Image& face, int k, int mode, const Game& g) {
    const Wood& w = WoodOf(mode);
    const double ang = Angles[static_cast<size_t>(k)], th = ang * Deg;
    const double d = k > Edge ? ang - 180 : ang; // how far the side you see is turned away from you
    const double sn = d == 0 ? 0 : std::sin(d * Deg), cs = k == Edge ? 0 : std::cos(d * Deg);
    Image o{Width(k), CanvasH};
    const double ax = o.w / 2.0, cy = BoardY + BoardH / 2.0;
    double lo = 1e9, hi = -1e9; // left and right end of the board in the picture
    for (const double s : {-BoardW / 2.0, BoardW / 2.0})
        for (const double t : {-Thick / 2, Thick / 2}) {
            const double X = (s * cs + t * sn) * Cam / (Cam - (t * cs - s * sn) + Thick / 2);
            lo = std::min(lo, X), hi = std::max(hi, X);
        }
    const Rgba shade = mode ? C(0, 0, 0, 120) : C(22, 84, 84, 56);
    const double r = std::min(Corner, (hi - lo) / 2 - 3);
    Paint(o, 0, BoardY - 14, o.w, BoardY + BoardH + 26, shade, [&](double x, double y) { // on the sea behind it
        if (x > ax + lo + 4 && x < ax + hi - 4 && y > BoardY + 40 && y < BoardY + BoardH - 40)
            return 0.0; // the board covers it
        const double b = Box(x, y, ax + lo + 2, BoardY + 9, ax + hi - 2, BoardY + BoardH + 8, r);
        const double q = 1 - std::clamp(b / 13 + 0.3, 0.0, 1.0);
        return q * q * (3 - 2 * q);
    });
    Pin(o, ax, th, mode, w, g.rope);
    Knob(o, ax, th, mode, w, shade, g);
    if (sn != 0)
        EdgeBand(o, ax, cy, sn, cs, w);
    if (k != Edge && !face.Empty())
        Front(o, face, ax, cy, sn, cs);
    return o;
}

Image Ring(int w, int h) {
    Image o{w, h};
    const auto sd = [=](double x, double y) { return Box(x, y, 4, 4, w - 4, h - 4, 22); };
    Paint(o, 0, 0, w, h, C(104, 62, 18), [&](double x, double y) { return 4.2 - std::abs(sd(x, y)); });
    Paint(o, 0, 0, w, h, C(255, 206, 60), [&](double x, double y) { return 2.8 - std::abs(sd(x, y)); });
    return o;
}

#ifndef ACNH_BOARD_HOST
namespace {
std::string_view Script(Lang l) {
    return l == Lang::CNzh ? "ui_cn" : l == Lang::TWzh ? "ui_tw" : l == Lang::KRko ? "ui_kr" : "ui";
}
/// Read once: the romfs does not change while the game runs.
const Game& Own(Art& art) {
    static std::mutex m;
    static Game g;
    static bool read = false;
    const std::scoped_lock lock{m};
    if (!std::exchange(read, true)) {
        if (const Image t = art.Tex("WorkBenchBG", "WorkBenchBG^_J"); !t.Empty())
            g.wood = draw::Resize(t, t.w * BoardH / t.h, BoardH);
        g.home = art.Tex("LBtnListConstructionPortfolioInfoBtn", "IconCatHome^s");
        g.leaf = art.Tex("LMenuDeviceBtn", "DeviceIconShopLeaf^s");
        g.pin = art.Tex("LBoardMsgInfoBtn", "BoardPinBase^t");
        if (const auto fence = art.Rom().Model("FencePegRope"))
            for (const auto& [name, bytes] : fence->members)
                if (Image t; BfresBntxDecode(bytes, "mFencePegRope_Alb", t) && t.w >= 64) {
                    g.rope = draw::Crop(t, 0, t.h * 3 / 256, t.w, t.h * 48 / 256); // the top strip is the rope
                    break;
                }
    }
    return g;
}

/// The flat side; drawn once, then turned for every angle.
std::shared_ptr<const Image> Flat(Art& art, int content, int mode) {
    Store& k = Kept();
    Side side;
    {
        const std::scoped_lock lock{k.mutex};
        for (const auto& f : k.flats)
            if (f.content == content && f.mode == mode)
                return f.img;
        const auto it = std::find_if(k.sides.begin(), k.sides.end(), [&](const auto& s) { return s.first == content; });
        if (it == k.sides.end())
            return {};
        side = it->second;
    }
    const std::string_view face = Script(art.Language());
    Env env;
    env.mode = mode;
    env.game = &Own(art);
    env.text = [&](std::string_view t, double em, Rgba c) {
        Image i;
        if (!art.Font().Text(face, t, em, c, i) && face != "ui")
            art.Font().Text("ui", t, em, c, i);
        return i;
    };
    env.width = [&](std::string_view t, double em) { return static_cast<double>(art.Font().TextWidth(face, t, em)); };
    env.icon = [&](const std::string& key, int s) {
        Image i;
        if (!key.empty() && art.Load(key + "s=" + std::to_string(s), i) && (i.w != s || i.h != s))
            i = draw::Fit(i, s, s);
        return i;
    };
    auto img = std::make_shared<const Image>(Face(env, side));
    const std::scoped_lock lock{k.mutex};
    k.flats.push_back({content, mode, img});
    while (k.flats.size() > 3)
        k.flats.pop_front();
    return img;
}
} // namespace
#endif
} // namespace acnh::board

#ifndef ACNH_BOARD_HOST
namespace acnh {
bool BuildBoard(Art& art, const ArtKey& key, const std::string& piece, Image& out) {
    if (piece == "ring") {
        out = board::Ring(std::clamp(key.Int("w", 100), 40, 400), std::clamp(key.Int("h", 100), 40, 400));
        return true;
    }
    const int k = key.Int("k", -1), content = key.Int("c", 0), mode = theme::Mode();
    if (piece != "a" || k < 0 || k >= board::Steps)
        return false;
    static const Image none;
    const auto flat = k == board::Edge ? nullptr : board::Flat(art, content, mode);
    if (!flat && k != board::Edge)
        return false;
    out = board::Draw(flat ? *flat : none, k, mode, board::Own(art));
    auto& kept = board::Kept();
    const std::scoped_lock lock{kept.mutex};
    kept.drawn[{k == board::Edge ? 0 : content, k}] = live::NowMs();
    return true;
}
} // namespace acnh
#endif
