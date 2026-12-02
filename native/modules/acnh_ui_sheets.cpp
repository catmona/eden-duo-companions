// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Event sheets: the whole card of one sheet in one picture, so its parts can never arrive apart.
// Texts, the event's picture and the name plate are widgets on top (ev.*).
//   ui/sheet/wait?w&h      the waiting page's cream card with its seam
//   ui/sheet/close?d       the closing X: cream disc, dark strokes
//   ui/sheet/board?h&c&l   card 1100 x h (+ 8 px of soft shadow) in accent c with light panel l
//     t                    under it (12 px below the shade) the closing line's pill, t wide
//     s=1                  a date tile in the panel (season) instead of room for a picture
//     r, i, j              number of line boxes (0-2) and their symbols (Glyph below)
//     m=1, p0..p4          museum: five bars, percent filled, a star beside a full one
//     b                    bottom row: 1 one box, 2 two boxes, 3 a box and the week with day d
//                          lit, 4 twenty wish stars with w of them lit
#include "acnh_draw.h"
#include "acnh_types.h"
#include "acnh_ui_art.h"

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
void Disc(Image& o, double cx, double cy, double r, Rgba c) {
    Box(o, {cx - r, cy - r, cx + r, cy + r}, r, c);
}
void Line(Image& o, double ax, double ay, double bx, double by, double r, Rgba c) {
    const double vx = bx - ax, vy = by - ay;
    Fill(o, {std::min(ax, bx) - r, std::min(ay, by) - r, std::max(ax, bx) + r, std::max(ay, by) + r}, c,
         [&](double x, double y) {
             const double t = std::clamp(((x - ax) * vx + (y - ay) * vy) / (vx * vx + vy * vy), 0.0, 1.0);
             return std::hypot(x - ax - vx * t, y - ay - vy * t) - r;
         });
}
/// A five-pointed star with soft tips, r to the tips.
void Star(Image& o, double cx, double cy, double r, Rgba c) {
    const double soft = r * 0.1, r1 = r - soft, r2 = r1 * 0.5, w = Pi / 5;
    const double ex = r2 * std::cos(w) - r1, ey = r2 * std::sin(w), len = std::hypot(ex, ey);
    Fill(o, {cx - r, cy - r, cx + r, cy + r}, c, [&](double x, double y) {
        // fold to the edge between a tip (angle 0) and the next notch (angle w)
        double a = std::fmod(std::atan2(x - cx, cy - y) + 4 * Pi, 2 * w);
        a = std::min(a, 2 * w - a);
        const double d = std::hypot(x - cx, y - cy), px = d * std::cos(a) - r1, py = d * std::sin(a);
        return (px * ey - py * ex) / len - soft;
    });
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

/// The white symbol of a line, in a disc centred at (x, y). `c` = the disc's colour (cut-outs).
void Glyph(Image& o, int g, double x, double y, Rgba c) {
    switch (g) {
    case 1: // clock
        Disc(o, x, y, 15, White);
        Disc(o, x, y, 11, c);
        Line(o, x, y, x, y - 7, 1.8, White);
        Line(o, x, y, x + 5, y + 3, 1.8, White);
        break;
    case 2: // place
        Disc(o, x, y - 4, 10, White);
        for (int i = 0; i < 10; ++i) // the point, as narrowing rows
            Box(o, {x - 8.8 + i * 0.9, y + i * 1.5, x + 8.8 - i * 0.9, y + 3 + i * 1.5}, 0.8, White);
        Disc(o, x, y - 4, 4, c);
        break;
    case 3: Star(o, x, y - 1, 17, White); break;
    case 4: // speech
        Box(o, {x - 15, y - 13, x + 15, y + 8}, 9, White);
        Line(o, x - 6, y + 6, x - 9, y + 13, 2.6, White);
        for (int i = -1; i <= 1; ++i)
            Disc(o, x + i * 7, y - 2.5, 2.2, c);
        break;
    case 5: // calendar
        Box(o, {x - 13, y - 11, x + 13, y + 14}, 5, White);
        Box(o, {x - 9, y - 2, x + 9, y + 10}, 2, c);
        Box(o, {x - 8, y - 15, x - 4, y - 7}, 2, White);
        Box(o, {x + 4, y - 15, x + 8, y - 7}, 2, White);
        Disc(o, x + 4, y + 5, 2.6, White);
        break;
    case 6: // ticket
        Box(o, {x - 16, y - 10, x + 16, y + 10}, 4, White);
        Disc(o, x - 16, y, 4, c);
        Disc(o, x + 16, y, 4, c);
        for (int i = -1; i <= 1; ++i)
            Box(o, {x + 5, y + i * 6 - 1.6, x + 7.4, y + i * 6 + 1.6}, 1, c);
        break;
    case 7: // pockets
        Box(o, {x - 13, y - 6, x + 13, y + 14}, 6, White);
        Box(o, {x - 7, y - 15, x + 7, y + 2}, 6, White);
        Box(o, {x - 3.6, y - 11.6, x + 3.6, y - 6}, 3, c);
        Box(o, {x - 8, y + 1, x + 8, y + 3.6}, 1.2, c);
        break;
    case 8: // gift
        Box(o, {x - 15, y - 7, x + 15, y}, 2.4, White);
        Box(o, {x - 12.5, y + 2, x + 12.5, y + 14}, 3, White);
        Box(o, {x - 1.8, y - 7, x + 1.8, y + 14}, 0.5, c);
        Line(o, x - 1, y - 8, x - 7, y - 13, 2.4, White);
        Line(o, x + 1, y - 8, x + 7, y - 13, 2.4, White);
        break;
    default: break;
    }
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
    if (piece == "close") {
        const int d = std::clamp(key.Int("d", 80), 24, 256);
        const double c = d / 2.0, arm = d * 0.17, r = d * 0.045;
        out = Image(d, d);
        Disc(out, c, c, c, C(240, 226, 190));
        Line(out, c - arm, c - arm, c + arm, c + arm, r, C(58, 42, 26));
        Line(out, c - arm, c + arm, c + arm, c - arm, r, C(58, 42, 26));
        return true;
    }
    if (piece != "board")
        return false;
    const int h = std::clamp(key.Int("h", 480), 480, 900);
    const Rgba acc = key.Col("c", C(60, 104, 164)), light = key.Col("l", C(214, 228, 244));
    const Rgba dash = draw::Mix(acc, Cream, 0.5), box = draw::Mix(Cream, light, 0.5);
    const double b = h;
    const int pill = std::clamp(key.Int("t", 0), 0, 1100);
    out = Image(1100, h + (pill ? 76 : 8));
    if (pill)
        Box(out, {550 - pill / 2.0, b + 20, 550 + pill / 2.0, b + 76}, 28, Cream);
    Box(out, {3, 8, 1097, b + 8}, 34, {0, 0, 0, 28});
    Box(out, {0, 4, 1100, b + 4}, 34, {0, 0, 0, 48});
    Box(out, {0, 0, 1100, b}, 34, acc);
    Box(out, {3, 3, 1097, b - 3}, 31, Cream);
    const auto seam = [&](double x0, double y0, double x1, double y1) { Seam(out, x0, y0, x1, y1, dash); };
    seam(40, 18, 1060, 18);
    seam(40, b - 18, 1060, b - 18);
    seam(18, 40, 18, b - 40);
    seam(1082, 40, 1082, b - 40);

    // the panel at the left: the event's picture, or a calendar leaf
    Box(out, {40, 140, 340, 440}, 36, light);
    const Rgba dots = draw::Mix(light, White, 0.45);
    for (int j = 0; j < 6; ++j)
        for (int i = 0; i < 6 - j % 2; ++i)
            Disc(out, 65 + i * 50 + j % 2 * 25, 165 + j * 50, 7, dots);
    if (key.Flag("s")) {
        constexpr Area leaf{80, 170, 300, 406};
        Box(out, {80, 176, 300, 412}, 26, draw::Mix(light, acc, 0.45));
        Box(out, leaf, 26, White);
        Fill(out, {80, 170, 300, 232}, acc,
             [&](double x, double y) { return std::max(BoxSd(x, y, leaf, 26), y - 232); });
    }

    seam(380, 186, 1060, 186);
    if (key.Flag("m")) { // museum bars beside the names
        for (int k = 0; k < 5; ++k) {
            const int p = std::clamp(key.Int(("p" + std::to_string(k)).c_str(), 0), 0, 100);
            const double y = 204 + k * 47 + 11;
            Box(out, {700, y, 880, y + 18}, 9, Track);
            if (p)
                Box(out, {700, y, 700 + std::max(18.0, 1.8 * p), y + 18}, 9, C(55, 171, 127));
            if (p == 100)
                Star(out, 912, y + 9, 16, Done);
        }
    } else {
        for (int i = 0; i < std::clamp(key.Int("r", 0), 0, 2); ++i) {
            const double y = 276 + i * 88;
            Box(out, {380, y, 1060, y + 76}, 24, box);
            Disc(out, 424, y + 38, 24, acc);
            Glyph(out, key.Int(i ? "j" : "i", 0), 424, y + 38, acc);
        }
    }

    const int bottom = key.Int("b", 0);
    const double y0 = 464, y1 = 604;
    if (bottom == 1 || bottom == 4)
        Box(out, {40, y0, 1060, y1}, 28, box);
    if (bottom == 2) {
        Box(out, {40, y0, 540, y1}, 28, box);
        Box(out, {560, y0, 1060, y1}, 28, box);
    }
    if (bottom == 3) {
        Box(out, {40, y0, 340, y1}, 28, box);
        for (int i = 0; i < 7; ++i) {
            const double x = 380 + i * 99;
            Box(out, {x, y0, x + 86, y1}, 24, i == key.Int("d", -1) ? acc : box);
        }
    }
    if (bottom == 4)
        for (int i = 0; i < 20; ++i) {
            const double x = 504 + i % 10 * 56, y = y0 + 42 + i / 10 * 56;
            const bool on = i < key.Int("w", 0);
            Star(out, x, y, 23, on ? GoldEdge : Edge);
            Star(out, x, y, 17, on ? Gold : Cream);
        }
    return true;
}

} // namespace acnh
