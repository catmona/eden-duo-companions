// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Critters page: the ruled sheet, its critters and the active hours bar (ui/crit/<piece>).
//   ui/crit/rule?w&h          one cell of the sheet: a 1 px line all round, so joined cells share one
//   ui/crit/sheet?w&h         the paper under the cells with the frame that closes the sheet
//   ui/crit/sel?w&h           the selected cell: light fill, dark rounded frame inside the cell
//   ui/crit/pic/<k>/<uid>?w&h&icon&shade  the critter cropped to its drawing and as large as the box
//                             allows, at most as in its whole icon `icon` px wide; shade 1 / 2: not
//                             caught yet, a flat shape (in the sheet / in the card)
//   ui/crit/card/<k>?w&h      the selected critter's card: the field of its picture and a dashed rule
//   ui/crit/pin?s             a place
//   ui/crit/shadow/<n>?w&h&on&sea  a shadow in the water, 0 - 5 tiny to huge, 6 long, 7 with a fin; on:
//                             the tile of the critter's own; sea: the round ones of the sea floor
//   ui/crit/wx?s&on           the disc under a weather, on = the critter comes out in it
//   ui/crit/no?s              the stroke over a weather it does not come out in
//   ui/crit/ring?w&h&c        an open capsule (the current month)
//   ui/crit/hours?m&w&h       the 0 - 24 bar; bit n of m (hex) = active from n to n + 1
//   ui/crit/now?w&h           the marker of the current time
//   ui/crit/wpic/<k>/<uid>?w&h&water  v5: the critter's flat sand shape on its water (0 river, 1 pond,
//                             2 sea, 3 land), the light above and a wave line below; bare=1 the water alone
//   ui/crit/oval?w&h&ew&eh    v5: a shadow's size, one flat ellipse ew x eh centred on w x h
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

/// The critter's menu icon without its empty border, as large as in a whole icon `icon` px wide, less
/// when that does not fit w x h. Centred.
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

void Hours(uint32_t mask, int w, int h, Image& out) {
    const double cap = 12, step = (w - 2 * cap) / 24;
    out = Image(w, h);
    draw::FillRoundRect(out, 0, 0, w, h, h / 2.0, {176, 154, 100, 255});
    draw::FillRoundRect(out, 2, 2, w - 2, h - 2, h / 2.0 - 2, {240, 230, 196, 255});
    for (int t = 1; t < 8; ++t) // a tick every three hours
        draw::FillRect(out, cap + t * 3 * step - 1, 8, cap + t * 3 * step + 1, h - 8, Line);
    for (int a = 0; a < 24;) {
        if (!((mask >> a) & 1)) {
            ++a;
            continue;
        }
        int b = a;
        while (b < 24 && ((mask >> b) & 1))
            ++b;
        // a run that starts or ends at midnight fills the round end of the track
        const double x0 = a == 0 ? 4 : cap + a * step, x1 = b == 24 ? w - 4 : cap + b * step;
        draw::FillRoundRect(out, x0, 4, x1, h - 4, (h - 8) / 2.0, {111, 174, 72, 255});
        a = b;
    }
}

/// A flat shape of one colour with the picture's outline.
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
    for (double x = 222; x + 10 <= w - 18; x += 18) // 10 px strokes, 8 px apart
        draw::FillRoundRect(out, x, 67, x + 10, 70, 1.5, {203, 185, 141, 255});
}

/// Seen from above: a body and a tail, in the middle of w x h.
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
        if (sea) // a shadow on the sea floor has no tail
            return shape::Ellipse(x, y, w / 2.0, cy, l * 0.42, l * 0.30);
        double d = std::min(shape::Ellipse(x, y, x0 + 0.42 * l, cy, 0.42 * l, t / 2),
                            shape::Tri(x, y, x0 + 0.72 * l, cy, x0 + l, cy - 0.42 * t, x0 + l, cy + 0.42 * t));
        if (n == 7) // the fin above the water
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
} // namespace

bool BuildCritterArt(Art& art, const ArtKey& key, const std::string& piece, Image& out) {
    const auto num = [&](size_t i) {
        return i < key.parts.size() ? std::atoi(std::string{key.parts[i]}.c_str()) : -1;
    };
    const int w = key.Int("w", 142), h = key.Int("h", 112);
    if (piece == "pic") {
        const int shade = key.Int("shade", 0);
        const double in = shade == 2 ? .62 : 1; // room for the ring
        if (!Pic(art, num(3), num(4), std::lround(w * in), std::lround(h * in), key.Int("icon", 131), out))
            return false;
        if (shade)
            Shade(out, theme::Mode()  ? Rgba{159, 178, 186, static_cast<uint8_t>(shade == 1 ? 120 : 190)}
                       : shade == 1 ? Rgba{112, 106, 88, 88}
                                    : Rgba{107, 107, 107, 158});
        if (shade == 2) { // the book's dashed ring round the shadow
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
        Hours(static_cast<uint32_t>(std::strtoul(key.Str("m", "0").c_str(), nullptr, 16)), w, h, out);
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
    if (piece == "ring") { // the capsule minus its inside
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
        for (int y = 0; y < h; ++y) // the light above the wave line
            for (int x = 0; x < w; ++x) {
                const double wave = line + 2.5 * std::sin(x / 9.0);
                if (y < wave)
                    std::copy(top.At(x, y), top.At(x, y) + 4, out.At(x, y));
                else if (y < wave + 2 && out.At(x, y)[3]) { // the wave line
                    const Rgba d = dim(0.72);
                    out.At(x, y)[0] = d.r, out.At(x, y)[1] = d.g, out.At(x, y)[2] = d.b;
                }
            }
        if (key.Int("bare", 0)) // bare=1: the water alone, a backdrop for an item picture drawn over it (shops2)
            return true;
        Image sil;
        // the mock's shape (mocks/p3/cpedia.png): about 58 x 35 in a 180 x 70 tile, the water showing round it; at
        // w - 20 x h - 12 it filled the tile and the rows read as blank sand tiles (shots1, Dec 7). full=1 (the catch
        // card) keeps the large picture
        const bool full = key.Int("full", 0) != 0;
        const int sw = std::max(8, full ? w - 20 : static_cast<int>(w * 0.38)),
                  sh = std::max(8, full ? h - 12 : static_cast<int>(h * 0.52));
        if (Pic(art, num(3), num(4), sw, sh, 512, sil)) {
            if (!key.Int("full", 0)) // full=1: the critter in its own colours (the catch card)
                Shade(sil, theme::Mode() ? Rgba{190, 182, 160, 255} : Rgba{214, 200, 162, 255});
            draw::PasteC(out, sil, w / 2.0, h / 2.0);
        }
        return true;
    }
    if (piece == "oval") {
        // the ellipse (ew x eh, the game's shadow size) centred on a fixed w x h canvas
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

} // namespace acnh
