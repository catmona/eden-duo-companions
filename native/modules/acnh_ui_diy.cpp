// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// DIY page: the pieces put together from several game textures (declared in acnh_ui_prims.h):
// the paper tile without its seams, the soft shadow of cards and panel, the tilted "New!" flag.
#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>
#include <utility>

#include "acnh_game_icons.h"
#include "acnh_ui_prims.h"
#include "acnh_ui_theme.h"

namespace acnh::ui {

namespace {
/// The last `b` columns blended into the first ones: column 0 then follows the new last column.
Image WrapX(const Image& t, int b) {
    Image out{t.w - b, t.h};
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            const uint8_t* p = t.At(x, y);
            const uint8_t* q = t.At(std::min(x + out.w, t.w - 1), y);
            const double k = std::min(1.0, static_cast<double>(x) / b);
            for (int c = 0; c < 4; ++c)
                out.At(x, y)[c] = static_cast<uint8_t>(std::lround(q[c] + (p[c] - q[c]) * k));
        }
    return out;
}
} // namespace

Image Seamless(const Image& t) {
    const int b = std::min(t.w, t.h) / 8;
    if (b < 1)
        return t;
    return draw::Rotate90(draw::Rotate90(draw::Rotate90(WrapX(draw::Rotate90(WrapX(t, b)), b))));
}

void SoftShadow(Art& art, Image& dst, double x, double y, double w, double h, double r, double blur, Rgba c) {
    gameicons::CardShadow(gameicons::From(art), dst, x, y, w, h, r, blur, c);
}

// The one card shadow: 6b5426, none on AMOLED.
Rgba CardShadowInk() {
    return theme::Mode() == 2 ? C("00000000") : C("6b54264a");
}

Image DiyPanel(Art& art, double w, double h) {
    Image out{static_cast<int>(w) + 24, static_cast<int>(h) + 24};
    SoftShadow(art, out, 12, 16, w, h, 30, 4, CardShadowInk());
    draw::Paste(out, Card(art, w, h, C("e2d3a6"), 30), 12, 12);
    Image paper = Card(art, w - 4, h - 4, C("fefbea"), 28);
    PaperGrain(art, paper);
    draw::Paste(out, paper, 14, 14);
    return out;
}

void SelRing(Art& art, Image& out, double x, double y, double w, double h, double r) {
    const int s = static_cast<int>(std::lround(r + 4));
    const Rgba c = theme::Draw(C("e8b830")); // the designs' gold ring (r3-r2-page.py:25 GOLD, ringr)
    const theme::Scope raw{0};
    draw::Paste(out, draw::Win(draw::Resize(art.Tex("LRecipeBtn", "WorkBenchCardCornerR12^s"), s, s), w + 8, h + 8, c), x - 4, y - 4);
}

Image NewTag(Art& art, const Image& text) {
    const Image flag = gameicons::NewFlag(gameicons::From(art), text, theme::Draw(C("c8261c")));
    if (flag.Empty())
        return text;
    const double a = -7 * 3.14159265 / 180, c = std::cos(a), s = std::sin(a);
    Image flat{flag.w + 8, flag.h + 8};
    draw::Paste(flat, flag, 4, 3, C("3a2b1870"), 3);
    Image out{static_cast<int>(flat.w * c - flat.h * s) + 1, static_cast<int>(flat.h * c - flat.w * s) + 1};
    const double cx = out.w / 2.0, cy = out.h / 2.0, fx = flat.w / 2.0, fy = flat.h / 2.0;
    const double inv[6] = {c, s, fx - c * cx - s * cy, -s, c, fy + s * cx - c * cy};
    draw::AffineComposite(out, flat, inv);
    return out;
}

namespace {
std::mutex gap_mutex;
std::string gap_log;
} // namespace

void NoteGap(std::string_view what) {
    std::scoped_lock lock{gap_mutex};
    const std::string line = std::string{what} + "\n";
    if (gap_log.size() < 2048 && gap_log.find(line) == std::string::npos)
        gap_log += line;
}

std::string TakeGapLog() {
    std::scoped_lock lock{gap_mutex};
    return std::exchange(gap_log, {});
}

Image ItemBadge(Art& art, std::string_view kind, double d) {
    const int n = std::max(2, static_cast<int>(std::lround(d)));
    // ui::Disc's mask (Maru128_00^s) keeps 16 of 128 px of air each side: drawn at 4/3 and cut to n, the disc seen is d
    // across, the design's size (FIX-pages2-r4 Art 1, 2: You own 28, Redd 44)
    const auto seen = [&](double dd, Rgba c) {
        const Image big = Disc(art, dd * 4 / 3, c);
        const int m = std::max(2, static_cast<int>(std::lround(dd)));
        if (big.Empty())
            return big;
        Image o{m, m};
        draw::Paste(o, big, (m - big.w) / 2, (m - big.h) / 2);
        return o;
    };
    const auto mark = [&](const char* tex, Rgba lo, Rgba hi) {
        return draw::Resize(draw::Tint(art.Tex("LRecipeBtn", tex), lo, hi), n, n);
    };
    // the card's corner marks, as LRecipeBtn draws them (#252525 on clear)
    if (kind == "pocket")
        return mark("WorkBenchPocketMark^t", C("bdbdbd00"), C("252525ff"));
    if (kind == "stor")
        return mark("WorkBenchCardStorage^t", C("bdbdbd00"), C("252525ff"));
    if (kind == "made")
        return mark("WorkBenchCardCheckMark^t", C("bdbdbd00"), C("252525ff"));
    if (kind == "none") // places12: "Not made yet" had no picture; the game's craft hammer, in the marks' ink
        return draw::Resize(draw::MaskTint(art.Tex("LRecipeBtn", "IconCatCanMake_64^s"), C("252525")), n, n);
    if (kind == "custom")
        return mark("WorkBenchCardRemakeMark^t", C("bdbdbd00"), C("252525ff"));
    if (kind == "fav")
        return mark("PocketMenuFavoriteMark^t", C("6d3f0000"), C("ff9400ff"));
    if (kind == "can" || kind == "both") { // N_CanMake_00: #ffa100 round base, the hammer 36 of 61 in #281f0b
        Image out = draw::Resize(draw::MaskTint(art.Tex("LRecipeBtn", "WorkBenchCardNewBase^s"), C("ffa100f0")), n, n);
        const Image g = kind == "can" ? art.Tex("LRecipeBtn", "IconCatCanMake_64^s")
                                      : art.Tex("LRecipeCategory", "IconCatCanMakeBoth^s");
        if (out.Empty() || g.Empty())
            return {};
        draw::PasteC(out, draw::Fit(draw::MaskTint(g, C("281f0b")), d * 36 / 61, d * 36 / 61), out.w / 2.0,
                     out.h / 2.0);
        return out;
    }
    if (kind == "own") { // Art "You own" (p3_page.py:254): the round disc a85d16, the game's bag (IconCatBag^s) in fffbe9 at 18 of 28
        const Image bag = art.Tex("LCatalogShoppingBCatBtn", "IconCatBag^s");
        if (!bag.Empty()) {
            Image out = seen(d, C("a85d16"));
            draw::PasteC(out, draw::Fit(draw::MaskTint(bag, C("fffbe9")), d * 18 / 28, d * 18 / 28), out.w / 2.0,
                         out.h / 2.0);
            return out;
        }
    }
    if (kind == "done" || kind == "own") { // a filled round disc (ui::Disc), white face (check: donated, bag: yours)
        Image out = seen(d, C(kind == "own" ? "a85d16" : "e8862a"));
        // the card's own pocket mark: its dark outline in white, its white fill left clear (as one white shape it read as
        // a blob; IconCatBag^s is a disc with the bag cut out and read as a ring)
        const auto outline = [](Image t) {
            for (size_t p = 0; p + 3 < t.rgba.size(); p += 4) {
                t.rgba[p + 3] = static_cast<uint8_t>(t.rgba[p + 3] * (255 - t.rgba[p]) / 255);
                t.rgba[p] = t.rgba[p + 1] = t.rgba[p + 2] = 255;
            }
            return t;
        };
        const Image mk =
            kind == "done"
                ? draw::Fit(draw::Tint(art.Tex("LRecipeBtn", "WorkBenchCardCheckMark^t"), C("ffffff00"), C("ffffffff")),
                            d * 0.6, d * 0.6)
                : draw::Fit(outline(art.Tex("LRecipeBtn", "WorkBenchPocketMark^t")), d * 0.66, d * 0.66);
        if (out.Empty() || mk.Empty())
            return {};
        draw::PasteC(out, mk, out.w / 2.0, out.h / 2.0);
        return out;
    }
    if (kind.rfind("npc:", 0) == 0) { // a face on a cream disc in a thin ring (p3_talk.py disc: c4ac78 ring, fdf8e6 face)
        const Image face = art.ModelIcon("Layout_NpcIcon_" + std::string{kind.substr(4)});
        if (face.Empty())
            return {};
        Image out = seen(d, C("c4ac78"));
        draw::PasteC(out, seen(d - 4, C("fdf8e6")), out.w / 2.0, out.h / 2.0);
        draw::PasteC(out, draw::Fit(face, d - 10, d - 10), out.w / 2.0, out.h / 2.0);
        return out;
    }
    return {};
}

} // namespace acnh::ui
