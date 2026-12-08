// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ui/sec/<piece>: the checklist's panels, each with the colour and the faint pattern of what it holds.
//   box?k&w&h       the panel of section k (drop, talk, rocks, trees, dig, extra, turn, todo)
//   plate?k&w&cw&h  its title plate: the game's name plate (MsgWinNameBase^s), no shadow, w x h (36), left
//                   in a canvas cw wide
//   ring?d          the round plate behind a picture, exactly d wide

#include "acnh_draw.h"
#include "acnh_game_icons.h"
#include "acnh_shape.h"
#include "acnh_ui_art.h"
#include "acnh_ui_prims.h"

#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace acnh {

using namespace shape;

namespace {

constexpr Rgba Hex(uint32_t v) {
    return {static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v), 255};
}
constexpr Rgba Cream = Hex(0xfdfbeb), Pill = Hex(0xe5edd4), Rim = Hex(0xe2cca0);

/// tint, pattern and plate of the light look; `hue` colours the two night looks.
struct Section {
    const char* name;
    uint32_t tint, pattern, plate, hue;
};
constexpr Section Sections[] = {
    {"drop", 0xeaf5f8, 0xd8ecf2, 0xcbe5ee, 0x58b4d8},  {"talk", 0xfdf0ea, 0xf9e1d7, 0xf8d6c8, 0xe08a68},
    {"rocks", 0xf3f1ed, 0xe6e3dd, 0xdedad2, 0xb0a894}, {"trees", 0xf1f7e0, 0xe1edc6, 0xd2e5ae, 0x8cc048},
    {"dig", 0xf8ecd9, 0xeedcc0, 0xe8cfa8, 0xd89c48},   {"extra", 0xe6f5f0, 0xcfeae2, 0xbfe3d8, 0x4cc0a0},
    {"turn", 0xf5f1f8, 0xe8e0ef, 0xddd1e9, 0xa888d8},  {"todo", 0xfffbe8, 0xefe6c6, 0xfbe6a4, 0xd8b848},
};

Rgba Mix(Rgba a, Rgba b, double t) {
    const auto f = [t](int p, int q) { return static_cast<uint8_t>(std::lround(p * (1 - t) + q * t)); };
    return {f(a.r, b.r), f(a.g, b.g), f(a.b, b.b), 255};
}

/// Like Shape, for a colour that already is the theme's own.
template <class F>
void Put(Image& o, Rgba c, F cover) {
    for (int y = 0; y < o.h; ++y)
        for (int x = 0; x < o.w; ++x) {
            const double v = std::clamp(cover(x, y), 0.0, 1.0);
            if (v <= 0)
                continue;
            uint8_t* p = o.At(x, y);
            const double b = p[3] / 255.0 * (1 - v), a = v + b;
            p[0] = static_cast<uint8_t>(std::lround((c.r * v + p[0] * b) / a));
            p[1] = static_cast<uint8_t>(std::lround((c.g * v + p[1] * b) / a));
            p[2] = static_cast<uint8_t>(std::lround((c.b * v + p[2] * b) / a));
            p[3] = static_cast<uint8_t>(std::lround(a * 255));
        }
}
/// Coverage of a round-cornered box `in` px inside w x h, made of the game's round button.
std::function<double(int, int)> Rounded(Art& art, double in, double w, double h, double r) {
    const Image t = art.Tex("LPocketBtn", "Maru128_00^s");
    if (t.Empty())
        return [=](int x, int y) { return std::clamp(0.5 - Box(x + 0.5, y + 0.5, in, in, w - in, h - in, r - in), 0.0, 1.0); };
    const Image disc = draw::CropAlpha(t);
    const int d = static_cast<int>(in);
    auto m = std::make_shared<Image>(draw::Nine(disc, std::min(disc.w, disc.h) / 2 - 1, w - 2 * d, h - 2 * d, r - d));
    return [m, d](int x, int y) {
        return x >= d && y >= d && x - d < m->w && y - d < m->h ? m->At(x - d, y - d)[3] / 255.0 : 0.0;
    };
}

// ---- the patterns: one small shape, stamped in staggered rows ------------------------------------
using Shade = std::function<double(double, double)>; ///< coverage at (x, y) from the shape's middle
struct Stamp {
    int half = 0;
    std::vector<float> a;
};
Stamp MakeStamp(int half, double angle, const Shade& shade) {
    Stamp s{half, std::vector<float>(static_cast<size_t>(4 * half * half))};
    const double c = std::cos(angle * 0.01745329), n = std::sin(angle * 0.01745329);
    for (int y = 0; y < 2 * half; ++y)
        for (int x = 0; x < 2 * half; ++x) {
            double v = 0;
            for (int q = 0; q < 16; ++q) {
                const double u = x - half + (q % 4 + 0.5) / 4, w = y - half + (q / 4 + 0.5) / 4;
                v += shade(u * c - w * n, u * n + w * c);
            }
            s.a[static_cast<size_t>(y * 2 * half + x)] = static_cast<float>(v / 16);
        }
    return s;
}
bool In(double x, double y, double cx, double cy, double rx, double ry) {
    return (x - cx) * (x - cx) / (rx * rx) + (y - cy) * (y - cy) / (ry * ry) < 1;
}
bool Poly(double x, double y, const std::vector<std::pair<double, double>>& p) {
    bool in = false;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
        if ((p[i].second > y) != (p[j].second > y) &&
            x < (p[j].first - p[i].first) * (y - p[i].second) / (p[j].second - p[i].second) + p[i].first)
            in = !in;
    return in;
}
double Cloud(double x, double y) {
    x += 31, y += 18;
    return In(x, y, 12, 24, 12, 10) || In(x, y, 27, 18, 15, 16) || In(x, y, 47, 22, 13, 12) ||
           (x > 12 && x < 48 && y > 24 && y < 34);
}
double Bubble(double x, double y) {
    x += 22.5, y += 20;
    if (In(x, y, 13, 15, 2.8, 2.8) || In(x, y, 22, 15, 2.8, 2.8) || In(x, y, 31, 15, 2.8, 2.8))
        return 0;
    return Box(x, y, 0, 0, 44, 30, 15) < 0 || Poly(x, y, {{10, 26}, {22, 28}, {9, 39}});
}
double Crack(double x, double y) {
    std::vector<std::pair<double, double>> p;
    for (int k = 0; k < 10; ++k) {
        const double r = k % 2 ? 6 : 18, t = 3.14159265 * (k / 5.0 - 0.5);
        p.emplace_back(r * std::cos(t), r * std::sin(t));
    }
    return Poly(x, y, p);
}
double Turnip(double x, double y) {
    x += 23.5, y += 33;
    const double u = x - 19, v = y - 37, r = std::hypot(u, v), t = std::atan2(v, u) * 57.29578;
    if (r > 9 && r < 11 && (t > 150 || t < -125))
        return 0;
    return In(x, y, 23, 36.5, 21, 16.5) || Poly(x, y, {{13, 49}, {33, 49}, {23, 64}}) ||
           Poly(x, y, {{21, 18}, {8, 13}, {3, 2}, {14, 5}}) || Poly(x, y, {{23, 18}, {17, 8}, {23, -2}, {29, 8}}) ||
           Poly(x, y, {{25, 18}, {32, 5}, {43, 2}, {38, 13}});
}

std::vector<float> Pattern(Art& art, const std::string& k, int w, int h) {
    std::vector<float> m(static_cast<size_t>(w * h));
    if (k == "extra") { // small waves
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                double best = 9;
                for (int j = std::max(0, (y - 12) / 30 - 1); j <= (y + 30) / 30; ++j) {
                    const double base = 12 + 30 * j, off = -60 + (j % 2) * 36;
                    const double t = std::fmod(x + 0.5 - off, 72.0);
                    for (double q = std::max(0.0, t - 4); q <= std::min(44.0, t + 4); q += 0.5)
                        best = std::min(best, std::hypot(t - q, y + 0.5 - base +
                                                                    6 * std::abs(std::sin(3.14159265 * q / 22))));
                }
                m[static_cast<size_t>(y * w + x)] = static_cast<float>(std::clamp(2.0 - best, 0.0, 1.0));
            }
        return m;
    }
    std::vector<Stamp> s;
    int dx = 92, dy = 58;
    const auto icon = [&](const char* name, double size) { // a game icon's outline
        Image i;
        if (!art.Load(std::string{"icon/menu/"} + name + "?s=128", i) || i.Empty())
            return;
        int x0 = i.w, y0 = i.h, x1 = 0, y1 = 0;
        for (int y = 0; y < i.h; ++y)
            for (int x = 0; x < i.w; ++x)
                if (i.At(x, y)[3] > 40)
                    x0 = std::min(x0, x), x1 = std::max(x1, x + 1), y0 = std::min(y0, y), y1 = std::max(y1, y + 1);
        if (x1 <= x0)
            return;
        const double f = std::max(x1 - x0, y1 - y0) / size, cx = (x0 + x1) / 2.0, cy = (y0 + y1) / 2.0;
        for (const double angle : {18.0, -14.0})
            s.push_back(MakeStamp(static_cast<int>(size * 0.75) + 2, angle, [&](double u, double v) {
                const int x = static_cast<int>(std::floor(cx + u * f)), y = static_cast<int>(std::floor(cy + v * f));
                return x < 0 || y < 0 || x >= i.w || y >= i.h ? 0.0 : i.At(x, y)[3] / 255.0;
            }));
    };
    if (k == "drop") {
        dx = 118, dy = 62;
        s = {MakeStamp(33, 0, Cloud), MakeStamp(24, 0, [](double x, double y) { return Cloud(x * 1.4, y * 1.4); })};
    } else if (k == "talk") {
        dx = 112, dy = 66;
        s = {MakeStamp(24, 0, Bubble)};
    } else if (k == "dig") {
        dy = 60;
        s = {MakeStamp(20, 9, Crack), MakeStamp(20, -12, Crack)};
    } else if (k == "turn") {
        dx = 116, dy = 84;
        s = {MakeStamp(42, 14, Turnip), MakeStamp(42, -14, Turnip)};
    } else if (k == "rocks") {
        icon("OreStone", 34);
    } else if (k == "trees") {
        icon("Leaf", 38);
    }
    if (s.empty())
        return m;
    size_t n = 0;
    for (int j = 0, y = dy / 3; y < h + dy; y += dy, ++j)
        for (int x = dx / 3 - (j % 2) * ((dx + 1) / 2); x < w + dx; x += dx) {
            const Stamp& t = s[n++ % s.size()];
            for (int v = 0; v < 2 * t.half; ++v)
                for (int u = 0; u < 2 * t.half; ++u) {
                    const int px = x - t.half + u, py = y - t.half + v;
                    if (px >= 0 && py >= 0 && px < w && py < h) {
                        float& d = m[static_cast<size_t>(py * w + px)];
                        d = std::max(d, t.a[static_cast<size_t>(v * 2 * t.half + u)]);
                    }
                }
        }
    return m;
}

} // namespace

bool BuildSectionArt(Art& art, const ArtKey& key, const std::string& piece, Image& out) {
    const bool night = theme::Mode() != 0;
    if (piece == "ring") {
        const double d = key.Num("d", 66), r = d / 2;
        out = Image(static_cast<int>(d), static_cast<int>(d));
        const auto disc = [&](double in) { return Rounded(art, in, d, d, r); };
        Put(out, night ? theme::Draw(Hex(0xc4ac78)) : Hex(0xcbbc93), disc(0));
        Put(out, theme::IconPlate(Hex(0xe8debf)), disc(2));
        return true;
    }
    const std::string k = key.Str("k");
    const Section* s = nullptr;
    for (const auto& q : Sections)
        if (k == q.name)
            s = &q;
    if (!s)
        return false;
    const Rgba paper = night ? theme::Fill(Hex(0xfefbea)) : Cream;
    const int w = key.Int("w", 250), h = key.Int("h", 44);
    if (piece == "plate") {
        out = Image(std::max(w, key.Int("cw", w)), h);
        const Rgba c = night ? Mix(paper, Hex(s->hue), 0.26) : Mix(Pill, Hex(s->plate), 0.45);
        const Image mask = ui::NamePlateMask(art, w, h);
        if (mask.Empty())
            Put(out, c, Rounded(art, 0, w, h, h / 2.0));
        else
            Put(out, c, [&](int x, int y) { return x < mask.w ? mask.At(x, y)[3] / 255.0 : 0.0; });
        return true;
    }
    if (piece != "box" || w < 60 || h < 60)
        return false;
    out = Image(w, h);
    const Rgba base = night ? Mix(paper, Hex(s->hue), 0.05) : Mix(Cream, Hex(s->tint), 0.42);
    const Rgba mark = night ? Mix(paper, Hex(s->hue), 0.10) : Mix(Cream, Hex(s->pattern), 0.58);
    const int iw = w - 4, ih = h - 4;
    const auto m = Pattern(art, k, iw, ih);
    Put(out, night ? theme::Draw(Rim) : Rim, Rounded(art, 0, w, h, 24));
    const auto inside = Rounded(art, 2, w, h, 24);
    Put(out, base, inside);
    Put(out, mark, [&](int x, int y) {
        if (x < 2 || y < 2 || x >= w - 2 || y >= h - 2)
            return 0.0;
        return m[static_cast<size_t>((y - 2) * iw + x - 2)] * inside(x, y);
    });
    // the stitched line under the plate (pg-check): whole dashes from x 21, one per 25.15 px while they
    // fit in w-42; each column keeps only the game dash's cover (its own colour greys the edge rows),
    // laid across 3 rows at .26/.85/.31 of the seam colour b8a56c
    // night: a light tan ink (the flowers night ink d6ceb4, a quarter of the hue) so the stitch reads 3:1 or better on the night paper (was 1.1:1)
    const Rgba seam = night ? Mix(Hex(0xd6ceb4), Hex(s->hue), 0.25) : Hex(0xb8a56c);
    const Image one = gameicons::Dashes(gameicons::From(art), 25, 3, 25, seam);
    const int span = w - 42;
    if (!one.Empty() && span > 24) {
        std::vector<double> cover(one.w + 1, 0.0);
        for (int x = 0; x < one.w; ++x)
            for (int y = 0; y < one.h; ++y)
                cover[x] = std::max(cover[x], one.At(x, y)[3] / 255.0);
        const double step = 25.15;
        const int n = span / 25 + 1;
        static constexpr double across[] = {0.26, 0.85, 0.31};
        Image line(static_cast<int>((n - 1) * step) + 13, 3);
        for (int x = 0; x < line.w; ++x) {
            const int i = std::min(n - 1, static_cast<int>(x / step));
            const double u = x - i * step + 0.7;
            const int k = static_cast<int>(u);
            const double a = k + 1 < static_cast<int>(cover.size()) ? cover[k] + (cover[k + 1] - cover[k]) * (u - k) : 0.0;
            for (int y = 0; y < 3; ++y) {
                auto* p = line.At(x, y);
                p[0] = seam.r, p[1] = seam.g, p[2] = seam.b;
                p[3] = static_cast<uint8_t>(std::lround(255 * a * across[y]));
            }
        }
        draw::Paste(out, line, 21, 55);
    }
    return true;
}

} // namespace acnh
