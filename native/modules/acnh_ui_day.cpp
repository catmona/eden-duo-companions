// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Today page and daily checklist: the small pictures the game has no sharp copy of, drawn with
// analytic edge coverage (one sample per pixel) at the size the key asks for.
//   ui/today/wx/<type>?s&n   weather now: 0 clear, 1 sunny, 2 cloudy, 3 rain clouds, 4 rain,
//                            5 heavy rain (with a bolt), 6 snow, 7 heavy snow; n = 1 night (moon)
//                            sky = 1: on a disc of that sky, the symbol 3/4 of it
//   ui/day/sun?s&c, moon?s&c the bare symbol in one colour
//   ui/day/cake?s            a birthday cake
//   ui/day/bday?w&h&on       the birthday strip: a pink plate with a garland along its top edge;
//                            on = 1 gold, on the day itself
//   ui/day/page?s            a calendar page (the passport's registration date)
//   ui/day/note?s            a notepad with a pencil (the to-dos)
//   ui/day/open?d            the empty ring of an item that is still open
//   ui/day/tick?d            the tick of a done row: orange, a cream ring in an orange one
//   ui/day/plate?w&cw&h&c    a capsule w wide, left in a canvas cw wide: the header plate hugs its
//                            measured text while its widget keeps one rect
//   ui/day/slot?w&h&c        the dashed outline of a free place, no fill
//   ui/day/seam?w&h&r&t&c  a dashed rounded outline (18 on, 12 off), the catch card's inset border
//   ui/day/plus?d&c          a white disc with a plus in colour c
#include "acnh_draw.h"
#include "acnh_shape.h"
#include "acnh_types.h"
#include "acnh_ui_art.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace acnh {

using namespace shape;

namespace {
constexpr Rgba SunC = C(255, 206, 60), MoonC = C(255, 232, 150), White = C(255, 255, 250), Grey = C(178, 192, 204),
               GreyBack = C(138, 153, 168), Drop = C(134, 208, 248);

void Sun(Image& o, double k, double cx, double cy, double r, Rgba c0 = SunC) {
    Shape(o, k, c0, [&](double x, double y) {
        double d = Circle(x, y, cx, cy, r);
        for (int i = 0; i < 8; ++i) {
            const double a = i * 0.78539816, c = std::cos(a), s = std::sin(a);
            d = std::min(d, Seg(x, y, cx + c * r * 1.42, cy + s * r * 1.42, cx + c * r * 1.72, cy + s * r * 1.72,
                                r * 0.16));
        }
        return d;
    });
}
void Moon(Image& o, double k, double cx, double cy, double r, Rgba c0 = MoonC) {
    Shape(o, k, c0, [&](double x, double y) {
        return std::max(Circle(x, y, cx, cy, r), -Circle(x, y, cx + r * 0.52, cy - r * 0.36, r * 0.86));
    });
}
void Star(Image& o, double k, double cx, double cy, double r) { // four points
    Shape(o, k, MoonC, [&](double x, double y) {
        return (std::sqrt(std::abs(x - cx) / r) + std::sqrt(std::abs(y - cy) / r) - 1) * r * 0.5;
    });
}
/// A cloud 64 s units wide, its flat bottom at by.
void Cloud(Image& o, double k, double cx, double by, double s, Rgba c) {
    Shape(o, k, c, [&](double x, double y) {
        const double u = (x - cx) / s, v = (y - by) / s;
        return s * std::min({Circle(u, v, -18, -14, 14), Circle(u, v, 0, -25, 19), Circle(u, v, 18, -15, 15),
                             Box(u, v, -32, -24, 33, 0, 12)});
    });
}

bool Weather(int type, bool night, double s, Image& out) {
    if (type < 0 || type > 7)
        return false;
    out = Image(static_cast<int>(std::lround(s)), static_cast<int>(std::lround(s)));
    const double k = s / 100;
    const auto light = [&](double cx, double cy, double r) {
        if (night)
            Moon(out, k, cx, cy, r * 1.35);
        else
            Sun(out, k, cx, cy, r);
    };
    if (type == 0) {
        if (!night) {
            Sun(out, k, 50, 50, 26);
        } else {
            Moon(out, k, 44, 54, 34);
            Star(out, k, 74, 24, 13);
            Star(out, k, 88, 50, 8);
        }
        return true;
    }
    if (type == 1) {
        light(58, 40, 22);
        Cloud(out, k, 36, 88, 0.92, White);
        return true;
    }
    // under a closed sky a corner of the sun or moon shows; rain clouds, storm and blizzard hide it
    const bool dark = type == 3 || type == 5 || type == 7;
    const double by = type >= 4 ? 62 : 78;
    if (dark)
        Cloud(out, k, 64, by - 14, 0.95, GreyBack);
    else
        light(76, 26, 13);
    Cloud(out, k, dark ? 42 : 45, by, 1.2, dark ? Grey : White);
    if (type == 4 || type == 5) {
        const int n = type == 4 ? 3 : 4;
        for (int i = 0; i < n; ++i) {
            if (type == 5 && i == 2)
                continue; // the bolt's place
            const double x0 = (type == 4 ? 26 : 18) + i * 22, y0 = i % 2 ? 77 : 71;
            Shape(out, k, Drop, [&](double x, double y) { return Seg(x, y, x0, y0, x0 - 5, y0 + 16, 3.6); });
        }
        if (type == 5)
            Shape(out, k, SunC, [](double x, double y) {
                return std::min({Seg(x, y, 62, 56, 53, 75, 3.4), Seg(x, y, 53, 75, 65, 75, 3.0),
                                 Seg(x, y, 65, 75, 56, 95, 3.0)});
            });
    } else if (type >= 6) {
        const int n = type == 6 ? 3 : 5;
        for (int i = 0; i < n; ++i) {
            const double x0 = type == 6 ? 24 + i * 22 : 14 + i * 16, y0 = i % 2 ? 90 : 75;
            Shape(out, k, White, [&](double x, double y) {
                double d = 1e9;
                for (int a = 0; a < 3; ++a) {
                    const double c = std::cos(a * 1.0471976 + 0.5236), q = std::sin(a * 1.0471976 + 0.5236);
                    d = std::min(d, Seg(x, y, x0 - c * 6.5, y0 - q * 6.5, x0 + c * 6.5, y0 + q * 6.5, 1.6));
                }
                return d;
            });
        }
    }
    return true;
}

void Cake(double s, Image& out) {
    out = Image(static_cast<int>(std::lround(s)), static_cast<int>(std::lround(s)));
    const double k = s / 100;
    // a birthday present: red box, darker lid, yellow ribbon and bow, readable from 24 px
    Shape(out, k, C(226, 84, 70), [](double x, double y) { return Box(x, y, 10, 52, 90, 97, 8); });
    Shape(out, k, C(184, 52, 44), [](double x, double y) { return Box(x, y, 3, 32, 97, 57, 7); });
    Shape(out, k, C(255, 206, 60), [](double x, double y) { return Box(x, y, 41, 32, 59, 97, 1); });
    Shape(out, k, C(236, 160, 24), [](double x, double y) {
        return std::min(Circle(x, y, 30, 18, 16), Circle(x, y, 70, 18, 16));
    });
    Shape(out, k, C(255, 206, 60), [](double x, double y) { return Circle(x, y, 50, 24, 12); });
}

void Birthday(double w, double h, bool on, Image& out) {
    out = Image(static_cast<int>(w), static_cast<int>(h));
    const double r = 22;
    const auto plate = [=](double x, double y, double in) {
        return Box(x, y, in, in, w - in, h - in, r - in);
    };
    Shape(out, 1, on ? C(236, 172, 44) : C(240, 178, 166), [&](double x, double y) { return plate(x, y, 0); });
    Shape(out, 1, on ? C(255, 226, 132) : C(253, 224, 214), [&](double x, double y) { return plate(x, y, 2); });
    static constexpr Rgba Flag[5] = {C(240, 106, 96), C(255, 206, 60), C(92, 178, 120), C(98, 176, 226),
                                     C(240, 140, 60)};
    const int n = static_cast<int>((w - 2 * r) / 24);
    const double step = (w - 2 * r) / n;
    for (int c = 0; c < 5; ++c)
        Shape(out, 1, Flag[c], [&](double x, double y) {
            const int i = static_cast<int>(std::floor((x - r) / step));
            if (i < 0 || i >= n || i % 5 != c)
                return 1.0;
            const double u = std::abs(x - r - (i + 0.5) * step), v = y - 2;
            return std::max({-v, v - 10, u - 6.5 * (1 - v / 11)});
        });
}

void Page(double s, Image& out) {
    out = Image(static_cast<int>(s), static_cast<int>(s));
    const double k = s / 100;
    Shape(out, k, C(148, 120, 78), [](double x, double y) { return Box(x, y, 8, 14, 92, 94, 14); });
    Shape(out, k, C(255, 252, 238), [](double x, double y) { return Box(x, y, 15, 34, 85, 87, 8); });
    Shape(out, k, C(226, 84, 70),
          [](double x, double y) { return std::max(Box(x, y, 8, 14, 92, 94, 14), y - 36); });
    Shape(out, k, C(92, 70, 42), [](double x, double y) {
        return std::min(Seg(x, y, 32, 10, 32, 24, 5), Seg(x, y, 68, 10, 68, 24, 5));
    });
    Shape(out, k, C(94, 170, 96), [](double x, double y) {
        return std::min(Seg(x, y, 36, 62, 46, 72, 5.5), Seg(x, y, 46, 72, 65, 50, 5.5));
    });
}

void Note(double s, Image& out) {
    out = Image(static_cast<int>(s), static_cast<int>(s));
    const double k = s / 100;
    Shape(out, k, C(92, 142, 112), [](double x, double y) { return Box(x, y, 16, 8, 78, 94, 10); });
    Shape(out, k, C(255, 252, 238), [](double x, double y) { return Box(x, y, 22, 20, 72, 88, 5); });
    Shape(out, k, C(176, 160, 122), [](double x, double y) {
        return std::min({Seg(x, y, 32, 36, 62, 36, 2.8), Seg(x, y, 32, 52, 62, 52, 2.8),
                         Seg(x, y, 32, 68, 50, 68, 2.8)});
    });
    Shape(out, k, C(255, 250, 232), [](double x, double y) { return Seg(x, y, 58, 80, 88, 42, 11); });
    Shape(out, k, C(242, 170, 40), [](double x, double y) { return Seg(x, y, 62, 75, 88, 42, 7.5); });
    Shape(out, k, C(70, 52, 34), [](double x, double y) { return Seg(x, y, 56, 82, 59, 79, 4); });
}
} // namespace

bool BuildDayArt(const ArtKey& key, const std::string& piece, Image& out) {
    if (piece == "wx") {
        const int type = key.parts.size() > 3 ? std::atoi(key.parts[3].c_str()) : -1;
        const bool night = key.Flag("n");
        const double s = key.Num("s", 110);
        if (!key.Flag("sky"))
            return Weather(type, night, s, out);
        Image sym;
        if (!Weather(type, night, std::round(s * 0.75), sym))
            return false;
        out = Image(static_cast<int>(s), static_cast<int>(s));
        const Rgba sky = night ? C(62, 78, 126) : type <= 1 ? C(98, 186, 232) : type == 2 ? C(126, 182, 214) : C(112, 140, 164);
        Shape(out, 1, sky, [&](double x, double y) { return Circle(x, y, s / 2, s / 2, s / 2); });
        draw::Paste(out, sym, (out.w - sym.w) / 2, (out.h - sym.h) / 2);
        return true;
    }
    if (piece == "sun" || piece == "moon") {
        const double s = key.Num("s", 18);
        out = Image(static_cast<int>(s), static_cast<int>(s));
        if (piece == "sun")
            Sun(out, s / 100, 50, 50, 27, key.Col("c", SunC));
        else
            Moon(out, s / 100, 48, 52, 44, key.Col("c", MoonC));
        return true;
    }
    if (piece == "cake") {
        Cake(key.Num("s", 28), out);
        return true;
    }
    if (piece == "bday") {
        Birthday(key.Num("w", 556), key.Num("h", 66), key.Flag("on"), out);
        return true;
    }
    if (piece == "page" || piece == "note") {
        (piece == "page" ? Page : Note)(key.Num("s", 34), out);
        return true;
    }
    const double d = key.Num("d", 32), r = d / 2;
    if (piece == "open") {
        out = Image(static_cast<int>(d), static_cast<int>(d));
        Shape(out, 1, C(164, 140, 84), [&](double x, double y) { return Circle(x, y, r, r, r); });
        Shape(out, 1, C(255, 250, 232), [&](double x, double y) { return Circle(x, y, r, r, r * 0.8); });
        return true;
    }
    if (piece == "tick") {
        out = Image(static_cast<int>(d), static_cast<int>(d));
        const Rgba orange = C(232, 138, 45), cream = C(255, 251, 233);
        const double u = d / 40; // 30 px of orange, 3 of ring, 2 of outer ring a side
        Shape(out, 1, orange, [&](double x, double y) { return Circle(x, y, r, r, r); });
        Shape(out, 1, cream, [&](double x, double y) { return Circle(x, y, r, r, r - 2 * u); });
        Shape(out, 1, orange, [&](double x, double y) { return Circle(x, y, r, r, r - 5 * u); });
        Shape(out, 1, White, [&](double x, double y) {
            return std::min(Seg(x, y, r - 7 * u, r + 0.5 * u, r - 2 * u, r + 5.5 * u, 2.1 * u),
                            Seg(x, y, r - 2 * u, r + 5.5 * u, r + 7.5 * u, r - 5 * u, 2.1 * u));
        });
        return true;
    }
    if (piece == "plus") {
        out = Image(static_cast<int>(d), static_cast<int>(d));
        const double q = d * 0.22, t = d * 0.06;
        Shape(out, 1, White, [&](double x, double y) { return Circle(x, y, r, r, r); });
        Shape(out, 1, key.Col("c", C(200, 122, 30)), [&](double x, double y) {
            return std::min(Seg(x, y, r - q, r, r + q, r, t), Seg(x, y, r, r - q, r, r + q, t));
        });
        return true;
    }
    if (piece == "slot") {
        const double w = key.Num("w", 552), h = key.Num("h", 72), q = h / 2, arc = 3.14159265 * q;
        const double run = w - h, dash = (2 * run + 2 * arc) / std::round((2 * run + 2 * arc) / 22);
        out = Image(static_cast<int>(w), static_cast<int>(h));
        Shape(out, 1, key.Col("c", C(196, 172, 120)), [&](double x, double y) {
            const double line = std::abs(Box(x, y, 1.5, 1.5, w - 1.5, h - 1.5, q - 1.5)) - 1;
            // the way along the outline, clockwise from the top left end of the straight part
            double t = y < q ? x - q : 2 * run + arc - (x - q);
            if (x > w - q)
                t = run + q * std::atan2(x - (w - q), q - y);
            else if (x < q)
                t = 2 * run + arc + q * std::atan2(q - x, y - q);
            return std::max(line, std::abs(std::fmod(t, dash) - dash / 2) - 6);
        });
        return true;
    }
    if (piece == "seam") { // a dashed rounded outline (design/room.py seam: 18 on, 12 off, t px thick)
        const double w = key.Num("w", 400), h = key.Num("h", 200), t = key.Num("t", 4);
        const double r = std::clamp(key.Num("r", 20), t, std::min(w, h) / 2) - t / 2;
        const double x0 = t / 2, y0 = t / 2, x1 = w - t / 2, y1 = h - t / 2;
        const double a = x1 - x0 - 2 * r, b = y1 - y0 - 2 * r, pi = 3.14159265, len = 2 * a + 2 * b + 2 * pi * r;
        const double per = len / std::max(1.0, std::round(len / 30)), on = per * 18 / 30;
        out = Image(static_cast<int>(w), static_cast<int>(h));
        Shape(out, 1, key.Col("c", C(152, 191, 165)), [&](double x, double y) {
            const double line = std::abs(Box(x, y, x0, y0, x1, y1, r)) - t / 2;
            const double dx = x < x0 + r ? x - (x0 + r) : x > x1 - r ? x - (x1 - r) : 0;
            const double dy = y < y0 + r ? y - (y0 + r) : y > y1 - r ? y - (y1 - r) : 0;
            double u = 0; // the way along the outline, clockwise from the top left end of the top edge
            if (dy < 0 && dx == 0)
                u = x - (x0 + r);
            else if (dx > 0 && dy < 0)
                u = a + r * std::atan2(dx, -dy);
            else if (dx > 0 && dy == 0)
                u = a + r * pi / 2 + (y - (y0 + r));
            else if (dx > 0 && dy > 0)
                u = a + r * pi / 2 + b + r * std::atan2(dy, dx);
            else if (dy > 0 && dx == 0)
                u = a + r * pi + b + ((x1 - r) - x);
            else if (dx < 0 && dy > 0)
                u = 2 * a + r * pi + b + r * std::atan2(-dx, dy);
            else if (dx < 0 && dy == 0)
                u = 2 * a + 1.5 * r * pi + b + ((y1 - r) - y);
            else if (dx < 0 && dy < 0)
                u = 2 * a + 1.5 * r * pi + 2 * b + r * std::atan2(-dy, -dx);
            return std::max(line, std::abs(std::fmod(u + on / 2, per) - on / 2) - on / 2);
        });
        return true;
    }
    if (piece == "plate") {
        const double w = key.Num("w", 200), h = key.Num("h", 44);
        out = Image(static_cast<int>(std::max(w, key.Num("cw", w))), static_cast<int>(h));
        Shape(out, 1, key.Col("c", C(228, 237, 210)),
              [&](double x, double y) { return Box(x, y, 0, 0, w, h, h / 2); });
        return true;
    }
    return false;
}

} // namespace acnh
