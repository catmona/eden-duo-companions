// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Paper pieces: cards and rows with the game's paper grain, the workbench's dotted lines and the
// item balloon of the pockets. Every picture is read from the player's game; a missing one leaves
// the plain surface.

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <string_view>

#include "acnh_ui_prims.h"
#include "acnh_ui_theme.h"

namespace acnh::ui {

namespace {
/// The paper's grain as a tile that repeats (red channel), made once.
struct Grain {
    Image tile;
    int top = 0;     // the lightest fifth begins here
    double mean = 0;
};

/// recipe: MenuRecipe P_Tex_00 (the DIY app's recipe paper), else the book page's paper (LBookDetail).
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
    // the paper has no matching edges: the last `Lap` px of a tile fade into the next one (mirrored it shows a pattern)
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
} // namespace

/// Only for what is paper in the game (a book's page, a recipe, a pinned note), never on buttons, rows, boards or
/// cloth, and never over another pattern (owner, Dec 3: case by case, the paper was overused).
void PaperGrain(Art& art, Image& out, bool recipe) {
    const Grain* g = PaperTile(art, recipe);
    if (!g)
        return;
    // the lightest fifth of the paper stays as it is, the rest gets a little darker
    const std::array<double, 3> k = theme::Mode() ? std::array{.08, .08, .08} : std::array{.03, .034, .044};
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            uint8_t* p = out.At(x, y);
            if (!p[3])
                continue;
            const double d = (g->tile.At(x % g->tile.w, y % g->tile.h)[0] - g->top) / 255.0;
            for (int c = 0; c < 3; ++c)
                p[c] = static_cast<uint8_t>(std::clamp(std::lround(p[c] * (1 + d * k[c])), 0L, 255L));
        }
}

void ButtonStripe(Art& art, Image& out) {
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
            // a colour carries more of it than cream; on the night looks' dark buttons a share of nearly nothing
            // would not show, so there it is a few steps of light
            const double l = p[0] * .3 + p[1] * .59 + p[2] * .11, u = std::clamp((l - 170) / 65, 0.0, 1.0);
            if (mode == 2 && l < 40) { // AMOLED's black face: the light half of the stripe rises to 221e16
                const double f = std::clamp(v * 4 + .5, 0.0, 1.0);
                constexpr uint8_t lift[3]{0x22, 0x1e, 0x16};
                for (int c = 0; c < 3; ++c)
                    p[c] = static_cast<uint8_t>(std::max<double>(p[c], std::lround(p[c] + (lift[c] - p[c]) * f)));
                continue;
            }
            const double d = v * std::max(l * (.085 - .055 * u * u * (3 - 2 * u)), mode ? 6.0 : 0.0);
            for (int c = 0; c < 3; ++c)
                p[c] = static_cast<uint8_t>(std::clamp(std::lround(p[c] + d * (l > 24 ? p[c] / l : 1)), 0L, 255L));
        }
}

Image NotCaught(Art& art, int s) {
    Image t = art.Tex("LBookIllust", "BookCircleInvInsect^s");
    if (t.Empty())
        return Image{s, s};
    t = draw::MaskTint(draw::Resize(t, s, s), theme::Mode() ? C("9fb2ba") : C("7f7860"), 204);
    for (int y = 0; y < s; ++y) // its dashed ring; the game's one shape per kind stays out
        for (int x = 0; x < s; ++x)
            if (std::hypot(x + .5 - s / 2.0, y + .5 - s / 2.0) < .42 * s)
                t.At(x, y)[3] = 0;
    return t;
}

namespace {

/// A row's band: the guide capsule, plain (the stripe is only for what is pressed).
Image Band(Art& art, double w, double h, Rgba colour) {
    return Capsule(art, w, h, colour);
}

/// The workbench's dotted line at its own size, repeated over `w`.
Image Dots(Art& art, int w, Rgba colour, bool bold) {
    const Image t = bold ? art.Tex("KitchenInfo", "WorkBenchDotLineBold^s")
                         : art.Tex("LRecipeMaterial", "WorkBenchDotLine^s");
    if (t.Empty())
        return Image{w, 8};
    return draw::MaskTint(draw::Tile(w, t.h, t), colour);
}

/// A page of the Critterpedia: its edge and the pencil line inside it, `k` times the game's size. The
/// game's corner piece lets the line fade out at the corner; here its straight part runs all the way round.
Image BookPage(Art& art, int w, int h, double k, Rgba fill, Rgba line) {
    const Image t = art.Tex("MenuBook", "BookBaseWinU^w");
    if (t.Empty())
        return Card(art, w, h, fill, 8);
    fill = theme::Fill(fill), line = theme::Draw(line);
    const double r = 9 * k, cx = w / 2.0, cy = h / 2.0;
    const auto at = [&](double d, int c) { // the line's cross-section, `d` px of the texture inside the edge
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

/// Two end pieces at height `h` with the last column of the left one between them, `w` long.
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

/// The card of the chosen critter: a small page under its picture, the book's cut label under its name
/// and the workbench's stitched line below that.
Image CritterCard(Art& art, int kind, int w, int h) {
    Image out = Card(art, w, h, C("e2d3a6"), 26);
    draw::Paste(out, Card(art, w - 4, h - 4, C("fdfbeb"), 24), 2, 2);
    const auto tint = [](const Image& m, Rgba c) { // `c` is already the look's own colour
        const theme::Scope raw{0};
        return draw::MaskTint(m, c);
    };
    Image label = Ends(art.Tex("LBookDetail", "BookDetailTitleBaseL^r"), art.Tex("LBookDetail", "BookDetailTitleBaseR^r"),
                       w - 220, 48);
    for (size_t i = 0; i + 3 < label.rgba.size(); i += 4)
        label.rgba[i + 3] = label.rgba[i]; // red is the shape
    if (!label.Empty())
        draw::Paste(out, tint(label, theme::Fill(C("f2e2b8"))), 206, 8);
    // the workbench's stitched line under the name (no double line); MaskTint gives it the look
    draw::Composite(out, Dots(art, w - 244, C("b8a56c"), false), 218, 60);
    const bool land = kind == 0;
    const int ph = std::min(156, h - 36); // the photo frame, 18 px from the card's edge
    draw::Paste(out, BookPage(art, ph, ph, 1.5, land ? C("e0eccb") : C("cfe6ee"), land ? C("a1aa92") : C("95a6ab")), 18, 18);
    return out;
}

constexpr int BalloonW = 340, BalloonH = 98; ///< room for the longest name, the beak and the shadow

/// LPocketBalloon: body and beak in one shape over one soft shadow. The body (w x h) is centred in the
/// picture; `tip` is where the beak points, from the body's left end.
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
    // the shadow: the same shape, about 2 px soft, 4 px lower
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

/// The notebook: clean paper with its grain (no stains, they read as dirt), the book's pencil for the lines and the
/// photo frame's hole shadow for the punched holes.
constexpr int NoteW = 844, NoteH = 842, NoteRow = 74;

/// Four rows of the pencil line round a critter, there and back, `n` px long and 4 px high.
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

/// A punched hole, lit from above.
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

Image NotePage(Art& art) {
    const bool night = theme::Mode() != 0;
    Image out = Card(art, NoteW, NoteH, C("d9c99a"), 26); // the lip under it
    draw::Paste(out, Card(art, NoteW, NoteH - 4, C("d9c99a"), 26), 0, 0);
    draw::Paste(out, Card(art, NoteW, NoteH - 4, C("e2d3a6"), 26), 0, 0);
    draw::Paste(out, Card(art, NoteW - 4, NoteH - 8, C("fefbea"), 24), 2, 2);
    const Image line = Pencil(art, NoteW - 6, night ? theme::Draw(C("c9d9e2")) : C("bacdd8"));
    for (int i = 0; i < 11; ++i)
        draw::Paste(out, line, 3, 70 + NoteRow * i);
    draw::Paste(out, draw::Rotate90(Pencil(art, NoteH - 14, night ? theme::Draw(C("e9a39a")) : C("e28c82"))), 92, 5);
    PaperGrain(art, out);
    const Image hole = Hole(art, 36, night ? theme::Page(theme::Look(), 0, 0) : C("e8dbae"),
                            night ? theme::Fill(C("e2d3a6")) : Rgba{0, 0, 0, 0});
    for (int i = 0; i < 11; ++i)
        draw::Paste(out, hole, 26, 19 + NoteRow * i);
    return out;
}

/// The cover: cloth with the custom design frame's stitches along its back and a small page as the label.
Image NoteCover(Art& art) {
    const theme::Scope raw{0}; // the same book in every look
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

/// A sheet that turns bends: light in the middle, darker towards the free edge.
void Bend(Image& out) {
    for (int x = 0; x < out.w; ++x) {
        const double u = (x + 0.5) / out.w, d = 1 - 0.16 * std::pow(u, 3) - 0.07 * std::exp(-u * 9);
        for (int y = 0; y < out.h; ++y)
            for (int c = 0; c < 3; ++c)
                out.At(x, y)[c] = static_cast<uint8_t>(std::lround(out.At(x, y)[c] * d));
    }
}

/// What a turning sheet throws on the one under it: the fold shadow of an open book (blue of BookSdwGrad^w),
/// dark at its left edge.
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

/// The point under the accent popup: the player marker's half beak and its mirror.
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

} // namespace

bool BuildPaper(Art& art, const ArtKey& key, std::string_view n, Image& out) {
    if (n == "card") {
        out = Card(art, key.Num("w", 612), key.Num("h", 310), key.Col("c", C("fefbea")), key.Num("r", 22));
    } else if (n == "recipe") { // the DIY recipe card: a card on the game's recipe paper (owner, Dec 8, restore11)
        out = Card(art, key.Num("w", 612), key.Num("h", 310), key.Col("c", C("fefbea")), key.Num("r", 22));
        PaperGrain(art, out, true);
    } else if (n == "band") {
        out = Band(art, key.Num("w", 584), key.Num("h", 52), key.Col("c", C("f7ecce")));
    } else if (n == "dots") {
        out = Dots(art, key.Int("w", 504), key.Col("c", C("d0bb8a")), key.Flag("b"));
    } else if (n == "panel") { // the recipe panel: here the looks colour its parts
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
        out = NotePage(art);
    } else if (n == "turn" || n == "cover") { // squashed as it turns, so half its size is enough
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

} // namespace acnh::ui
