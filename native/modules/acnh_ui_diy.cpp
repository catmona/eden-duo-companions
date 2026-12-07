// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// DIY page: the pieces put together from several game textures (declared in acnh_ui_prims.h):
// the paper tile without its seams, the soft shadow of cards and panel, the tilted "New!" flag.
#include <algorithm>
#include <cmath>

#include "acnh_game_icons.h"
#include "acnh_ui_prims.h"
#include "acnh_ui_theme.h"

namespace acnh::ui {

namespace {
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

void SoftShadow(Art& art, Image& dst, double x, double y, double w, double h, double r, double blur, Rgba c) {
    gameicons::CardShadow(gameicons::From(art), dst, x, y, w, h, r, blur, c);
}

// The one card shadow: 6b5426, none on AMOLED.
Rgba CardShadowInk() {
    return theme::Mode() == 2 ? C("00000000") : C("6b54264a");
}

Image DiyPanel(Art& art, double w, double h) {
    Image out{static_cast<int>(w) + 24, static_cast<int>(h) + 24};
    SoftShadow(art, out, 12, 16, w, h, 30, 4, CardShadowInk());
    draw::Paste(out, Card(art, w, h, C("e2d3a6"), 30), 12, 12);
    Image paper = Card(art, w - 4, h - 4, C("fefbea"), 28);
    PaperGrain(art, paper);
    draw::Paste(out, paper, 14, 14);
    return out;
}

void SelRing(Art& art, Image& out, double x, double y, double w, double h, double r) {
    const int s = static_cast<int>(std::lround(r + 4));
    const Rgba c = theme::Draw(C("e8b830")); // the designs' gold ring (r3-r2-page.py:25 GOLD, ringr)
    const theme::Scope raw{0};
    draw::Paste(out, draw::Win(draw::Resize(art.Tex("LRecipeBtn", "WorkBenchCardCornerR12^s"), s, s), w + 8, h + 8, c), x - 4, y - 4);
}

Image NewTag(Art& art, const Image& text) {
    const Image flag = gameicons::NewFlag(gameicons::From(art), text, theme::Draw(C("c8261c")));
    if (flag.Empty())
        return text;
    const double a = -7 * 3.14159265 / 180, c = std::cos(a), s = std::sin(a);
    Image flat{flag.w + 8, flag.h + 8};
    draw::Paste(flat, flag, 4, 3, C("3a2b1870"), 3);
    Image out{static_cast<int>(flat.w * c - flat.h * s) + 1, static_cast<int>(flat.h * c - flat.w * s) + 1};
    const double cx = out.w / 2.0, cy = out.h / 2.0, fx = flat.w / 2.0, fy = flat.h / 2.0;
    const double inv[6] = {c, s, fx - c * cx - s * cy, -s, c, fy + s * cx - c * cy};
    draw::AffineComposite(out, flat, inv);
    return out;
}

} // namespace acnh::ui
