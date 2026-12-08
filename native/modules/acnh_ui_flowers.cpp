// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Pieces of the flowers page: ui/flow/<piece>.
//   card?on        a step's card with its three plates, plus and arrow
//   pic/<id>?w&h   a picked flower, with a light rim on the night themes
//   fade/<id>?w&h  a picked flower the island does not have: pale and nearly grey
//   bag, step      marks of a flower with hidden genes: from a seed bag, from the step whose number stands on it
//   tick           already bred
//   arrow?w        the bank's long arrow alone (v5 pairs to try)

#include "acnh_flower_tone.h"
#include "acnh_shape.h"
#include "acnh_game_icons.h"
#include "acnh_ui_art.h"
#include "acnh_ui_prims.h"
#include "acnh_ui_theme.h"
#include "acnh_draw.h"
#include "acnh_catalog.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace acnh {

using namespace shape;

namespace {

void Card(Art& art, Image& out, bool on) { // 864 x 146, the places are the drawing's
    draw::Paste(out, ui::Card(art, out.w, out.h, C(226, 211, 166), 26), 0, 0);
    draw::Paste(out, ui::Card(art, out.w - 4, out.h - 4, C(253, 251, 235), 24), 2, 2);
    for (size_t i = 3; !on && i < out.rgba.size(); i += 4) // not possible yet: the card steps back
        out.rgba[i] = static_cast<uint8_t>(out.rgba[i] * 204 / 255);
    const Image disc = draw::CropAlpha(art.Tex("LPocketBtn", "Maru128_00^s"), 128);
    for (const double cx : {85.0, 269.0, 509.0}) {
        draw::PasteC(out, draw::MaskTint(draw::Resize(disc, 114, 114), C(226, 211, 166)), cx, 73);
        draw::PasteC(out, draw::MaskTint(draw::Resize(disc, 110, 110), C(246, 236, 210)), cx, 73);
    }
    // the game's plus sign and the long arrow of its bank; dark ink turns light at night
    const bool night = theme::Mode() != 0;
    const Rgba ink = night ? C(214, 206, 180) : C(122, 106, 80), gold = night ? C(214, 154, 82) : C(189, 127, 54);
    const theme::Scope raw{0};
    if (const Image plus = gameicons::From(art).text("parkext", "", 38, ink); !plus.Empty())
        draw::PasteC(out, draw::Fit(plus, 30, 30), 177, 73);
    if (const Image arrow = draw::CropAlpha(art.Tex("SwkbdTextAreaInputBankPoki", "MenuMobileBankPokiArrowLong^s")); !arrow.Empty())
        draw::PasteC(out, draw::MaskTint(draw::Fit(arrow, 78, 40), gold), 389, 73);
}

void Bag(Image& out, double k) { // in a field of 46
    const auto bag = [](double x, double y, double more) {
        return std::min(Box(x, y, 9 - more, 13 - more, 37 + more, 43 + more, 4 + more),
                        Box(x, y, 7 - more, 3 - more, 39 + more, 14 + more, 3 + more));
    };
    Shape(out, k, C(255, 255, 250), [&](double x, double y) { return bag(x, y, 2.6); });
    Shape(out, k, C(214, 160, 88), [](double x, double y) { return Box(x, y, 9, 10, 37, 43, 4); });
    Shape(out, k, C(241, 206, 142), [](double x, double y) { return Box(x, y, 9, 10, 37, 40, 4); });
    Shape(out, k, C(176, 118, 56), [](double x, double y) { return Box(x, y, 7, 3, 39, 14, 3); });
    Shape(out, k, C(94, 160, 84), [](double x, double y) { // the stem and its leaf
        return std::min(Seg(x, y, 23, 29, 23, 38, 1.3), Ellipse(x, y, 27, 35, 4, 2));
    });
    Shape(out, k, C(226, 78, 60), [](double x, double y) {
        double d = 1e9;
        for (int i = 0; i < 5; ++i) {
            const double a = 6.2831853 * i / 5 - 1.5707963;
            d = std::min(d, Circle(x, y, 23 + 4.6 * std::cos(a), 24 + 4.6 * std::sin(a), 3.4));
        }
        return d;
    });
    Shape(out, k, C(255, 224, 110), [](double x, double y) { return Circle(x, y, 23, 24, 2.6); });
}

double Line(double x, double y, std::initializer_list<double> p, double r) { // x, y, x, y ...
    double d = 1e9;
    for (const double* q = p.begin(); q + 3 < p.end(); q += 2)
        d = std::min(d, Seg(x, y, q[0], q[1], q[2], q[3], r));
    return d;
}

double Digit(int n, double x, double y, double r) { // in a field of 10 x 16
    const auto ring = [&](double cy, double rx, double ry) { return std::abs(Ellipse(x, y, 5, cy, rx, ry)) - r; };
    switch (n) {
    case 0: return ring(8, 4.6, 8);
    case 1: return Line(x, y, {2.2, 2.8, 6, 0, 6, 16}, r);
    case 2: return Line(x, y, {0.8, 3.6, 2.4, 0.9, 5, 0, 7.8, 1.1, 8.9, 4, 7.8, 7, 1, 16, 9.4, 16}, r);
    case 3: return Line(x, y, {1, 1.6, 4.4, 0, 7.6, 1.2, 8.4, 4, 7.2, 6.6, 4.4, 7.6, 7.8, 8.8, 9, 11.6, 8, 14.6, 4.8, 16, 0.8, 14.4}, r);
    case 4: return Line(x, y, {7, 16, 7, 0, 0.4, 11.4, 10, 11.4}, r);
    case 5: return Line(x, y, {8.6, 0, 1.8, 0, 1.2, 7.2, 5, 6.4, 8, 7.8, 9, 11, 7.8, 14.6, 4.6, 16, 0.8, 14.4}, r);
    case 6: return std::min(ring(11.2, 4.4, 4.8), Line(x, y, {7.6, 0, 3, 5, 0.8, 10}, r));
    case 7: return Line(x, y, {0.8, 0, 9.2, 0, 3.8, 16}, r);
    case 8: return std::min(ring(4, 3.7, 4), ring(12, 4.4, 4));
    default: return std::min(ring(4.8, 4.4, 4.8), Line(x, y, {9.2, 6, 7, 11, 2.4, 16}, r));
    }
}

} // namespace

bool BuildFlowerArt(Art& art, const ArtKey& key, const std::string& piece, int id, Image& out) {
    const int s = std::clamp(static_cast<int>(key.Num("s", 46)), 8, 200);
    if (piece == "card") {
        out = Image(864, 146);
        Card(art, out, key.Num("on", 1) > 0);
        return true;
    }
    if (piece == "pic" || piece == "fade") {
        if (id <= 0 || id > 0xFFFF)
            return false;
        for (const auto& name : art.Cat().ItemIcons(static_cast<uint16_t>(id), false))
            if (out = art.ModelIcon(name); !out.Empty())
                break;
        if (out.Empty())
            return false;
        if (key.Num("crop", 0) > 0) // v5 pairs and goal: the flower itself fills the tile, not the icon's empty margin
            out = draw::CropAlpha(out);
        out = draw::SizeTo(out, 0, key.Num("w", 84), key.Num("h", 84));
        flowers::Tone(out.rgba.data(), out.w, out.h, piece == "fade", theme::Mode() > 0);
        return true;
    }
    if (piece == "arrow") { // v5 pairs: the bank's long arrow alone, w wide, in the page's second ink
        const Image arrow = draw::CropAlpha(art.Tex("SwkbdTextAreaInputBankPoki", "MenuMobileBankPokiArrowLong^s"));
        if (arrow.Empty())
            return false;
        const int w = std::clamp(static_cast<int>(key.Num("w", 40)), 8, 200);
        const int h = std::max(1, static_cast<int>(std::lround(static_cast<double>(w) * arrow.h / arrow.w)));
        const Rgba ink = theme::Mode() != 0 ? C(214, 206, 180) : C(107, 90, 62);
        const theme::Scope raw{0};
        out = draw::MaskTint(draw::Resize(arrow, w, h), ink);
        return true;
    }
    if (piece == "bag") {
        out = Image(s, s);
        Bag(out, s / 46.0);
        return true;
    }
    if (piece == "step" || piece == "tick") { // a disc with a light rim
        out = Image(s, s);
        const double k = s / 42.0;
        const bool tick = piece == "tick";
        Shape(out, k, C(255, 255, 250), [](double x, double y) { return Circle(x, y, 21, 21, 20.5); });
        Shape(out, k, tick ? C(63, 158, 104) : C(189, 127, 54), [](double x, double y) { return Circle(x, y, 21, 21, 17.5); });
        if (tick)
            Shape(out, k, C(255, 255, 250), [](double x, double y) {
                return std::min(Seg(x, y, 13, 21.5, 19, 27.5, 2.5), Seg(x, y, 19, 27.5, 29.5, 15.5, 2.5));
            });
        const int n = std::clamp(static_cast<int>(key.Num("n", 1)), 0, 99);
        if (!tick)
            Shape(out, k, C(255, 255, 250), [&](double x, double y) {
                return n < 10 ? Digit(n, x - 16, y - 13, 1.7)
                              : std::min(Digit(n / 10, x - 8.8, y - 13, 1.6), Digit(n % 10, x - 22.4, y - 13, 1.6));
            });
        return true;
    }
    return false;
}

} // namespace acnh
