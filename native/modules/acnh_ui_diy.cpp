// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// DIY page: the pieces its game textures do not give at this size (declared in acnh_ui_prims.h):
// the paper tile without its seams, the one soft shadow of cards and panel, the tilted "New!" tag.
#include <algorithm>
#include <cmath>

#include "acnh_ui_prims.h"

namespace acnh::ui {

namespace {
/// Signed distance to a rounded rect.
double Box(double x, double y, double x0, double y0, double x1, double y1, double r) {
    const double dx = std::max({x0 + r - x, x - x1 + r, 0.0}), dy = std::max({y0 + r - y, y - y1 + r, 0.0});
    return std::hypot(dx, dy) - r;
}

/// The last `b` columns blended into the first ones: column 0 then follows the new last column.
Image WrapX(const Image& t, int b) {
    Image out{t.w - b, t.h};
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            const uint8_t* p = t.At(x, y);
            const uint8_t* q = t.At(std::min(x + out.w, t.w - 1), y);
            const double k = std::min(1.0, static_cast<double>(x) / b);
            for (int c = 0; c < 4; ++c)
                out.At(x, y)[c] = static_cast<uint8_t>(std::lround(q[c] + (p[c] - q[c]) * k));
        }
    return out;
}
} // namespace

Image Seamless(const Image& t) {
    const int b = std::min(t.w, t.h) / 8;
    if (b < 1)
        return t;
    return draw::Rotate90(draw::Rotate90(draw::Rotate90(WrapX(draw::Rotate90(WrapX(t, b)), b))));
}

void SoftShadow(Image& dst, double x, double y, double w, double h, double r, double blur, Rgba c) {
    Image sh{dst.w, dst.h};
    for (int j = 0; j < sh.h; ++j)
        for (int i = 0; i < sh.w; ++i) {
            const double t =
                std::clamp((blur - Box(i + 0.5, j + 0.5, x, y, x + w, y + h, r)) / (2 * blur), 0.0, 1.0);
            uint8_t* p = sh.At(i, j);
            p[0] = c.r, p[1] = c.g, p[2] = c.b;
            p[3] = static_cast<uint8_t>(std::lround(c.a * t * t * (3 - 2 * t)));
        }
    draw::Composite(dst, sh, 0, 0);
}

Image DiyPanel(Art& art, double w, double h) {
    Image out{static_cast<int>(w) + 24, static_cast<int>(h) + 24};
    SoftShadow(out, 12, 14, w, h, 30, 10, C("41322360"));
    draw::Paste(out, Card(art, w, h, C("e2cca0"), 30), 12, 12);
    draw::Paste(out, Card(art, w - 4, h - 4, C("fefbea"), 28), 14, 14);
    return out;
}

void SelRing(Image& out, double x, double y, double w, double h, double r) {
    draw::FillRoundRect(out, x - 4, y - 4, x + w + 4, y + h + 4, r + 4, C("4b4335"));
}

Image NewTag(const Image& text) {
    const double w = text.w + 22, h = text.h + 16;
    const double a = -7 * 3.14159265 / 180, c = std::cos(a), s = std::sin(a);
    Image flat{static_cast<int>(w) + 8, static_cast<int>(h) + 8};
    SoftShadow(flat, 4, 6, w, h, h / 2, 2.5, C("3a2b1870"));
    draw::FillRoundRect(flat, 4, 3, 4 + w, 3 + h, h / 2, C("c8261c"));
    draw::PasteC(flat, text, 4 + w / 2, 3 + h / 2);
    Image out{static_cast<int>(flat.w * c - flat.h * s) + 1, static_cast<int>(flat.h * c - flat.w * s) + 1};
    const double cx = out.w / 2.0, cy = out.h / 2.0, fx = flat.w / 2.0, fy = flat.h / 2.0;
    const double inv[6] = {c, s, fx - c * cx - s * cy, -s, c, fy + s * cx - c * cy};
    draw::AffineComposite(out, flat, inv);
    return out;
}

} // namespace acnh::ui
