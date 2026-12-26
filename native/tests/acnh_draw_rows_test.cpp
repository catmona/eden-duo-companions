// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Rows of a picture are the same rows cut from the whole one (acnh_draw.h ResizeRows, NineRows), the whole one is the plain
// Lanczos sum, and a card address with a parameter CardArt does not draw is refused (acnh_ui_prims.h CardRowsKnow).
// Not covered, for lack of the game's textures: CardArt, CardRows and the place of CardShadow in a strip.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>
#include <vector>

#include "acnh_draw.h"
#include "acnh_ui_prims.h"

namespace acnh::theme {
Rgba Ink(Rgba c) { return c; }
Rgba Fill(Rgba c) { return c; }
Rgba Draw(Rgba c) { return c; }
}

namespace {
using acnh::Image;
int fails = 0;

void Same(const Image& got, const Image& want, const char* what, int a, int b, int c, int d) {
    if (got.w == want.w && got.h == want.h && got.rgba == want.rgba)
        return;
    if (++fails <= 20)
        std::printf("FAIL %s %d %d %d %d: %dx%d for %dx%d\n", what, a, b, c, d, got.w, got.h, want.w, want.h);
}

/// Flat inside, round and soft at the edges, noise in a band across and in one down.
Image Source(int w, int h) {
    Image out{w, h};
    unsigned seed = 7;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            seed = seed * 1103515245u + 12345u;
            const bool noisy = (y >= h / 3 && y < h / 3 + 9) || (x >= w / 2 && x < w / 2 + 5);
            const int edge = std::min({x, y, w - 1 - x, h - 1 - y});
            uint8_t* p = out.At(x, y);
            for (int c = 0; c < 4; ++c)
                p[c] = static_cast<uint8_t>(noisy ? seed >> (8 + c * 4) : c == 3 ? std::min(255, edge * 23) : 240 - c * 30);
        }
    return out;
}

/// Rows of one colour, runs of equal ones between single ones; `soft` gives them round ends, so a row is not one colour.
Image Bars(int w, int h, bool soft) {
    Image out{w, h};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int run = y % 17 == 16 ? y : y / 17;
            uint8_t* p = out.At(x, y);
            for (int c = 0; c < 4; ++c)
                p[c] = static_cast<uint8_t>(run * 83 + c * 41);
            if (soft)
                p[3] = static_cast<uint8_t>(std::min(255, std::min(x, w - 1 - x) * 40));
        }
    return out;
}

double Lanczos(double x) {
    const auto sinc = [](double v) { return v == 0 ? 1.0 : std::sin(v * std::numbers::pi) / (v * std::numbers::pi); };
    return x > -3 && x < 3 ? sinc(x) * sinc(x / 3) : 0;
}

/// One direction of the Lanczos resize, every pixel summed (Pillow's 22 bit weights).
Image Plain(const Image& in, int to, bool across) {
    const int from = across ? in.w : in.h, other = across ? in.h : in.w;
    const double scale = static_cast<double>(from) / to, wide = std::max(scale, 1.0), reach = 3 * wide;
    Image out{across ? to : in.w, across ? in.h : to};
    for (int i = 0; i < to; ++i) {
        const double centre = (i + 0.5) * scale;
        const int first = std::max(0, static_cast<int>(centre - reach + 0.5)), last = std::min(from, static_cast<int>(centre + reach + 0.5));
        std::vector<double> k;
        double all = 0;
        for (int s = first; s < last; ++s)
            all += k.emplace_back(Lanczos((s - centre + 0.5) * (1 / wide)));
        for (int o = 0; o < other; ++o)
            for (int c = 0; c < 4; ++c) {
                int64_t sum = 1 << 21;
                for (int s = first; s < last; ++s) {
                    const double v = k[static_cast<size_t>(s - first)] / all * (1 << 22);
                    sum += int64_t{(across ? in.At(s, o) : in.At(o, s))[c]} * static_cast<int>(v < 0 ? v - 0.5 : v + 0.5);
                }
                (across ? out.At(i, o) : out.At(o, i))[c] = static_cast<uint8_t>(std::clamp<int64_t>(sum >> 22, 0, 255));
            }
    }
    return out;
}

Image Reference(const Image& in, int w, int h) {
    Image cur = in;
    for (size_t p = 0; p < cur.rgba.size(); p += 4)
        for (size_t c = 0; c < 3; ++c)
            if (const uint32_t a = cur.rgba[p + 3]; a != 255) {
                const uint32_t v = cur.rgba[p + c] * a + 128;
                cur.rgba[p + c] = static_cast<uint8_t>(((v >> 8) + v) >> 8);
            }
    if (w != in.w)
        cur = Plain(cur, w, true);
    if (h != in.h)
        cur = Plain(cur, h, false);
    for (size_t p = 0; p < cur.rgba.size(); p += 4)
        for (size_t c = 0; c < 3; ++c)
            if (const int a = cur.rgba[p + 3]; a != 0 && a != 255)
                cur.rgba[p + c] = static_cast<uint8_t>(std::min(255, 255 * cur.rgba[p + c] / a));
    return cur;
}

/// Every pair of rows of a low picture; of a tall one every single row and the pairs a prime number of rows apart.
template <class F>
void Pairs(int h, F check) {
    const int step = h <= 48 ? 1 : 23;
    for (int y0 = 0; y0 <= h; y0 += step)
        for (int y1 = y0; y1 <= h; y1 += step)
            check(y0, y1);
    for (int y = 0; step > 1 && y < h; ++y)
        check(y, y + 1);
    check(0, h);
}

void Resizes(const Image& src) {
    for (const auto& [w, h] : {std::pair{150, 150}, {150, 47}, {61, 150}, {61, 47}, {40, 211}, {300, 1}, {1, 90}, {1, 1}}) {
        const Image whole = acnh::draw::Resize(src, w, h);
        if (w != src.w || h != src.h)
            Same(whole, Reference(src, w, h), "resize against the plain sum", src.w, src.h, w, h);
        Pairs(h, [&, w = w, h = h](int y0, int y1) {
            Same(acnh::draw::ResizeRows(src, w, h, y0, y1), acnh::draw::Crop(whole, 0, y0, w, y1), "rows of a resize", w, h, y0, y1);
        });
    }
}

void Nines(const Image& src, int border) {
    struct Size {
        double w, h, r;
    };
    for (const Size& s : {Size{120, 90, 28}, {120, 43, 30}, {31, 64, 8.5}, {12, 40, 28}, {90, 1, 5}, {1, 30, 5}, {60.5, 33.5, 11}}) {
        const Image whole = acnh::draw::Nine(src, border, s.w, s.h, s.r);
        Pairs(whole.h, [&](int y0, int y1) {
            Same(acnh::draw::NineRows(src, border, s.w, s.h, s.r, y0, y1), acnh::draw::Crop(whole, 0, y0, whole.w, y1), "rows of a nine-slice",
                 static_cast<int>(s.w), static_cast<int>(s.h), y0, y1);
        });
    }
}

void Known(const char* piece, std::initializer_list<const char*> params, bool want) {
    acnh::ArtKey key;
    key.parts = {"ui", piece};
    for (const char* p : params)
        key.params[p] = "1";
    if (acnh::ui::CardRowsKnow(key) != want) {
        std::printf("FAIL ui/%s with %s: %d\n", piece, params.size() ? *(params.end() - 1) : "nothing", !want);
        ++fails;
    }
}
}

int main() {
    const Image big = Source(150, 150), small = Source(20, 14);
    const Image bars = Bars(70, 90, false), soft = Bars(70, 90, true);
    for (const Image* src : {&big, &small, &bars, &soft}) {
        Resizes(*src);
        Nines(*src, 52);
    }
    Known("card", {"w", "h", "r", "c", "e", "t", "sd", "box", "plain", "sewn", "flat", "ne", "ns", "th", "smooth"}, true);
    Known("card", {}, true);
    for (const char* other : {"nc", "edge", "disc", "stripe", "sh", "dy", "sc", "anything"})
        Known("card", {"w", "h", other}, false);
    Known("capsule", {"w", "h"}, false);
    std::printf(fails ? "DRAW ROWS FAIL %d\n" : "DRAW ROWS PASS\n", fails);
    return fails != 0;
}
