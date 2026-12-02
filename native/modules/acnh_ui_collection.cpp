// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Pieces of the Collection: ui/coll/<piece>, ui/coll/tab/<name>. The artworks come from the player's game files.

#include "acnh_catalog.h"
#include "acnh_collection.h"
#include "acnh_draw.h"
#include "acnh_romfs.h"
#include "acnh_shape.h"
#include "acnh_tex.h"
#include "acnh_ui_art.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

namespace acnh {

using namespace draw;
using namespace shape;

namespace {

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

bool BuildPic(Art& art, const coll::Artwork& a, bool fake, Image& out) {
    const coll::Place b = coll::FitIn(a, out.w, out.h);
    const int x = static_cast<int>(b.x), y = static_cast<int>(b.y), w = static_cast<int>(b.w), h = static_cast<int>(b.h);
    if (!a.statue) {
        if (Image flat = Flat(art, a, fake ? a.res_fake : a.res); !flat.Empty()) {
            Shape(out, 1, C(107, 69, 38), [&](double px, double py) { return Box(px, py, x - 10, y - 10, x + w + 10, y + h + 10, 6); });
            Shape(out, 1, C(138, 95, 60), [&](double px, double py) { return Box(px, py, x - 7, y - 7, x + w + 7, y + h + 7, 4); });
            for (size_t i = 3; i < flat.rgba.size(); i += 4)
                flat.rgba[i] = 255;
            Composite(out, ResizeArea(flat, w, h), x, y);
            return true;
        }
    }
    const Image icon = Icon(art, fake ? a.fake : a.id);
    if (icon.Empty())
        return false;
    if (a.statue) // the spots are parts of the whole icon
        Composite(out, Resize(icon, w, h), x, y);
    else // the icon shows the painting with its own frame, nearly from the front
        Composite(out, Resize(CropAlpha(icon), w + 20, h + 20), x - 10, y - 10);
    return true;
}

/// A ring that closes clockwise from the top: `k` of 12 parts, in a place of 80 x 80.
void BuildRing(const ArtKey& key, Image& out) {
    constexpr double Pi = std::numbers::pi, Rx = 27, Ry = 30;
    constexpr int S = coll::ArtPage::RingBox;
    out = Image(S, S);
    const double end = std::clamp(key.Num("k", 12), 0.0, 12.0) / 12 * 2 * Pi;
    const auto line = [&](double half) {
        return [=](double x, double y) {
            const double dx = x - S / 2.0, dy = y - S / 2.0;
            double at = std::atan2(dx / Rx, -dy / Ry);
            if (at < 0)
                at += 2 * Pi;
            if (at > end) // the nearer of the two round ends
                return std::min(std::hypot(dx, dy + Ry), std::hypot(dx - Rx * std::sin(end), dy + Ry * std::cos(end))) - half;
            return std::abs(Ellipse(x, y, S / 2.0, S / 2.0, Rx, Ry)) - half;
        };
    };
    Shape(out, 1, C(255, 255, 249), line(6));
    Shape(out, 1, key.Col("c", C(63, 154, 90)), line(3));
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
        BuildRing(key, out);
        return true;
    }
    if (piece == "badge") { // genuine / fake
        const int s = std::clamp(key.Int("s", 56), 8, 120);
        const bool no = key.Flag("no");
        out = Image(s, s);
        const double k = s / 56.0;
        Shape(out, k, C(255, 251, 233), [](double x, double y) { return Circle(x, y, 28, 28, 27.5); });
        Shape(out, k, no ? C(216, 54, 42) : C(63, 154, 90), [](double x, double y) { return Circle(x, y, 28, 28, 23.5); });
        Shape(out, k, C(255, 255, 255), [&](double x, double y) {
            return no ? std::min(Seg(x, y, 20, 20, 36, 36, 3.4), Seg(x, y, 36, 20, 20, 36, 3.4))
                      : std::min(Seg(x, y, 17.5, 29, 25, 36, 3.4), Seg(x, y, 25, 36, 38, 21, 3.4));
        });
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
        if (key.Flag("off")) { // missing: paler and nearly grey
            for (size_t p = 0; p + 3 < i.rgba.size(); p += 4) {
                const double g = 0.3 * i.rgba[p] + 0.59 * i.rgba[p + 1] + 0.11 * i.rgba[p + 2];
                for (int c = 0; c < 3; ++c)
                    i.rgba[p + c] = static_cast<uint8_t>(std::lround(i.rgba[p + c] * 0.25 + g * 0.75));
            }
            i = Fade(i, 0.36);
        }
        Composite(out, i, (w - i.w) / 2, (h - i.h) / 2);
        return true;
    }
    return false;
}

} // namespace acnh
