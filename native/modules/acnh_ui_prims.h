// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include <string_view>
#include <vector>

#include "acnh_draw.h"
#include "acnh_ui_art.h"
#include "acnh_ui_theme.h"

namespace acnh::ui {

inline constexpr int CanvasW = 1240, CanvasH = 1080;
inline constexpr int Top = 12;  ///< content top
inline constexpr int Bar = 112; ///< bottom tab bar height

inline Rgba C(std::string_view hex) {
    return draw::Color(hex);
}
inline constexpr std::string_view Cream = "fff1c3"; ///< LPocketBtn / LMapBtn / PocketMenu cream
inline constexpr std::string_view SeaLive =
    "7fd8c1"; ///< LIVE sea (MenuMapFull P_Base_00 renders lighter)

/// LMenuDeviceBtn#DeviceBtnBase^s (NookPhone app squircle) 9-sliced (52 px corners -> r), tinted.
Image Card(Art& art, double w, double h, Rgba colour, double r = 44);
/// Rows y0 .. y1 of a card.
Image CardRows(Art& art, double w, double h, Rgba colour, double r, int y0, int y1);
/// Whether CardArt draws all this address asks for; Art::Build and BuildUi add more to a picture for other parameters.
inline bool CardRowsKnow(const ArtKey& key) {
    static constexpr std::string_view known[] = {"w", "h", "r", "c", "e", "t", "sd", "box", "plain", "sewn", "flat", "ne", "ns", "th", "smooth"};
    return key.parts.size() == 2 && key.parts[0] == "ui" && key.parts[1] == "card" && std::all_of(key.params.begin(), key.params.end(), [](const auto& p) {
        return std::find(std::begin(known), std::end(known), p.first) != std::end(known);
    });
}
/// Rows from `row_at` on, `rows` at most, of the picture of a ui/card address; false when there is no such row.
bool CardArt(Art& art, const ArtKey& key, int row_at, int rows, Image& out);
/// LBookCatBtnS_00 W_Base_00 window: CmnGuideCorner^s caps, tinted.
Image Capsule(Art& art, double w, double h, Rgba colour);
/// LPocketBtn#Maru128_00^s circle.
Image Disc(Art& art, double d, Rgba colour);
/// LArrowBtn#ListArrow^s + its vertical flip = chevron (mirrored for the left side).
Image Chevron(Art& art, Rgba colour, double h, bool right);
/// Orange selected-slot stripes: LPocketBtn#DeviceAppPattern04^r b #ffbb00 w #f38500, tiled at
/// `period` px, masked by `shape`.
Image Stripes(Art& art, const Image& shape, double period = 40);
/// round-2 page background (LCmnBg): cream #fff1c3 + wash #bfa46738 + CmnBgDot^s #fff4c2 tiled.
Image LcmnBg(Art& art, int w, int h);
/// Full-content panels of the Map / Critters / DIY pages (w x h; no shadow).
Image PanelSea(Art& art, int w, int h, double r = 46);
Image PanelBook(Art& art, int w, int h);
Image PanelPaper(Art& art, int w, int h);

/// The game's name plate (MsgWin#MsgWinNameBase^s: its end, the middle stretched, the end mirrored) as a
/// white w x h mask; empty without the picture.
inline Image NamePlateMask(Art& art, int w, int h) {
    const Image t = art.Tex("MsgWin", "MsgWinNameBase^s");
    if (t.Empty() || w < 1 || h < 1)
        return {};
    const Image ink = draw::CropAlpha(t);
    const Image end = draw::Resize(ink, ink.w * h / ink.h, h);
    Image mask(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* o = mask.At(x, y);
            o[0] = o[1] = o[2] = 255;
            o[3] = end.At(std::min({x, w - 1 - x, end.w - 1}), y)[3];
        }
    return mask;
}

/// The name plate in `c` (the look's own colour), (w+16) x (h+16) with the plate at 8,8 over one soft
/// shadow (6b5426, 70 of 255, 3 px down, 2 px soft; none on AMOLED); exactly w x h without the shadow.
inline Image NamePlate(Art& art, int w, int h, Rgba c, bool shadow) {
    Image mask = NamePlateMask(art, w, h);
    if (mask.Empty()) {
        mask = Image(w, h);
        const double r = h / 2.0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const double dx = std::max({r - (x + .5), (x + .5) - (w - r), 0.0}), dy = (y + .5) - r;
                uint8_t* o = mask.At(x, y);
                o[0] = o[1] = o[2] = 255;
                o[3] = static_cast<uint8_t>(std::lround(255 * std::clamp(r + .5 - std::hypot(dx, dy), 0.0, 1.0)));
            }
    }
    const bool soft = theme::Mode() != 2;
    const theme::Scope raw{0};
    if (!shadow)
        return draw::MaskTint(mask, c);
    Image out(w + 16, h + 16);
    if (!soft) {
        draw::Paste(out, draw::MaskTint(mask, c), 8, 8);
        return out;
    }
    std::vector<int> a(out.w * out.h, 0), b(a.size());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            a[(y + 11) * out.w + x + 8] = mask.At(x, y)[3];
    for (int pass = 0; pass < 6; ++pass) {
        const bool across = pass % 2 == 0;
        for (int y = 0; y < out.h; ++y)
            for (int x = 0; x < out.w; ++x) {
                int s = 0;
                for (int i = -1; i <= 1; ++i) {
                    const int u = across ? x + i : x, v = across ? y : y + i;
                    if (u >= 0 && v >= 0 && u < out.w && v < out.h)
                        s += a[v * out.w + u];
                }
                b[y * out.w + x] = s / 3;
            }
        a.swap(b);
    }
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            uint8_t* o = out.At(x, y);
            o[0] = 0x6b, o[1] = 0x54, o[2] = 0x26, o[3] = static_cast<uint8_t>(a[y * out.w + x] * 70 / 255);
        }
    draw::Composite(out, draw::MaskTint(mask, c), 8, 8);
    return out;
}

void PaperGrain(Art& art, Image& out, bool recipe = false);
/// The game's own button stripe, tone on tone, for every key with stripe=1 (the pictures under a tap).
void ButtonStripe(Art& art, Image& out, double gain = 1);
/// The Critterpedia's dashed ring for a critter not caught yet, `s` px.
Image NotCaught(Art& art, int s);
/// ui/paper/<card | band | dots | panel | balloon>.
bool BuildPaper(Art& art, const ArtKey& key, std::string_view n, Image& out);

Image Seamless(const Image& tile);
/// Shadow of a rounded rect, fading over `blur` px to both sides of its edge, composited on dst.
void SoftShadow(Art& art, Image& dst, double x, double y, double w, double h, double r, double blur, Rgba c, int first_row = 0);
/// The one soft card shadow colour (6b5426 at 29%), clear on AMOLED.
Rgba CardShadowInk();
/// The docked recipe panel: cream card with its rim and shadow, 12 px of room on every side.
Image DiyPanel(Art& art, double w, double h);
/// The workbench's "New" flag around `text`, tilted 7 degrees.
Image NewTag(Art& art, const Image& text);
/// The 4 px dark ring around the selected card (x, y, w, h: the card, `r` its corner).
void SelRing(Art& art, Image& out, double x, double y, double w, double h, double r);
/// The one item badge, d px across, for DIY cards, the DIY key and Art tiles: can / both (hammer on the orange
/// disc), pocket / stor / made / custom (the card's #252525 corner marks), fav, done / own (filled orange disc,
/// white check or bag), npc:<label> (the face on a cream disc in a thin ring). Empty when a picture is missing.
Image ItemBadge(Art& art, std::string_view kind, double d);
/// A picture that is not there is drawn as nothing and noted here, one line each (the diag log reads it).
void NoteGap(std::string_view what);
std::string TakeGapLog();

}
