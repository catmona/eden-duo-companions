// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ui/cal/<piece>: the calendar page's own pieces.
//   cell?k&w&h   a day cell, 102 x 148, no edge of its own (k 0 weekday, 1 Sunday, 2 Saturday)
//   box?w&h&r&c&e&t   a flat rounded box, edge colour e, t px thick
//   plate?k&w&h  the side panel's picture field (k 1 = birthday, pink)
//   dash?w       the game's dashed line (KitchenInfo WorkBenchDotLineBold^s), 3 px high
//   x?s          remove button: the striped cream disc with a cross of ui/pockets/close
//   party, bells, fossil, calm ?s   small pictures

#include "acnh_game_icons.h"
#include "acnh_shape.h"
#include "acnh_ui_art.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace acnh {

using namespace shape;

namespace {

constexpr Rgba Ink = C(50, 38, 26), White = C(255, 255, 255);

void Frame(Image& out, double w, double h, double r, double t, Rgba edge, Rgba fill) {
    if (t > 0)
        Shape(out, 1, edge, [&](double x, double y) { return Box(x, y, 0, 0, w, h, r); });
    Shape(out, 1, fill, [&](double x, double y) { return Box(x, y, t, t, w - t, h - t, std::max(r - t, 0.0)); });
}

void Party(Image& out, double k) { // a popper with confetti
    Shape(out, k, Ink, [](double x, double y) { return Tri(x, y, 34, 40, 62, 68, 8, 94) - 3; });
    Shape(out, k, C(247, 180, 44), [](double x, double y) { return Tri(x, y, 34, 40, 62, 68, 8, 94); });
    Shape(out, k, C(230, 91, 75), [](double x, double y) {
        return std::max(Tri(x, y, 34, 40, 62, 68, 8, 94), std::abs(x - y + 38) - 5);
    });
    Shape(out, k, C(255, 244, 214), [](double x, double y) { return Seg(x, y, 35, 41, 61, 67, 4); });
    constexpr struct {
        double x, y, r;
        Rgba c;
    } dots[] = {{48, 14, 6, C(230, 91, 75)},  {70, 26, 6.5, C(79, 159, 224)}, {88, 46, 6, C(75, 164, 130)},
                {86, 14, 5, C(247, 180, 44)}, {66, 46, 5, C(247, 180, 44)},   {90, 74, 5, C(230, 91, 75)},
                {26, 24, 5, C(75, 164, 130)}};
    for (const auto& d : dots)
        Shape(out, k, d.c, [&](double x, double y) { return Circle(x, y, d.x, d.y, d.r); });
}

void Bells(Image& out, double k) { // a full money bag
    const auto bag = [](double x, double y) {
        return std::min(Ellipse(x, y, 50, 64, 33, 28), Tri(x, y, 50, 22, 74, 58, 26, 58) - 3);
    };
    const auto frill = [](double x, double y) { return Tri(x, y, 32, 12, 68, 12, 50, 40) - 3; };
    Shape(out, k, C(128, 92, 44), [&](double x, double y) { return std::min(bag(x, y), frill(x, y)) - 3; });
    Shape(out, k, C(246, 232, 190), [&](double x, double y) { return std::min(bag(x, y), frill(x, y)); });
    Shape(out, k, C(214, 110, 52), [](double x, double y) { return Seg(x, y, 40, 33, 60, 33, 4); });
    Shape(out, k, C(236, 176, 40), [](double x, double y) { return Circle(x, y, 50, 65, 15); });
    Shape(out, k, C(255, 226, 120), [](double x, double y) { return Circle(x, y, 50, 65, 10); });
}

void Fossil(Image& out, double k) { // an ammonite
    Shape(out, k, C(96, 72, 48), [](double x, double y) { return Circle(x, y, 50, 50, 43); });
    Shape(out, k, C(206, 178, 134), [](double x, double y) { return Circle(x, y, 50, 50, 39); });
    Shape(out, k, C(132, 100, 66), [](double x, double y) {
        const double r = std::hypot(x - 50, y - 50), t = std::atan2(y - 50, x - 50) / 6.2831853;
        const double turn = r / 13 - t;
        return std::max(std::abs(turn - std::round(turn)) * 13 - 2.4, r - 39);
    });
    for (int i = 0; i < 14; ++i) { // ribs on the outer turn
        const double a = i * 6.2831853 / 14;
        Shape(out, k, C(166, 134, 92), [&](double x, double y) {
            return Seg(x, y, 50 + 31 * std::cos(a), 50 + 31 * std::sin(a), 50 + 36 * std::cos(a),
                       50 + 36 * std::sin(a), 1.4);
        });
    }
}

void Calm(Image& out, double k) { // a warm cup
    const Rgba rim = C(122, 92, 60), cup = C(255, 250, 236);
    Shape(out, k, C(214, 190, 142), [](double x, double y) { return Ellipse(x, y, 47, 84, 36, 7); });
    const auto body = [](double x, double y) { return std::max(Box(x, y, 20, 20, 74, 82, 22), 42 - y); };
    const auto ear = [](double x, double y) { return std::abs(Circle(x, y, 75, 57, 11)) - 3; };
    Shape(out, k, rim, [&](double x, double y) { return std::min(body(x, y), ear(x, y)) - 3; });
    Shape(out, k, cup, [&](double x, double y) { return std::min(body(x, y), ear(x, y)); });
    Shape(out, k, C(150, 96, 52), [](double x, double y) { return Ellipse(x, y, 47, 44, 24, 4.5); });
    Shape(out, k, C(230, 91, 75), [](double x, double y) { // a heart
        return std::min({Circle(x, y, 42, 61, 5.5), Circle(x, y, 52, 61, 5.5), Tri(x, y, 37.2, 63.6, 56.8, 63.6, 47, 74)});
    });
    for (const double cx : {38.0, 56.0})
        Shape(out, k, C(168, 178, 190), [&](double x, double y) {
            return std::max(std::abs(x - cx - 4 * std::sin(y / 4.2)) * 0.75 - 2, std::abs(y - 20) - 12);
        });
}

} // namespace

bool BuildCalendarArt(Art& art, const ArtKey& key, const std::string& piece, Image& out) {
    const double w = key.Num("w", 102), h = key.Num("h", 148);
    const int kind = static_cast<int>(key.Num("k", 0));
    if (piece == "cell") {
        out = Image(static_cast<int>(w), static_cast<int>(h));
        Frame(out, w, h, 16, 0, Ink,
              kind == 1   ? C(249, 238, 225)
              : kind == 2 ? C(234, 240, 243)
                          : C(244, 236, 213));
        return true;
    }
    if (piece == "box") {
        out = Image(static_cast<int>(w), static_cast<int>(h));
        Frame(out, w, h, key.Num("r", 16), key.Num("t", 0), key.Col("e", Ink), key.Col("c", White));
        return true;
    }
    if (piece == "plate") {
        constexpr Rgba fill[] = {C(223, 234, 246), C(251, 220, 216), C(253, 236, 196), C(224, 238, 220),
                                 C(235, 223, 199)};
        out = Image(static_cast<int>(w), static_cast<int>(h));
        Frame(out, w, h, 26, 0, Ink, fill[std::clamp(kind, 0, 4)]);
        return true;
    }
    if (piece == "dash") { // the game's dashes; drawn when the picture is missing
        out = gameicons::Dashes(gameicons::From(art), static_cast<int>(w), 3, 25, theme::Draw(C(184, 165, 108)));
        if (out.Empty()) {
            out = Image(static_cast<int>(w), 3);
            for (double at = 0; at + 13 <= w; at += 25)
                Shape(out, 1, C(184, 165, 108), [&](double x, double y) { return Box(x, y, at, 0, at + 13, 3, 1.5); });
        }
        return true;
    }
    const double s = key.Num("s", 72), k = s / 100;
    out = Image(static_cast<int>(s), static_cast<int>(s));
    if (piece == "x") {
        ArtKey close;
        if (ArtKey::Parse("ui/pockets/close?d=" + std::to_string(static_cast<int>(s)), close) &&
            gameicons::Build(gameicons::From(art), close, "pockets", "close", out) && !out.Empty())
            return true;
        out = Image(static_cast<int>(s), static_cast<int>(s));
        Shape(out, k, C(228, 213, 178), [](double x, double y) { return Circle(x, y, 50, 50, 49); });
        Shape(out, k, C(122, 106, 80), [](double x, double y) {
            return std::min(Seg(x, y, 33, 33, 67, 67, 6), Seg(x, y, 67, 33, 33, 67, 6));
        });
        return true;
    }
    if (piece == "party")
        return Party(out, k), true;
    if (piece == "bells")
        return Bells(out, k), true;
    if (piece == "fossil")
        return Fossil(out, k), true;
    if (piece == "calm")
        return Calm(out, k), true;
    return false;
}

} // namespace acnh
