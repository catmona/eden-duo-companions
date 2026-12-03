// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ui/map/marker: the Map page's round badge (T9 R mock, build.py marker()): a cream rim with a tail
// below it, a baked 3/3 34% drop shadow, an inner disc (250,240,214) inset 6 px holding the face
// (empty margin cropped, fitted at d-8, clipped to that disc). ?s=<d> (default 50); ?ring=<hex>
// paints a ring inset 3 (the player pin, d=56 orange). The image is square, (d+21) px a side; the
// tail tip, the anchor, is at x = w/2, y = h - 6, so the manifest anchors at (h-6)/h. ?c=[&dy=]:
// a fixed canvas with the tip at h - 12 (moved by dy); ?rim=<hex> / ?fill=<hex>: a visitor's coloured rim and
// inner disc. Above d = 50 (the zoomed map's badges) the tail and insets grow with the head.
// ?in=<px>: the villager is indoors: no pin, the bare face d px large with a thin cream (&ring=: orange) edge, its
// middle <px> right of and above the tip; 0 = in the middle of the canvas (the filter chip).
// ui/map/ring?w=&h=[&c=]: the ground ring under a tapped outdoor resident; c = a square canvas the
// ring is centred in (the selection markers are drawn into a fixed size x size box). ?dy=: moved
// down; ?gap=<px>: the far arc is left out that far each side of the middle (round a house).
#include <algorithm>
#include <cmath>

#include "acnh_draw.h"
#include "acnh_ui_art.h"

namespace acnh {
namespace {

/// The pixels a layer can touch: a badge fills a small part of its fan canvas.
struct Area {
    int x0 = 0, y0 = 0, x1 = 1 << 16, y1 = 1 << 16;
};

template <class Pred>
void Layer(Image& dst, Pred inside, Rgba c, double alpha_k, int dx, int dy, Area in = {}) {
    constexpr int N = 4;
    for (int y = std::max(0, in.y0); y < std::min(dst.h, in.y1); ++y)
        for (int x = std::max(0, in.x0); x < std::min(dst.w, in.x1); ++x) {
            int hit = 0;
            for (int j = 0; j < N; ++j)
                for (int i = 0; i < N; ++i)
                    hit += inside(x - dx + (i + 0.5) / N, y - dy + (j + 0.5) / N) ? 1 : 0;
            if (!hit)
                continue;
            const int a = static_cast<int>(std::lround(255.0 * alpha_k * hit / (N * N)));
            Image one{1, 1};
            one.rgba = {c.r, c.g, c.b, static_cast<uint8_t>(a)};
            draw::Composite(dst, one, x, y);
        }
}

} // namespace

bool BuildMapRing(const ArtKey& key, Image& out) {
    const int w = std::clamp(key.Int("w", 64), 8, 400), h = std::clamp(key.Int("h", 26), 4, 200);
    const int cv = std::clamp(key.Int("c", 0), 0, 640);
    out = cv ? Image{cv, cv} : Image{w + 4, h + 4}; // c: square canvas, the runtime fits the ring into a size x size box
    const double cx = out.w / 2.0, cy = out.h / 2.0 + key.Int("dy", 0), gap = key.Int("gap", 0);
    const auto ring = [&](double ra, double rb, double th) {
        return [=](double x, double y) {
            const double u = (x - cx) / ra, v = (y - cy) / rb;
            const double iu = (x - cx) / (ra - th), iv = (y - cy) / (rb - th);
            return u * u + v * v <= 1.0 && iu * iu + iv * iv >= 1.0 &&
                   (y >= cy || std::abs(x - cx) >= gap);
        };
    };
    const double th = std::max(2.5, h * 0.22);
    Layer(out, ring(w / 2.0, h / 2.0, th), Rgba{255, 252, 240, 255}, 1.0, 0, 0);
    Layer(out, ring(w / 2.0 - 1.5, h / 2.0 - 1.5, th - 3), Rgba{237, 154, 33, 255}, 1.0, 0, 0);
    return true;
}

bool BuildMapMarker(const Image& face, const ArtKey& key, Image& out) {
    const int d = std::clamp(key.Int("s", 50), 16, 120);
    constexpr int Pad = 6;
    const int cv = std::clamp(key.Int("c", 0), 0, 400);
    const int w = cv ? cv : d + 2 * Pad + 9, h = w; // square: the runtime fits the marker into size x size
    const double r = d / 2.0, k = std::max(1.0, d / 50.0);
    const double tx = w / 2.0, ty = cv ? h - 12.0 : Pad + d + 9.0;
    const double cx = tx, cy = ty - r - 9 * k + (cv ? key.Int("dy", 0) : 0);
    out = Image{w, h};
    if (key.params.contains("in")) {
        const int off = key.Int("in", 0), edge = std::max(2, d / 14);
        Image tight = draw::CropAlpha(face, 8);
        const Image f = draw::SizeTo(tight.Empty() ? face : tight, d - 2 * edge, 0, 0);
        const int x0 = static_cast<int>(std::lround(tx + off - f.w / 2.0));
        const int y0 = static_cast<int>(std::lround((off ? ty - off : h / 2.0) - f.h / 2.0));
        const auto face_at = [&](double x, double y) { // inside the face's outline, one row and column per px
            const int i = static_cast<int>(std::floor(x)) - x0, j = static_cast<int>(std::floor(y)) - y0;
            return i >= 0 && j >= 0 && i < f.w && j < f.h && f.At(i, j)[3] >= 110;
        };
        const auto grown = [&](double x, double y) {
            for (int a = 0; a < 16; ++a)
                if (face_at(x + edge * std::cos(a * 0.3927), y + edge * std::sin(a * 0.3927)))
                    return true;
            return face_at(x, y);
        };
        const Area at{x0 - edge - 1, y0 - edge - 1, x0 + f.w + edge + 4, y0 + f.h + edge + 4};
        Layer(out, grown, Rgba{0, 0, 0, 255}, 0.34, 2, 2, at);
        Layer(out, grown, key.Col("ring", Rgba{255, 252, 240, 255}), 1.0, 0, 0, at);
        draw::Composite(out, f, x0, y0);
        return true;
    }
    // the tail: from a base 18 px wide inside the head (r - 6 from its centre) narrowing to the tip
    const double t0 = r - 6 * k;
    const auto tail = [=](double x, double y) {
        const double t = y - cy;
        return t >= t0 && t <= ty - cy && std::abs(x - cx) <= 9 * k * (ty - cy - t) / (ty - cy - t0);
    };
    const auto badge = [&](double x, double y) {
        return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r || tail(x, y);
    };
    const auto disc = [&](double inset) {
        const double rr = r - inset;
        return [=](double x, double y) {
            return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= rr * rr;
        };
    };
    const Rgba rim = key.Col("rim", Rgba{255, 252, 240, 255});
    const double far = r + 4; // the head and its shadow
    const Area head{static_cast<int>(cx - far), static_cast<int>(cy - far),
                    static_cast<int>(cx + far) + 1, static_cast<int>(cy + far) + 1};
    const Area all{std::min(head.x0, static_cast<int>(tx) - 8), head.y0,
                   std::max(head.x1, static_cast<int>(tx) + 12), std::max(head.y1, static_cast<int>(ty) + 12)};
    Layer(out, badge, Rgba{0, 0, 0, 255}, 0.34, 3, 3, all);
    Layer(out, badge, rim, 1.0, 0, 0, all);
    if (key.params.contains("ring"))
        Layer(out, disc(3 * k), key.Col("ring", Rgba{237, 154, 33, 255}), 1.0, 0, 0, head);
    Layer(out, disc(6 * k), key.Col("fill", Rgba{250, 240, 214, 255}), 1.0, 0, 0, head);
    if (!face.Empty()) {
        // the icon textures carry an empty margin: crop it so the face fills the disc, and let it
        // run a little past the inner disc (clipped) instead of floating small inside it
        Image tight = draw::CropAlpha(face, 8);
        Image f = draw::SizeTo(tight.Empty() ? face : tight, d - 8, 0, 0);
        // clip to the inner disc (smooth edge from the same coverage the disc layer used)
        const int x0 = static_cast<int>(std::lround(cx - f.w / 2.0));
        const int y0 = static_cast<int>(std::lround(cy + 1 - f.h / 2.0));
        const auto in = disc(6 * k);
        for (int y = 0; y < f.h; ++y)
            for (int x = 0; x < f.w; ++x) {
                int hit = 0;
                for (int j = 0; j < 4; ++j)
                    for (int i = 0; i < 4; ++i)
                        hit += in(x0 + x + (i + 0.5) / 4, y0 + y + (j + 0.5) / 4) ? 1 : 0;
                uint8_t* px = f.At(x, y);
                px[3] = static_cast<uint8_t>(px[3] * hit / 16);
            }
        draw::Composite(out, f, x0, y0);
    }
    return true;
}

} // namespace acnh
