// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Pieces of the turnips page: ui/turn/<piece>, made of the game's own pictures read through art.Tex at run time.
// Bars and ranges change their height on the page, so they are small pictures that are stretched, tiled or
// capped there (h/patch_turn.py places them). Without a picture the drawn piece of the same key stands in.

#include "acnh_draw.h"
#include "acnh_shape.h"
#include "acnh_ui_art.h"
#include "acnh_ui_prims.h"
#include "acnh_ui_theme.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace acnh {

using namespace shape;

namespace {

constexpr Rgba Edge = C(141, 187, 157); // the dashed border of a range
constexpr double Dash = 13, DashOn = 8;
constexpr int Period = 13, On = 8;
// the seven bars of a pattern card, of the chart's height: fluctuating, small spike, large spike, decreasing
constexpr double Seven[4][7] = {{.3, .25, .45, .75, 1, .6, .28},
                                {.45, .38, .32, .55, .72, .55, .35},
                                {.8, .95, .5, .38, .85, .6, .4},
                                {.92, .82, .72, .62, .52, .42, .32}};

/// A game picture in one colour of the look (`c` through theme::Draw); empty without it.
Image Mask(Art& art, const char* layout, const char* tex, Rgba c, bool fill = false) {
    const Image t = art.Tex(layout, tex);
    if (t.Empty())
        return t;
    c = fill ? theme::Fill(c) : theme::Draw(c);
    const theme::Scope raw{0};
    return draw::MaskTint(draw::CropAlpha(t), c);
}

/// The game's round button shape (LPocketBtn Maru128_00^s) as a w x h box with corners r.
Image Round(Art& art, double w, double h, double r, Rgba c, bool fill = false) {
    const Image d = Mask(art, "LPocketBtn", "Maru128_00^s", c, fill);
    if (d.Empty())
        return d;
    return draw::Nine(d, std::min(d.w, d.h) / 2 - 1, w, h, std::min({r, w / 2, h / 2}));
}

void Stretch(Image& out, const Image& img, double x, double y, double w, double h) {
    draw::Paste(out, draw::Resize(img, std::max(1, static_cast<int>(std::lround(w))), std::max(1, static_cast<int>(std::lround(h)))), x, y);
}

/// A bar of the chart, round at the top only; with t > 0 an edge in e that is open at the foot.
Image Bar(Art& art, int w, int h, Rgba c, double t, Rgba e) {
    Image out(w, h);
    if (t > 0) {
        const Image o = Round(art, w, h + 20, 10, e);
        if (o.Empty())
            return o;
        draw::Paste(out, o, 0, 0);
    }
    const Image in = Round(art, w - 2 * t, h + 20, 10 - t, c);
    if (in.Empty())
        return in;
    draw::Paste(out, in, t, t);
    return out;
}

/// The dashed side of a range (LBtnListShopBridgeSlopeBtn MapLineDot^s).
Image SideDot(Art& art) {
    return Mask(art, "LBtnListShopBridgeSlopeBtn", "MapLineDot^s", Edge);
}

bool Game(Art& art, const ArtKey& key, const std::string& n, Image& out) {
    const int w = key.Int("w", 0), h = key.Int("h", 0), s = key.Int("s", 0);
    if (n == "empty") { // no turnips with you: the game's grey turnip in a cream disc
        const int d = s > 0 ? s : 88;
        const Image ring = Round(art, d, d, d / 2.0, C(226, 211, 166), true), in = Round(art, d - 4, d - 4, d / 2.0 - 2, C(247, 238, 212), true);
        const Image kabu = Mask(art, "SwkbdTextAreaKaburiba", "IconKabu^w", C(185, 171, 134));
        if (ring.Empty() || in.Empty() || kabu.Empty())
            return false;
        out = Image(d, d);
        draw::Paste(out, ring, 0, 0);
        draw::Paste(out, in, 2, 2);
        draw::PasteC(out, draw::Fit(kabu, d * 56.0 / 88, d * 56.0 / 88), d / 2.0, d / 2.0);
        return true;
    }
    if (w <= 0 || h <= 0)
        return false;
    if (n == "plate") { // the sell box's name: the game's name plate, left in a canvas cw wide
        const int cw = std::max(w, key.Int("cw", w));
        const Image mask = ui::NamePlateMask(art, w, h);
        if (mask.Empty())
            return false;
        const Rgba c = theme::Fill(key.Col("c", C(223, 233, 214)));
        const theme::Scope raw{0};
        out = Image(cw, h);
        draw::Paste(out, draw::MaskTint(mask, c), 0, 0);
        return true;
    }
    if (n == "sw") { // a switch: the track is pressed, so it has the stripe; a cream knob with its edge
        const bool yes = key.Num("on", 0) > 0;
        const Image track = Round(art, w, h, h / 2.0, yes ? C(47, 122, 94) : C(201, 185, 140), true);
        const Image ring = Round(art, h - 4, h - 4, h / 2.0 - 2, C(226, 211, 166), true);
        const Image knob = Round(art, h - 8, h - 8, h / 2.0 - 4, C(254, 251, 234), true);
        if (track.Empty() || ring.Empty() || knob.Empty())
            return false;
        out = Image(w, h);
        draw::Paste(out, track, 0, 0);
        ui::ButtonStripe(art, out);
        const int x = yes ? w - h : 0;
        draw::Paste(out, ring, x + 2, 2);
        draw::Paste(out, knob, x + 4, 4);
        return true;
    }
    if (n == "dots") { // the chart's grid: the game's dotted line, along the longer side
        const Image t = art.Tex("LRecipeMaterial", "WorkBenchDotLine^s");
        if (t.Empty())
            return false;
        const int len = std::max(w, h), thick = std::min(w, h);
        const Rgba c = theme::Draw(key.Col("c", C(208, 187, 138)));
        const theme::Scope raw{0};
        Image line = draw::MaskTint(draw::Tile(len, t.h, t), c);
        if (thick != t.h)
            line = draw::Resize(line, len, thick);
        out = w >= h ? line : draw::Rotate90(line);
        return true;
    }
    if (n == "dash") { // the recipes' long dashes, one every 20 px
        // pages13 (r4 turnips night: Daisy Mae's line was dark brown on purple, barely seen): on the night grounds
        // the dashes are her light gold, drawn as is (over 3:1 on the dark and AMOLED cards)
        const bool dark = theme::Mode() != 0;
        const theme::Scope raw{dark ? 0 : theme::Mode()};
        const Image t = Mask(art, "KitchenInfo", "WorkBenchDotLineBold^s", dark ? C(240, 198, 110) : key.Col("c", C(203, 185, 140)));
        if (t.Empty())
            return false;
        const Image ink = draw::CropAlpha(t, 140); // five dashes
        const int len = std::max(w, h), thick = std::min(w, h);
        const Image line = draw::Tile(len, thick, draw::Resize(draw::Crop(ink, 0, 0, t.w / 5, ink.h), 20, thick));
        out = w >= h ? line : draw::Rotate90(line);
        return true;
    }
    if (n == "bar") {
        out = Bar(art, w, h, key.Col("c", C(253, 251, 235)), key.Num("t", 0), key.Col("e", Edge));
        return !out.Empty();
    }
    if (n == "pat") { // a pattern card: seven small bars of the chart; a = their cover in percent
        const int k = std::clamp(static_cast<int>(key.Num("k", 0)), 0, 3);
        const double z = h / 82.0, a = std::clamp(key.Num("a", 100), 0.0, 100.0) / 100;
        // cream bars sit on the chosen (green) card: in dark and AMOLED they stay light, as text on it
        const int mode = theme::Mode();
        Rgba bc = key.Col("c", C(75, 164, 130));
        const bool cream = mode && bc.r > 240 && bc.g > 240 && bc.b > 220;
        if (cream)
            bc = mode == 2 ? C(247, 239, 210) : C(251, 243, 213);
        const theme::Scope keep{cream ? 0 : mode};
        out = Image(w, h);
        for (int j = 0; j < 7; ++j) {
            const int bh = std::max(2, static_cast<int>(std::lround(74 * z * Seven[k][j])));
            Image b = Bar(art, static_cast<int>(std::lround(16 * z)), bh, bc, 0, Edge);
            if (b.Empty())
                return false;
            for (size_t i = 3; i < b.rgba.size(); i += 4)
                b.rgba[i] = static_cast<uint8_t>(std::lround(b.rgba[i] * a));
            draw::Paste(out, b, std::lround((w - 136 * z) / 2 + j * 20 * z), h - 2 * z - bh);
        }
        return true;
    }
    const Image dot = SideDot(art);
    if (dot.Empty())
        return false;
    if (n == "range") { // a guessed range: the game's stripe inside both dashed sides; tiled upwards
        const Image t = art.Tex("LPocketBtn", "DeviceAppPattern04^r");
        if (t.Empty())
            return false;
        const Image s = draw::Resize(t, 32, 32);
        int lo = 255, hi = 0;
        for (size_t i = 0; i + 3 < s.rgba.size(); i += 4)
            lo = std::min<int>(lo, s.rgba[i]), hi = std::max<int>(hi, s.rgba[i]);
        Rgba l = theme::Fill(C(228, 239, 217)), dk = theme::Fill(C(195, 220, 192));
        if (const int mode = theme::Mode()) { // the guessed range stays a readable green on the night grounds (3:1)
            l = mode == 2 ? C(0x2e, 0x6f, 0x58) : C(0x3d, 0x8a, 0x6c);
            dk = mode == 2 ? C(0x26, 0x5f, 0x4a) : C(0x34, 0x7a, 0x60);
        }
        out = Image(w, h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const double v = (s.At(x % 32, y % 32)[0] - lo) / (hi - lo + 1e-6);
                uint8_t* q = out.At(x, y);
                q[0] = static_cast<uint8_t>(std::lround(l.r + (dk.r - l.r) * v));
                q[1] = static_cast<uint8_t>(std::lround(l.g + (dk.g - l.g) * v));
                q[2] = static_cast<uint8_t>(std::lround(l.b + (dk.b - l.b) * v));
                q[3] = 255;
            }
        const Image up = draw::Rotate90(dot);
        for (int y = 0; y < h; y += Period) {
            Stretch(out, up, 0, y + (Period - On) / 2, 3, On);
            Stretch(out, up, w - 3, y + (Period - On) / 2, 3, On);
        }
        return true;
    }
    if (n == "cap") { // the round end of a range: card colour outside the corners, the dashed edge
        const Image hole = Round(art, w, h + 40, 10, Edge), in = Round(art, w - 6, h + 34, 7, Edge);
        if (hole.Empty() || in.Empty())
            return false;
        out = Image(w, h);
        const Rgba card = theme::Draw(key.Col("c", C(253, 251, 235))), line = theme::Draw(Edge);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int a = hole.At(x, y)[3], b = x >= 3 && x < w - 3 && y >= 3 ? in.At(x - 3, y - 3)[3] : 0;
                const bool corner = x < 10 || x >= w - 10;
                const int ring = corner ? std::max(0, a - b) : 0, sum = 255 - a + ring;
                uint8_t* q = out.At(x, y);
                q[0] = static_cast<uint8_t>(sum ? (card.r * (255 - a) + line.r * ring) / sum : line.r);
                q[1] = static_cast<uint8_t>(sum ? (card.g * (255 - a) + line.g * ring) / sum : line.g);
                q[2] = static_cast<uint8_t>(sum ? (card.b * (255 - a) + line.b * ring) / sum : line.b);
                q[3] = static_cast<uint8_t>(std::min(255, sum));
            }
        for (double x = w / 2.0 - Period * std::floor((w / 2.0 - 10 - On / 2.0) / Period); x + On / 2.0 <= w - 10; x += Period)
            Stretch(out, dot, std::lround(x - On / 2.0), 0, On, 3);
        if (key.Num("b", 0) > 0)
            out = draw::FlipV(out);
        return true;
    }
    return false;
}

void Pattern(Image& out, int kind, Rgba col) { // drawn stand-in: the week's line in a field of 46 x 32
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

bool BuildTurnipArt(Art& art, const ArtKey& key, const std::string& piece, Image& out) {
    if (Game(art, key, piece, out))
        return true;
    // drawn stand-ins, without the game's pictures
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
        Shape(out, 1, C(195, 220, 192), [](double x, double y) { // a stripe is 13 px wide along x
            return (std::abs(std::fmod(x + y, 2 * Dash) - Dash) - Dash / 2) * 0.707;
        });
        Shape(out, 1, Edge, [&](double x, double y) {
            return std::max(std::min(x, w - x) - 3, std::abs(std::fmod(y, Dash) - Dash / 2) - DashOn / 2);
        });
        return true;
    }
    if (piece == "cap") {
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
    if (piece == "sw") {
        out = Image(w, h);
        const bool on = key.Num("on", 0) > 0;
        const double r = h / 2.0, cx = on ? w - r : r;
        Shape(out, 1, on ? C(47, 122, 94) : C(201, 185, 140),
              [&](double x, double y) { return Box(x, y, 0, 0, w, h, r); });
        Shape(out, 1, C(254, 251, 234), [&](double x, double y) { return Circle(x, y, cx, r, r - 4); });
        return true;
    }
    return false;
}

} // namespace acnh
