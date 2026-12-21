// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_catalog.h"
#include "acnh_draw.h"
#include "acnh_shape.h"
#include "acnh_types.h"
#include "acnh_ui_art.h"
#include "acnh_ui_prims.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace acnh {

namespace {
constexpr Rgba Ink{75, 67, 53, 255}, Paper{255, 251, 231, 255}, Line{196, 177, 126, 255};

bool Pic(Art& art, int kind, int uid, int w, int h, int icon, Image& out) {
    const auto* c = art.Cat().FindCritter(kind, static_cast<uint16_t>(uid));
    const auto* it = c ? art.Cat().FindItem(c->item) : nullptr;
    if (!it || it->menu_icon.empty())
        return false;
    const Image src = art.ModelIcon(it->menu_icon);
    if (src.Empty())
        return false;
    const Image box = draw::CropAlpha(src);
    if (box.Empty())
        return false;
    const double k = std::min({double(icon) / src.w, double(w) / box.w, double(h) / box.h});
    out = Image(w, h);
    draw::PasteC(out,
                 draw::ResizeArea(box, std::max(1, static_cast<int>(std::lround(box.w * k))),
                                  std::max(1, static_cast<int>(std::lround(box.h * k)))),
                 w / 2.0, h / 2.0);
    return true;
}

void Hours(uint32_t mask, int w, int h, Image& out, bool wrap_ok, const Image& arrow) {
    const double cap = 12, step = (w - 2 * cap) / 24;
    out = Image(w, h);
    draw::FillRoundRect(out, 0, 0, w, h, h / 2.0, {176, 154, 100, 255});
    draw::FillRoundRect(out, 2, 2, w - 2, h - 2, h / 2.0 - 2, {240, 230, 196, 255});
    for (int t = 1; t < 8; ++t)
        draw::FillRect(out, cap + t * 3 * step - 1, 8, cap + t * 3 * step + 1, h - 8, Line);
    const bool wrap = wrap_ok && (mask & 1) && ((mask >> 23) & 1) && (mask & 0xFFFFFF) != 0xFFFFFF;
    Image fill(w, h), inner(w, h);
    draw::FillRoundRect(inner, 4, 4, w - 4, h - 4, (h - 8) / 2.0, {255, 255, 255, 255});
    for (int a = 0; a < 24;) {
        if (!((mask >> a) & 1)) {
            ++a;
            continue;
        }
        int b = a;
        while (b < 24 && ((mask >> b) & 1))
            ++b;
        const double x0 = a == 0 ? 4 : cap + a * step, x1 = b == 24 ? w - 4 : cap + b * step;
        draw::FillRoundRect(fill, x0, 4, x1, h - 4, (h - 8) / 2.0, {111, 174, 72, 255});
        a = b;
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint8_t* s = fill.At(x, y);
            const int k = s[3] * inner.At(x, y)[3] / 255;
            uint8_t* o = out.At(x, y);
            for (int c = 0; c < 3; ++c)
                o[c] = static_cast<uint8_t>((s[c] * k + o[c] * (255 - k)) / 255);
        }
    const Image half = arrow.Empty() ? arrow : draw::CropAlpha(arrow);
    if (!wrap || half.Empty())
        return;
    Image chev(half.w, half.h * 2); // WHY: the texture holds the upper half of a left-pointing arrow
    draw::Composite(chev, half, 0, 0);
    draw::Composite(chev, draw::FlipV(half), 0, half.h);
    const double ch = (h - 8) * 0.7, r = (h - 8) / 2.0;
    chev = draw::MaskTint(draw::Resize(chev, std::max(3, static_cast<int>(std::lround(ch * chev.w / chev.h))),
                                       std::max(4, static_cast<int>(std::lround(ch)))),
                          {240, 230, 196, 255});
    const Image back = draw::FlipH(chev);
    for (const double t : {-0.5, 0.5}) {
        draw::PasteC(out, chev, 3 + r + t, h / 2.0);
        draw::PasteC(out, back, w - 3 - r + t, h / 2.0);
    }
}

void Shade(Image& img, Rgba c) {
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x) {
            uint8_t* p = img.At(x, y);
            const uint8_t a = static_cast<uint8_t>(p[3] * c.a / 255);
            p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = a;
        }
}

void Card(int kind, int w, int h, Image& out) {
    out = Image(w, h);
    draw::FillRoundRect(out, 0, 0, w, h, 26, {226, 211, 166, 255});
    draw::FillRoundRect(out, 2, 2, w - 2, h - 2, 24, {253, 251, 235, 255});
    const double side = h - 32;
    draw::FillRoundRect(out, 16, 16, 16 + side, 16 + side, 26,
                        kind == 0 ? Rgba{224, 236, 203, 255} : Rgba{207, 230, 238, 255});
    for (double x = 222; x + 10 <= w - 18; x += 18)
        draw::FillRoundRect(out, x, 67, x + 10, 70, 1.5, {203, 185, 141, 255});
}

void FishShadow(int n, bool on, bool sea, int w, int h, Image& out) {
    static constexpr double Size[][2] = {{26, 12}, {36, 15}, {48, 19}, {60, 23}, {74, 28}, {92, 34}, {96, 14}, {80, 28}};
    if (n < 0 || n > 7)
        return;
    out = Image(w, h);
    if (on) {
        draw::FillRoundRect(out, 0, 0, w, h, 18, {35, 80, 110, 255});
        draw::FillRoundRect(out, 3, 3, w - 3, h - 3, 15, {207, 230, 238, 255});
    }
    const double l = Size[n][0], t = Size[n][1], x0 = (w - l) / 2, cy = h / 2.0 + (n == 7 ? 4 : 0);
    shape::Shape(out, 1, on ? shape::C(35, 80, 110) : shape::C(159, 192, 204), [&](double x, double y) {
        if (sea)
            return shape::Ellipse(x, y, w / 2.0, cy, l * 0.42, l * 0.30);
        double d = std::min(shape::Ellipse(x, y, x0 + 0.42 * l, cy, 0.42 * l, t / 2),
                            shape::Tri(x, y, x0 + 0.72 * l, cy, x0 + l, cy - 0.42 * t, x0 + l, cy + 0.42 * t));
        if (n == 7)
            d = std::min(d, shape::Tri(x, y, x0 + 0.30 * l, cy - 0.40 * t, x0 + 0.56 * l, cy - 0.40 * t - 13,
                                       x0 + 0.58 * l, cy - 0.40 * t));
        return d;
    });
}

void Pin(int s, Image& out) {
    out = Image(s, s);
    const double k = s / 34.0;
    shape::Shape(out, k, shape::C(72, 127, 96), [](double x, double y) { return shape::Circle(x, y, 17, 17, 17); });
    shape::Shape(out, k, shape::C(255, 255, 255), [](double x, double y) {
        const double drop = std::min(shape::Circle(x, y, 17, 14.5, 6.6),
                                     shape::Tri(x, y, 10.9, 17, 23.1, 17, 17, 27));
        return std::max(drop, -shape::Circle(x, y, 17, 14.5, 2.6));
    });
}
}

bool BuildCritterArt(Art& art, const ArtKey& key, const std::string& piece, Image& out) {
    const auto num = [&](size_t i) {
        return i < key.parts.size() ? std::atoi(std::string{key.parts[i]}.c_str()) : -1;
    };
    const int w = key.Int("w", 142), h = key.Int("h", 112);
    if (piece == "pic") {
        const int shade = key.Int("shade", 0);
        const double in = shade == 2 ? .62 : 1;
        if (!Pic(art, num(3), num(4), std::lround(w * in), std::lround(h * in), key.Int("icon", 131), out))
            return false;
        if (shade)
            Shade(out, theme::Mode()  ? Rgba{159, 178, 186, static_cast<uint8_t>(shade == 1 ? 120 : 190)}
                       : shade == 1 ? Rgba{112, 106, 88, 88}
                                    : Rgba{107, 107, 107, 158});
        if (shade == 2) {
            Image ring = ui::NotCaught(art, std::min(w, h));
            draw::PasteC(ring, out, ring.w / 2.0, ring.h / 2.0);
            out = std::move(ring);
        }
        return true;
    }
    if (piece == "card") {
        Card(num(3), w, h, out);
        return true;
    }
    if (piece == "pin") {
        Pin(key.Int("s", 34), out);
        return true;
    }
    if (piece == "shadow") {
        FishShadow(num(3), key.Int("on", 0) != 0, key.Int("sea", 0) != 0, w, h, out);
        return !out.Empty();
    }
    if (piece == "wx" || piece == "no") {
        const int s = key.Int("s", 80);
        out = Image(s, s);
        if (piece == "wx")
            draw::FillRoundRect(out, 0, 0, s, s, s / 2.0,
                                key.Int("on", 0) ? Rgba{229, 237, 213, 255} : Rgba{243, 227, 210, 255});
        else
            shape::Shape(out, s / 80.0, shape::C(216, 54, 42),
                         [](double x, double y) { return shape::Seg(x, y, 18, 62, 62, 18, 4); });
        return true;
    }
    if (piece == "hours") {
        Hours(static_cast<uint32_t>(std::strtoul(key.Str("m", "0").c_str(), nullptr, 16)), w, h, out, key.Flag("wrap"),
              art.Tex("LDateArrowBtn", "ListArrowS^s"));
        return true;
    }
    if (piece == "rule") {
        out = Image(w, h);
        draw::FillRect(out, 0, 0, w, 1, Line);
        draw::FillRect(out, 0, h - 1, w, h, Line);
        draw::FillRect(out, 0, 1, 1, h - 1, Line);
        draw::FillRect(out, w - 1, 1, w, h - 1, Line);
        return true;
    }
    if (piece == "sheet") {
        out = Image(w, h);
        draw::FillRoundRect(out, 0, 0, w, h, 8, {168, 145, 90, 255});
        draw::FillRoundRect(out, 3, 3, w - 3, h - 3, 5, {250, 241, 209, 255});
        return true;
    }
    if (piece == "sel") {
        out = Image(w, h);
        draw::FillRoundRect(out, 1, 1, w - 1, h - 1, 14, Ink);
        draw::FillRoundRect(out, 5, 5, w - 5, h - 5, 10, {255, 246, 178, 255});
        return true;
    }
    if (piece == "ring") {
        const Rgba c = key.Col("c", Ink);
        Image in(w, h);
        out = Image(w, h);
        draw::FillRoundRect(out, 0, 0, w, h, h / 2.0, c);
        draw::FillRoundRect(in, 4, 4, w - 4, h - 4, h / 2.0 - 4, c);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                out.At(x, y)[3] = static_cast<uint8_t>(out.At(x, y)[3] * (255 - in.At(x, y)[3]) / 255);
        return true;
    }
    if (piece == "wpic") {
        static constexpr Rgba Water[] = {{207, 227, 240, 255}, {213, 231, 198, 255}, {201, 210, 236, 255},
                                         {226, 235, 207, 255}};
        const int wt = std::clamp(key.Int("water", 0), 0, 3);
        const Rgba c = Water[wt];
        const auto dim = [&](double f) {
            return Rgba{static_cast<uint8_t>(c.r * f), static_cast<uint8_t>(c.g * f), static_cast<uint8_t>(c.b * f), 255};
        };
        out = Image(w, h);
        const double line = h * 0.52;
        draw::FillRoundRect(out, 0, 0, w, h, 14, dim(0.86));
        Image top(w, h);
        draw::FillRoundRect(top, 0, 0, w, h, 14, c);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const double wave = line + 2.5 * std::sin(x / 9.0);
                if (y < wave)
                    std::copy(top.At(x, y), top.At(x, y) + 4, out.At(x, y));
                else if (y < wave + 2 && out.At(x, y)[3]) {
                    const Rgba d = theme::Draw(dim(0.72));
                    out.At(x, y)[0] = d.r, out.At(x, y)[1] = d.g, out.At(x, y)[2] = d.b;
                }
            }
        if (key.Int("bare", 0))
            return true;
        Image sil;
        const bool full = key.Int("full", 0) != 0;
        const int sw = std::max(8, full ? w - 20 : static_cast<int>(w * 0.6)),
                  sh = std::max(8, full ? h - 12 : static_cast<int>(h * 0.84));
        if (Pic(art, num(3), num(4), sw, sh, 512, sil))
            draw::PasteC(out, sil, w / 2.0, h / 2.0);
        return true;
    }
    if (piece == "oval") {
        out = Image(w, h);
        const double ew = std::clamp(key.Int("ew", w), 2, w) / 2.0, eh = std::clamp(key.Int("eh", h), 2, h) / 2.0;
        shape::Shape(out, 1, theme::Mode() ? shape::C(207, 211, 242) : shape::C(95, 107, 120),
                     [&](double x, double y) { return shape::Ellipse(x, y, w / 2.0, h / 2.0, ew, eh); });
        return true;
    }
    if (piece == "now") {
        out = Image(w, h);
        draw::FillRoundRect(out, 0, 0, w, h, w / 2.0, Paper);
        draw::FillRoundRect(out, 2, 2, w - 2, h - 2, w / 2.0 - 2, {214, 64, 52, 255});
        return true;
    }
    return false;
}

}
