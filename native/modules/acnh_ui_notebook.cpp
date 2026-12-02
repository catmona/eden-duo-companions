// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Pieces of the notebook page and its keyboard: ui/note/<piece> (build-v3/page_note.py).

#include "acnh_shape.h"
#include "acnh_ui_art.h"

#include <algorithm>
#include <cmath>

namespace acnh {

using namespace shape;

namespace {

/// The sheet that turns and the cover are drawn small and stretched, so their corners are ellipses of the same place
/// on the screen: a distance in screen pixels, with the picture's own scale in x and y.
template <class F>
void Screen(Image& out, double kx, double ky, Rgba c, F sd) {
    c = theme::Draw(c);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            const double cov = std::clamp(0.5 - sd((x + 0.5) / kx, (y + 0.5) / ky) * std::min(kx, ky), 0.0, 1.0);
            if (cov <= 0)
                continue;
            uint8_t* p = out.At(x, y);
            const double a = c.a / 255.0 * cov, b = p[3] / 255.0 * (1 - a), o = a + b;
            p[0] = static_cast<uint8_t>(std::lround((c.r * a + p[0] * b) / o));
            p[1] = static_cast<uint8_t>(std::lround((c.g * a + p[1] * b) / o));
            p[2] = static_cast<uint8_t>(std::lround((c.b * a + p[2] * b) / o));
            p[3] = static_cast<uint8_t>(std::lround(o * 255));
        }
}

} // namespace

bool BuildNotebookArt(const ArtKey& key, const std::string& piece, Image& out) {
    const int w = std::clamp(static_cast<int>(key.Num("w", 113)), 8, 1240);
    const int h = std::clamp(static_cast<int>(key.Num("h", 85)), 8, 900);
    const int s = std::clamp(static_cast<int>(key.Num("s", 40)), 8, 200);
    const Rgba col = key.Col("c", C(255, 253, 240));
    if (piece == "cap") { // a key: the face, and a lip of 5 px under it
        out = Image(w, h);
        const double r = key.Num("r", 18);
        Shape(out, 1, key.Col("e", C(203, 188, 140)), [&](double x, double y) { return Box(x, y, 0, 4, w, h, r); });
        Shape(out, 1, col, [&](double x, double y) { return Box(x, y, 0, 0, w, h - 5, r); });
        return true;
    }
    if (piece == "down") { // the same key pressed: lower by 4 px, no lip
        out = Image(w, h);
        Shape(out, 1, col, [&](double x, double y) { return Box(x, y, 0, 4, w, h, key.Num("r", 18)); });
        return true;
    }
    if (piece == "hole") { // punched: the page's ground with the paper's shadow in it
        out = Image(s, s);
        const double k = s / 34.0;
        Shape(out, k, C(214, 199, 152), [](double x, double y) { return Circle(x, y, 17, 17, 16.5); });
        Shape(out, k, C(239, 229, 190), [](double x, double y) {
            return std::max(Circle(x, y, 17, 20, 16), Circle(x, y, 17, 17, 16.2));
        });
        return true;
    }
    if (piece == "book") { // the notebook itself, for the door and the title
        out = Image(s, s);
        const double k = s / 40.0;
        Shape(out, k, C(120, 70, 24), [](double x, double y) { return Box(x, y, 6, 4, 35, 37, 4); });
        Shape(out, k, C(255, 253, 240), [](double x, double y) { return Box(x, y, 9, 4, 33, 34, 3); });
        Shape(out, k, C(224, 122, 48), [](double x, double y) { return Box(x, y, 6, 3, 32, 34, 4); });
        Shape(out, k, C(255, 251, 233), [](double x, double y) { return Box(x, y, 14, 9, 27, 17, 2); });
        Shape(out, k, C(224, 122, 48), [](double x, double y) { return Seg(x, y, 16.5, 13, 24.5, 13, 0.9); });
        for (int i = 0; i < 4; ++i)
            Shape(out, k, C(250, 236, 200), [&](double x, double y) { return Seg(x, y, 4, 9 + 6.5 * i, 9, 9 + 6.5 * i, 1.4); });
        return true;
    }
    if (piece == "bin") {
        out = Image(s, s);
        const double k = s / 40.0;
        Shape(out, k, col, [](double x, double y) {
            const double body = std::max(Box(x, y, 10, 13, 30, 35, 4), -Seg(x, y, 16.5, 19, 16.5, 29.5, 1.5));
            return std::min({std::max(body, -Seg(x, y, 23.5, 19, 23.5, 29.5, 1.5)), Seg(x, y, 8, 10, 32, 10, 1.9),
                             std::max(Box(x, y, 15, 4.5, 25, 12, 3), -Box(x, y, 18, 7.5, 22, 12, 1))});
        });
        return true;
    }
    if (piece == "shift") { // n: 0 off, 1 once, 2 held
        out = Image(s, s);
        const double k = s / 40.0;
        const int n = static_cast<int>(key.Num("n", 0));
        const auto arrow = [](double x, double y) {
            return std::min(Tri(x, y, 20, 6, 34, 21, 6, 21), Box(x, y, 14.5, 18, 25.5, 30, 1.5)) - 1.2;
        };
        if (n)
            Shape(out, k, col, arrow);
        else
            Shape(out, k, col, [&](double x, double y) { return std::abs(arrow(x, y) + 1.4) - 1.4; });
        if (n == 2)
            Shape(out, k, col, [](double x, double y) { return Seg(x, y, 15, 36, 25, 36, 1.7); });
        return true;
    }
    if (piece == "back") { // backspace
        out = Image(s, s);
        const double k = s / 40.0;
        Shape(out, k, col, [](double x, double y) {
            const double shape = std::min(Box(x, y, 14, 9, 37, 31, 4), Tri(x, y, 16, 9.6, 16, 30.4, 4, 20) - 0.8);
            return std::max({shape, -Seg(x, y, 20.5, 15.5, 29.5, 24.5, 1.7), -Seg(x, y, 20.5, 24.5, 29.5, 15.5, 1.7)});
        });
        return true;
    }
    if (piece == "enter") {
        out = Image(s, s);
        const double k = s / 40.0;
        Shape(out, k, col, [](double x, double y) {
            return std::min({Seg(x, y, 32, 10, 32, 23, 2.1), Seg(x, y, 10, 23, 32, 23, 2.1), Seg(x, y, 8, 23, 15, 16, 2.1),
                             Seg(x, y, 8, 23, 15, 30, 2.1)});
        });
        return true;
    }
    if (piece == "chev") { // more lines above (d=0) or below (d=1)
        out = Image(s, s);
        const double k = s / 40.0;
        const bool down = key.Num("d", 0) > 0;
        Shape(out, k, key.Col("g", C(200, 122, 30)), [](double x, double y) { return Circle(x, y, 20, 20, 19); });
        Shape(out, k, C(255, 251, 233), [&](double x, double y) {
            const double v = down ? 40 - y : y;
            return std::min(Seg(x, v, 12, 23.5, 20, 15.5, 2.4), Seg(x, v, 28, 23.5, 20, 15.5, 2.4));
        });
        return true;
    }
    if (piece == "sheet" || piece == "cover") { // 844 x 842 on the page, hinged at its left edge and squashed as it turns
        const double kx = w / 844.0, ky = h / 842.0;
        out = Image(w, h);
        const auto paper = [](double x, double y) { return Box(x, y, 0, 0, 844, 842, 26); };
        if (piece == "sheet") {
            Screen(out, kx, ky, C(250, 244, 222), paper);
            for (int i = 1; i < 11; ++i)
                Screen(out, kx, ky, C(201, 217, 226), [&](double x, double y) { return Box(x, y, 4, 74 * i - 3, 840, 74 * i, 0); });
            Screen(out, kx, ky, C(233, 163, 154), [](double x, double y) { return Box(x, y, 92, 2, 96, 840, 0); });
        } else {
            Screen(out, kx, ky, C(176, 88, 30), paper);
            Screen(out, kx, ky, C(224, 122, 48), [](double x, double y) { return Box(x, y, 0, 0, 840, 836, 26); });
            Screen(out, kx, ky, C(196, 100, 36), [](double x, double y) { return Box(x, y, 0, 0, 84, 836, 26); });
            Screen(out, kx, ky, C(255, 251, 233), [](double x, double y) { return Box(x, y, 240, 190, 700, 420, 30); });
            Screen(out, kx, ky, C(224, 122, 48), [](double x, double y) {
                return std::abs(Box(x, y, 258, 208, 682, 402, 18)) - 3;
            });
            for (int i = 0; i < 2; ++i)
                Screen(out, kx, ky, C(217, 201, 154), [&](double x, double y) { return Seg(x, y, 320, 278 + 60 * i, 620, 278 + 60 * i, 4); });
        }
        // it bends: light in the middle, darker towards the free edge
        for (int y = 0; y < out.h; ++y)
            for (int x = 0; x < out.w; ++x) {
                const double u = (x + 0.5) / out.w, d = 1 - 0.16 * std::pow(u, 3) - 0.07 * std::exp(-u * 9);
                uint8_t* p = out.At(x, y);
                for (int c = 0; c < 3; ++c)
                    p[c] = static_cast<uint8_t>(std::lround(p[c] * d));
            }
        return true;
    }
    if (piece == "shade") { // the shadow the turning sheet throws on the one under it, dark at its left edge
        out = Image(w, h);
        for (int y = 0; y < out.h; ++y)
            for (int x = 0; x < out.w; ++x) {
                const double u = 1 - (x + 0.5) / out.w;
                uint8_t* p = out.At(x, y);
                p[0] = 60, p[1] = 44, p[2] = 20;
                p[3] = static_cast<uint8_t>(std::lround(84 * u * u));
            }
        return true;
    }
    if (piece == "tail") { // the point under the accent popup
        out = Image(s, s / 2);
        Shape(out, s / 40.0, col, [](double x, double y) { return Tri(x, y, 2, -1, 38, -1, 20, 18); });
        return true;
    }
    return false;
}

} // namespace acnh
