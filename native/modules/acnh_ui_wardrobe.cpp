// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_draw.h"
#include "acnh_shape.h"
#include "acnh_ui_art.h"
#include "acnh_ui_prims.h"
#include "acnh_ui_theme.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace acnh {

using namespace shape;

namespace {
Rgba MeanColour(Art& art, int id) {
    Image icon;
    if (id < 0 || !art.Load("icon/itemart/" + std::to_string(id) + "?s=64", icon) || icon.Empty())
        return C(200, 190, 170);
    double r = 0, g = 0, b = 0, n = 0;
    for (size_t i = 0; i + 3 < icon.rgba.size(); i += 4) {
        const double a = icon.rgba[i + 3];
        if (a < 200)
            continue;
        r += icon.rgba[i];
        g += icon.rgba[i + 1];
        b += icon.rgba[i + 2];
        n += 1;
    }
    if (n < 1)
        return C(200, 190, 170);
    return Rgba{static_cast<uint8_t>(r / n), static_cast<uint8_t>(g / n), static_cast<uint8_t>(b / n), 255};
}

Rgba Shade(Rgba c, double f) {
    return Rgba{static_cast<uint8_t>(c.r * f), static_cast<uint8_t>(c.g * f), static_cast<uint8_t>(c.b * f), c.a};
}
}

bool BuildWardrobeArt(Art& art, const ArtKey& key, const std::string& piece, Image& out) {
    if (piece == "disc" || piece == "ring") {
        const int d = std::clamp(key.Int("d", 68), 16, 256);
        const Rgba c = MeanColour(art, key.Int("id", -1));
        const double m = d / 2.0;
        out = Image{d, d};
        if (piece == "disc") {
            Shape(out, 1, Shade(c, 0.68), [&](double x, double y) { return Circle(x, y, m, m, m - 1); });
            Shape(out, 1, c, [&](double x, double y) { return Circle(x, y, m, m, m - 4); });
        } else {
            const double r = d * 29.0 / 68.0;
            const bool night = theme::Mode() != 0;
            const theme::Scope raw{0};
            if (night)
                Shape(out, 1, C(0xee, 0xe4, 0xca), [&](double x, double y) { return std::abs(Circle(x, y, m, m, r - 4)) - 6.5; });
            Shape(out, 1, c, [&](double x, double y) { return std::abs(Circle(x, y, m, m, r - 4)) - 4; });
        }
        return true;
    }
    if (piece == "cur") {
        const int w = std::clamp(key.Int("w", 120), 16, 1200), h = std::clamp(key.Int("h", 134), 16, 600);
        const int cw = std::clamp(key.Int("cw", w + 12), w + 12, 1240);
        out = Image{cw, h + 12};
        const double x0 = 6, y0 = 6, x1 = 6 + w, y1 = 6 + h;
        Shape(out, 1, C(0xe8, 0xb8, 0x30), [&](double x, double y) { return std::abs(Box(x, y, x0, y0, x1, y1, 22) + 2) - 2; });
        return true;
    }
    if (piece == "face") {
        const int d = std::clamp(key.Int("d", 116), 16, 256);
        const double m = d / 2.0;
        out = Image{d, d};
        Shape(out, 1, theme::Fill(C(0xc4, 0xac, 0x78)), [&](double x, double y) { return Circle(x, y, m, m, m - 1); });
        Shape(out, 1, theme::Fill(C(0xfd, 0xf8, 0xe6)), [&](double x, double y) { return Circle(x, y, m, m, m - 5); });
        return true;
    }
    return false;
}

}
