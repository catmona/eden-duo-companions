// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Pieces of the notebook page and its keyboard: ui/note/<piece> (build-v3/page_note.py).

#include "acnh_shape.h"
#include "acnh_ui_art.h"

#include <algorithm>
#include <cmath>

namespace acnh {

using namespace shape;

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
    return false;
}

} // namespace acnh
