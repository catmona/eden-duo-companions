// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Pieces of the Collection: ui/coll/<piece>, ui/coll/tab/<name>. The artworks come from the player's game files.

#include "acnh_catalog.h"
#include "acnh_collection.h"
#include "acnh_draw.h"
#include "acnh_game_icons.h"
#include "acnh_msbt.h"
#include "acnh_romfs.h"
#include "acnh_shape.h"
#include "acnh_tex.h"
#include "acnh_ui_art.h"
#include "acnh_ui_prims.h"
#include "acnh_ui_theme.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

namespace acnh {

using namespace draw;
using namespace shape;

namespace {

constexpr double Pi6 = std::numbers::pi / 6;

const coll::Artwork* Find(int id) {
    for (const auto& a : coll::Artworks)
        if (a.id == id)
            return &a;
    return nullptr;
}

Image Icon(Art& art, int id) {
    for (const auto& name : art.Cat().ItemIcons(static_cast<uint16_t>(id), true))
        if (Image i = art.ModelIcon(name); !i.Empty())
            return i;
    return {};
}

/// The flat painting out of the furniture's model: its largest colour texture of the painting's own shape.
/// Anything else (a frame, a shared sheet) is not taken; the caller then draws the item icon.
Image Flat(Art& art, const coll::Artwork& a, const char* res) {
    const auto arc = art.Rom().Model(res);
    if (!arc)
        return {};
    const std::vector<uint8_t>* best = nullptr;
    TexInfo tex;
    for (const auto& [name, bytes] : arc->members)
        for (const auto& t : BntxList(bytes)) {
            bool data = t.w < 128 || t.h < 128 || std::abs(std::log(static_cast<double>(t.w) / t.h * a.h / a.w)) > 0.06;
            for (const char* end : {"_Nrm", "_Mix", "_Rgh", "_Ao", "_AO", "_Emm", "_Mtl", "_Spm"})
                data |= t.name.ends_with(end);
            if (!data && (!best || t.w * t.h > tex.w * tex.h)) {
                best = &bytes;
                tex = t;
            }
        }
    Image out;
    if (best)
        BfresBntxDecode(*best, tex.name, out);
    return out;
}

/// Alpha of `a` grown by `r` px (a round max filter): the light casing of a mark.
std::vector<uint8_t> Grow(const std::vector<uint8_t>& a, int w, int h, int r) {
    std::vector<uint8_t> o(a.size());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int m = 0;
            for (int dy = -r; dy <= r && m < 255; ++dy)
                for (int dx = -r; dx <= r; ++dx) {
                    const int u = x + dx, v = y + dy;
                    if (u < 0 || v < 0 || u >= w || v >= h || dx * dx + dy * dy > r * r + r)
                        continue;
                    m = std::max<int>(m, a[static_cast<size_t>(v * w + u)]);
                }
            o[static_cast<size_t>(y * w + x)] = static_cast<uint8_t>(m);
        }
    return o;
}

/// The picture in a white photo frame with a cream mat and the one soft shadow (none on AMOLED).
bool BuildPic(Art& art, const coll::Artwork& a, bool fake, Image& out) {
    const coll::Place b = coll::FitIn(a, out.w, out.h);
    const int x = static_cast<int>(b.x), y = static_cast<int>(b.y), w = static_cast<int>(b.w), h = static_cast<int>(b.h);
    const double e = coll::Frame;
    Image pic;
    if (!a.statue)
        if (Image flat = Flat(art, a, fake ? a.res_fake : a.res); !flat.Empty()) {
            for (size_t i = 3; i < flat.rgba.size(); i += 4)
                flat.rgba[i] = 255;
            pic = ResizeArea(flat, w, h);
        }
    if (pic.Empty()) { // the item icon: the spots of a statue are parts of it
        const Image icon = Icon(art, fake ? a.fake : a.id);
        if (icon.Empty())
            return false;
        pic = a.statue ? Resize(icon, w, h) : Fit(CropAlpha(icon), w + 8, h + 8);
    }
    if (theme::Mode() != 2)
        ui::SoftShadow(art, out, x - e, y - e + 4, w + 2 * e, h + 2 * e, 8, 4, WithAlpha(C(107, 84, 38), 90));
    Shape(out, 1, C(255, 255, 255), [&](double px, double py) { return Box(px, py, x - e, y - e, x + w + e, y + h + e, 8); });
    Shape(out, 1, C(241, 234, 210), [&](double px, double py) { return Box(px, py, x - e + 10, y - e + 10, x + w + e - 10, y + h + e - 10, 3); });
    Composite(out, pic, x + (w - pic.w) / 2, y + (h - pic.h) / 2);
    return true;
}

/// A ring that closes clockwise from the top: `k` of 12 parts, in a place of 80 x 80. The game gauge
/// (LPointGauge CircleGaugeBase^s, its top left quarter) at 60 px with a light casing of 4 px.
void BuildRing(Art& art, const ArtKey& key, Image& out) {
    constexpr double Pi = std::numbers::pi;
    constexpr int S = coll::ArtPage::RingBox, D = 60, Case = 4;
    out = Image(S, S);
    const double end = std::clamp(key.Num("k", 12), 0.0, 12.0) / 12 * 2 * Pi;
    const Rgba col = theme::Draw(key.Col("c", C(63, 154, 90))), rim = theme::Draw(C(255, 255, 249));
    const Image q = art.Tex("LPointGauge", "CircleGaugeBase^s");
    if (q.Empty()) { // drawn
        constexpr double R = 27;
        const auto line = [&](double half) {
            return [=](double x, double y) {
                const double dx = x - S / 2.0, dy = y - S / 2.0;
                double at = std::atan2(dx, -dy);
                if (at < 0)
                    at += 2 * Pi;
                if (at > end)
                    return std::min(std::hypot(dx, dy + R), std::hypot(dx - R * std::sin(end), dy + R * std::cos(end))) - half;
                return std::abs(std::hypot(dx, dy) - R) - half;
            };
        };
        Shape(out, 1, C(255, 255, 249), line(7));
        Shape(out, 1, key.Col("c", C(63, 154, 90)), line(3));
        return;
    }
    const Image ring = ResizeArea(CropAlpha(Mirror4(q)), D, D);
    std::vector<uint8_t> a(static_cast<size_t>(S * S));
    const int o = (S - D) / 2;
    for (int y = 0; y < D; ++y)
        for (int x = 0; x < D; ++x) {
            const double dx = x + 0.5 - D / 2.0, dy = y + 0.5 - D / 2.0;
            double at = std::atan2(dx, -dy);
            if (at < 0)
                at += 2 * Pi;
            const double cut = std::clamp((end - at) * D / 2 + 0.5, 0.0, 1.0); // soft end of an open ring
            a[static_cast<size_t>((y + o) * S + x + o)] =
                static_cast<uint8_t>(std::lround(ring.rgba[static_cast<size_t>(y * D + x) * 4 + 3] * cut));
        }
    const auto casing = Grow(a, S, S, Case);
    for (size_t i = 0; i < a.size(); ++i) {
        const double k = a[i] / 255.0, c = casing[i] / 255.0, al = k + c * (1 - k);
        if (al <= 0)
            continue;
        uint8_t* p = &out.rgba[i * 4];
        p[0] = static_cast<uint8_t>(std::lround((col.r * k + rim.r * c * (1 - k)) / al));
        p[1] = static_cast<uint8_t>(std::lround((col.g * k + rim.g * c * (1 - k)) / al));
        p[2] = static_cast<uint8_t>(std::lround((col.b * k + rim.b * c * (1 - k)) / al));
        p[3] = static_cast<uint8_t>(std::lround(al * 255));
    }
}

/// Genuine or fake: a cream disc, green or red inside, the game tick (BtnOpt_Root) or cross (ParkExt E14C).
void BuildBadge(Art& art, const ArtKey& key, Image& out) {
    const int s = std::clamp(key.Int("s", 56), 8, 120);
    const bool no = key.Flag("no");
    out = Image(s, s);
    const double k = s / 56.0;
    Shape(out, k, C(255, 251, 233), [](double x, double y) { return Circle(x, y, 28, 28, 27.5); });
    Shape(out, k, no ? C(216, 54, 42) : C(63, 154, 90), [](double x, double y) { return Circle(x, y, 28, 28, 23.5); });
    const Rgba white = C(255, 255, 255);
    if (!no) {
        const Image t = art.Tex("BtnOpt_Root", "IconCatCheck_64^s");
        if (!t.Empty()) {
            const theme::Scope raw{0}; // the marks stay white in every look
            PasteC(out, Fit(CropAlpha(MaskTint(t, white)), 0.5 * s, 0.5 * s), s / 2.0, s / 2.0);
            return;
        }
    } else {
        const auto src = gameicons::From(art);
        std::string g;
        AppendUtf8(g, 0xE14C);
        bool ok = static_cast<bool>(src.text);
        const theme::Scope raw{0};
        for (int i = 0; i < 12 && ok; ++i) { // bold: the sign 2 units round its place
            const Image t = src.text("parkext", g, std::max(8.0, 21 * k * 1.3), white);
            ok = !t.Empty();
            if (ok)
                PasteC(out, Fit(CropAlpha(t), 21 * k, 21 * k), s / 2.0 + 2 * k * std::cos(i * Pi6), s / 2.0 + 2 * k * std::sin(i * Pi6));
        }
        if (ok)
            return;
    }
    const theme::Scope raw{0};
    Shape(out, k, white, [&](double x, double y) { // drawn, without the game pictures
        return no ? std::min(Seg(x, y, 20, 20, 36, 36, 3.4), Seg(x, y, 36, 20, 20, 36, 3.4))
                  : std::min(Seg(x, y, 17.5, 29, 25, 36, 3.4), Seg(x, y, 25, 36, 38, 21, 3.4));
    });
}

void BuildTab(const std::string& name, Image& out) {
    const double k = out.w / 40.0;
    if (name == "flowers") {
        for (int i = 0; i < 5; ++i) {
            const double t = (i * 72 - 90) * std::numbers::pi / 180;
            Shape(out, k, C(217, 92, 108), [&](double x, double y) { return Circle(x, y, 20 + 10 * std::cos(t), 20.5 + 10 * std::sin(t), 7.6); });
        }
        Shape(out, k, C(250, 208, 78), [](double x, double y) { return Circle(x, y, 20, 20.5, 6.2); });
        return;
    }
    Shape(out, k, C(107, 69, 38), [](double x, double y) { return Box(x, y, 3, 5, 37, 35, 4); });
    Shape(out, k, C(214, 166, 104), [](double x, double y) { return Box(x, y, 5, 7, 35, 33, 2.5); });
    const auto in = [](double x, double y) { return Box(x, y, 8.5, 10.5, 31.5, 29.5, 1); };
    Shape(out, k, C(169, 216, 222), in);
    Shape(out, k, C(255, 226, 122), [&](double x, double y) { return std::max(in(x, y), Circle(x, y, 25.5, 15.5, 2.8)); });
    Shape(out, k, C(95, 168, 106), [&](double x, double y) { return std::max(in(x, y), Circle(x, y, 15, 34, 11.5)); });
    Shape(out, k, C(63, 134, 82), [&](double x, double y) { return std::max(in(x, y), Circle(x, y, 28, 35, 9.5)); });
}

} // namespace

bool BuildCollectionArt(Art& art, const ArtKey& key, const std::string& piece, const std::string& name, Image& out) {
    const int w = std::clamp(key.Int("w", 84), 1, 600), h = std::clamp(key.Int("h", 76), 1, 400);
    if (piece == "tab") {
        const int s = std::clamp(key.Int("s", 40), 8, 200);
        out = Image(s, s);
        BuildTab(name, out);
        return true;
    }
    if (piece == "cell") { // its right and lower line; the page draws the frame
        out = Image(w, h);
        Shape(out, 1, C(249, 242, 212), [](double, double) { return -1.0; });
        Shape(out, 1, C(195, 183, 138), [&](double x, double y) { return std::min(w - 2 - x, h - 2 - y); });
        return true;
    }
    if (piece == "sel") {
        out = Image(w, h);
        Shape(out, 1, C(50, 38, 26), [&](double x, double y) { return Box(x, y, 0, 0, w, h, 14); });
        Shape(out, 1, C(251, 245, 185), [&](double x, double y) { return Box(x, y, 4, 4, w - 4, h - 4, 10); });
        return true;
    }
    if (piece == "ring") {
        BuildRing(art, key, out);
        return true;
    }
    if (piece == "badge") {
        BuildBadge(art, key, out);
        return true;
    }
    if (piece == "mat") {
        // the cream mat behind the chosen work (art page, collect12): k = the work's place in the list * 4 + the looks;
        // it hugs the photo frame that ui/coll/pic draws in the same w x h place, so a wide painting no longer sits in
        // a box far taller than itself
        const int at = key.Int("k", -1) / 4;
        if (at < 0 || at >= static_cast<int>(coll::Artworks.size()))
            return false;
        const theme::Scope look(key.Int("k", 0) % 4); // k's low part is the look (thv): the night mat is the night
                                                      // paper, not day cream on indigo (r5 M10, art and wishlist)
        const coll::Place b = coll::FitIn(coll::Artworks[static_cast<size_t>(at)], w, h);
        const double top = std::max(0.0, b.y - coll::Frame - 10), bot = std::min<double>(h, b.y + b.h + coll::Frame + 14);
        out = Image(w, h);
        Shape(out, 1, theme::Fill(C(243, 232, 200)), [&](double x, double y) { return Box(x, y, 0, top, w, bot, 16); });
        return true;
    }
    const coll::Artwork* a = Find(key.Int("id", 0));
    if (!a)
        return false;
    out = Image(w, h);
    if (piece == "pic") {
        return BuildPic(art, *a, key.Flag("fake"), out);
    }
    if (piece == "icon") {
        Image i = Icon(art, a->id);
        if (i.Empty())
            return false;
        i = Fit(CropAlpha(i), w, h);
        if (theme::Mode()) { // the night looks: the dark paintings and statues lifted (gamma 0.55: 40-60 % -> 60-75 %); the
                             // missing ones too (they are most of a new save's grid), so this comes before the fade below
            std::array<uint8_t, 256> lift{};
            for (int v = 0; v < 256; ++v)
                lift[static_cast<size_t>(v)] = static_cast<uint8_t>(std::lround(255 * std::pow(v / 255.0, 0.55)));
            for (size_t p = 0; p + 3 < i.rgba.size(); p += 4)
                for (int c = 0; c < 3; ++c)
                    i.rgba[p + c] = lift[i.rgba[p + c]];
        }
        if (key.Flag("off")) { // missing: paler and nearly grey (in the night looks a little less faded: the ground is dark)
            for (size_t p = 0; p + 3 < i.rgba.size(); p += 4) {
                const double g = 0.3 * i.rgba[p] + 0.59 * i.rgba[p + 1] + 0.11 * i.rgba[p + 2];
                for (int c = 0; c < 3; ++c)
                    i.rgba[p + c] = static_cast<uint8_t>(std::lround(i.rgba[p + c] * 0.25 + g * 0.75));
            }
            i = Fade(i, theme::Mode() ? 0.62 : 0.36);
        }
        const int ox = (w - i.w) / 2, oy = (h - i.h) / 2;
        Composite(out, i, ox, oy);
        if (key.Flag("off")) {
            // a missing white statue faded on the pale tile was all but gone (b05 art 3): the shape gets a 2 px edge in
            // the page's muted ink, 3:1 or more on the tile in both looks, so every missing work reads as its outline
            const Rgba edge = theme::Mode() ? C(196, 188, 214) : C(122, 108, 84);
            const auto solid = [&](int x, int y) {
                x -= ox, y -= oy;
                return x >= 0 && y >= 0 && x < i.w && y < i.h && i.rgba[(static_cast<size_t>(y) * i.w + x) * 4 + 3] > 24;
            };
            std::vector<uint8_t> ring(static_cast<size_t>(w) * h, 0);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    if (solid(x, y))
                        continue;
                    for (int dy = -2; dy <= 2 && !ring[static_cast<size_t>(y) * w + x]; ++dy)
                        for (int dx = -2; dx <= 2; ++dx)
                            if (dx * dx + dy * dy <= 5 && solid(x + dx, y + dy)) {
                                ring[static_cast<size_t>(y) * w + x] = 1;
                                break;
                            }
                }
            for (size_t p = 0; p < ring.size(); ++p)
                if (ring[p]) {
                    out.rgba[p * 4 + 0] = edge.r, out.rgba[p * 4 + 1] = edge.g, out.rgba[p * 4 + 2] = edge.b;
                    out.rgba[p * 4 + 3] = 255;
                }
        }
        return true;
    }
    return false;
}

} // namespace acnh
