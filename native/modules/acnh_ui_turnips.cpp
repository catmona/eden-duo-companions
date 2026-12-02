// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Pieces of the turnips page: ui/turn/<piece>. Bars and ranges change their height on the page, so they
// are small pictures that are stretched, tiled or capped there (page_turn.py).

#include "acnh_shape.h"
#include "acnh_ui_art.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace acnh {

using namespace shape;

namespace {

constexpr Rgba Edge = C(141, 187, 157); // the dashed border of a range
constexpr double Dash = 13, DashOn = 8;

void Pattern(Image& out, int kind, Rgba col) { // the week's line, drawn in a field of 46 x 32
    struct P {
        double x, y;
    };
    static const std::vector<P> lines[] = {{{2, 26}, {12, 28}, {20, 22}, {28, 4}, {36, 22}, {44, 28}},
                                           {{2, 26}, {14, 28}, {22, 18}, {30, 14}, {38, 22}, {44, 28}},
                                           {{2, 12}, {10, 20}, {18, 10}, {26, 22}, {34, 10}, {44, 20}},
                                           {{2, 8}, {44, 28}}};
    const auto& line = lines[std::clamp(kind, 0, 3)];
    const double k = std::min(out.w / 46.0, out.h / 32.0), dx = (out.w / k - 46) / 2, dy = (out.h / k - 32) / 2;
    Shape(out, k, col, [&](double x, double y) {
        double d = 1e9;
        for (size_t i = 1; i < line.size(); ++i)
            d = std::min(d, Seg(x - dx, y - dy, line[i - 1].x, line[i - 1].y, line[i].x, line[i].y, 1.8));
        return d;
    });
}

} // namespace

bool BuildTurnipArt(const ArtKey& key, const std::string& piece, Image& out) {
    const int w = std::clamp(static_cast<int>(key.Num("w", 75)), 1, 1200);
    const int h = std::clamp(static_cast<int>(key.Num("h", 12)), 1, 600);
    const Rgba col = key.Col("c", C(253, 251, 235));
    if (piece == "bar") { // round at the top only; with `t` an edge that is open at the foot
        out = Image(w, h);
        const double t = key.Num("t", 0);
        if (t > 0)
            Shape(out, 1, key.Col("e", Edge), [&](double x, double y) { return Box(x, y, 0, 0, w, h + 20, 10); });
        Shape(out, 1, col, [&](double x, double y) { return Box(x, y, t, t, w - t, h + 20, 10 - t); });
        return true;
    }
    if (piece == "range") { // the stripes and both sides of a range, to be tiled upwards
        out = Image(w, h);
        Shape(out, 1, C(228, 239, 217), [](double, double) { return -1.0; });
        Shape(out, 1, C(207, 227, 203), [](double x, double y) { // a stripe is 13 px wide along x
            return (std::abs(std::fmod(x + y, 2 * Dash) - Dash) - Dash / 2) * 0.707;
        });
        Shape(out, 1, Edge, [&](double x, double y) {
            return std::max(std::min(x, w - x) - 3, std::abs(std::fmod(y, Dash) - Dash / 2) - DashOn / 2);
        });
        return true;
    }
    if (piece == "cap") { // the round end of a range: card colour outside the corners, the dashed edge
        out = Image(w, h);
        const bool foot = key.Num("b", 0) > 0;
        const auto box = [&](double x, double y, double in) {
            return Box(x, foot ? h - y : y, in, in, w - in, h + 40, 10 - in);
        };
        Shape(out, 1, col, [&](double x, double y) { return -box(x, y, 0); });
        Shape(out, 1, Edge, [&](double x, double y) {
            const double ring = std::max(box(x, y, 0), -box(x, y, 3));
            const double dash = std::abs(std::fmod(std::abs(x - w / 2.0) + Dash / 2, Dash) - Dash / 2) - DashOn / 2;
            return x > 10 && x < w - 10 ? std::max(ring, dash) : ring;
        });
        return true;
    }
    if (piece == "back") { // the field behind a number, `p` wide in the middle
        out = Image(w, h);
        const double p = std::min(key.Num("p", w), static_cast<double>(w)), x0 = (w - p) / 2;
        Shape(out, 1, col, [&](double x, double y) { return Box(x, y, x0, 0, x0 + p, h, 9); });
        return true;
    }
    if (piece == "dots" || piece == "dash") { // a line along the longer side: round dots, or dashes
        out = Image(w, h);
        const bool dash = piece == "dash", across = w >= h;
        const double t = across ? h : w, step = dash ? 20 : 8, on = dash ? 12 : 0;
        Shape(out, 1, col, [&](double x, double y) {
            const double u = across ? x : y, v = across ? y : x;
            const double m = std::fmod(u, step) - step / 2;
            return dash ? std::max(std::abs(m) - on / 2, std::abs(v - t / 2) - t / 2)
                        : std::hypot(m, v - t / 2) - t / 2;
        });
        return true;
    }
    if (piece == "pat") {
        out = Image(w, h);
        Pattern(out, static_cast<int>(key.Num("k", 0)), col);
        return true;
    }
    if (piece == "sw") { // a switch
        out = Image(w, h);
        const bool on = key.Num("on", 0) > 0;
        const double r = h / 2.0, cx = on ? w - r : r;
        Shape(out, 1, on ? C(47, 122, 94) : C(201, 185, 140),
              [&](double x, double y) { return Box(x, y, 0, 0, w, h, r); });
        Shape(out, 1, C(255, 253, 246), [&](double x, double y) { return Circle(x, y, cx, r, r - 4); });
        return true;
    }
    return false;
}

} // namespace acnh
