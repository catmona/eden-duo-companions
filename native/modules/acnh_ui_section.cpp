// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_draw.h"
#include "acnh_game_icons.h"
#include "acnh_shape.h"
#include "acnh_ui_art.h"
#include "acnh_ui_prims.h"

#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace acnh {

using namespace shape;

namespace {

constexpr Rgba Hex(uint32_t v) {
    return {static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v), 255};
}
constexpr Rgba Cream = Hex(0xfdfbeb), Pill = Hex(0xe5edd4), Rim = Hex(0xe2cca0);

struct Section {
    const char* name;
    uint32_t tint, pattern, plate, hue;
};
constexpr Section Sections[] = {
    {"drop", 0xeaf5f8, 0xd8ecf2, 0xcbe5ee, 0x58b4d8},  {"talk", 0xfdf0ea, 0xf9e1d7, 0xf8d6c8, 0xe08a68},
    {"rocks", 0xf3f1ed, 0xe6e3dd, 0xdedad2, 0xb0a894}, {"trees", 0xf1f7e0, 0xe1edc6, 0xd2e5ae, 0x8cc048},
    {"dig", 0xf8ecd9, 0xeedcc0, 0xe8cfa8, 0xd89c48},   {"extra", 0xe6f5f0, 0xcfeae2, 0xbfe3d8, 0x4cc0a0},
    {"turn", 0xf5f1f8, 0xe8e0ef, 0xddd1e9, 0xa888d8},  {"todo", 0xfffbe8, 0xefe6c6, 0xfbe6a4, 0xd8b848},
};

Rgba Mix(Rgba a, Rgba b, double t) {
    const auto f = [t](int p, int q) { return static_cast<uint8_t>(std::lround(p * (1 - t) + q * t)); };
    return {f(a.r, b.r), f(a.g, b.g), f(a.b, b.b), 255};
}

template <class F>
void Put(Image& o, Rgba c, F cover) {
    for (int y = 0; y < o.h; ++y)
        for (int x = 0; x < o.w; ++x) {
            const double v = std::clamp(cover(x, y), 0.0, 1.0);
            if (v <= 0)
                continue;
            uint8_t* p = o.At(x, y);
            const double b = p[3] / 255.0 * (1 - v), a = v + b;
            p[0] = static_cast<uint8_t>(std::lround((c.r * v + p[0] * b) / a));
            p[1] = static_cast<uint8_t>(std::lround((c.g * v + p[1] * b) / a));
            p[2] = static_cast<uint8_t>(std::lround((c.b * v + p[2] * b) / a));
            p[3] = static_cast<uint8_t>(std::lround(a * 255));
        }
}
std::function<double(int, int)> Rounded(Art& art, double in, double w, double h, double r) {
    const Image t = art.Tex("LPocketBtn", "Maru128_00^s");
    if (t.Empty())
        return [=](int x, int y) { return std::clamp(0.5 - Box(x + 0.5, y + 0.5, in, in, w - in, h - in, r - in), 0.0, 1.0); };
    const Image disc = draw::CropAlpha(t);
    const int d = static_cast<int>(in);
    auto m = std::make_shared<Image>(draw::Nine(disc, std::min(disc.w, disc.h) / 2 - 1, w - 2 * d, h - 2 * d, r - d));
    return [m, d](int x, int y) {
        return x >= d && y >= d && x - d < m->w && y - d < m->h ? m->At(x - d, y - d)[3] / 255.0 : 0.0;
    };
}

}

bool BuildSectionArt(Art& art, const ArtKey& key, const std::string& piece, Image& out) {
    const bool night = theme::Mode() != 0;
    if (piece == "ring") {
        const double d = key.Num("d", 66), r = d / 2;
        out = Image(static_cast<int>(d), static_cast<int>(d));
        const auto disc = [&](double in) { return Rounded(art, in, d, d, r); };
        Put(out, night ? theme::Draw(Hex(0xc4ac78)) : Hex(0xcbbc93), disc(0));
        Put(out, theme::IconPlate(Hex(0xe8debf)), disc(2));
        return true;
    }
    const std::string k = key.Str("k");
    const Section* s = nullptr;
    for (const auto& q : Sections)
        if (k == q.name)
            s = &q;
    if (!s)
        return false;
    const Rgba paper = night ? theme::Fill(Hex(0xfefbea)) : Cream;
    const int w = key.Int("w", 250), h = key.Int("h", 44);
    if (piece == "plate") {
        out = Image(std::max(w, key.Int("cw", w)), h);
        const Rgba c = night ? Mix(paper, Hex(0xb0a894), 0.26) : Mix(Pill, Hex(s->plate), 0.45);
        const Image mask = ui::NamePlateMask(art, w, h);
        if (mask.Empty())
            Put(out, c, Rounded(art, 0, w, h, h / 2.0));
        else
            Put(out, c, [&](int x, int y) { return x < mask.w ? mask.At(x, y)[3] / 255.0 : 0.0; });
        return true;
    }
    if (piece != "box" || w < 60 || h < 60)
        return false;
    out = Image(w, h);
    const Rgba base = night ? Mix(paper, Hex(s->hue), 0.05) : Mix(Cream, Hex(s->tint), 0.42);
    Put(out, night ? theme::Draw(Rim) : Rim, Rounded(art, 0, w, h, 24));
    Put(out, base, Rounded(art, 2, w, h, 24));
    const Rgba seam = night ? Mix(Hex(0xd6ceb4), Hex(s->hue), 0.25) : Hex(0xb8a56c);
    const Image one = gameicons::Dashes(gameicons::From(art), 25, 3, 25, seam);
    const int span = w - 42;
    if (!one.Empty() && span > 24) {
        std::vector<double> cover(one.w + 1, 0.0);
        for (int x = 0; x < one.w; ++x)
            for (int y = 0; y < one.h; ++y)
                cover[x] = std::max(cover[x], one.At(x, y)[3] / 255.0);
        const double step = 25.15;
        const int n = span / 25 + 1;
        static constexpr double across[] = {0.26, 0.85, 0.31};
        Image line(static_cast<int>((n - 1) * step) + 13, 3);
        for (int x = 0; x < line.w; ++x) {
            const int i = std::min(n - 1, static_cast<int>(x / step));
            const double u = x - i * step + 0.7;
            const int k = static_cast<int>(u);
            const double a = k + 1 < static_cast<int>(cover.size()) ? cover[k] + (cover[k + 1] - cover[k]) * (u - k) : 0.0;
            for (int y = 0; y < 3; ++y) {
                auto* p = line.At(x, y);
                p[0] = seam.r, p[1] = seam.g, p[2] = seam.b;
                p[3] = static_cast<uint8_t>(std::lround(255 * a * across[y]));
            }
        }
        draw::Paste(out, line, 21, 55);
    }
    return true;
}

}
