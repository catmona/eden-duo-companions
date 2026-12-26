// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <mutex>
#include <string_view>

#include "acnh_ui_prims.h"
#include "acnh_ui_theme.h"

namespace acnh::ui {

namespace {
struct Grain {
    Image tile;
    int top = 0;
    double mean = 0;
};

const Grain* PaperTile(Art& art, bool recipe = false) {
    static std::mutex lock;
    static Grain grains[2];
    const std::lock_guard guard{lock};
    Grain& g = grains[recipe ? 1 : 0];
    if (!g.tile.Empty())
        return &g;
    const Image t = art.Tex(recipe ? "MenuRecipe" : "LBookDetail", "TexPaper^r");
    if (t.w < 64 || t.h < 64)
        return nullptr;
    std::array<int, 256> count{};
    for (int i = 0; i < t.w * t.h; ++i)
        ++count[t.rgba[i * 4]], g.mean += t.rgba[i * 4];
    g.mean /= t.w * t.h;
    for (int seen = 0; g.top < 255 && (seen += count[g.top]) < t.w * t.h * 4 / 5;)
        ++g.top;
    // WHY: the game's paper texture has no matching edges, and mirrored it shows a pattern
    constexpr int Lap = 32;
    const int pw = t.w - Lap, ph = t.h - Lap;
    const auto row = [&](int x, int y) {
        const double a = t.At(x, y)[0] - g.mean;
        return x >= Lap ? a : a * std::sqrt(x / double(Lap)) + (t.At(x + pw, y)[0] - g.mean) * std::sqrt(1 - x / double(Lap));
    };
    Image tile{pw, ph};
    for (int y = 0; y < ph; ++y)
        for (int x = 0; x < pw; ++x) {
            const double a = row(x, y), f = y / double(Lap);
            const double v = g.mean + (y >= Lap ? a : a * std::sqrt(f) + row(x, y + ph) * std::sqrt(1 - f));
            tile.At(x, y)[0] = static_cast<uint8_t>(std::clamp(std::lround(v), 0L, 255L));
        }
    g.tile = std::move(tile);
    return &g;
}
}

void PaperGrain(Art& art, Image& out, bool recipe) {
    const Grain* g = PaperTile(art, recipe);
    if (!g)
        return;
    const std::array<double, 3> k = theme::Mode() ? std::array{.08, .08, .08} : std::array{.03, .034, .044};
    // one table per grain value that occurs: [grain][channel][colour]
    std::array<std::unique_ptr<std::array<std::array<uint8_t, 256>, 3>>, 256> tables;
    for (int y = 0; y < out.h; ++y) {
        const uint8_t* grain = g->tile.At(0, y % g->tile.h);
        for (int x = 0, at = 0; x < out.w; ++x, at = at + 1 == g->tile.w ? 0 : at + 1) {
            uint8_t* p = out.At(x, y);
            if (!p[3])
                continue;
            auto& table = tables[grain[at * 4]];
            if (!table) {
                table = std::make_unique<std::array<std::array<uint8_t, 256>, 3>>();
                const double d = (grain[at * 4] - g->top) / 255.0;
                for (size_t c = 0; c < 3; ++c)
                    for (int v = 0; v < 256; ++v)
                        (*table)[c][static_cast<size_t>(v)] = static_cast<uint8_t>(std::clamp(std::lround(v * (1 + d * k[c])), 0L, 255L));
            }
            for (size_t c = 0; c < 3; ++c)
                p[c] = (*table)[c][p[c]];
        }
    }
}

void ButtonStripe(Art& art, Image& out, double gain) {
    const Image t = draw::Resize(art.Tex("LPocketBtn", "DeviceAppPattern04^r"), 32, 32);
    if (t.Empty())
        return;
    const int mode = theme::Mode();
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            uint8_t* p = out.At(x, y);
            if (!p[3])
                continue;
            const double v = t.At(x % 32, y % 32)[0] / 255.0 - .5;
            const double l = p[0] * .3 + p[1] * .59 + p[2] * .11, u = std::clamp((l - 170) / 65, 0.0, 1.0);
            if (mode == 2 && l < 40) {
                const double f = std::clamp(v * 4 + .5, 0.0, 1.0);
                constexpr uint8_t lift[3]{0x22, 0x1e, 0x16};
                for (int c = 0; c < 3; ++c)
                    p[c] = static_cast<uint8_t>(std::max<double>(p[c], std::lround(p[c] + (lift[c] - p[c]) * f)));
                continue;
            }
            const double d = gain * v * std::max(l * (.085 - .055 * u * u * (3 - 2 * u)), mode ? 6.0 : 0.0);
            for (int c = 0; c < 3; ++c)
                p[c] = static_cast<uint8_t>(std::clamp(std::lround(p[c] + d * (l > 24 ? p[c] / l : 1)), 0L, 255L));
        }
}

Image NotCaught(Art& art, int s) {
    Image t = art.Tex("LBookIllust", "BookCircleInvInsect^s");
    if (t.Empty())
        return Image{s, s};
    t = draw::MaskTint(draw::Resize(t, s, s), theme::Mode() ? C("9fb2ba") : C("7f7860"), 204);
    for (int y = 0; y < s; ++y)
        for (int x = 0; x < s; ++x)
            if (std::hypot(x + .5 - s / 2.0, y + .5 - s / 2.0) < .42 * s)
                t.At(x, y)[3] = 0;
    return t;
}

namespace {

Image Band(Art& art, double w, double h, Rgba colour) {
    return Capsule(art, w, h, colour);
}

Image Dots(Art& art, int w, Rgba colour, bool bold) {
    const Image t = bold ? art.Tex("KitchenInfo", "WorkBenchDotLineBold^s")
                         : art.Tex("LRecipeMaterial", "WorkBenchDotLine^s");
    if (t.Empty())
        return Image{w, 8};
    return draw::MaskTint(draw::Tile(w, t.h, t), colour);
}

Image BookPage(Art& art, int w, int h, double k, Rgba fill, Rgba line) {
    const Image t = art.Tex("MenuBook", "BookBaseWinU^w");
    if (t.Empty())
        return Card(art, w, h, fill, 8);
    fill = theme::Fill(fill), line = theme::Draw(line);
    const double r = 9 * k, cx = w / 2.0, cy = h / 2.0;
    const auto at = [&](double d, int c) {
        const double f = std::clamp(d, 0.0, t.w - 2.0);
        const int i = static_cast<int>(f);
        return t.At(i, t.h - 1)[c] * (1 - f + i) + t.At(i + 1, t.h - 1)[c] * (f - i);
    };
    Image out{w, h};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const double qx = std::abs(x + .5 - cx) - cx + r, qy = std::abs(y + .5 - cy) - cy + r;
            const double in = r - std::min(std::max(qx, qy), 0.0) - std::hypot(std::max(qx, 0.0), std::max(qy, 0.0));
            const Rgba c = draw::Mix(fill, line, static_cast<float>(std::clamp((255 - at(in / k + .5, 2)) / 110, 0.0, 1.0)));
            uint8_t* o = out.At(x, y);
            o[0] = c.r, o[1] = c.g, o[2] = c.b;
            o[3] = static_cast<uint8_t>(std::lround(255 * std::clamp(in + .5, 0.0, 1.0)));
        }
    return out;
}

Image Ends(const Image& left, const Image& right, int w, int h) {
    if (left.Empty() || right.Empty())
        return {};
    const Image a = draw::Resize(left, std::max(1, left.w * h / left.h), h),
                b = draw::Resize(right, std::max(1, right.w * h / right.h), h);
    Image out{w, h};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            std::copy_n(x >= w - b.w ? b.At(x - w + b.w, y) : a.At(std::min(x, a.w - 1), y), 4, out.At(x, y));
    return out;
}

Image CritterCard(Art& art, int kind, int w, int h) {
    Image out = Card(art, w, h, C("e2d3a6"), 26);
    draw::Paste(out, Card(art, w - 4, h - 4, C("fdfbeb"), 24), 2, 2);
    const auto tint = [](const Image& m, Rgba c) {
        const theme::Scope raw{0};
        return draw::MaskTint(m, c);
    };
    Image label = Ends(art.Tex("LBookDetail", "BookDetailTitleBaseL^r"), art.Tex("LBookDetail", "BookDetailTitleBaseR^r"),
                       w - 220, 48);
    for (size_t i = 0; i + 3 < label.rgba.size(); i += 4)
        label.rgba[i + 3] = label.rgba[i]; // WHY: the texture's red channel is the shape
    if (!label.Empty())
        draw::Paste(out, tint(label, theme::Fill(C("f2e2b8"))), 206, 8);
    draw::Composite(out, Dots(art, w - 244, C("b8a56c"), false), 218, 60);
    const bool land = kind == 0;
    const int ph = std::min(156, h - 36);
    draw::Paste(out, BookPage(art, ph, ph, 1.5, land ? C("e0eccb") : C("cfe6ee"), land ? C("a1aa92") : C("95a6ab")), 18, 18);
    return out;
}

constexpr int BalloonW = 340, BalloonH = 98;

Image Balloon(Art& art, int w, int h, int tip) {
    constexpr std::array teal{"2e8577", "287266", "216056"};
    const Rgba colour = C(teal[std::clamp(theme::Mode(), 0, 2)]);
    const theme::Scope raw{0};
    Image mask{BalloonW, BalloonH};
    const auto add = [&mask](const Image& m, int x0, int y0) {
        for (int y = std::max(0, -y0); y < m.h && y + y0 < mask.h; ++y)
            for (int x = std::max(0, -x0); x < m.w && x + x0 < mask.w; ++x) {
                uint8_t& a = mask.At(x + x0, y + y0)[3];
                a = std::max(a, m.At(x, y)[3]);
            }
    };
    const int left = (BalloonW - w) / 2;
    const Image base = art.Tex("LPocketBalloon", "ItemBalloonBase^s");
    add(base.Empty() ? Capsule(art, w, h, colour) : draw::Pill(draw::CropAlpha(base), w, h), left, 0);
    Image beak = art.Tex("LPocketBalloon", "BalloonBeakBlur^s");
    if (!beak.Empty()) {
        beak = draw::CropAlpha(beak, 0);
        beak = draw::Resize(beak, static_cast<int>(std::lround(beak.w * .9)),
                            static_cast<int>(std::lround(beak.h * .9)));
        const bool flip = tip < 90 && w - tip > tip;
        add(flip ? draw::FlipH(beak) : beak, left + (flip ? tip - 2 : tip - beak.w + 2), h - 6);
    }
    Image soft{mask.w, mask.h};
    for (int y = 4; y < mask.h; ++y)
        for (int x = 0; x < mask.w; ++x)
            soft.At(x, y)[3] = mask.At(x, y - 4)[3];
    for (int pass = 0; pass < 8; ++pass) {
        const Image from = soft;
        const int dx = pass % 2 ? 0 : 1, dy = 1 - dx;
        constexpr std::array bell{1, 4, 6, 4, 1};
        for (int y = 0; y < soft.h; ++y)
            for (int x = 0; x < soft.w; ++x) {
                int sum = 8;
                for (int i = -2; i <= 2; ++i) {
                    const int sx = x + i * dx, sy = y + i * dy;
                    if (sx >= 0 && sy >= 0 && sx < soft.w && sy < soft.h)
                        sum += bell[i + 2] * from.At(sx, sy)[3];
                }
                soft.At(x, y)[3] = static_cast<uint8_t>(sum / 16);
            }
    }
    Image out = draw::MaskTint(soft, C("04554f38"));
    draw::Paste(out, draw::MaskTint(mask, colour), 0, 0);
    return out;
}

constexpr int NoteW = 844, NoteH = 842, NoteRow = 74;

Image Pencil(Art& art, int n, Rgba c) {
    const Image t = art.Tex("LBookBtn", "BookBtnFrame^z");
    Image out{n, 4};
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < n; ++x) {
            const int i = x % 88, j = i < 44 ? i : 87 - i;
            uint8_t* o = out.At(x, y);
            o[0] = c.r, o[1] = c.g, o[2] = c.b;
            o[3] = t.w < 64 || t.h < 7 ? (y < 3 ? 255 : 0) : t.At(20 + j, 3 + y)[3];
        }
    return out;
}

Image Hole(Art& art, int s, Rgba ground, Rgba rim) {
    const Image t = art.Tex("LDIYTradeBtn", "DIYTradePhotoFrameHoleSdw^s");
    Image out{s, s};
    const double m = s / 2.0;
    for (int y = 0; y < s; ++y)
        for (int x = 0; x < s; ++x) {
            const double d = std::hypot(x + .5 - m, y + .5 - m), in = std::clamp(m - d, 0.0, 1.0);
            double dark = 0;
            if (!t.Empty()) {
                const auto at = [](double v, int n) { return std::clamp(static_cast<int>(v * n / 46), 0, n - 1); };
                dark = t.At(at(23 + (x + .5 - m) * .8, t.w), at(23 + (y + .5 - m - 6) * .8, t.h))[3] / 255.0;
            }
            dark = .2 * std::clamp((dark - .5) / .5, 0.0, 1.0);
            const Rgba c = draw::Mix(ground, rim, static_cast<float>(std::clamp(d - m + 2, 0.0, 1.0) * rim.a / 255.0));
            uint8_t* o = out.At(x, y);
            o[0] = static_cast<uint8_t>(std::lround(c.r * (1 - dark * .8)));
            o[1] = static_cast<uint8_t>(std::lround(c.g * (1 - dark)));
            o[2] = static_cast<uint8_t>(std::lround(c.b * (1 - dark * 1.3)));
            o[3] = static_cast<uint8_t>(std::lround(255 * in));
        }
    return out;
}

struct NoteRule {
    int w = NoteW, h = NoteH, top = 70, row = NoteRow, margin = 92, hole = 26, from = 5;
};

Image NotePage(Art& art, const NoteRule& k = {}) {
    const bool night = theme::Mode() != 0;
    const Rgba ground = C("e8dbae"), rim = Rgba{0, 0, 0, 0};
    const theme::Scope raw{0};
    Image out = Card(art, k.w, k.h, C("d9c99a"), 26);
    draw::Paste(out, Card(art, k.w, k.h - 4, C("d9c99a"), 26), 0, 0);
    draw::Paste(out, Card(art, k.w, k.h - 4, C("e2d3a6"), 26), 0, 0);
    draw::Paste(out, Card(art, k.w - 4, k.h - 8, C("fefbea"), 24), 2, 2);
    const Image line = Pencil(art, k.w - 6, C("bacdd8"));
    for (int y = k.top; k.row > 0 && y + 32 <= k.h; y += k.row)
        draw::Paste(out, line, 3, y);
    if (k.margin >= 0)
        draw::Paste(out, draw::Rotate90(Pencil(art, k.h - 9 - k.from, C("e28c82"))), k.margin, k.from);
    PaperGrain(art, out);
    if (k.hole >= 0) {
        const Image hole = Hole(art, 36, ground, rim);
        for (int y = k.top; k.row > 0 && y + 32 <= k.h; y += k.row)
            draw::Paste(out, hole, k.hole, y - 51);
    }
    if (night)
        for (int y = 0; y < out.h; ++y)
            for (int x = 0; x < out.w; ++x) {
                uint8_t* o = out.At(x, y);
                o[0] = static_cast<uint8_t>(o[0] * 30 / 100);
                o[1] = static_cast<uint8_t>(o[1] * 30 / 100);
                o[2] = static_cast<uint8_t>(o[2] * 34 / 100);
            }
    return out;
}

Image NoteCover(Art& art) {
    const theme::Scope raw{0};
    Image out = Card(art, NoteW, NoteH, C("b0581e"), 26);
    draw::Paste(out, Card(art, NoteW - 4, NoteH - 6, C("e07a30"), 26), 0, 0);
    draw::Paste(out, draw::Crop(Card(art, NoteW - 4, NoteH - 6, C("c46424"), 26), 0, 0, 84, NoteH - 6), 0, 0);
    const Image t = art.Tex("FacilityTheme", "FacilityThemeFrameStitchU^s");
    int top = 0, end = t.h - 1;
    const auto blank = [&t](int y) {
        for (int x = 0; x < t.w; ++x)
            if (t.At(x, y)[3] > 127)
                return false;
        return true;
    };
    while (top < t.h && blank(top))
        ++top;
    while (end > top && blank(end))
        --end;
    if (top > 0 && top < t.h && end + 2 <= t.h) {
        const Image row = draw::Crop(t, 0, top - 1, t.w, end + 2);
        draw::Paste(out, draw::Rotate90(draw::MaskTint(draw::Tile(t.w * 36, row.h, row), C("fff0cd"))), 90, 22);
    }
    PaperGrain(art, out);
    Image label = BookPage(art, 460, 230, 2.2, C("fffbe9"), C("be8c54"));
    PaperGrain(art, label);
    draw::Paste(out, draw::MaskTint(label, C("000000"), 41), 240, 196);
    draw::Paste(out, label, 240, 190);
    const Image line = Pencil(art, 300, C("b29a68"));
    draw::Paste(out, line, 320, 284);
    draw::Paste(out, line, 320, 340);
    return out;
}

Image NoteBinder(Art& art, int w, int h, int spine) {
    const bool night = theme::Mode() != 0;
    const theme::Scope raw{0};
    const Rgba edge = night ? C("5e3016") : C("b0581e"), face = night ? C("8a4a22") : C("e07a30"),
               fold = night ? C("74401e") : C("c46424"), seam = night ? C("d9b48a") : C("fff0cd");
    Image out = Card(art, w, h, edge, 30);
    draw::Paste(out, Card(art, w - 4, h - 6, face, 30), 2, 0);
    if (spine > 0)
        draw::Paste(out, draw::Crop(Card(art, w - 4, h - 6, fold, 30), spine - 14, 0, spine + 14, h - 6), spine - 14, 0);
    const Image t = art.Tex("FacilityTheme", "FacilityThemeFrameStitchU^s");
    int top = 0, end = t.h - 1;
    const auto blank = [&t](int y) {
        for (int x = 0; x < t.w; ++x)
            if (t.At(x, y)[3] > 127)
                return false;
        return true;
    };
    while (top < t.h && blank(top))
        ++top;
    while (end > top && blank(end))
        --end;
    if (top > 0 && top < t.h && end + 2 <= t.h) {
        const Image row = draw::Crop(t, 0, top - 1, t.w, end + 2);
        const int y0 = std::max(2, 9 - row.h / 2);
        const Image across = draw::MaskTint(draw::Tile(w - 56, row.h, row), seam);
        const Image down = draw::Rotate90(draw::MaskTint(draw::Tile(h - 62, row.h, row), seam));
        draw::Paste(out, across, 28, y0);
        draw::Paste(out, across, 28, h - 6 - y0 - row.h);
        draw::Paste(out, down, y0, 28);
        draw::Paste(out, down, w - 4 - y0 - row.h, 28);
    }
    PaperGrain(art, out);
    return out;
}

void Bend(Image& out) {
    for (int x = 0; x < out.w; ++x) {
        const double u = (x + 0.5) / out.w, d = 1 - 0.16 * std::pow(u, 3) - 0.07 * std::exp(-u * 9);
        for (int y = 0; y < out.h; ++y)
            for (int c = 0; c < 3; ++c)
                out.At(x, y)[c] = static_cast<uint8_t>(std::lround(out.At(x, y)[c] * d));
    }
}

Image FoldShade(Art& art, int w, int h) {
    const Image t = art.Tex("MenuBookDetail", "BookSdwGrad^w");
    int from = 0, to = 0;
    for (int y = 0; y < t.h; ++y)
        if (t.At(0, y)[2] > t.At(0, from)[2])
            from = y;
    for (to = from; to < t.h - 1 && t.At(0, to)[2] > 0;)
        ++to;
    Image out{w, h};
    for (int x = 0; x < w; ++x) {
        const double u = (x + .5) / w;
        double a = (1 - u) * (1 - u);
        if (to > from) {
            const double y = from + u * (to - from);
            const int i = std::min(static_cast<int>(y), t.h - 2);
            a = (t.At(0, i)[2] * (1 - y + i) + t.At(0, i + 1)[2] * (y - i)) / t.At(0, from)[2];
        }
        for (int y = 0; y < h; ++y) {
            uint8_t* p = out.At(x, y);
            p[0] = 60, p[1] = 44, p[2] = 20, p[3] = static_cast<uint8_t>(std::lround(84 * a));
        }
    }
    return out;
}

Image Beak(Art& art, int s, Rgba c) {
    const Image t = draw::CropAlpha(art.Tex("LPlayerMarker", "PlayerMarkerBeak^s"));
    if (t.Empty())
        return {};
    Image both{t.w * 2, t.h};
    draw::Paste(both, t, 0, 0);
    draw::Paste(both, draw::FlipH(t), t.w, 0);
    c = theme::Draw(c);
    const theme::Scope raw{0};
    return draw::MaskTint(draw::Resize(draw::FlipV(both), s, s / 2), c);
}

Image Sheet(Art& art, const ArtKey& key) {
    const int w = std::clamp(key.Int("w", 940), 64, 1200), ch = std::clamp(key.Int("ch", 480), 64, 1080);
    const int h = std::clamp(key.Int("h", 420), 60, ch - 6);
    Image out{w + 4, ch};
    draw::Composite(out, Card(art, w, h, C("d9cba0"), 30), 2, 6);
    draw::Composite(out, Card(art, w + 4, h + 4, C("e4d6aa"), 30), 0, 0);
    draw::Composite(out, Card(art, w, h, C("fefbea"), 28), 2, 2);
    if (key.Flag("seam")) {
        std::string k = "ui/day/seam?w=" + std::to_string(w - 16) + "&h=" + std::to_string(h - 16) + "&r=20&t=4&c=98bfa5";
        if (theme::Mode() && theme::Look() != 3)
            k += "&th=" + std::to_string(theme::Mode());
        if (Image seam; art.Load(k, seam))
            draw::Composite(out, seam, 10, 10);
    }
    return out;
}

Image Plates(Art& art, const ArtKey& key) {
    const int w = std::clamp(key.Int("w", 492), 64, 1200), ch = std::clamp(key.Int("ch", 364), 32, 1080);
    const int h = std::clamp(key.Int("h", 300), 32, ch), n = std::clamp(key.Int("n", 1), 1, 12), cols = std::clamp(key.Int("cols", 1), 1, n);
    const int g = std::clamp(key.Int("g", 8), 0, 32), rows = (n + cols - 1) / cols;
    const int pw = (w - (cols - 1) * g) / cols, ph = (h - (rows - 1) * g) / rows;
    const Rgba fill = theme::Fill(key.Col("c", C("f6efd8")));
    const theme::Scope raw{0};
    const Image plate = Card(art, pw, ph, fill, key.Num("r", 14));
    Image out{w, ch};
    for (int k = 0; k < n; ++k) {
        const int in_row = std::min(cols, n - k / cols * cols);
        draw::Composite(out, plate, (w - in_row * pw - (in_row - 1) * g) / 2 + k % cols * (pw + g), k / cols * (ph + g));
    }
    return out;
}

}

bool BuildPaper(Art& art, const ArtKey& key, std::string_view n, Image& out) {
    if (n == "card") {
        out = Card(art, key.Num("w", 612), key.Num("h", 310), key.Col("c", C("fefbea")), key.Num("r", 22));
    } else if (n == "recipe") {
        out = Card(art, key.Num("w", 612), key.Num("h", 310), key.Col("c", C("fefbea")), key.Num("r", 22));
        PaperGrain(art, out, true);
    } else if (n == "sheet") {
        out = Sheet(art, key);
    } else if (n == "plates") {
        out = Plates(art, key);
    } else if (n == "band") {
        out = Band(art, key.Num("w", 584), key.Num("h", 52), key.Col("c", C("f7ecce")));
    } else if (n == "dots") {
        out = Dots(art, key.Int("w", 504), key.Col("c", C("d0bb8a")), key.Flag("b"));
    } else if (n == "panel") {
        out = DiyPanel(art, key.Num("w", 1192), key.Num("h", 265));
    } else if (n == "balloon") {
        out = Balloon(art, key.Int("w", 196), key.Int("h", 66), key.Int("tip", 98));
    } else if (n == "page") {
        out = BookPage(art, key.Int("w", 1142), key.Int("h", 426), 1, C("faf1d1"), C("967c4a"));
        PaperGrain(art, out);
    } else if (n == "critter") {
        out = CritterCard(art, key.parts.size() > 3 && key.parts[3] != "0", key.Int("w", 1160), key.Int("h", 202));
        PaperGrain(art, out);
    } else if (n == "note") {
        NoteRule k;
        k.w = std::clamp(key.Int("w", NoteW), 64, 1240);
        k.h = std::clamp(key.Int("h", NoteH), 64, 1080);
        k.top = key.Int("top", k.top), k.row = key.Int("row", k.row);
        k.margin = key.Int("mx", k.margin), k.hole = key.Int("hx", k.hole);
        k.from = std::clamp(key.Int("my", k.from), 0, k.h - 24);
        out = NotePage(art, k);
    } else if (n == "binder") {
        out = NoteBinder(art, std::clamp(key.Int("w", 1232), 64, 1240), std::clamp(key.Int("h", 958), 64, 1080),
                         key.Int("spine", 0));
    } else if (n == "turn" || n == "cover") {
        out = draw::Resize(n == "turn" ? NotePage(art) : NoteCover(art), key.Int("w", 422), key.Int("h", 421));
        Bend(out);
    } else if (n == "shade") {
        out = FoldShade(art, key.Int("w", 45), key.Int("h", 8));
    } else if (n == "beak") {
        out = Beak(art, key.Int("s", 36), key.Col("c", C("2f7a5e")));
    } else if (n == "ring") {
        out = NotCaught(art, key.Int("s", 148));
    } else {
        return false;
    }
    return true;
}

}
