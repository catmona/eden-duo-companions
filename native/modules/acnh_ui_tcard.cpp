// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_event_card.h"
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
bool InLine(double px, double py, double ax, double ay, double bx, double by, double w) {
    const double dx = bx - ax, dy = by - ay;
    const double t = std::clamp(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
    return std::hypot(px - ax - t * dx, py - ay - t * dy) <= w / 2;
}
bool InLeaf(double x, double y) {
    const double co = std::cos(40 * Pi / 180), si = std::sin(40 * Pi / 180);
    const double u = (x - 128) * co - (y - 128) * si, v = std::abs((x - 128) * si + (y - 128) * co);
    if (u >= 72 && u <= 122 && v <= 8)
        return true;
    if (std::abs(u) >= 104 || (v <= 7 && u >= -88 && u <= 86))
        return false;
    return v <= 66 * std::pow(1 - u * u / (104 * 104), 0.625);
}

bool InGlyph(int icon, double x, double y) {
    switch (icon) {
    case 1:
        return ((InRR(x, y, 48, 112, 208, 216, 17)) && !(y >= 145 && y <= 155 && x >= 56 && x <= 200)) ||
               InRR(x, y, 118, 56, 138, 112, 6) || InOval(x, y, 112, 22, 144, 58);
    case 2:
        return (InRR(x, y, 40, 96, 216, 228, 22) && !InOval(x, y, 112, 140, 144, 172)) ||
               (y <= 96 && InOval(x, y, 80, 30, 176, 140) && !(InOval(x, y, 100, 50, 156, 120) || (y > 85 && x > 100 && x < 156)));
    case 3: {
        const double r = std::hypot(x - 128, y - 128);
        return (r <= 104 && r >= 78) || InLine(x, y, 128, 128, 128, 74, 18) ||
               InLine(x, y, 128, 128, 170, 150, 18);
    }
    case 4:
        return (InOval(x, y, 60, 20, 196, 156) || InTri(x, y, 70, 116, 186, 116, 128, 236)) &&
               !InOval(x, y, 102, 62, 154, 114);
    case 5:
        return (InTri(x, y, 128, 24, 240, 120, 16, 120) || (x >= 44 && x <= 212 && y >= 118 && y <= 226)) &&
               !(InRR(x, y, 104, 150, 152, 240, 10));
    case 6:
        return InRR(x, y, 24, 36, 232, 180, 56) || InTri(x, y, 64, 160, 128, 160, 52, 236);
    case 7:
        return InRR(x, y, 52, 24, 74, 236, 10) || InTri(x, y, 74, 30, 226, 84, 74, 144);
    case 8:
    case 12:
        return InLeaf(x, y);
    case 9: {
        const double r = std::hypot(x - 128, y - 44), a = std::atan2(y - 44, x - 128) * 180 / Pi;
        return (r >= 8 && r <= 24 && !(a > 70 && a < 180)) || InLine(x, y, 128, 64, 128, 98, 16) ||
               InLine(x, y, 128, 98, 26, 174, 18) || InLine(x, y, 128, 98, 230, 174, 18) ||
               InRR(x, y, 20, 166, 236, 190, 12);
    }
    case 10:
        return (InRR(x, y, 36, 30, 220, 226, 22) && !InRR(x, y, 62, 56, 194, 200, 12)) ||
               InOval(x, y, 104, 74, 152, 122) || (y <= 176 && InOval(x, y, 80, 128, 176, 224));
    case 11:
        return InLine(x, y, 52, 132, 104, 184, 34) || InLine(x, y, 104, 184, 204, 76, 34);
    case 13:
        return InRR(x, y, 60, 116, 196, 140, 8) || InRR(x, y, 36, 72, 80, 184, 14) ||
               InRR(x, y, 176, 72, 220, 184, 14) || InRR(x, y, 16, 100, 38, 156, 8) ||
               InRR(x, y, 218, 100, 240, 156, 8);
    case 14:
        return std::hypot(x - 128, y - 128) <= 100 && std::abs(std::hypot(x - 8, y - 128) - 78) > 8 &&
               std::abs(std::hypot(x - 248, y - 128) - 78) > 8;
    case 15:
        return InOval(x, y, 28, 160, 100, 218) || InOval(x, y, 140, 138, 212, 196) ||
               (x >= 80 && x <= 100 && y >= 70 && y <= 190) || (x >= 192 && x <= 212 && y >= 46 && y <= 168) ||
               (x >= 80 && x <= 212 && std::abs(y - (86 - (x - 80) * 24 / 132)) <= 22);
    case 16:
        return InRR(x, y, 48, 26, 208, 230, 18) && !InRR(x, y, 74, 186, 222, 206, 6) &&
               !InRR(x, y, 92, 62, 168, 88, 6);
    case 17:
        return ((x >= 74 && x <= 182 && y >= 44 && y <= 220) || InTri(x, y, 84, 44, 20, 92, 50, 136) ||
                InTri(x, y, 84, 44, 50, 136, 86, 120) || InTri(x, y, 172, 44, 236, 92, 206, 136) ||
                InTri(x, y, 172, 44, 206, 136, 170, 120)) &&
               !(InOval(x, y, 100, 18, 156, 70)) && !(y < 60 && InTri(x, y, 74, 40, 84, 44, 74, 50));
    default: return false;
    }
}
void Glyph(Art& art, Image& dst, int icon, double cx, double cy, double s, Rgba c) {
    if (const Image m = gameicons::Mark(gameicons::From(art), icon, s, c); !m.Empty())
        return draw::PasteC(dst, m, cx, cy);
    const double k = 256 / s;
    Paint(dst, cx - s / 2, cy - s / 2, cx + s / 2, cy + s / 2, c, [&](double x, double y) {
        return InGlyph(icon, (x - cx) * k + 128, (y - cy) * k + 128);
    });
}

void DashedRound(Image& dst, double x0, double y0, double x1, double y1, double r, double sw, double on,
                 double off, Rgba c) {
    const double w = x1 - x0 - 2 * r, h = y1 - y0 - 2 * r, q = Pi * r / 2;
    const double total = 2 * (w + h) + 4 * q;
    const double pitch = total / std::max(1.0, std::round(total / (on + off)));
    const double in = r + sw;
    const auto px = [&](int x, int y) {
        const double X = x + 0.5, Y = y + 0.5;
        const double cx = std::clamp(X, x0 + r, x1 - r), cy = std::clamp(Y, y0 + r, y1 - r);
        double d, s;
        if (X != cx && Y != cy) {
            d = std::hypot(X - cx, Y - cy) - r;
            const double a = std::atan2(std::abs(Y - cy), std::abs(X - cx)) * r;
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

Image Pattern(Art& art, int kind) {
    const Image t = kind == 4 ? art.Tex("LPocketBtn", "DeviceAppPattern04^r") : art.Tex("LCmnBg", "CmnBgDot^s");
    if (t.Empty())
        return t;
    const int n = kind == 4 ? 32 : kind == 1 ? 80 : 56;
    Image tile = draw::Resize(t, n, n);
    for (size_t i = 0; kind == 4 && i + 3 < tile.rgba.size(); i += 4)
        tile.rgba[i + 3] = tile.rgba[i]; // WHY: the texture's red channel is the stripe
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

struct PosterSource {
    Image img;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};

// WHY: special characters' poster art is Layout_NpcPoster_<npc>, villagers' Layout_NpcBromide_<npc>: a 256 x 256 texture whose centred 4:5 part the poster shows; else the poster's 128 px item icon, its picture at (20, 9)-(108, 119); the item table's poster icons share one leaf
PosterSource FindPoster(Art& art, std::string_view who, bool photo = false) {
    PosterSource s;
    if (who.empty())
        return s;
    std::string up{who};
    if (up[0] >= 'a' && up[0] <= 'z')
        up[0] = static_cast<char>(up[0] - 'a' + 'A');
    const std::string npcs[] = {"NpcNml" + up, "NpcSp" + up};
    const char* const order[2][2] = {{"Layout_NpcPoster_", "Layout_NpcBromide_"}, {"Layout_NpcBromide_", "Layout_NpcPoster_"}};
    for (const char* fam : order[photo ? 1 : 0])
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

void Sharpen(Image& img) {
    const int w = img.w, h = img.h;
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
                             sum[r[4] + i];
            uint8_t mn = 255, mx = 0;
            for (const size_t o : r)
                mn = std::min(mn, lo[o + i]), mx = std::max(mx, hi[o + i]);
            p[i] = static_cast<uint8_t>(std::clamp<int>((p[i] * 512 - blur + 128) >> 8, mn, mx));
        }
    }
}

Image CoverPicture(const PosterSource& s, int w, int h, int ax) {
    const Image pic = draw::Crop(s.img, s.x0, s.y0, s.x1, s.y1);
    const double k = std::max(double(w) / pic.w, double(h) / pic.h);
    const int rw = std::max(w, static_cast<int>(std::lround(pic.w * k)));
    const int rh = std::max(h, static_cast<int>(std::lround(pic.h * k)));
    Image big = draw::Resize(pic, rw, rh);
    if (k > 1.2)
        Sharpen(big);
    const int ox = (rw - w) * ax / 100, oy = (rh - h) / 2;
    return rw == w && rh == h ? big : draw::Crop(big, ox, oy, ox + w, oy + h);
}

#if EDEN_ACNH_DIAGNOSTICS
std::mutex log_mutex;
std::string art_log;
#endif

bool Board(Art& art, const ArtKey& key, int kind, const Pal& p, Image& out) {
    const int w = std::clamp(key.Int("w", 1088), 600, 1100), h = std::clamp(key.Int("h", 774), 300, evcard::BoardImgH - 8);
    const int aw = std::clamp(key.Int("aw", 532), 100, w - 200);
    out = Image(1100, evcard::BoardImgH);
    const int x0 = (1100 - w) / 2, y0 = (evcard::BoardImgH - h - 8) / 2, x1 = x0 + w, y1 = y0 + h;
    RRect(out, x0, y0 + 8, x1, y1 + 8, 34, Th(Mul(p.acc, 0.78)));
    RRect(out, x0, y0, x1, y1, 34, Th(p.acc));
    RRect(out, x0 + 6, y0 + 6, x1 - 6, y1 - 6, 28, Th(Cream));
    const gameicons::Source src = gameicons::From(art);
    const Rgba seam = Th(draw::Mix(p.acc, Cream, 0.5f));
    const bool panel = key.Flag("plain");
    const int sn = panel ? evcard::PanelSeam : 16;
    if (!gameicons::Stitch(src, out, x0 + sn, y0 + sn, x1 - sn, y1 - sn, 18, 4, 18, 12, seam))
        DashedRound(out, x0 + sn, y0 + sn, x1 - sn, y1 - sn, 18, 4, 18, 12, seam);
    const int Inset = panel ? evcard::PanelInset : 38;
    const int ax = x0 + Inset, ay = y0 + Inset;
    const Image tile = Pattern(art, kind);
    const bool plain = key.Flag("plain") && kind != 4;
    RoundFill(out, ax, ay, ax + aw, y1 - Inset, 22, [&](int x, int y) {
        if (plain)
            return Th(p.pat);
        return Th(tile.Empty() ? PatternAt(p, kind, x - ax, y - ay)
                               : draw::Mix(p.pat, p.pat2, tile.At((x - ax) % tile.w, (y - ay) % tile.h)[3] / 255.0f));
    });
    const int cx = ax + aw + 20;
    RRect(out, cx + 4, ay + 6, cx + 64, ay + 66, 30, Th(p.acc));
    const Image mus = key.Int("m", 0) ? draw::MaskTint(art.Tex("LBookItemName", "IconMuseum^s"), Cream) : Image{};
    if (mus.Empty()) {
        Glyph(art, out, key.Int("b", p.badge), cx + 34, ay + 36, 37, Cream);
    } else {
        const Image f = draw::Fit(mus, 40, 40);
        draw::Composite(out, f, cx + 34 - f.w / 2, ay + 36 - f.h / 2);
    }
    if (const Image line = gameicons::Dashes(src, x1 - 40 - cx, 4, 30, Th(p.dash)); !line.Empty())
        draw::Paste(out, line, cx, ay + 86);
    else for (int x = cx; x < x1 - 40; x += 30)
        RRect(out, x, ay + 86, std::min(x + 18, x1 - 40), ay + 90, 2, Th(p.dash));
    return true;
}

bool Poster(Art& art, const ArtKey& key, const Pal& p, Image& out, std::string& note) {
    const int w = std::clamp(key.Int("w", 488), 100, 640), h = std::clamp(key.Int("h", 610), 100, 760);
    constexpr int B = 12;
    out = key.Flag("fit") ? Image(w, h + 6) : Image(std::max(488, w + 6), std::max(616, h + 6));
    Plate(art, out, 0, 6, w, h + 6, 8, Th(Shade));
    Plate(art, out, 0, 0, w, h, 8, Th(Cream));
    const PosterSource src = FindPoster(art, key.Str("who"), key.Flag("ph"));
    note = " src " + std::to_string(src.x1 - src.x0) + "x" + std::to_string(src.y1 - src.y0);
    const auto stamp = [&] {
        if (!key.Flag("td"))
            return;
        const Image tx = gameicons::From(art).text("ui", key.Int("de", 0) ? "Heute gesprochen" : "Talked today", 26, Cream);
        if (tx.Empty())
            return;
        const int sw = tx.w + 40 + 34, sh = 48, x0 = B + 14, y0 = h - B - 14 - sh;
        Plate(art, out, x0, y0 + 4, x0 + sw, y0 + sh + 4, sh / 2, Th(Shade));
        Plate(art, out, x0, y0, x0 + sw, y0 + sh, sh / 2, Th(p.acc));
        Glyph(art, out, 11, x0 + 20 + 13, y0 + sh / 2.0, 26, Cream);
        draw::Composite(out, tx, x0 + 20 + 34, y0 + (sh - tx.h) / 2);
    };
    if (!src.img.Empty()) {
        draw::Composite(out, CoverPicture(src, w - 2 * B, h - 2 * B, std::clamp(key.Int("ax", 50), 0, 100)), B, B);
        stamp();
        return true;
    }
    draw::FillRect(out, B, B, w - B, h - B, p.light);
    const std::string who = key.Str("who");
    Image face;
    if (!who.empty() && art.Load("icon/npc/" + who, face) && !face.Empty()) {
        const Image f = draw::Fit(face, (w - 2 * B) * 0.9, (h - 2 * B) * 0.9);
        draw::Composite(out, f, (w - f.w) / 2, (h - f.h) / 2);
    }
    stamp();
    return true;
}

bool Frame(Art& art, const ArtKey& key, Image& out) {
    const int w = std::clamp(key.Int("w", 160), 24, 640), h = std::clamp(key.Int("h", w), 24, 700);
    const int b = std::clamp(key.Int("b", std::max(5, w / 16)), 3, 24), sh = std::max(3, h / 30);
    const double r = std::max(4.0, w / 22.0);
    out = Image(w, h + sh);
    const Rgba frame = theme::Mode() == 0 ? Cream : C(238, 228, 202);
    Plate(art, out, 0, sh, w, h + sh, r, Th(Shade));
    if (theme::Mode() == 0) {
        Plate(art, out, 0, 0, w, h, r, Edge);
        Plate(art, out, 3, 3, w - 3, h - 3, r - 2, frame);
    } else
        Plate(art, out, 0, 0, w, h, r, frame);
    RRect(out, b, b, w - b, h - b, std::max(2.0, r - b / 2.0), Th(key.Col("c", C(246, 235, 203))));
    return true;
}

bool NamePlate(Art& art, const ArtKey& key, const Pal& p, Image& out) {
    constexpr int W = 532, H = 84;
    const int w = std::clamp(key.Int("w", 300), 160, 508), x0 = (W - w) / 2, x1 = x0 + w;
    out = Image(W, 106);
    const Rgba rib = p.rib.r == Special.rib.r && p.rib.b == Special.rib.b ? (theme::Mode() ? C(200, 140, 24) : p.rib) : Th(p.rib);
    const Image mask = ui::NamePlateMask(art, w, H);
    if (mask.Empty()) {
        RRect(out, x0, 0, x1, H, H / 2, rib);
        return true;
    }
    const theme::Scope raw{0};
    for (int d = 2; d <= 10; d += 2)
        draw::Composite(out, draw::MaskTint(mask, {40, 30, 16, 14}), x0, d);
    draw::Composite(out, draw::MaskTint(mask, rib), x0, 0);
    return true;
}

void Icon(Art& art, const std::string& route, int cx, int cy, int s, Image& out) {
    Image img;
    if (!art.Load(route, img) || img.Empty())
        return;
    const Image f = draw::Fit(img, s, s);
    draw::Composite(out, f, cx - f.w / 2, cy - f.h / 2);
}

void Paper(Art& art, Image& out, int top, int h) {
    Plate(art, out, 0, top + 6, out.w, top + h + 6, 20, Th(Shade));
    Plate(art, out, 0, top, out.w, top + h, 20, Th(Edge));
    Plate(art, out, 3, top + 3, out.w - 3, top + h - 3, 17, Th(Cream));
    if (theme::Mode() == 0)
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
        Disc(art, out, 18, y + 12, 56, theme::IconPlate(p.light));
        if (const std::string id{key.Str("u" + n)}; !id.empty())
            Icon(art, r < 3 ? "icon/crit/" + n + "/" + id : r == 4 ? "ui/coll/tab/art?s=46" : "icon/item/" + id, 46, y + 40, 46, out); // WHY: the item table's art items share one leaf icon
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
    if (type == 8 || type == 10) {
        static const char* const MonEn[] = {"Jan.", "Feb.", "Mar.", "Apr.", "May", "June", "July", "Aug.", "Sep.", "Oct.", "Nov.", "Dec."};
        static const char* const MonDe[] = {"Jan.", "Feb.", "März", "Apr.", "Mai", "Juni", "Juli", "Aug.", "Sep.", "Okt.", "Nov.", "Dez."};
        const int mo = std::clamp(key.Int("mo", 1), 1, 12), dd = std::clamp(key.Int("dd", 1), 1, 31);
        const evcard::ClockFace face = evcard::ClockTag(std::clamp(key.Int("hr", 0), 0, 23), key.Int("de", 0) != 0);
        const int ty = Top + (h - 92) / 2;
        Plate(art, out, 14, ty, 86, ty + 92, 18, Th(p.acc));
        const gameicons::Source src = gameicons::From(art);
        const Image m = src.text("ui", type == 10 ? face.unit : std::string{(key.Int("de", 0) ? MonDe : MonEn)[mo - 1]}, 22, Cream);
        const Image d = src.text("ui", type == 10 ? face.num : std::to_string(dd), 40, Cream);
        if (type == 10) {
            if (!d.Empty())
                draw::Composite(out, d, 50 - d.w / 2, ty + 14);
            if (!m.Empty())
                draw::Composite(out, m, 50 - m.w / 2, ty + 78 - m.h);
            Pin(art, out, W / 2.0 - 12, 0, 24 / 36.0, p.acc, true);
            return true;
        }
        if (!m.Empty())
            draw::Composite(out, m, 50 - m.w / 2, ty + 14);
        if (!d.Empty())
            draw::Composite(out, d, 50 - d.w / 2, ty + 78 - d.h);
        Pin(art, out, W / 2.0 - 12, 0, 24 / 36.0, p.acc, true);
        return true;
    }
    const int item = key.Int("it", 0);
    Disc(art, out, 18, dy, 64, type == 6 ? theme::IconPlate(p.light) : Th(p.acc));
    bool item_drawn = false;
    if (Image img; item > 0 && art.Load("icon/item/" + std::to_string(item), img) && !img.Empty()) {
        // WHY: beside the white signs of the other rows an item stands on the same disc; only the row that counts keeps the item's own white one
        if (type == 9)
            Disc(art, out, 24, dy + 6, 52, Th(Cream));
        draw::PasteC(out, draw::SizeTo(draw::CropAlpha(img, 8), type == 9 ? 38 : 44, 0, 0), 50, dy + 32);
        item_drawn = true;
    }
    if (type == 9) {
        const int all = std::clamp(key.Int("n", 1), 1, 99), got = std::clamp(key.Int("g", 0), 0, all);
        const int y = Top + h / 2 + 14, x0 = 100, x1 = W - 28;
        const Rgba empty = theme::Mode() ? C(140, 136, 196) : EdgeDark;
        if (evcard::DotsFit(all)) {
            constexpr int D = 30, G = 12;
            for (int i = 0; i < all; ++i)
                Disc(art, out, x0 + i * (D + G), y, D, i < got ? Th(p.acc) : empty);
        } else {
            const Image n = gameicons::From(art).text("ui", std::to_string(got) + " / " + std::to_string(all), 26,
                                                      theme::Ink(C(58, 43, 24)));
            const int bx1 = n.Empty() ? x1 : x1 - n.w - 16;
            Pill(art, out, x0, y + 4, bx1, y + 26, theme::Mode() ? empty : Th(p.light));
            if (got > 0)
                Pill(art, out, x0, y + 4, x0 + std::max(22, (bx1 - x0) * got / all), y + 26, Th(p.acc));
            if (!n.Empty())
                draw::Composite(out, n, x1 - n.w, y + 15 - n.h / 2);
        }
    }
    if (type == 6)
        Icon(art, "icon/menu/" + std::string{key.Str("m")}, 50, dy + 32, 46, out);
    if (!item_drawn)
        Glyph(art, out, key.Int("i", 0), 50, dy + 32, 40, Cream);
    if (type == 3) {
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
            Image chip(cw, 64);
            Pill(art, chip, 0, 0, cw, 64, state == 2 ? Th(p.light) : Th(draw::Mix(p.light, Cream, 0.6f)));
            ui::ButtonStripe(art, chip);
            if (state == 2) {
                Disc(art, chip, cw - 42, 17, 30, Th(p.acc));
                Glyph(art, chip, 11, cw - 27, 32, 19, Cream);
            }
            draw::Composite(out, chip, x, y);
            x += cw + 12;
        }
    }
    Pin(art, out, W / 2.0 - 12, 0, 24 / 36.0, p.acc, true);
    return true;
}

bool Sheet(Art& art, const ArtKey& key, const Pal& p, Image& out) {
    const int w = std::clamp(key.Int("w", 1192), 200, 1240), h = std::clamp(key.Int("h", 727), 100, 1000);
    out = Image(w, h + 8);
    Plate(art, out, 0, 8, w, h + 8, 30, Th(Shade));
    Plate(art, out, 0, 0, w, h, 30, Th(Edge));
    Plate(art, out, 3, 3, w - 3, h - 3, 27, Th(Cream));
    const Rgba seam = theme::Look() == 3 ? C(168, 232, 196) : Th(draw::Mix(p.acc, Cream, 0.5f));
    if (!gameicons::Stitch(gameicons::From(art), out, 14, 14, w - 14, h - 14, 20, 4, 18, 12, seam))
        DashedRound(out, 14, 14, w - 14, h - 14, 20, 4, 18, 12, seam);
    return true;
}

bool ArtArea(Art& art, const ArtKey& key, int kind, const Pal& p, Image& out) {
    const int w = std::clamp(key.Int("w", 530), 60, 1200), h = std::clamp(key.Int("h", 667), 60, 1000);
    out = Image(w, h);
    const Image tile = Pattern(art, kind);
    const bool dim = key.Flag("nd") && theme::Look() == 3;
    RoundFill(out, 0, 0, w, h, 20, [&](int x, int y) {
        const Rgba c = tile.Empty() ? PatternAt(p, kind, x, y)
                                    : draw::Mix(p.pat, p.pat2, tile.At(x % tile.w, y % tile.h)[3] / 255.0f);
        if (!dim)
            return Th(c);
        const auto f = [](uint8_t v) { return static_cast<uint8_t>(v * 0.52 + 0.5); };
        return Rgba{f(c.r), f(c.g), f(c.b), c.a};
    });
    return true;
}

bool GlyphDisc(Art& art, const ArtKey& key, const Pal& p, Image& out) {
    const int d = std::clamp(key.Int("d", 68), 24, 200);
    const bool off = key.Flag("o");
    out = Image(d, d);
    Disc(art, out, 0, 0, d, off ? Th(p.light) : Th(p.acc));
    if (const int i = key.Int("i", 0); i > 0)
        Glyph(art, out, i, d / 2.0, d / 2.0, d * 40 / 64.0,
              !off ? Cream : theme::Mode() == 0 ? Th(draw::Mix(p.acc, p.light, 0.45f)) : C(150, 186, 170));
    return true;
}

bool Chip(Art& art, const ArtKey& key, const Pal& p, Image& out) {
    const int w = std::clamp(key.Int("w", 76), 24, 300), h = std::clamp(key.Int("h", 80), 24, 300);
    out = Image(w, h);
    Plate(art, out, 0, 0, w, h, 14, Th(p.light));
    return true;
}

bool Notice(Art& art, const ArtKey& key, Image& out) {
    const int w = std::clamp(key.Int("w", 568), 100, 1200), h = std::clamp(key.Int("h", 80), 40, 200);
    out = Image(w, h);
    Plate(art, out, 0, 0, w, h, 22, Th(NearLight));
    return true;
}

// WHY: the catalog's way: an item you have shows in colour, one you lack faded; the pictures are the items' own icons (Layout_FtrIcon_BromideNpc<Nml|Sp><Label>_Remake_0_0, Layout_FtrIcon_PosterNpc<Nml|Sp><Label>)
bool Keepsake(Art& art, const ArtKey& key, const Pal& p, Image& out) {
    const int w = std::clamp(key.Int("w", 272), 120, 400), h = std::clamp(key.Int("h", 200), 120, 400);
    const bool poster = key.Int("t", 0) == 1, have = key.Int("s", 1) == 2;
    std::string up{key.Str("who")};
    if (up.empty())
        return false;
    if (up[0] >= 'a' && up[0] <= 'z')
        up[0] = static_cast<char>(up[0] - 'a' + 'A');
    Image pic;
    for (const char* fam : {"Nml", "Sp"}) {
        pic = art.ModelIcon(poster ? "Layout_FtrIcon_PosterNpc" + std::string{fam} + up
                                   : "Layout_FtrIcon_BromideNpc" + std::string{fam} + up + "_Remake_0_0");
        if (!pic.Empty())
            break;
    }
    if (pic.Empty())
        return false;
    out = Image(w, h);
    const int fh = std::min(h - 4, (w - 4) * 6 / 5);
    Image f = draw::Fit(draw::CropAlpha(pic), w - 4, fh);
    if (!have) {
        const bool day = theme::Mode() == 0;
        const Rgba bg = day ? Th(Cream) : C(196, 200, 226);
        for (size_t i = 0; i + 3 < f.rgba.size(); i += 4) {
            const int l = (f.rgba[i] * 30 + f.rgba[i + 1] * 59 + f.rgba[i + 2] * 11) / 100;
            f.rgba[i] = static_cast<uint8_t>((l * 45 + bg.r * 55) / 100);
            f.rgba[i + 1] = static_cast<uint8_t>((l * 45 + bg.g * 55) / 100);
            f.rgba[i + 2] = static_cast<uint8_t>((l * 45 + bg.b * 55) / 100);
            f.rgba[i + 3] = static_cast<uint8_t>(f.rgba[i + 3] * (day ? 70 : 60) / 100);
        }
    }
    const int x0 = (w - f.w) / 2, y0 = h - f.h;
    draw::Composite(out, f, x0, y0);
    if (have) {
        const int d = 52, cx = x0 + f.w - d / 2 - 6, cy = y0 + d / 2 + 6;
        Disc(art, out, cx - d / 2, cy - d / 2, d, Th(p.acc));
        Glyph(art, out, 11, cx, cy, d * 0.56, Cream);
    }
    return true;
}
}

bool BuildTalkCard(Art& art, const ArtKey& key, const std::string& piece, Image& out) {
    const int kind = key.Int("k", 0);
    if (kind < 1 || kind > 4)
        return false;
#if EDEN_ACNH_DIAGNOSTICS
    const auto t0 = std::chrono::steady_clock::now();
#endif
    Pal p = PalOf(kind);
    if ((theme::Mode() != 0 || key.Int("th", 0) != 0) && kind != 1 && kind != 4)
        p.pat = Visitor.pat, p.pat2 = Visitor.pat2;
    std::string note;
    bool ok = true;
    if (piece == "tboard")
        ok = Board(art, key, kind, p, out);
    else if (piece == "tposter")
        ok = Poster(art, key, p, out, note);
    else if (piece == "tframe")
        ok = Frame(art, key, out);
    else if (piece == "tribbon")
        ok = NamePlate(art, key, p, out);
    else if (piece == "tfact")
        ok = key.Int("t", 1) == 7 ? Museum(art, key, p, out) : Fact(art, key, p, out);
    else if (piece == "tpin")
        out = Image(36, 40), Pin(art, out, 0, 0, 1, theme::Look() == 3 ? C(31, 38, 94) : p.acc, true);
    else if (piece == "tsheet")
        ok = Sheet(art, key, p, out);
    else if (piece == "tart")
        ok = ArtArea(art, key, kind, p, out);
    else if (piece == "tglyph")
        ok = GlyphDisc(art, key, p, out);
    else if (piece == "tnote")
        ok = Notice(art, key, out);
    else if (piece == "tkeep")
        ok = Keepsake(art, key, p, out);
    else if (piece == "tchip")
        ok = Chip(art, key, p, out);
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

}
