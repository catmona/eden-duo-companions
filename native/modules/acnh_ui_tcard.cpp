// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Talk card (talk / visitor sheet, design D "pinned to an app board", owner's pick of Dec 2): the
// card's pictures, one route per moving piece, so acnh_publish_scene.cpp (CardPieces) can animate
// them apart. The texts are labels over them. Every canvas has a fixed size, so a widget's rect and
// pivot never change; the content sits centred or at the top left as noted.
//   ui/tboard?k&w&h&aw   1100 x 808, centred: frame, offset, dashed line, patterned art area (aw
//                        wide), the heading's ring badge and its dashed rule
//   ui/tposter?k&w&h&who 488 x 616, top left: the paper with NPC `who`'s poster picture; without
//                        one the npc icon on the kind's pattern colour
//   ui/tpin?k            36 x 40: a push pin
//   ui/tribbon?k&w       532 x 106, centred: the name plate, w wide
//   ui/tfact?k&h&i&t     470 x 220, top left: one fact card, h high, its small pin above it
//                        (TFactTop). t = 1 one line, 2 two lines, 3 date + capsule (&cw wide, &warm=1
//                        orange), 4 the two owned capsules (&w0&s0&w1&s1: width, state 0 none,
//                        1 not owned, 2 owned), 5 the pockets' items (&g0 .. g4: item ids, no disc),
//                        6 menu picture &m on the disc
//   ui/tfact?k&h&t=7     470 x 460, top left: the museum's five wings on one paper, per wing &p its
//                        percentage (bar) and &u its picture (critter uid, from wing 3 on an item id)
//   ui/tsheet?k&w&h      w x h+8: the v5 talk page's card (shade, rim, paper, stitched seam)
//   ui/tart?k&w&h        w x h: the patterned art area alone
//   ui/tglyph?k&i&d      d x d: a disc in the kind's colour with fact icon i
//   k  kind: 1 resident (teal, dots, leaf), 2 shop and 3 service (amber, yellow banner), 4 visitor
//      (blue, stripes, flag)
//   i  fact icon: 1 cake, 2 shop, 3 clock, 4 map pin, 5 house, 6 speech, 9 hanger, 10 picture
//      frame, 11 + hobby (1 Nature leaf .. 6 Fashion shirt)
// Big shapes use analytic edge coverage (one sample per pixel); only the small glyphs and the
// ribbon's corners are supersampled.
#include "acnh_catalog.h"
#include "acnh_draw.h"
#include "acnh_romfs.h"
#include "acnh_tex.h"
#include "acnh_ui_art.h"
#include "acnh_game_icons.h"
#include "acnh_ui_prims.h"
#include "acnh_ui_theme.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <utility>
#include <vector>

namespace acnh {

namespace {
constexpr double Pi = 3.14159265358979323846;

struct Pal {
    Rgba acc, light, pat, pat2, dash, rib, rib_back, tail;
    int badge;
};
constexpr Rgba C(int r, int g, int b) {
    return {static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b), 255};
}
constexpr Rgba Cream = C(255, 251, 232), Edge = C(226, 204, 160), EdgeDark = C(204, 178, 130),
               Shade = C(234, 222, 190),
               Near = C(224, 106, 74), NearLight = C(251, 222, 208);
const Pal Resident = {C(45, 130, 96),   C(213, 227, 204), C(134, 206, 160), C(96, 172, 126),
                      C(156, 187, 163), C(45, 130, 96),   C(33, 106, 77),   C(26, 84, 60), 8};
const Pal Special = {C(174, 125, 61),  C(246, 232, 196), C(255, 243, 166), C(254, 234, 75),
                     C(214, 186, 140), C(254, 234, 75),  C(253, 205, 21),  C(140, 105, 16), 2};
const Pal Visitor = {C(60, 104, 164),  C(214, 226, 243), C(188, 216, 244), C(160, 199, 238),
                     C(166, 185, 218), C(60, 104, 164),  C(46, 84, 138),   C(34, 62, 106), 7};
/// A paper colour in the look that is being drawn (a no-op on the light look). The board is mapped as a
/// whole by the theme, so it does not use this.
Rgba Th(Rgba c) {
    return theme::Fill(c);
}
Pal PalOf(int k) {
    Pal p = k == 1 ? Resident : k == 4 ? Visitor : Special;
    if (k == 3)
        p.badge = 5;
    return p;
}

Rgba Mul(Rgba c, double k) {
    return {static_cast<uint8_t>(c.r * k), static_cast<uint8_t>(c.g * k), static_cast<uint8_t>(c.b * k), c.a};
}

/// Source-over of colour c at coverage cov (0..1) on one pixel (straight alpha).
inline void Blend(Image& dst, int x, int y, Rgba c, double cov) {
    if (cov <= 0 || x < 0 || y < 0 || x >= dst.w || y >= dst.h)
        return;
    uint8_t* p = dst.At(x, y);
    const int a = static_cast<int>(c.a * std::min(cov, 1.0) + 0.5);
    if (a >= 255 || p[3] == 0) {
        p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = static_cast<uint8_t>(a);
        return;
    }
    const int ia = p[3] * (255 - a) / 255, oa = a + ia;
    if (oa == 0)
        return;
    p[0] = static_cast<uint8_t>((c.r * a + p[0] * ia + oa / 2) / oa);
    p[1] = static_cast<uint8_t>((c.g * a + p[1] * ia + oa / 2) / oa);
    p[2] = static_cast<uint8_t>((c.b * a + p[2] * ia + oa / 2) / oa);
    p[3] = static_cast<uint8_t>(oa);
}

/// Rounded rect on whole pixels, colour from `f(x, y)`; coverage is computed in the corners only.
template <class F>
void RoundFill(Image& dst, int x0, int y0, int x1, int y1, double r, F f) {
    for (int y = std::max(0, y0); y < std::min(dst.h, y1); ++y) {
        const double dy = std::max({y0 + r - (y + 0.5), (y + 0.5) - (y1 - r), 0.0});
        for (int x = std::max(0, x0); x < std::min(dst.w, x1); ++x) {
            double cov = 1;
            if (dy > 0) {
                const double dx = std::max({x0 + r - (x + 0.5), (x + 0.5) - (x1 - r), 0.0});
                if (dx > 0)
                    cov = std::clamp(r + 0.5 - std::hypot(dx, dy), 0.0, 1.0);
            }
            Blend(dst, x, y, f(x, y), cov);
        }
    }
}
void RRect(Image& dst, int x0, int y0, int x1, int y1, double r, Rgba c) {
    RoundFill(dst, x0, y0, x1, y1, r, [c](int, int) { return c; });
}

/// The game's rounded plate, its capsule and its disc in colour c (already the look's own).
void Shape(Image& dst, const Image& shape, int x0, int y0, int x1, int y1, double r, Rgba c) {
    if (shape.Empty())
        return RRect(dst, x0, y0, x1, y1, r, c);
    const theme::Scope raw{0};
    draw::Paste(dst, draw::MaskTint(shape, c), x0, y0);
}
void Plate(Art& art, Image& dst, int x0, int y0, int x1, int y1, double r, Rgba c) {
    const Image t = art.Tex("LMenuDeviceBtn", "DeviceBtnBase^s");
    Shape(dst, t.Empty() ? t : draw::Nine(t, 52, x1 - x0, y1 - y0, r), x0, y0, x1, y1, r, c);
}
void Pill(Art& art, Image& dst, int x0, int y0, int x1, int y1, Rgba c) {
    const Image t = art.Tex("LBookCatBtnS_00", "CmnGuideCorner^s");
    Shape(dst, t.Empty() ? t : draw::Pill(draw::CropAlpha(t), x1 - x0, y1 - y0), x0, y0, x1, y1, (y1 - y0) / 2.0, c);
}
void Disc(Art& art, Image& dst, int x0, int y0, int d, Rgba c) {
    const Image t = art.Tex("LPocketBtn", "Maru128_00^s");
    Shape(dst, t.Empty() ? t : draw::Resize(draw::CropAlpha(t, 128), d, d), x0, y0, x0 + d, y0 + d, d / 2.0, c);
}

/// 4x4 supersampled fill of `inside` over a small box.
template <class F>
void Paint(Image& dst, double x0, double y0, double x1, double y1, Rgba c, F inside) {
    for (int y = static_cast<int>(std::floor(y0)); y < static_cast<int>(std::ceil(y1)); ++y)
        for (int x = static_cast<int>(std::floor(x0)); x < static_cast<int>(std::ceil(x1)); ++x) {
            int hits = 0;
            for (int s = 0; s < 16; ++s)
                hits += inside(x + (s % 4 + 0.5) / 4, y + (s / 4 + 0.5) / 4) ? 1 : 0;
            Blend(dst, x, y, c, hits / 16.0);
        }
}

bool InTri(double px, double py, double ax, double ay, double bx, double by, double cx, double cy) {
    const double d1 = (px - bx) * (ay - by) - (ax - bx) * (py - by);
    const double d2 = (px - cx) * (by - cy) - (bx - cx) * (py - cy);
    const double d3 = (px - ax) * (cy - ay) - (cx - ax) * (py - ay);
    const bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
}
bool InRR(double px, double py, double x0, double y0, double x1, double y1, double r) {
    if (px < x0 || px > x1 || py < y0 || py > y1)
        return false;
    const double cx = std::clamp(px, x0 + r, x1 - r), cy = std::clamp(py, y0 + r, y1 - r);
    return (px - cx) * (px - cx) + (py - cy) * (py - cy) <= r * r;
}
bool InOval(double px, double py, double x0, double y0, double x1, double y1) {
    const double u = (2 * px - x0 - x1) / (x1 - x0), v = (2 * py - y0 - y1) / (y1 - y0);
    return u * u + v * v <= 1;
}
/// Within w / 2 of the segment a-b (round ends).
bool InLine(double px, double py, double ax, double ay, double bx, double by, double w) {
    const double dx = bx - ax, dy = by - ay;
    const double t = std::clamp(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
    return std::hypot(px - ax - t * dx, py - ay - t * dy) <= w / 2;
}
bool InLeaf(double x, double y) { // a lens with a vein and a stem, turned 40 degrees
    const double co = std::cos(40 * Pi / 180), si = std::sin(40 * Pi / 180);
    const double u = (x - 128) * co - (y - 128) * si, v = std::abs((x - 128) * si + (y - 128) * co);
    if (u >= 72 && u <= 122 && v <= 8)
        return true;
    if (std::abs(u) >= 104 || (v <= 7 && u >= -88 && u <= 86))
        return false;
    return v <= 66 * std::pow(1 - u * u / (104 * 104), 0.625);
}

/// Is (x, y) of the 256 px glyph box inked? Ids: the header comment, plus 7 flag, 8 leaf (badges)
/// and 11 check.
bool InGlyph(int icon, double x, double y) {
    switch (icon) {
    case 1: // cake: two tiers with a line of icing, a candle, its flame
        return ((InRR(x, y, 48, 112, 208, 216, 17)) && !(y >= 145 && y <= 155 && x >= 56 && x <= 200)) ||
               InRR(x, y, 118, 56, 138, 112, 6) || InOval(x, y, 112, 22, 144, 58);
    case 2: // shop bag with a lock-shaped hole
        return (InRR(x, y, 40, 96, 216, 228, 22) && !InOval(x, y, 112, 140, 144, 172)) ||
               (y <= 96 && InOval(x, y, 80, 30, 176, 140) && !(InOval(x, y, 100, 50, 156, 120) || (y > 85 && x > 100 && x < 156)));
    case 3: { // clock
        const double r = std::hypot(x - 128, y - 128);
        return (r <= 104 && r >= 78) || InLine(x, y, 128, 128, 128, 74, 18) ||
               InLine(x, y, 128, 128, 170, 150, 18);
    }
    case 4: // map pin
        return (InOval(x, y, 60, 20, 196, 156) || InTri(x, y, 70, 116, 186, 116, 128, 236)) &&
               !InOval(x, y, 102, 62, 154, 114);
    case 5: // house
        return (InTri(x, y, 128, 24, 240, 120, 16, 120) || (x >= 44 && x <= 212 && y >= 118 && y <= 226)) &&
               !(InRR(x, y, 104, 150, 152, 240, 10));
    case 6: // speech bubble
        return InRR(x, y, 24, 36, 232, 180, 56) || InTri(x, y, 64, 160, 128, 160, 52, 236);
    case 7: // flag
        return InRR(x, y, 52, 24, 74, 236, 10) || InTri(x, y, 74, 30, 226, 84, 74, 144);
    case 8:
    case 12: // leaf (resident badge, hobby Nature)
        return InLeaf(x, y);
    case 9: { // hanger
        const double r = std::hypot(x - 128, y - 44), a = std::atan2(y - 44, x - 128) * 180 / Pi;
        return (r >= 8 && r <= 24 && !(a > 70 && a < 180)) || InLine(x, y, 128, 64, 128, 98, 16) ||
               InLine(x, y, 128, 98, 26, 174, 18) || InLine(x, y, 128, 98, 230, 174, 18) ||
               InRR(x, y, 20, 166, 236, 190, 12);
    }
    case 10: // picture frame with a head and shoulders
        return (InRR(x, y, 36, 30, 220, 226, 22) && !InRR(x, y, 62, 56, 194, 200, 12)) ||
               InOval(x, y, 104, 74, 152, 122) || (y <= 176 && InOval(x, y, 80, 128, 176, 224));
    case 11: // check
        return InLine(x, y, 52, 132, 104, 184, 34) || InLine(x, y, 104, 184, 204, 76, 34);
    case 13: // Fitness: dumbbell
        return InRR(x, y, 60, 116, 196, 140, 8) || InRR(x, y, 36, 72, 80, 184, 14) ||
               InRR(x, y, 176, 72, 220, 184, 14) || InRR(x, y, 16, 100, 38, 156, 8) ||
               InRR(x, y, 218, 100, 240, 156, 8);
    case 14: // Play: ball with two seams
        return std::hypot(x - 128, y - 128) <= 100 && std::abs(std::hypot(x - 8, y - 128) - 78) > 8 &&
               std::abs(std::hypot(x - 248, y - 128) - 78) > 8;
    case 15: // Music: two beamed notes
        return InOval(x, y, 28, 160, 100, 218) || InOval(x, y, 140, 138, 212, 196) ||
               (x >= 80 && x <= 100 && y >= 70 && y <= 190) || (x >= 192 && x <= 212 && y >= 46 && y <= 168) ||
               (x >= 80 && x <= 212 && std::abs(y - (86 - (x - 80) * 24 / 132)) <= 22);
    case 16: // Education: closed book with its page edge
        return InRR(x, y, 48, 26, 208, 230, 18) && !InRR(x, y, 74, 186, 222, 206, 6) &&
               !InRR(x, y, 92, 62, 168, 88, 6);
    case 17: // Fashion: shirt
        return ((x >= 74 && x <= 182 && y >= 44 && y <= 220) || InTri(x, y, 84, 44, 20, 92, 50, 136) ||
                InTri(x, y, 84, 44, 50, 136, 86, 120) || InTri(x, y, 172, 44, 236, 92, 206, 136) ||
                InTri(x, y, 172, 44, 206, 136, 170, 120)) &&
               !(InOval(x, y, 100, 18, 156, 70)) && !(y < 60 && InTri(x, y, 74, 40, 84, 44, 74, 50));
    default: return false;
    }
}
/// Glyph `icon` in a box s px wide centred on (cx, cy); cut-outs stay as they are. The game's own mark first.
void Glyph(Art& art, Image& dst, int icon, double cx, double cy, double s, Rgba c) {
    if (const Image m = gameicons::Mark(gameicons::From(art), icon, s, c); !m.Empty())
        return draw::PasteC(dst, m, cx, cy);
    const double k = 256 / s;
    Paint(dst, cx - s / 2, cy - s / 2, cx + s / 2, cy + s / 2, c, [&](double x, double y) {
        return InGlyph(icon, (x - cx) * k + 128, (y - cy) * k + 128);
    });
}

/// Dashed outline of a rounded rect (stroke sw centred on it, dash / gap along the path, the gap
/// stretched so that a whole number of dashes goes round).
void DashedRound(Image& dst, double x0, double y0, double x1, double y1, double r, double sw, double on,
                 double off, Rgba c) {
    const double w = x1 - x0 - 2 * r, h = y1 - y0 - 2 * r, q = Pi * r / 2;
    const double total = 2 * (w + h) + 4 * q;
    const double pitch = total / std::max(1.0, std::round(total / (on + off)));
    const double in = r + sw; // rows / columns further inside than this hold no stroke
    const auto px = [&](int x, int y) {
        const double X = x + 0.5, Y = y + 0.5;
        const double cx = std::clamp(X, x0 + r, x1 - r), cy = std::clamp(Y, y0 + r, y1 - r);
        double d, s; // distance to the outline, arc length from the top edge's left end, clockwise
        if (X != cx && Y != cy) {
            d = std::hypot(X - cx, Y - cy) - r;
            const double a = std::atan2(std::abs(Y - cy), std::abs(X - cx)) * r; // from the x axis
            s = X > cx ? (Y < cy ? w + q - a : w + q + h + a)
                       : (Y > cy ? 2 * w + h + 3 * q - a : 2 * w + 2 * h + 3 * q + a);
        } else {
            const double t = Y - y0, b = y1 - Y, l = X - x0, e = x1 - X, m = std::min({t, b, l, e});
            d = -m;
            s = m == t   ? X - x0 - r
                : m == e ? w + q + Y - y0 - r
                : m == b ? w + h + 2 * q + x1 - r - X
                         : 2 * w + h + 3 * q + y1 - r - Y;
        }
        const double edge = sw / 2 + 0.5 - std::abs(d);
        if (edge <= 0)
            return;
        const double u = std::fmod(s + pitch, pitch);
        const double dash = std::clamp(on / 2 + 0.5 - std::abs(u - on / 2), 0.0, 1.0) +
                            std::clamp(u - pitch + 0.5, 0.0, 1.0);
        Blend(dst, x, y, c, std::min(edge, 1.0) * std::min(dash, 1.0));
    };
    const int ix0 = static_cast<int>(x0 - sw), ix1 = static_cast<int>(x1 + sw);
    for (int y = static_cast<int>(y0 - sw); y <= static_cast<int>(y1 + sw); ++y) {
        const bool full = y < y0 + in || y > y1 - in;
        for (int x = ix0; x <= ix1; ++x) {
            if (!full && x > x0 + in && x < x1 - in)
                x = static_cast<int>(x1 - in);
            px(x, y);
        }
    }
}

/// The art area's pattern colour at (x, y): offset dots, or 45 degree stripes for a visitor.
Rgba PatternAt(const Pal& p, int kind, int x, int y) {
    double cov;
    if (kind == 4) {
        const double u = std::fmod(x + y + 1.0, 32);
        cov = std::clamp((7 - std::abs(u - 7)) / 1.414 + 0.5, 0.0, 1.0) +
              std::clamp((u - 32) / 1.414 + 0.5, 0.0, 1.0);
    } else {
        const double first = kind == 1 ? 10 : 12, pitch = kind == 1 ? 56 : 40, r = kind == 1 ? 9 : 4.5;
        const double row = std::round((y + 0.5 - first) / pitch);
        const double ox = first + (std::fmod(std::abs(row), 2) == 1 ? pitch / 2 : 0);
        const double cx = ox + pitch * std::round((x + 0.5 - ox) / pitch);
        const double dx = std::abs(x + 0.5 - cx), dy = std::abs(y + 0.5 - first - pitch * row);
        if (dx > r + 1 || dy > r + 1)
            return p.pat;
        cov = std::clamp(r + 0.5 - std::hypot(dx, dy), 0.0, 1.0);
    }
    return cov <= 0 ? p.pat : cov >= 1 ? p.pat2 : draw::Mix(p.pat, p.pat2, static_cast<float>(cov));
}

/// The art area's pattern from the game: the stripes of its app buttons for a visitor, else the dots of its menus.
Image Pattern(Art& art, int kind) {
    const Image t = kind == 4 ? art.Tex("LPocketBtn", "DeviceAppPattern04^r") : art.Tex("LCmnBg", "CmnBgDot^s");
    if (t.Empty())
        return t;
    const int n = kind == 4 ? 32 : kind == 1 ? 80 : 56;
    Image tile = draw::Resize(t, n, n);
    for (size_t i = 0; kind == 4 && i + 3 < tile.rgba.size(); i += 4)
        tile.rgba[i + 3] = tile.rgba[i]; // red is the stripe
    return tile;
}

void Pin(Art& art, Image& dst, double ox, double oy, double k, Rgba acc, bool shadow) {
    if (gameicons::Pushpin(gameicons::From(art), dst, ox + 2 * k, oy + k, 30 * k, acc, shadow))
        return;
    const auto oval = [&](double x0, double y0, double x1, double y1, Rgba c) {
        Paint(dst, ox + x0 * k, oy + y0 * k, ox + x1 * k, oy + y1 * k, c, [&](double x, double y) {
            return InOval(x, y, ox + x0 * k, oy + y0 * k, ox + x1 * k, oy + y1 * k);
        });
    };
    if (shadow)
        oval(4, 8, 34, 38, Rgba{120, 96, 60, 90});
    oval(2, 2, 32, 32, Mul(acc, 0.62));
    oval(2, 1, 32, 29, acc);
    oval(9, 6, 18, 14, draw::Mix(acc, C(255, 255, 255), 0.55f));
}

// ---- the poster picture

struct PosterSource {
    Image img;                          ///< decoded texture, empty = none
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0; ///< the picture's rect inside it
};

/// The poster picture of NPC label `who` ("rbt19", "rco"). The artwork is a 256 x 256 texture whose
/// centred 4:5 part the real poster shows: Layout_NpcPoster_<npc> for special characters,
/// Layout_NpcBromide_<npc> for villagers (LIVE Dec 2). Else the poster's own 128 px item icon, whose
/// picture is the (20, 9)-(108, 119) part. Never the item table's icon: poster items share one leaf.
PosterSource FindPoster(Art& art, std::string_view who) {
    PosterSource s;
    if (who.empty())
        return s;
    std::string up{who};
    if (up[0] >= 'a' && up[0] <= 'z')
        up[0] = static_cast<char>(up[0] - 'a' + 'A');
    const std::string npcs[] = {"NpcNml" + up, "NpcSp" + up};
    for (const char* fam : {"Layout_NpcPoster_", "Layout_NpcBromide_"})
        for (const std::string& npc : npcs)
            if (s.img = art.ModelIcon(fam + npc); !s.img.Empty()) {
                s.x1 = s.img.w, s.y1 = s.img.h;
                return s;
            }
    for (const std::string& npc : npcs)
        if (s.img = art.ModelIcon("Layout_FtrIcon_Poster" + npc); !s.img.Empty()) {
            s.x0 = s.img.w * 20 / 128, s.y0 = s.img.h * 9 / 128;
            s.x1 = s.img.w * 108 / 128, s.y1 = s.img.h * 119 / 128;
            return s;
        }
    return s;
}

/// A mild unsharp mask for an enlarged picture: adds the difference to a small blur and keeps every
/// channel inside the range of its 5 x 5 neighbours, so an edge gets steeper without a halo.
void Sharpen(Image& img) {
    const int w = img.w, h = img.h;
    // rows first: the blurred (1 4 6 4 1), smallest and largest value of every channel
    const size_t n = static_cast<size_t>(w) * 4;
    std::vector<uint16_t> sum(n * h);
    std::vector<uint8_t> lo(n * h), hi(n * h);
    for (int y = 0; y < h; ++y) {
        const uint8_t* s = img.At(0, y);
        for (int x = 0; x < w; ++x) {
            const int at[5] = {std::max(x - 2, 0) * 4, std::max(x - 1, 0) * 4, x * 4,
                               std::min(x + 1, w - 1) * 4, std::min(x + 2, w - 1) * 4};
            for (int k = 0; k < 3; ++k) {
                const uint8_t a = s[at[0] + k], b = s[at[1] + k], c = s[at[2] + k], d = s[at[3] + k],
                              e = s[at[4] + k];
                const size_t i = y * n + x * 4 + k;
                sum[i] = static_cast<uint16_t>(a + 4 * b + 6 * c + 4 * d + e);
                lo[i] = std::min(std::min(std::min(a, b), std::min(d, e)), c);
                hi[i] = std::max(std::max(std::max(a, b), std::max(d, e)), c);
            }
        }
    }
    for (int y = 0; y < h; ++y) {
        uint8_t* p = img.At(0, y);
        const size_t r[5] = {std::max(y - 2, 0) * n, std::max(y - 1, 0) * n, y * n,
                             std::min(y + 1, h - 1) * n, std::min(y + 2, h - 1) * n};
        for (size_t i = 0; i < n; ++i) {
            if (i % 4 == 3)
                continue;
            const int blur = sum[r[0] + i] + 4 * sum[r[1] + i] + 6 * sum[r[2] + i] + 4 * sum[r[3] + i] +
                             sum[r[4] + i]; // x 256
            uint8_t mn = 255, mx = 0;
            for (const size_t o : r)
                mn = std::min(mn, lo[o + i]), mx = std::max(mx, hi[o + i]);
            p[i] = static_cast<uint8_t>(std::clamp<int>((p[i] * 512 - blur + 128) >> 8, mn, mx));
        }
    }
}

/// The source's picture cover-cropped (centred) to w x h; an enlarged one is sharpened, once, here.
Image CoverPicture(const PosterSource& s, int w, int h) {
    const Image pic = draw::Crop(s.img, s.x0, s.y0, s.x1, s.y1);
    const double k = std::max(double(w) / pic.w, double(h) / pic.h);
    const int rw = std::max(w, static_cast<int>(std::lround(pic.w * k)));
    const int rh = std::max(h, static_cast<int>(std::lround(pic.h * k)));
    Image big = draw::Resize(pic, rw, rh);
    if (k > 1.2)
        Sharpen(big);
    const int ox = (rw - w) / 2, oy = (rh - h) / 2;
    return rw == w && rh == h ? big : draw::Crop(big, ox, oy, ox + w, oy + h);
}

#if EDEN_ACNH_DIAGNOSTICS
std::mutex log_mutex;
std::string art_log;
#endif

// ---- the routes

bool Board(Art& art, const ArtKey& key, int kind, const Pal& p, Image& out) {
    const int w = std::clamp(key.Int("w", 1088), 600, 1100), h = std::clamp(key.Int("h", 774), 300, 800);
    const int aw = std::clamp(key.Int("aw", 532), 100, w - 200);
    out = Image(1100, 808);
    const int x0 = (1100 - w) / 2, y0 = (808 - h - 8) / 2, x1 = x0 + w, y1 = y0 + h;
    RRect(out, x0, y0 + 8, x1, y1 + 8, 34, Mul(p.acc, 0.78));
    RRect(out, x0, y0, x1, y1, 34, p.acc);
    RRect(out, x0 + 6, y0 + 6, x1 - 6, y1 - 6, 28, Cream);
    const gameicons::Source src = gameicons::From(art);
    const Rgba seam = draw::Mix(p.acc, Cream, 0.5f);
    if (!gameicons::Stitch(src, out, x0 + 16, y0 + 16, x1 - 16, y1 - 16, 18, 4, 18, 12, seam))
        DashedRound(out, x0 + 16, y0 + 16, x1 - 16, y1 - 16, 18, 4, 18, 12, seam);
    const int ax = x0 + 26, ay = y0 + 26;
    const Image tile = Pattern(art, kind);
    RoundFill(out, ax, ay, ax + aw, y1 - 26, 22, [&](int x, int y) {
        return tile.Empty() ? PatternAt(p, kind, x - ax, y - ay)
                            : draw::Mix(p.pat, p.pat2, tile.At((x - ax) % tile.w, (y - ay) % tile.h)[3] / 255.0f);
    });
    const int cx = ax + aw + 20;
    RRect(out, cx + 4, ay + 6, cx + 64, ay + 66, 30, p.acc);
    RRect(out, cx + 9, ay + 11, cx + 59, ay + 61, 25, Cream);
    const Image mus = key.Int("m", 0) ? draw::MaskTint(art.Tex("LBookItemName", "IconMuseum^s"), p.acc) : Image{};
    if (mus.Empty()) {
        Glyph(art, out, p.badge, cx + 34, ay + 36, 37, p.acc);
    } else { // the game's own museum mark
        const Image f = draw::Fit(mus, 40, 40);
        draw::Composite(out, f, cx + 34 - f.w / 2, ay + 36 - f.h / 2);
    }
    if (const Image line = gameicons::Dashes(src, x1 - 40 - cx, 4, 30, p.dash); !line.Empty())
        draw::Paste(out, line, cx, ay + 86);
    else for (int x = cx; x < x1 - 40; x += 30)
        RRect(out, x, ay + 86, std::min(x + 18, x1 - 40), ay + 90, 2, p.dash);
    return true;
}

bool Poster(Art& art, const ArtKey& key, const Pal& p, Image& out, std::string& note) {
    const int w = std::clamp(key.Int("w", 488), 100, 488), h = std::clamp(key.Int("h", 610), 100, 610);
    constexpr int B = 12;
    out = Image(488, 616);
    Plate(art, out, 0, 6, w, h + 6, 8, Th(Shade));
    Plate(art, out, 0, 0, w, h, 8, Th(Cream));
    const PosterSource src = FindPoster(art, key.Str("who"));
    note = " src " + std::to_string(src.x1 - src.x0) + "x" + std::to_string(src.y1 - src.y0);
    if (!src.img.Empty()) {
        draw::Composite(out, CoverPicture(src, w - 2 * B, h - 2 * B), B, B);
        return true;
    }
    draw::FillRect(out, B, B, w - B, h - B, p.pat); // FillRect themes it itself
    const std::string who = key.Str("who");
    Image face;
    if (!who.empty() && art.Load("icon/npc/" + who, face) && !face.Empty()) {
        const Image f = draw::Fit(face, (w - 2 * B) * 0.8, (h - 2 * B) * 0.8);
        draw::Composite(out, f, (w - f.w) / 2, (h - f.h) / 2 - 20);
    }
    return true;
}

/// The plate the talk window shows the speaker's name on: the game's own rounded end, the middle, the end mirrored. Flat
/// in one colour as in the game, on a soft shadow.
bool NamePlate(Art& art, const ArtKey& key, const Pal& p, Image& out) {
    constexpr int W = 532, H = 84;
    const int w = std::clamp(key.Int("w", 300), 160, 508), x0 = (W - w) / 2, x1 = x0 + w;
    out = Image(W, 106);
    const Rgba rib = Th(p.rib); // deep enough for light text in the night looks
    const Image mask = ui::NamePlateMask(art, w, H); // the shared plate (acnh_ui_prims.h)
    if (mask.Empty()) {
        RRect(out, x0, 0, x1, H, H / 2, rib);
        return true;
    }
    const theme::Scope raw{0}; // the colours are the look's already
    for (int d = 2; d <= 10; d += 2)
        draw::Composite(out, draw::MaskTint(mask, {40, 30, 16, 14}), x0, d);
    draw::Composite(out, draw::MaskTint(mask, rib), x0, 0);
    return true;
}

/// Picture `route` inside a box s px wide centred on (cx, cy).
void Icon(Art& art, const std::string& route, int cx, int cy, int s, Image& out) {
    Image img;
    if (!art.Load(route, img) || img.Empty())
        return;
    const Image f = draw::Fit(img, s, s);
    draw::Composite(out, f, cx - f.w / 2, cy - f.h / 2);
}

/// A pinned note over the picture's whole width: its shade, rim and paper.
void Paper(Art& art, Image& out, int top, int h) {
    Plate(art, out, 0, top + 6, out.w, top + h + 6, 20, Th(Shade));
    Plate(art, out, 0, top, out.w, top + h, 20, Th(Edge));
    Plate(art, out, 3, top + 3, out.w - 3, top + h - 3, 17, Th(Cream));
    ui::PaperGrain(art, out);
}

bool Museum(Art& art, const ArtKey& key, const Pal& p, Image& out) {
    const int h = std::clamp(key.Int("h", 420), 412, 440);
    constexpr int W = 470, Top = 14;
    out = Image(W, 460);
    Paper(art, out, Top, h);
    for (int r = 0; r < 5; ++r) {
        const int y = Top + 10 + 80 * r;
        const std::string n = std::to_string(r);
        if (r > 0)
            if (const Image line = gameicons::Dashes(gameicons::From(art), 434, 3, 30, Th(p.dash)); !line.Empty())
                draw::Paste(out, line, 18, y - 1);
            else for (int x = 18; x < 452; x += 30)
                RRect(out, x, y - 1, std::min(x + 18, 452), y + 2, 1, Th(p.dash));
        Disc(art, out, 18, y + 12, 56, theme::IconPlate(p.light)); // a plate under a game icon
        if (const std::string id{key.Str("u" + n)}; !id.empty()) // "0" is a critter: the bitterling, the seaweed
            Icon(art, r < 3 ? "icon/crit/" + n + "/" + id : r == 4 ? "ui/coll/tab/art?s=46" : "icon/item/" + id, 46, y + 40, 46, out); // art items share one leaf
        const int pct = std::clamp(key.Int("p" + n, 0), 0, 100);
        Pill(art, out, 92, y + 50, 452, y + 64, Th(p.light));
        if (pct > 0)
            Pill(art, out, 92, y + 50, 92 + std::max(14, 360 * pct / 100), y + 64, theme::Ink(p.acc));
    }
    Pin(art, out, W / 2.0 - 12, 0, 24 / 36.0, p.acc, true);
    return true;
}

bool Fact(Art& art, const ArtKey& key, const Pal& p, Image& out) {
    const int h = std::clamp(key.Int("h", 104), 60, 200), type = key.Int("t", 1);
    constexpr int W = 470, Top = 14;
    out = Image(W, 220);
    Paper(art, out, Top, h);
    const int dy = Top + (h - 64) / 2;
    if (type == 5) {
        for (int i = 0; i < 5; ++i)
            if (const int id = key.Int("g" + std::to_string(i), 0); id > 0)
                Icon(art, "icon/item/" + std::to_string(id), 50 + 88 * i, Top + h - 52, 64, out);
        Pin(art, out, W / 2.0 - 12, 0, 24 / 36.0, p.acc, true);
        return true;
    }
    Disc(art, out, 18, dy, 64, type == 6 ? theme::IconPlate(p.light) : Th(p.acc));
    if (type == 6)
        Icon(art, "icon/menu/" + std::string{key.Str("m")}, 50, dy + 32, 46, out);
    Glyph(art, out, key.Int("i", 0), 50, dy + 32, 40, Cream);
    if (type == 3) { // the days capsule, under the date
        const int cw = std::clamp(key.Int("cw", 200), 64, W - 96 - 16);
        const int y = Top + 75 + (h - 164) / 2;
        Pill(art, out, 96, y, 96 + cw, y + 64, key.Flag("warm") ? Th(NearLight) : Th(p.light));
    } else if (type == 4) {
        const int y = Top + (h - 64) / 2;
        int x = 96;
        for (const char* n : {"0", "1"}) {
            const int state = key.Int(std::string{"s"} + n, 0);
            const int cw = std::clamp(key.Int(std::string{"w"} + n, 120), 64, 300);
            if (state == 0)
                continue;
            if (state == 2) {
                Pill(art, out, x, y, x + cw, y + 64, Th(p.light));
                Disc(art, out, x + cw - 42, y + 17, 30, Th(p.acc));
                Glyph(art, out, 11, x + cw - 27, y + 32, 19, Cream);
            } else {
                Pill(art, out, x, y, x + cw, y + 64, Th(EdgeDark));
                Pill(art, out, x + 3, y + 3, x + cw - 3, y + 61, Th(Cream));
            }
            x += cw + 12;
        }
    }
    Pin(art, out, W / 2.0 - 12, 0, 24 / 36.0, p.acc, true);
    return true;
}

// ---- the v5 talk page's pieces (context/mocks/pilot3/talk.png): the card laid out over the page's width

/// The card's paper w x h (8 px of shade below it): rim, paper and the seam stitched 14 px inside.
bool Sheet(Art& art, const ArtKey& key, const Pal& p, Image& out) {
    const int w = std::clamp(key.Int("w", 1192), 200, 1240), h = std::clamp(key.Int("h", 727), 100, 1000);
    out = Image(w, h + 8);
    Plate(art, out, 0, 8, w, h + 8, 30, Th(Shade));
    Plate(art, out, 0, 0, w, h, 30, Th(Edge));
    Plate(art, out, 3, 3, w - 3, h - 3, 27, Th(Cream));
    const Rgba seam = theme::Look() == 3 ? C(168, 232, 196) : Th(draw::Mix(p.acc, Cream, 0.5f)); // nightc5: mint at C2
    if (!gameicons::Stitch(gameicons::From(art), out, 14, 14, w - 14, h - 14, 20, 4, 18, 12, seam))
        DashedRound(out, 14, 14, w - 14, h - 14, 20, 4, 18, 12, seam);
    return true;
}

/// The board's patterned art area alone, w x h, corners of 20.
bool ArtArea(Art& art, const ArtKey& key, int kind, const Pal& p, Image& out) {
    const int w = std::clamp(key.Int("w", 530), 60, 1200), h = std::clamp(key.Int("h", 667), 60, 1000);
    out = Image(w, h);
    const Image tile = Pattern(art, kind);
    RoundFill(out, 0, 0, w, h, 20, [&](int x, int y) {
        return Th(tile.Empty() ? PatternAt(p, kind, x, y)
                               : draw::Mix(p.pat, p.pat2, tile.At(x % tile.w, y % tile.h)[3] / 255.0f));
    });
    return true;
}

/// A disc d wide in the kind's colour with fact glyph i in cream (i 0: the disc alone).
bool GlyphDisc(Art& art, const ArtKey& key, const Pal& p, Image& out) {
    const int d = std::clamp(key.Int("d", 68), 24, 200);
    out = Image(d, d);
    Disc(art, out, 0, 0, d, Th(p.acc));
    if (const int i = key.Int("i", 0); i > 0)
        Glyph(art, out, i, d / 2.0, d / 2.0, d * 40 / 64.0, Cream);
    return true;
}
} // namespace

bool BuildTalkCard(Art& art, const ArtKey& key, const std::string& piece, Image& out) {
    const int kind = key.Int("k", 0);
    if (kind < 1 || kind > 4)
        return false;
#if EDEN_ACNH_DIAGNOSTICS
    const auto t0 = std::chrono::steady_clock::now();
#endif
    const Pal p = PalOf(kind);
    std::string note;
    bool ok = true;
    if (piece == "tboard")
        ok = Board(art, key, kind, p, out);
    else if (piece == "tposter")
        ok = Poster(art, key, p, out, note);
    else if (piece == "tribbon")
        ok = NamePlate(art, key, p, out);
    else if (piece == "tfact")
        ok = key.Int("t", 1) == 7 ? Museum(art, key, p, out) : Fact(art, key, p, out);
    else if (piece == "tpin")
        out = Image(36, 40), Pin(art, out, 0, 0, 1, theme::Look() == 3 ? C(31, 38, 94) : p.acc, true); // nightc5: C2's pins are dark navy
    else if (piece == "tsheet")
        ok = Sheet(art, key, p, out);
    else if (piece == "tart")
        ok = ArtArea(art, key, kind, p, out);
    else if (piece == "tglyph")
        ok = GlyphDisc(art, key, p, out);
    else
        return false;
#if EDEN_ACNH_DIAGNOSTICS
    const double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    char b[64];
    std::snprintf(b, sizeof b, " k%d %dx%d %.1f ms", kind, out.w, out.h, ms);
    std::scoped_lock lock{log_mutex};
    if (art_log.size() < 4096)
        art_log += "built " + piece + b + note + "\n";
#endif
    return ok;
}

#if EDEN_ACNH_DIAGNOSTICS
std::string TakeTalkCardLog() {
    std::scoped_lock lock{log_mutex};
    return std::exchange(art_log, {});
}
#endif

} // namespace acnh
