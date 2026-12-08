// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// module:acnh/ui/<recipe>: the chrome of the round-3 mocks, one image per element so the
// manifest places them with plain Image widgets (text stays in Label/Value widgets, except three
// short game strings baked into their art: DIY "New!", the passport header, the "x2" badge).
// Every recipe is the matching acnh_mock.py code (function named in the comment); colours are
// DATA (material / FLMC of the named pane), LIVE (sampled from the game's screen) or LAYOUT.
//
// Common parameters: w, h (size), d (diameter), s (box), c (colour rrggbb[aa]), on (0/1).
// Any ui/ key also takes sh=<rgba>&dy=<px>: the element's drop shadow (acnh_mock.paste sh/dy),
// returned in the same image (height grows by |dy|; the element keeps its top-left), and
// sc=<rgba>: the element's silhouette alone (acnh_mock.shadow_of), i.e. the exact shadow image of
// any recipe for a separate widget (applied before sh).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "acnh_catalog.h"
#include "acnh_font.h"
#include "acnh_game_icons.h"
#include "acnh_lyt.h"
#include "acnh_ribbon.h"
#include "acnh_romfs.h"
#include "acnh_tex.h"
#include "acnh_ui_prims.h"
#include "acnh_ui_theme.h"

namespace acnh {
namespace ui {

namespace {
/// A surface in the theme of the key being built; at night dark ones get a thin line around them.
template <class F>
Image Surface(double w, double h, Rgba light, F mask) {
    const Rgba fill = theme::Fill(light), edge = theme::Edge(light);
    const theme::Scope raw{0};
    if (!edge.a || w < 40 || h < 24)
        return draw::MaskTint(mask(w, h, 0), fill);
    Image out = draw::MaskTint(mask(w, h, 0), edge);
    draw::Composite(out, draw::MaskTint(mask(w - 4, h - 4, 2), fill), 2, 2);
    return out;
}
} // namespace

Image Card(Art& art, double w, double h, Rgba colour, double r) {
    return Surface(w, h, colour, [&](double cw, double ch, double in) {
        return draw::Nine(art.Tex("LMenuDeviceBtn", "DeviceBtnBase^s"), 52, cw, ch, std::max(r - in, 2.0));
    });
}

Image Capsule(Art& art, double w, double h, Rgba colour) {
    return Surface(w, h, colour, [&](double cw, double ch, double) {
        return draw::Pill(art.Tex("LBookCatBtnS_00", "CmnGuideCorner^s"), cw, ch);
    });
}

Image Disc(Art& art, double d, Rgba colour) {
    const int n = static_cast<int>(std::nearbyint(d));
    colour = theme::Fill(colour);
    const int mode = theme::Mode();
    const theme::Scope raw{0};
    const Image disc = draw::Resize(art.Tex("LPocketBtn", "Maru128_00^s"), n, n);
    // a big disc (100 px: the tool row, the tool ring) that turns as dark as the page (the tool row's buttons) gets a light ring, the
    // palette's lightest ramp stop: 3 px, 4.2:1 on the dark page, 5.4:1 on AMOLED black
    if (mode && n >= 96 && colour.a >= 200 && colour.r + colour.g + colour.b < 200) {
        const Rgba ring = mode == 2 ? Rgba{0x8a, 0x81, 0x64, colour.a} : Rgba{0x7a, 0x8f, 0x98, colour.a};
        Image out = draw::MaskTint(disc, ring);
        const int in = std::max(n - 6, 4);
        draw::PasteC(out, draw::MaskTint(draw::Resize(art.Tex("LPocketBtn", "Maru128_00^s"), in, in), colour),
                     out.w / 2.0, out.h / 2.0);
        return out;
    }
    return draw::MaskTint(disc, colour);
}

Image Chevron(Art& art, Rgba colour, double h, bool right) {
    const Image a = draw::CropAlpha(draw::MaskTint(art.Tex("LArrowBtn", "ListArrow^s"), colour));
    if (a.Empty())
        return a;
    Image out{a.w, a.h * 2 - 8};
    draw::Composite(out, draw::FlipV(a), 0, 0);
    draw::Composite(out, a, 0, a.h - 8);
    if (!right)
        out = draw::FlipH(out);
    return draw::Fit(out, h, h);
}

Image Stripes(Art& art, const Image& shape, double period, Rgba black, Rgba white) {
    const int p = static_cast<int>(std::nearbyint(period));
    const Image tile = draw::Tile(
        shape.w, shape.h, draw::Resize(art.Tex("LPocketBtn", "DeviceAppPattern04^r"), p, p));
    return draw::Masked(draw::Tint(tile, black, white), shape);
}

Image Stripes(Art& art, const Image& shape, double period) {
    return Stripes(art, shape, period, C("ffbb00ff"), C("f38500ff"));
}

Image LcmnBg(Art& art, int w, int h) {
    Image bg{w, h};
    const Rgba cream = C(Cream);
    for (size_t p = 0; p < bg.rgba.size(); p += 4)
        std::memcpy(&bg.rgba[p], &cream, 4);
    Image wash{w, h};
    const Rgba wc = C("bfa46738");
    for (size_t p = 0; p < wash.rgba.size(); p += 4)
        std::memcpy(&wash.rgba[p], &wc, 4);
    draw::Composite(bg, wash, 0, 0);
    draw::Composite(
        bg, draw::Tile(w, h, draw::MaskTint(art.Tex("LCmnBg", "CmnBgDot^s"), C("fff4c2"))), 0, 0);
    return bg;
}

// page_map: content card = sea (LIVE colour) + MapBGPattern00^s wave rows (#12907050,
// P_SeaPattern_*) in 30 px bands every 140 px (LAYOUT, like the live screen).
// r: the corner radius (46 the map card; the Look page's ribbon tile passes r=2: p3_pages2.py look() rib_crop is a square crop of Home's sea)
Image PanelSea(Art& art, int w, int h, double r) {
    Image sea = Card(art, w, h, C(SeaLive), r);
    const Image waves =
        draw::Tile(sea.w, sea.h,
                   draw::MaskTint(draw::Resize(art.Tex("MenuMapFull", "MapBGPattern00^s"), 40, 28),
                                  C("12907050")));
    for (int yy = 0; yy < h; yy += 140) {
        // Only these rows carry waves; masking a full-page transparent image per band used
        // several extra canvas buffers and scanned the entire page for each 30-pixel strip.
        const int y1 = std::min(yy + 30, h);
        const Image band = draw::Crop(waves, 0, yy, sea.w, y1);
        const Image mask = draw::Crop(sea, 0, yy, sea.w, y1);
        draw::Composite(sea, draw::Masked(band, mask), 0, yy);
    }
    return sea;
}

// page_critters: a rounded card in the colour of MenuBook#BookBg^w; that picture's stains read as dirt on a whole page.
Image PanelBook(Art& art, int w, int h) {
    Image out = Card(art, w, h, C("f1ebc7"), 46);
    PaperGrain(art, out);
    return out;
}

// page_diy: MenuRecipe P_Tex_00 = TexPaper^r (#eaeef1 -> #ffffff) tiled, rounded card.
Image PanelPaper(Art& art, int w, int h) {
    const Image paper = draw::Tint(draw::Tile(w, h, Seamless(art.Tex("MenuRecipe", "TexPaper^r"))),
                                   C("eaeef1ff"), C("ffffffff"));
    // Top corners r46, bottom r34 (pg-diy: the tray is cut above the recipe card).
    Image mask = Card(art, w, h, C("ffffff"), 46);
    draw::Paste(mask, draw::Crop(Card(art, w, h, C("ffffff"), 34), 0, h / 2, w, h), 0, h / 2);
    return draw::Masked(paper, mask);
}

} // namespace ui

namespace {
using ui::C;
using ui::Capsule;
using ui::Card;
using ui::Disc;

int R(double v) {
    return static_cast<int>(std::nearbyint(v));
}

Image Blank(double w, double h) {
    return Image{std::max(1, R(w)), std::max(1, R(h))};
}

/// acnh_mock.txt_img for one ParkExt glyph: rendered at `px` per em, ink-cropped.
Image Glyph(Art& art, char32_t cp, double px, Rgba colour) {
    std::string s;
    AppendUtf8(s, cp);
    Image out;
    art.Font().Text("parkext", s, px, theme::Ink(colour), out);
    return out;
}

// The game's SystemB_00_<lang> font packs for CNzh / TWzh / KRko put that language's face
// (DFP_GB_Y9_0 / DFPT_Y8 / AsiaKSDNR-B) after Seurat-B, and the page's atlas takes code points from
// U+2E80 from it first (acnh_font.h). Seurat-B has kana + JIS kanji only, so a baked CNzh text such
// as the passport header MenuProfile 0501 "护照" kept only "照" (round 7). A baked text with any
// code point from U+2E80 is drawn in that language's face (it has Latin too; a mixed Latin + CJK
// text then draws its Latin in the CJK face as well: LEAD, the fcpx per-face ranges are not
// decoded).
std::string_view CjkFace(Lang l) {
    return l == Lang::CNzh ? "ui_cn" : l == Lang::TWzh ? "ui_tw" : l == Lang::KRko ? "ui_kr" : "";
}

bool HasCjk(std::string_view s) {
    for (size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        const size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        uint32_t cp = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
        for (size_t k = 1; k < n && i + k < s.size(); ++k)
            cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
        if (cp >= 0x2E80)
            return true;
        i += n;
    }
    return false;
}

Image TextImg(Art& art, std::string_view text, double px, Rgba colour,
              std::string_view face = "ui") {
    Image out;
    if (face == "ui") {
        const std::string_view cjk = CjkFace(art.Language());
        if (!cjk.empty() && HasCjk(text) && art.Font().Text(cjk, text, px, colour, out))
            return out;
    }
    art.Font().Text(face, text, px, colour, out);
    return out;
}

// ---- the app buttons -------------------------------------------------------------------------
// acnh_mock.app_button: LMenuDeviceBtn N_NonSelect_00 at LMenuDeviceBtn_Type frame (P_Base colour
// FLMC + icon FLTP). Mile-type frames (1, 11): the masked base (P_Base_02) is approximated with
// DeviceIconMileCircle^w (texmap 1), as in the mock. Frame <-> app pairing: UNVERIFIED (catalog).
Image AppButtonRaw(Art& art, int frame) {
    const auto l = art.Lyt("LMenuDeviceBtn");
    if (!l)
        return {};
    Layout::ComposeOptions o;
    o.anim = "LMenuDeviceBtn_Type";
    o.frame = static_cast<float>(frame);
    o.canvas_w = o.canvas_h = 200;
    if (frame == 1 || frame == 11)
        o.hide = {"P_Base_02"};
    Image im = l->Compose("N_NonSelect_00", o);
    if (frame == 1 || frame == 11) {
        Image bg{200, 200};
        draw::Composite(bg,
                        draw::Resize(art.Tex("LMenuDeviceBtn", "DeviceIconMileCircle^w"), 150, 150),
                        25, 25);
        draw::Composite(bg, im, 0, 0);
        im = std::move(bg);
    }
    return im;
}

constexpr std::array<std::pair<const char*, const char*>, 6> Tabs{{
    // label (own word), colour = NookPhone app base colour (LMenuDeviceBtn P_Base_<App> / _Type
    // FLMC)
    {"Map", "37ab7f"},
    {"Bag", "ef6372"},
    {"Critters", "ed9a21"},
    {"DIY", "c54a23"},
    {"Today", "4154df"},
    {"Phone", "8847e5"},
}};

// acnh_mock.tab_icon
Image TabIcon(Art& art, int k, double size) {
    static constexpr int frames[6] = {5, 0, 19, 2, 1, 0};
    if (frames[k]) {
        Image b;
        if (!BuildAppButton(art, frames[k], b))
            return {};
        return draw::Fit(b, size, size);
    }
    Image base = Card(art, 150, 150, C(Tabs[k].second), 46);
    Image g;
    if (k == 1) // LRecipeCategory#IconCatGoodsBag^s cream on the Custom Designs squircle
        g = draw::Fit(draw::MaskTint(art.Tex("LRecipeCategory", "IconCatGoodsBag^s"), C(ui::Cream)),
                      100, 100);
    else // MainScreenSmartPhone#IconSmartPhone^t: ^t keeps the ring in its colour channel -> b/w
         // tint
        g = draw::Fit(
            draw::CropAlpha(draw::Tint(art.Tex("MainScreenSmartPhone", "IconSmartPhone^t"),
                                       C("5b2fa000"), C("fff1c3ff"))),
            104, 104);
    draw::PasteC(base, g, 75, 75);
    return draw::Fit(base, size, size);
}

// ---- weather (acnh_mock.weather_icon) ---------------------------------------------------------
// HHP time editor LTimeEditCheckBtn: P_Sunny_00 = TimeEditorIcon04^s #ab5b00; N_Cloudy_00 =
// TimeEditorIcon05^s + 4 Maru20_00^s drops #3f3f3f. Pattern -> icon by WeatherPatternParam label
// prefix (Fine*/Commun/EventDay = sunny, Cloud/Rain = cloudy-rain): LEAD (the hourly table is
// code).
bool WeatherIcon(Art& art, int pattern, double size, Image& out) {
    const Bcsv* t = art.Cat().Table("WeatherPatternParam");
    if (!t)
        return false;
    std::string label;
    for (size_t r = 0; r < t->Rows(); ++r)
        if (static_cast<int>(t->U(r, Bcsv::Key("UniqueID", "u16"))) == pattern)
            label = t->Str(r, Bcsv::Key("Label", "string32"));
    if (label.empty())
        return false;
    const bool sunny = label.starts_with("Fine0") || label.starts_with("Commun") ||
                       label.starts_with("EventDay") ||
                       (label.starts_with("Fine") && label.find("Rain") == std::string::npos &&
                        label.find("Cloud") == std::string::npos);
    const double s = size / 64;
    out = Blank(size, size);
    if (sunny) {
        draw::PasteC(out,
                     draw::Resize(draw::MaskTint(art.Tex("LTimeEditCheckBtn", "TimeEditorIcon04^s"),
                                                 C("ab5b00")),
                                  R(size), R(size)),
                     size / 2, size / 2);
    } else {
        const Rgba c = C("3f3f3f");
        draw::PasteC(
            out,
            draw::Resize(draw::MaskTint(art.Tex("LTimeEditCheckBtn", "TimeEditorIcon05^s"), c),
                         R(64 * s), R(33 * s)),
            size / 2, size / 2 - 13 * s);
        static constexpr int drops[4][2] = {{-12, -10}, {-4, -21}, {8, -10}, {16, -21}};
        for (const auto& d : drops)
            draw::PasteC(
                out,
                draw::Resize(draw::MaskTint(art.Tex("LTimeEditCheckBtn", "Maru20_00^s"), c),
                             R(9 * s), R(9 * s)),
                size / 2 + d[0] * s, size / 2 - d[1] * s);
    }
    return true;
}

// ---- weather now by wx.type (round 7) ----------------------------------------------------------
// The game's own weather art is its TV forecast programme (romfs Model/FtrTVProgramWeather<AB>,
// AB = today/tomorrow of F fine, C cloudy, R rain, S snow; TVProgram.bcsv). Each archive's
// TVProgram_Alb.1 (128 x 64, BC1) is the forecast screen with one big symbol: FF sun, CC cloud,
// RR umbrella, SS snowman + snow crystal, at the same place (inside x 26..62, y 13..49). wx.type
// (GetWeatherType's mWeatherType enum: 0 clear, 1 fine, 2 cloudy, 3 rain clouds, 4 rain, 5 heavy
// rain, 6 snow, 7 heavy snow) picks the programme by the enum's own words: 0/1 -> F, 2/3 -> C,
// 4/5 -> R, 6/7 -> S (the forecast letter the code picks from mReport is not decoded: LEAD).
// Owner, Nov 30 (twice): no blue box behind the icon. The TV screen's sky (blue with halftone
// dots and lavender clouds) was the box, so the symbol is keyed out of it here: the symbol is one
// flat colour (sampled at the crop centre, inside all four symbols); background = the texels
// reached from the crop border through colours farther than kIn from it; what the flood cannot
// reach (snowman's eyes) stays opaque; edge texels get a soft alpha (kIn..kOut) in the symbol
// colour; specks under 6 texels are dropped. The result is cropped to its alpha and fitted to the
// s x s box (centred), so the symbol fills the box.
// ---- zodiac / passport (acnh_mock.zodiac, page_today passport block) --------------------------
// Standard sign boundaries (LEAD: the code's date->sign table is not located).
std::string Zodiac(int m, int d) {
    static constexpr struct {
        int m, d;
        const char* sign;
    } table[] = {{1, 20, "Aquarius"}, {2, 19, "Pisces"},       {3, 21, "Aries"},
                 {4, 20, "Taurus"},   {5, 21, "Gemini"},       {6, 22, "Cancer"},
                 {7, 23, "Leo"},      {8, 23, "Virgo"},        {9, 23, "Libra"},
                 {10, 24, "Scorpio"}, {11, 23, "Sagittarius"}, {12, 22, "Capricorn"}};
    std::string sign = "Capricorn";
    for (const auto& z : table)
        if (m > z.m || (m == z.m && d >= z.d))
            sign = z.sign;
    return sign;
}

int FrameForTexture(const Layout& l, std::string_view anim, std::string_view material,
                    std::string_view tex, int frames = 24) {
    for (int f = 0; f < frames; ++f)
        if (l.AnimTexture(anim, static_cast<float>(f), material) == tex)
            return f;
    return 0;
}

bool IEquals(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) ==
                      std::tolower(static_cast<unsigned char>(y));
           });
}

// ---- DIY recipe card (acnh_mock.recipe_card) ----------------------------------------------------
bool RecipeCard(Art& art, const ArtKey& key, uint16_t uid, Image& out) {
    const Catalog::Recipe* rc = nullptr;
    // res=<item label>: the card of the recipe whose made item has that label in the game's own item table
    // (the covers' Stone axe), never a typed uid; without the table the label itself names the card art
    const std::string res{key.Str("res", "")};
    if (!res.empty()) {
        for (const auto& r : art.Cat().Recipes()) {
            const auto* it = art.Cat().FindItem(r.item);
            if (it && it->label == res) {
                rc = &r;
                break;
            }
        }
    } else {
        for (const auto& r : art.Cat().Recipes())
            if (r.uid == uid)
                rc = &r;
    }
    const auto l = art.Lyt("LRecipeBtn");
    // the recipe row gives the board and the result item; a key may name them (it=, b=) for a recipe
    // the table does not hold
    if ((!rc && !key.params.count("it") && res.empty()) || !l)
        return false;
    const double w = key.Num("w", 120);
    const double k = w / 220, h = 324 * k;
    const uint16_t result = rc ? rc->item : static_cast<uint16_t>(key.Int("it", 0));
    const float f = rc ? static_cast<float>(rc->board) : static_cast<float>(key.Num("b", 0));
    const char* A = "LRecipeBtn_BoardColor";
    // room around the card for its shadow and the "New!" tag: 8 px left, right and above, 12 below
    const double ox = 8, oy = 8;
    out = Image{static_cast<int>(w) + 16, static_cast<int>(h) + 20};
    // W_Frame_00 #f2e6c7 (WorkBenchCardCornerR12^s) on one soft shadow
    ui::SoftShadow(art, out, ox, oy + 4, w, h, 14 * k, 4, ui::CardShadowInk());
    const int cr = std::max(2, R(14 * k));
    if (key.Flag("sel"))
        ui::SelRing(art, out, ox, oy, w, h, cr);
    draw::Paste(out,
                draw::Win(draw::Resize(art.Tex("LRecipeBtn", "WorkBenchCardCornerR12^s"), cr, cr),
                          w, h, C(key.Flag("sel") ? "fdf6ba" : "f2e6c7")), // sel per pg-diy
                ox, oy);
    const double fw = 200 * k, fh = 304 * k, fx = ox + 10 * k, fy = oy + 10 * k;
    Image face;
    if (l->AnimVisible(A, f, "N_CardDIY_00", false)) {
        Rgba b = C("00000000"), wc = C("000000ff");
        l->AnimMaterial(A, f, "P_CardDIY_00", b, wc);
        face = draw::Tint(draw::Crop(draw::Resize(art.Tex("LRecipeBtn", "WorkBenchCardPatternA^r"),
                                                  R(fw * 2), R(fw * 2)),
                                     0, 0, static_cast<int>(fw), static_cast<int>(fh)),
                          b, wc);
    } else if (l->AnimVisible(A, f, "N_CardNook_00", false)) {
        face = draw::Resize(art.Tex("LRecipeBtn", "AnimalPatternColor^_D"), R(fw), R(fh));
    } else if (l->AnimVisible(A, f, "N_CardTapa_00", false)) {
        Rgba b = C("84848800"), wc = C("75757bff");
        l->AnimMaterial(A, f, "P_CardTapa_00", b, wc);
        face =
            draw::Tint(draw::Tile(static_cast<int>(fw), static_cast<int>(fh),
                                  draw::Resize(art.Tex("LRecipeBtn", "WorkBenchCardPatternTapa^r"),
                                               R(fw), R(fw * 84 / 276))),
                       b, wc);
    } else {
        Rgba b = C("bdbdbd00"), wc = C("bdbdbdff");
        l->AnimMaterial(A, f, "P_CardCook_00", b, wc);
        face = draw::Tint(
            draw::Resize(art.Tex("LRecipeBtn", "KitchenCardPatternRecipe^r"), R(fw), R(fh)), b, wc);
    }
    const int fr = std::max(2, R(10 * k));
    const Image rm =
        draw::Win(draw::Resize(art.Tex("LRecipeBtn", "WorkBenchCardCornerR12^s"), fr, fr), fw, fh,
                  C("ffffff"));
    draw::Paste(out, draw::Masked(face, rm), fx, fy);
    // card art (item icon resolver 0x19f6a60): "Layout_DIYRecipeIcon_<item label>" for a DIY
    // recipe, "Layout_CookingIcon_<label>" for cooking, "Layout_%s_%s_Remake_%d_%d" for the rows
    // with column 0xad0c787a set (variant 0_0 here: LEAD); P_Icon_00 = 256 x 256 at (0, +8)
    const Catalog::Item* item = art.Cat().FindItem(result);
    std::vector<std::string> names;
    if (!res.empty() && !rc) {
        names.push_back("Layout_DIYRecipeIcon_" + res);
    } else if (item && !item->label.empty()) {
        const bool cooking = rc && rc->data_type == Crc32("Cooking");
        const std::string fam = cooking ? "CookingIcon" : "DIYRecipeIcon";
        if (rc && rc->remake_art)
            names.push_back("Layout_" + fam + "_" + item->label + "_Remake_0_0");
        names.push_back("Layout_" + fam + "_" + item->label);
    }
    for (const auto& n : art.Cat().ItemIcons(result, true))
        names.push_back(n);
    bool drawn = false;
    for (const auto& name : names) {
        const Image ic = art.ModelIcon(name);
        if (ic.Empty())
            continue;
        // what is drawn stays inside the 200 wide face (beds and benches fill the whole 256)
        const double s = std::min(256 * k, ic.w * (fw - 4) / draw::CropAlpha(ic).w);
        draw::PasteC(out, draw::Fit(ic, s, s), ox + w / 2, oy + h / 2 - 8 * k,
                     C("00000030"), std::max(2.0, 4 * k));
        drawn = true;
        break;
    }
    if (!drawn) // no picture of its own: the card stays empty, never another item's
        ui::NoteGap("diy card " + std::to_string(uid) + ": no art for item " + std::to_string(result));
    // customise brush (LRecipeBtn anim "Remake" frame 0 when card +0xbd: the result item has a
    // ItemRemake row, i.e. ItemParam.RemakeID != -1): P_IconRemake_00 56 x 56 at (-73, +124)
    const bool craft = key.Flag("can") || key.Flag("both");
    // the card's badges, drawn over its picture by the one helper (ui::ItemBadge) the DIY key and Art use
    const auto badge = [&](std::string_view kind, double d, double dx, double dy) {
        const Image b = ui::ItemBadge(art, kind, d * k);
        if (!b.Empty())
            draw::PasteC(out, b, ox + w / 2 + dx * k, oy + h / 2 + dy * k);
    };
    if (item && item->remake >= 0) // below the "New!" tag when there is one
        badge("custom", 56, -73, key.Flag("new") ? -66 : -124);
    if (key.Flag("fav"))
        badge("fav", 66, 70, craft ? -60 : -122);
    // N_Align_01 (56 x 56 at (-70, +124), #252525): the made item is in the pockets / storage
    if (key.Flag("pocket") || key.Flag("stor"))
        badge(key.Flag("pocket") ? "pocket" : "stor", 56, -70, 124);
    if (key.Flag("made")) // N_State_01 / P_CheckState_00
        badge("made", 56, 72, 124);
    if (craft) // in the corner, so that it never covers the item
        badge(key.Flag("can") ? "can" : "both", 61, 74, -126);
    if (key.Flag("new")) { // MenuRecipe 0401 "New!" on a tag in the top left corner
        const int l = key.Int("l", -1); // the page's language; none = the game's
        std::string t = art.Cat().Text(l >= 0 && l < static_cast<int>(Lang::Count)
                                           ? static_cast<Lang>(l)
                                           : art.Language(),
                                       "LayoutMsg/MenuRecipe", "0401");
        if (t.empty())
            t = "New!";
        draw::Paste(out, ui::NewTag(art, TextImg(art, t, 42 * k, C("fffbe8"))), 0, 0);
    }
    return true;
}

// ---- Nook Miles+ task card (acnh_mock.quest_card, without the texts the page draws) ------------
int QuestGenre(Art& art, uint16_t uid) {
    const Bcsv* t = art.Cat().Table("EventFlagsLifeSupportDailyParam");
    if (!t)
        return -1;
    for (size_t r = 0; r < t->Rows(); ++r)
        if (t->U(r, Bcsv::Key("UniqueID", "u16")) == uid)
            return static_cast<int>(t->U(r, Bcsv::Key("GenreID", "u16")));
    return -1;
}

// the quest's round task picture alone (the checklist badge, design checklist-R v2: the Nook
// Miles+ items show their own task art, not one shared ticket): QuestCard's white
// PointGaugeCircle disc with the genre icon masked into it, d x d
bool QuestPic(Art& art, const ArtKey& key, uint16_t uid, Image& out) {
    const int genre = QuestGenre(art, uid);
    if (genre < 0)
        return false;
    const double d = key.Num("d", 62);
    out = draw::Resize(
        draw::MaskTint(draw::Mirror4(art.Tex("LPointGauge", "PointGaugeCircle^s")), C("ffffff")),
        R(d), R(d));
    char name[64];
    std::snprintf(name, sizeof name, "Layout_DailyQuestIcon_DailyQuest%02d", genre);
    const Image ic = art.ModelIcon(name);
    if (!ic.Empty())
        draw::PasteC(out, draw::Masked(draw::Fit(ic, d, d), out), d / 2, d / 2);
    return !ic.Empty();
}

bool QuestCard(Art& art, const ArtKey& key, uint16_t uid, Image& out) {
    const int genre = QuestGenre(art, uid);
    if (genre < 0)
        return false;
    const double w = key.Num("w", 220), k = w / 400, h = 420 * k;
    out = Blank(w, h);
    // LPointBtn P_Base_00 QuestBtnBase00^s (left half, mirrored) #cfdbff (not done) / P_Base_01
    // #ffffff (done)
    draw::Paste(out,
                theme::Mode() && !key.Flag("done") // the mock's indigo, not the rule's blue grey
                    ? draw::Tint(draw::Resize(draw::MirrorH(art.Tex("LPointBtn", "QuestBtnBase00^s")), R(w), R(h)),
                                 draw::WithAlpha(C(theme::Mode() == 2 ? "11163a" : "3a4672"), 0), C(theme::Mode() == 2 ? "11163a" : "3a4672"))
                    : draw::MaskFill(draw::Resize(draw::MirrorH(art.Tex("LPointBtn", "QuestBtnBase00^s")),
                                                  R(w), R(h)),
                                     C(key.Flag("done") ? "ffeeaa" : "cfdbff")),
                0, 0);
    const double cx = w / 2, cy = h / 2 - 40 * k;
    // LPointGauge ring CircleGaugeBase^s (quarter, mirrored) #d3c59c
    draw::PasteC(
        out,
        draw::MaskTint(draw::Resize(draw::Mirror4(art.Tex("LPointGauge", "CircleGaugeBase^s")),
                                    R(300 * k), R(300 * k)),
                       C(key.Flag("done") ? "d6a83c" : "d3c59c")),
        cx, cy);
    const Image disk = draw::Resize(
        draw::MaskTint(draw::Mirror4(art.Tex("LPointGauge", "PointGaugeCircle^s")), C("ffffff")),
        R(236 * k), R(236 * k));
    draw::PasteC(out, disk, cx, cy);
    char name[64];
    std::snprintf(name, sizeof name, "Layout_DailyQuestIcon_DailyQuest%02d", genre);
    const Image ic = art.ModelIcon(name);
    if (!ic.Empty())
        draw::PasteC(out, draw::Masked(draw::Fit(ic, 236 * k, 236 * k), disk), cx, cy);
    // progress capsule under the ring (the "0/20" text is the page's, centred at (cx, cy + 113k))
    if (key.Int("progress_base", 1)) {
        Image pill = Capsule(art, key.Num("pw", 120 * k), 50 * k, C("ffffffe0"));
        // p = 0..20: the part that is done fills the pill from the left
        const Rgba fill = theme::Fill(C("ffd84a")); // the count is written over it
        for (int x = 0, n = pill.w * key.Int("p", 0) / 20; x < n; ++x)
            for (int y = 0; y < pill.h; ++y) {
                uint8_t* q = pill.At(x, y);
                q[0] = fill.r, q[1] = fill.g, q[2] = fill.b;
            }
        draw::PasteC(out, pill, cx, cy + 112 * k);
    }
    if (key.Flag("bonus")) { // BonusDaily: P_Bonus_00 PointBonusBase00^s #ff7414 + "x2" (multiplier
                             // LEAD)
        draw::PasteC(
            out,
            draw::MaskTint(draw::Resize(draw::Mirror4(art.Tex("LPointBtn", "PointBonusBase00^s")),
                                        R(110 * k), R(88 * k)),
                           C("ff7414")),
            w - 62 * k, 50 * k, C("00000030"), 3);
        std::string x = art.Cat().Text(art.Language(), "LayoutMsg/MenuPointTopQuest", "0002");
        if (x.empty())
            x = "\xC3\x97";
        draw::PasteC(out, TextImg(art, x + "2", static_cast<int>(44 * k), C("ffe6cc")), w - 62 * k,
                     52 * k);
    }
    return true;
}

// ---- Nook Miles+ x5 badge (round 7) ----------------------------------------------------------
// LPointBtn_BonusType frame 1 (IsFivePoint): P_Bonus_00 texture PointBonusBase01^s (FLTP), scale
// 1.4 (FLPA tgt 6/7), white #ff2411 (FLMC); T_BonusNumUnit_00 / T_BonusNum_00 #ffe647. The pane
// is 100 x 80 from a 50 x 40 quarter (mirrored), like the x2 badge the card draws (110 x 88 per
// 400-unit card). A separate image: at 1.4 it reaches past the card's corner. Canvas = the badge
// + its 3 px drop shadow; centred where the x2 badge is centred (card w - 62k, 50k).
bool FiveBadge(Art& art, const ArtKey& key, Image& out) {
    const double k = key.Num("w", 220) / 400, sc = 1.4;
    const double bw = 110 * k * sc, bh = 88 * k * sc;
    const auto l = art.Lyt("LPointBtn");
    Rgba b0 = C("00000000"), base = C("ff2411ff"), b1 = C("00000000"), num = C("ffe647ff");
    if (l) {
        l->AnimMaterial("LPointBtn_BonusType", 1, "P_Bonus_00", b0, base);
        l->AnimMaterial("LPointBtn_BonusType", 1, "T_BonusNum_00", b1, num);
    }
    const Image tex = art.Tex("LPointBtn", "PointBonusBase01^s");
    if (tex.Empty())
        return false;
    out = Blank(bw + 4, bh + 8);
    draw::PasteC(out, draw::MaskTint(draw::Resize(draw::Mirror4(tex), R(bw), R(bh)), base),
                 (bw + 4) / 2, bh / 2 + 2, C("00000030"), 3);
    std::string x = art.Cat().Text(art.Language(), "LayoutMsg/MenuPointTopQuest", "0002");
    if (x.empty())
        x = "\xC3\x97";
    draw::PasteC(out, TextImg(art, x + "5", 44 * k * sc, num), (bw + 4) / 2, bh / 2 + 4);
    return true;
}

// ---- passport card (page_today: LProfileBtn) --------------------------------------------------
/// Dark and AMOLED: one plate with one outline whose corners are notched, 3 px free all round.
void NotchedPlate(Image& out, int w, int h, Rgba fill, Rgba line) {
    constexpr double I = 3, N = 27;       // inset of the outline, size of a notch
    const auto arc = [](double t) {       // from (I+N, I) to (I, I+N), bent towards the plate
        return std::pair{I + N * (1 - t * t), I + N * (1 - (1 - t) * (1 - t))};
    };
    for (int py = 0; py < h; ++py)
        for (int px = 0; px < w; ++px) {
            // all four corners are one
            const double x = std::min(px + 0.5, w - px - 0.5), y = std::min(py + 0.5, h - py - 0.5);
            double d = 1e9; // distance to the outline
            if (y >= I + N)
                d = std::abs(x - I);
            if (x >= I + N)
                d = std::min(d, std::abs(y - I));
            bool in = x > I && y > I;
            if (x < I + N + 4 && y < I + N + 4) {
                auto p = arc(0);
                for (int i = 1; i <= 24; ++i) {
                    const auto q = arc(i / 24.0);
                    const double vx = q.first - p.first, vy = q.second - p.second;
                    const double t = std::clamp(((x - p.first) * vx + (y - p.second) * vy) / (vx * vx + vy * vy), 0.0, 1.0);
                    d = std::min(d, std::hypot(x - p.first - vx * t, y - p.second - vy * t));
                    p = q;
                }
                if (in && x < I + N && y < I + N)
                    in = std::sqrt(1 - (x - I) / N) + std::sqrt(1 - (y - I) / N) < 1;
            }
            const double a = std::clamp((in ? d : -d) + 0.5, 0.0, 1.0), s = std::clamp(2.0 - d, 0.0, 1.0);
            const double o = s + a * (1 - s);
            if (o <= 0)
                continue;
            uint8_t* q = out.At(px, py);
            const auto mix = [&](int l, int f) { return static_cast<uint8_t>((l * s + f * a * (1 - s)) / o + 0.5); };
            q[0] = mix(line.r, fill.r), q[1] = mix(line.g, fill.g), q[2] = mix(line.b, fill.b);
            q[3] = static_cast<uint8_t>(o * 255 + 0.5);
        }
}

bool PassportCard(Art& art, const ArtKey& key, Image& out) {
    const auto l = art.Lyt("LProfileBtn");
    if (!l)
        return false;
    const double pw = key.Num("w", 604), ph = key.Num("h", 250);
    const std::string sign = Zodiac(key.Int("m", 1), key.Int("d", 1));
    const char* A = "LProfileBtn_BirthdayType";
    const float fr =
        static_cast<float>(FrameForTexture(*l, A, "P_BirthdayIcon", "BirthdayIcon" + sign + "^s"));
    Rgba b0 = C("00000000"), pcol = C("717352ff");
    l->AnimMaterial(A, fr, "T_Passport_00", b0, pcol);
    Rgba b1 = C("c8d3aa00"), patc = C("e6f1c8ff");
    l->AnimMaterial(A, fr, "P_Pattern_00", b1, patc);
    patc = theme::Fill(patc);
    const int night = theme::Mode();
    if (night)
        pcol = C(night == 2 ? "9fb7a6" : "a9c9b8");
    out = Blank(pw, ph + 6);
    if (!night)
        draw::Paste(out, ui::Card(art, pw, ph, C("2e2b1c50"), 30), 0, 6);
    // a plain rounded plate: the game's card has bracket corners, which at this size read as boxes
    // that stick out of it (owner Dec 1), so they go
    Image base = Blank(pw, ph);
    if (night)
        NotchedPlate(base, R(pw), R(ph), C(night == 2 ? "000000" : "2d463f"), C(night == 2 ? "3b5a4b" : "4f7467"));
    else
        base = ui::Card(art, pw, ph, C("f8f8d1"), 30);
    draw::Paste(out, base, 0, 0);
    const Image pat =
        draw::Tint(draw::Tile(R(pw), R(ph),
                              draw::Resize(art.Tex("LProfileBtn", "ProfilePattern01^r"), 128, 128)),
                   draw::WithAlpha(patc, 0), draw::WithAlpha(patc, night == 2 ? 0 : night ? 0x48 : 0x90));
    draw::Paste(out, draw::Masked(pat, base), 0, 0);
    if (key.Int("header", 1)) {
        std::string hd = art.Cat().Text(art.Language(), "LayoutMsg/MenuProfile", "0501");
        if (hd.empty())
            hd = "PASSPORT";
        const Rgba pc = draw::WithAlpha(pcol, 255);
        const Image ti = TextImg(art, hd, 28, pc);
        draw::PasteC(out, ti, pw / 2, 30);
        const double tw = ti.Empty() ? art.Font().TextWidth("ui", hd, 28) : ti.w;
        for (const int side : {-1, 1}) {
            const double x0 = pw / 2 + side * (tw / 2 + 16);
            const theme::Scope raw{0}; // pc is the theme's own already
            const Image end = draw::CropAlpha(art.Tex("LProfileBtn", "ProfileLine^s"), 128);
            draw::Paste(out, draw::MaskTint(draw::Pill(end, 150, 6), pc), std::min(x0, x0 + side * 150), 27);
        }
    }
    return true;
}

// ---- NookPhone frame (page_phone: MenuDevice RootPane) ----------------------------------------
bool PhoneFrame(Art& art, const ArtKey& key, Image& out) {
    const auto l = art.Lyt("MenuDevice");
    if (!l)
        return false;
    Layout::ComposeOptions o;
    o.canvas_w = 900;
    o.canvas_h = 880;
    o.center_x = -360;
    o.center_y = 4;
    o.hide = {"P_CapMaskDown_00", "P_CapMaskDown_01"};
    Image phone = l->Compose("RootPane", o);
    // the body (P_Base_00 870x840 @ (-360,4)) rises from the screen edge in game; LAYOUT: closed
    // with the same squircle so nothing looks cropped
    Image clip{900, 880};
    draw::Composite(clip, Card(art, 870, 840, C("ffffff"), 120), 15, 20);
    phone = draw::Masked(phone, clip);
    {
        // T3 home d1 / phone-apps d3 (owner 2026-11-27): the waves and pin status glyphs sit low
        // enough to crowd the first icon row. Lift them into the top of the body, waves at 80%,
        // pin at 31 px, so both clear the icon tops; the old spots are refilled with the body.
        const uint8_t* b = phone.At(300, 88);
        const Rgba body{b[0], b[1], b[2], 255};
        const Image waves = draw::Crop(phone, 258, 105, 346, 135);
        const Image pin = draw::Crop(phone, 580, 100, 620, 138);
        draw::FillRect(phone, 256, 100, 348, 140, body);
        draw::FillRect(phone, 576, 96, 622, 140, body);
        draw::Composite(phone, draw::Resize(waves, 70, 24), 267, 82);
        draw::Composite(phone, draw::Resize(pin, 32, 31), 585, 82);
    }
    const int w = key.Int("w", 900), h = key.Int("h", 880);
    if (w == 900 && h == 880) {
        out = phone;
        return true;
    }
    // Scale to the height, then widen (6-column grid, owner 2026-10-02) by stretching only the flat
    // strip 340..560 between the status icons, so the squircle corners and icons keep their shape.
    const int sw = std::max(1, static_cast<int>(std::lround(900.0 * h / 880)));
    const Image scaled = draw::Resize(phone, sw, h);
    if (w <= sw) {
        out = draw::Resize(phone, w, h);
        return true;
    }
    const int s0 = static_cast<int>(340.0 * sw / 900), s1 = static_cast<int>(560.0 * sw / 900);
    out = Image{w, h};
    draw::Composite(out, draw::Crop(scaled, 0, 0, s0, h), 0, 0);
    draw::Composite(
        out, draw::ResizeNearest(draw::Crop(scaled, s0, 0, s1, h), s1 - s0 + (w - sw), h), s0, 0);
    draw::Composite(out, draw::Crop(scaled, s1, 0, sw, h), s1 + (w - sw), 0);
    return true;
}

// ---- misc -----------------------------------------------------------------------------------
// acnh_mock.gear_button: cream LPocketBtn#Maru128_00^s disc (#fff1c3 rim, #fffbe8 face), glyph =
// ParkExt U+E130 (no gear texture exists in the 960 layouts) #746144 (MenuDevice T_Hour colour);
// pressed = the orange selected-slot stripe.
Image Gear(Art& art, double d, bool pressed) {
    Image out = Blank(d + 10, d + 10);
    draw::PasteC(out, Disc(art, d + 10, C(ui::Cream)), (d + 10) / 2, (d + 10) / 2);
    if (pressed)
        draw::PasteC(out, ui::Stripes(art, Disc(art, d, C("ffffff")), 40), (d + 10) / 2,
                     (d + 10) / 2);
    else
        draw::PasteC(out, Disc(art, d, C("fffbe8")), (d + 10) / 2, (d + 10) / 2);
    draw::PasteC(out,
                 draw::Fit(Glyph(art, 0xE130, 80, C(pressed ? "ffffff" : "746144")), d * 62 / 96,
                           d * 62 / 96),
                 (d + 10) / 2, (d + 10) / 2);
    return out;
}

// LRecipeCategory_Pattern textures; 11.. are the DIY app's other categories (Seasonal, Craftable,
// Craftable + storage, Favorites, Requests, DIY Requests), appended so earlier indices stay put
const char* const RecipeCatIcons[] = {
    "IconCatAll^s",       "IconCatTool^s",        "IconCatFurniture^s", "IconCatGoods^s",
    "IconCatWallMount^s", "IconCatCeiling^s",     "IconCatFloorWall^s", "IconCatRing^s",
    "IconCatGoodsBag^s",  "IconCatFood^s",        "IconCatDessert^s",   "IconCat_Season^s",
    "IconCatCanMake^s",   "IconCatCanMakeBoth^s", "IconCatFavorite^s",  "IconCatRequest^s",
    "IconCatTradeBox^s"};
const char* const CritCatIcons[] = {"IconCatInsect^s", "IconCatFish^s", "IconCatDiveFish^s"};
const char* const CritInv[] = {"BookBtnInvInsect^z", "BookBtnInvFish^z", "BookBtnInvDiveFish^z"};

bool Recipe(Art& art, const ArtKey& key, Image& out) {
    const auto& p = key.parts; // "ui", group, ...
    const std::string g = p.size() > 1 ? p[1] : "";
    const std::string n = p.size() > 2 ? p[2] : "";
    const auto num = [&](size_t i, int fallback) {
        try {
            return p.size() > i ? std::stoi(p[i]) : fallback;
        } catch (...) {
            return fallback;
        }
    };
    // ---------------- shared chrome
    if (g == "title" && n == "logo") {
        const auto layout = art.Lyt("LTitleUSEU");
        if (!layout)
            return false;
        Layout::ComposeOptions o;
        o.canvas_w = 1920;
        o.canvas_h = 1080;
        o.anim = "LTitleUSEU_In";
        o.frame = 120;
        const Image logo = draw::CropAlpha(layout->Compose("RootPane", o));
        if (logo.Empty())
            return false;
        out = draw::Fit(logo, key.Num("w", 900), key.Num("h", 600));
        return true;
    }
    if (g == "card") {
        const double w = key.Num("w", 200), h = key.Num("h", 120), r = key.Num("r", 44);
        out = Card(art, w, h, key.Col("c", C("fffbe8")), r);
        // e=<rgb>: the designs' card (design/family.py card): a t px outline in e under the face; sd=N: the soft
        // drop shadow 5 px down, N px of room under the card (the rect is N px taller)
        if (key.params.contains("e")) {
            const double t = std::clamp(key.Num("t", 2), 1.0, 8.0);
            Image o = Card(art, w, h, key.Col("e", C("e2d3a6")), r);
            draw::Composite(o, Card(art, w - 2 * t, h - 2 * t, key.Col("c", C("fffbe8")), std::max(r - t, 2.0)),
                            static_cast<int>(t), static_cast<int>(t));
            out = std::move(o);
        }
        if (const int below = key.Int("sd", 0); below > 0) {
            Image o{out.w, out.h + std::min(below, 24)};
            if (key.Int("th", 0) != 2)
                ui::SoftShadow(art, o, 0, 5, w, h, r, 4, ui::CardShadowInk());
            draw::Paste(o, out, 0, 0);
            out = std::move(o);
        }
        return true;
    }
    if (g == "paper")
        return ui::BuildPaper(art, key, n, out);
    if (g == "capsule") {
        out = Capsule(art, key.Num("w", 200), key.Num("h", 52), key.Col("c", C("f5f7e0")));
        return true;
    }
    if (g == "disc") {
        out = Disc(art, key.Num("d", 88), key.Col("c", C(ui::Cream)));
        return true;
    }
    if (g == "ringdisc") { // the mocks' ring_disc (the shop's best-seller slots): a d px disc in r
                           // with a c face w px inside it, Maru128 cropped to its ink first (ui/disc
                           // keeps the texture's margin, so a 72 rect drew a 54 px disc)
        const int d = std::clamp(key.Int("d", 72), 8, 256);
        const int w = std::clamp(key.Int("w", 3), 1, d / 4);
        const Image m = draw::CropAlpha(art.Tex("LPocketBtn", "Maru128_00^s"), 128);
        if (m.Empty())
            return false;
        const Rgba ring = theme::Fill(key.Col("r", C("c4ac78")));
        const Rgba face = theme::Fill(key.Col("c", C("fdf8e6")));
        const theme::Scope raw{0};
        out = draw::MaskTint(draw::Resize(m, d, d), ring);
        draw::PasteC(out, draw::MaskTint(draw::Resize(m, d - 2 * w, d - 2 * w), face), d / 2.0,
                     d / 2.0);
        return true;
    }
    if (g == "arrow") { // acnh_mock.arrow_btn: ListArrow chevron on a Maru128 disc
        const double d = key.Num("d", 58);
        out = Disc(art, d, key.Col("c", C("ed9a21")));
        draw::PasteC(
            out, ui::Chevron(art, key.Col("g", C("ffffff")), d * 0.46, key.Str("dir", "r") != "l"),
            d / 2, d / 2);
        return true;
    }
    if (g == "glyph") { // a ParkExt picture glyph (?cp=e130 hex), fitted into s x s
        const auto cp =
            static_cast<char32_t>(std::strtoul(key.Str("cp", "e130").c_str(), nullptr, 16));
        const Image gi = Glyph(art, cp, key.Num("px", 80), key.Col("c", C("746144")));
        if (gi.Empty())
            return false;
        out = key.params.contains("s") ? draw::Fit(gi, key.Num("s", 62), key.Num("s", 62)) : gi;
        return true;
    }
    if (g == "gear") {
        out = Gear(art, key.Num("d", 96), key.Flag("pressed"));
        return true;
    }
    if (g == "close") { // one look everywhere: ui/pockets/close (cream disc, cross, shadow) at d, striped
        const int d = std::clamp(key.Int("d", 70), 24, 256);
        ArtKey big;
        ArtKey::Parse("ui/pockets/close?d=" + std::to_string(d * 84 / 70), big);
        Image disc;
        if (!gameicons::Build(gameicons::From(art), big, "pockets", "close", disc))
            return false;
        out = draw::Resize(disc, d, d);
        if (!key.params.contains("stripe")) // stripe=1 lets the art builder lay it on instead
            ui::ButtonStripe(art, out);
        return true;
    }
    if (g == "npcphoto") { // a special NPC's photo (Layout_NpcBromide_NpcSp<Who>) at its own size, never enlarged
        std::string who{key.Str("who")};
        if (who.empty())
            return false;
        if (who[0] >= 'a' && who[0] <= 'z')
            who[0] = static_cast<char>(who[0] - 'a' + 'A');
        // face=1 (home9, owner 12-07 "Tom Nook's portrait is cut off"): the game's whole flat face from the loading
        // tips (LLoadTips NpcSp<Who>^w, head and ears uncut) on a round disc s across, instead of the photo's bust
        if (key.Flag("face")) {
            const int d = std::clamp(key.Int("s", 256), 64, 400);
            Image f = draw::CropAlpha(art.Tex("LLoadTips", "NpcSp" + who + "^w"));
            // places12 (judge b03, Thor): the loading tips hold only Otg, Rco and Sza (gametex index); any other NPC
            // (Gulliver) takes the game's own face icon, Layout_NpcIcon_<who> (icon-models.txt: gul, gulB, ...)
            if (f.Empty())
                f = draw::CropAlpha(art.ModelIcon("Layout_NpcIcon_" + std::string{key.Str("who")}));
            if (f.Empty())
                return false;
            out = Disc(art, d, key.Col("c", C("f6efd8")));
            const theme::Scope raw{0};
            draw::PasteC(out, draw::Fit(f, d * 0.8, d * 0.8), d / 2.0, d / 2.0 + d * 0.02);
            return true;
        }
        out = art.ModelIcon("Layout_NpcBromide_NpcSp" + who);
        // s: fitted into an s x s box (v5 home2set nook-office's short look card, 96 px)
        if (const double s = key.Num("s", 0); s > 0 && !out.Empty())
            out = draw::Fit(out, s, s);
        return !out.Empty();
    }
    if (g == "nameplate") { // the game's name plate in c: (w+16) x (h+16) with its shadow, w x h with sh=0
        const int w = std::clamp(key.Int("w", 300), 8, 1240), h = std::clamp(key.Int("h", 76), 8, 400);
        out = ui::NamePlate(art, w, h, theme::Fill(key.Col("c", C("2f7a5e"))), key.Int("sh", 1) != 0);
        // cw: the plate at the left of a wider clear canvas (cw + 16 wide), for a plate whose width the module picks
        // inside a fixed rect (v5 home2set moments: the title plate of a villager's name)
        if (const int cw = std::clamp(key.Int("cw", 0), 0, 1240); cw > w) {
            Image wide(cw + (out.w - w), out.h);
            draw::Composite(wide, out, 0, 0);
            out = std::move(wide);
        }
        return true;
    }
    if (g == "v5" && n == "ribbon") {
        // ui/v5/ribbon?w=<face>&c=<colour>: Home's island ribbon (acnh_ribbon.h) on a 720 x 118 canvas, centred:
        // the face (w x 88, r 12) with its shadow 6 px down, the game's ribbon ends (MapFullBase^t, 106 high,
        // drawn for the default yellow, c0 x (.93, .86, .5) light and c0 x (.43, .3, .1) dark) under it at y 12,
        // each overlapping the face by 36 px. For another colour the ends are recoloured from the yellow to c as
        // the band is (hue to c's, saturation and value scaled), so their folds keep their shading.
        const Rgba c = key.Col("c", C("ffec4c"));
        const int w = std::clamp(key.Int("w", 400), 120, 632);
        const Rgba c0 = C(RibbonYellow);
        const Rgba ce{static_cast<uint8_t>(c0.r * 0.93), static_cast<uint8_t>(c0.g * 0.86),
                      static_cast<uint8_t>(c0.b * 0.5), 255};
        const Rgba dark{static_cast<uint8_t>(c0.r * 0.43), static_cast<uint8_t>(c0.g * 0.3),
                        static_cast<uint8_t>(c0.b * 0.1), 0};
        const Image e0 = draw::CropAlpha(draw::Tint(art.Tex("MenuMapFull", "MapFullBase^t"), dark, ce));
        Image e = draw::Resize(e0, R(e0.w * 106.0 / e0.h), 106);
        RibbonRecolour(e, c0, theme::Look() == 3 ? theme::Fill(c) : c); // C2: the ends as the face (the night table)
        out = Image{720, 118};
        const int fx = (720 - w) / 2;
        draw::Composite(out, e, fx + 36 - e.w, 12);
        draw::Composite(out, draw::FlipH(e), fx + w - 36, 12);
        draw::Composite(out, Card(art, w, 88, C("6b54264a"), 12), fx, 6);
        draw::Composite(out, Card(art, w, 88, c, 12), fx, 0);
        return true;
    }
    if (g == "v5" && n == "x2") {
        // ui/v5/x2?h=40: Home's Nook Miles+ bonus tab, the card's x2 badge alone (LPointBtn PointBonusBase00^s
        // mirrored, #ff7414, the game's multiplier sign + "2" in #ffe6cc) on a (1.25 h + 6) x (h + 6) canvas
        const double h = std::clamp(key.Num("h", 40), 16.0, 200.0), k = h / 88;
        // dark and AMOLED: the theme rule turned the cream "x2" dark on the deepened orange (1.6:1); the tab
        // takes the night looks' chosen orange (aa491f / 903e1a, as d45b26 maps) under the same cream: 4.7 / 6.0:1
        const int mode = theme::Mode();
        const theme::Scope plain{0};
        const char* tab = mode == 2 ? "903e1a" : mode == 1 ? "aa491f" : "ff7414";
        out = Image{R(110 * k) + 6, R(h) + 6};
        draw::PasteC(out,
                     draw::MaskTint(draw::Resize(draw::Mirror4(art.Tex("LPointBtn", "PointBonusBase00^s")),
                                                 R(110 * k), R(h)),
                                    C(tab)),
                     out.w / 2 - 2, out.h / 2 - 2, C("00000030"), 3);
        std::string x = art.Cat().Text(art.Language(), "LayoutMsg/MenuPointTopQuest", "0002");
        if (x.empty())
            x = "\xC3\x97";
        draw::PasteC(out, TextImg(art, x + "2", static_cast<int>(44 * k), C("ffe6cc")), out.w / 2 - 2,
                     out.h / 2 - 1);
        return true;
    }
    if (g == "v5" && n == "btn") {
        // ui/v5/btn?w=192&h=88&c=965c16&app=5: the v5 page frame's wooden button (mock r3-r2-page.py
        // game_button4) on a (w+24) x (h+24) canvas, the button at 12,12: soft shadow, the 8 px lip in
        // c x 0.72, the striped face (w x h-8, r 24), a faint sheen, the app tile (42 px) at the left and
        // the bold chevron at the right. The word is a label widget over it.
        const int w = std::clamp(key.Int("w", 192), 64, 1240), h = std::clamp(key.Int("h", 88), 40, 400);
        constexpr int M = 12, Lip = 8;
        const int fh = h - Lip;
        // press=1: the pressed face (mock r3-clock-press.png, r3-r2-map.py clock_button4 pressed): the face sinks
        // Lip - 2 px onto its lip, the shadow tightens, no sheen
        const bool press = key.Int("press", 0) != 0;
        const int dy = press ? Lip - 2 : 0;
        const Rgba light = key.Col("c", C("965c16"));
        const auto shade = [](Rgba c, double f) {
            return Rgba{static_cast<uint8_t>(c.r * f), static_cast<uint8_t>(c.g * f),
                        static_cast<uint8_t>(c.b * f), c.a};
        };
        out = Image{w + 2 * M, h + 2 * M};
        if (theme::Mode() != 2)
            ui::SoftShadow(art, out, M, M + 4 - (press ? 6 : 0), w, h, 24, press ? 2 : 4, C("6b54265a"));
        draw::Composite(out, Card(art, w, fh, shade(light, 0.72), 24), M, M + Lip);
        Image face = Card(art, w, fh, light, 24);
        ui::ButtonStripe(art, face);
        if (!press) {
            Image sheen{w, fh};
            draw::FillRoundRect(sheen, 3, 2, w - 1, 2 + fh / 2, 21, C("ffffff0a"));
            draw::Composite(face, draw::Masked(sheen, face), 0, 0);
        }
        draw::Composite(out, face, M, M + dy);
        Image tile;
        // tile=w (FIX-island-button): the design's NookPhone app tile (r3-pilot.py app_tile): the fffbe9 squircle
        // with the map-and-pin icon at 74 %, not the green phone button
        const Image map_icon = key.Int("tile", 0) ? art.Tex("LMenuDeviceBtn", "DeviceIconMap^x") : Image{};
        if (key.Int("tile", 0) == 2) {
            // tile=2 (home14b, r5 M17: the Pages button wore the Critterpedia app alone, a small orange square read
            // as Critterpedia): the same cream squircle as the island button holding four NookPhone apps 2 x 2 (Map,
            // Critterpedia, DIY, Nook Miles), a page of apps, sized ts as before (the word keeps its room)
            const int ts = std::clamp(key.Int("ts", 42), 24, 42);
            Image sq = Card(art, ts, ts, C("fffbe9"), ts * 13 / 42);
            static constexpr int apps[4] = {5, 19, 2, 1};
            const double cell = (ts - 7) / 2.0;
            for (int k = 0; k < 4; ++k) {
                Image a;
                if (!BuildAppButton(art, apps[k], a))
                    continue;
                draw::PasteC(sq, draw::Fit(a, cell, cell), 2.5 + cell * (k % 2 + 0.5) + (k % 2) * 2,
                             2.5 + cell * (k / 2 + 0.5) + (k / 2) * 2);
            }
            draw::Composite(out, sq, M + 10, M + dy + (fh - ts) / 2);
        } else if (!map_icon.Empty()) {
            Image sq = Card(art, 42, 42, C("fffbe9"), 13);
            draw::PasteC(sq, draw::Fit(draw::CropAlpha(map_icon), 31, 31), 21, 21);
            draw::Composite(out, sq, M + 10, M + dy + (fh - 42) / 2);
        } else if (key.Int("app", 5) >= 0 && BuildAppButton(art, key.Int("app", 5), tile) && !tile.Empty()) {
            // ts=<px> (home10, judge b01: Pages' icon pressed against its "P"): a smaller tile, so the word keeps
            // 10 px from it in the same room
            const int ts = std::clamp(key.Int("ts", 42), 24, 42);
            draw::Composite(out, draw::Resize(tile, ts, ts), M + 10, M + dy + (fh - ts) / 2);
        }
        if (key.Int("chev", 1)) {
            const Rgba ink = C("fffbe9");
            // the mock's chevron box: 14 x 26 at x + w - 24 (its own room, 10 px in from the face's right edge);
            // chx=<px from the button's left> centres it after the word instead (FIX-island-button: 8 px after it)
            const Image ch = ui::Chevron(art, ink, 26, true);
            const Image sh = ui::Chevron(art, draw::WithAlpha(shade(theme::Fill(light), 0.45), 150), 26, true);
            const double cx = M + std::clamp(key.Num("chx", w - 24 + 7), 20.0, w - 10.0), cy = M + dy + fh / 2.0;
            draw::PasteC(out, sh, cx, cy + 2);
            // drawn five times 1 px apart: the mock's bold chevron (bold_chevron: the stroke thickened, in the word's ink)
            for (int k = -2; k <= 2; ++k)
                draw::PasteC(out, ch, cx + k, cy);
        }
        return true;
    }
    if (g == "seam") { // the talk card's stitched seam 16 px inside a w x h sheet with corner r, nothing else
        // ui/seam/band?tall=H: the same w x H seam cut into a thin atlas (w and h are the atlas size):
        // rows 0..B top band, B..2B bottom band, then the left and right runs turned 90 deg, 8 rows each
        const bool band = n == "band";
        const int w = std::clamp(key.Int("w", 600), 48, 1240);
        const int h = std::clamp(key.Int(band ? "tall" : "h", 400), 48, 1080);
        const double r = std::max(key.Num("r", 36) - 16, 12.0);
        Image full(w, h);
        {
            const theme::Scope light{0}; // drawn in the light colour, then mapped like the talk card's board
            if (!gameicons::Stitch(gameicons::From(art), full, 16, 16, w - 16, h - 16, r, 4, 18, 12,
                                   key.Col("c", C("98bfa5"))))
                return false;
        }
        if (theme::Mode())
            theme::MapSurface(full, false);
        if (!band) {
            out = std::move(full);
            return true;
        }
        const int b = static_cast<int>(std::ceil(r)) + 8, len = h - 24 - 2 * b;
        if (len < 1)
            return false;
        out = Image(std::max(w, len), 2 * b + 17); // one clear row last, so no src_rect ends at 1.0
        const auto put = [&](int ax, int ay, int fx, int fy) {
            std::memcpy(out.At(ax, ay), full.At(fx, fy), 4);
        };
        for (int y = 0; y < b; ++y)
            for (int x = 0; x < w; ++x) {
                put(x, y, x, 12 + y);
                put(x, b + y, x, h - 12 - b + y);
            }
        for (int j = 0; j < 8; ++j)
            for (int i = 0; i < len; ++i) {
                put(i, 2 * b + j, 19 - j, 12 + b + i);
                put(i, 2 * b + 8 + j, w - 13 - j, 12 + b + i);
            }
        return true;
    }
    if (g == "check") { // selected swatch: BtnOpt_Root#IconCatCheck_64^s cream on a #f38500 disc,
                        // cream rim
        const double d = key.Num("d", 54);
        out = Disc(art, d, C(ui::Cream));
        draw::PasteC(out, Disc(art, d - 8, C("f38500")), d / 2, d / 2);
        draw::PasteC(
            out,
            draw::Fit(draw::MaskTint(art.Tex("BtnOpt_Root", "IconCatCheck_64^s"), C(ui::Cream)),
                      d * 30 / 54, d * 30 / 54),
            d / 2, d / 2);
        return true;
    }
    if (g == "glow") { // MenuDevice#Maru192blur^s
        const int d = key.Int("d", 110);
        out = draw::MaskTint(draw::Resize(art.Tex("MenuDevice", "Maru192blur^s"), d, d),
                             key.Col("c", C("ffbb00e0")));
        return true;
    }
    if (g == "sparkle") { // checklist slice 4: the 4-point catch sparkle (astroid, 4x4 AA)
        const int d = std::clamp(key.Int("d", 24), 4, 256);
        const Rgba c = key.Col("c", C("fff3b0"));
        out = Image{d, d};
        const double r = d / 2.0;
        for (int y = 0; y < d; ++y)
            for (int x = 0; x < d; ++x) {
                int hit = 0;
                for (int sy = 0; sy < 4; ++sy)
                    for (int sx = 0; sx < 4; ++sx) {
                        const double u = std::abs((x + (sx + 0.5) / 4 - r) / r);
                        const double v = std::abs((y + (sy + 0.5) / 4 - r) / r);
                        hit += std::pow(u, 0.6) + std::pow(v, 0.6) <= 1.0;
                    }
                uint8_t* px = out.At(x, y);
                px[0] = c.r, px[1] = c.g, px[2] = c.b;
                px[3] = static_cast<uint8_t>(c.a * hit / 16);
            }
        return true;
    }
    if (g == "cursor") { // LCursor#Cursor_00^w hand
        const int d = key.Int("d", 82);
        out = draw::Resize(art.Tex("LCursor", "Cursor_00^w"), d, d);
        return true;
    }
    if (g == "dock") {
        out = Card(art, key.Num("w", 1224), key.Num("h", 102), C("fffbe8"), 40);
        return true;
    }
    if (g == "tabicon") {
        const int k = num(2, -1);
        if (k < 0 || k > 5)
            return false;
        out = TabIcon(art, k, key.Num("s", 58));
        return !out.Empty();
    }
    if (g == "tabsel") { // active tab: W_Base_00 capsule in the app colour + white sheen (LAYOUT)
        const int k = std::clamp(key.Int("k", 0), 0, 5);
        const double w = key.Num("w", 192), h = key.Num("h", 90);
        out = Capsule(art, w, h, key.Col("c", C(Tabs[k].second)));
        draw::Paste(out,
                    draw::MaskTint(
                        draw::Pill(art.Tex("LBookCatBtnS_00", "CmnGuideCorner^s"), w - 10, h - 10),
                        C("ffffff24")),
                    5, 5);
        return true;
    }
    if (g == "panel") {
        const int w = key.Int("w", 1216), h = key.Int("h", 948);
        if (n == "map")
            out = ui::PanelSea(art, w, h, key.Int("r", 46));
        else if (n == "critters")
            out = ui::PanelBook(art, w, h);
        else if (n == "diy") {
            out = ui::PanelPaper(art, w, h);
            // below=N: N px under the tray for its own soft shadow, 3 px down.
            if (const int below = key.Int("below", 0); below > 0) {
                Image o{w, h + below};
                // a Surface is built in light then mapped: no shadow when the key is AMOLED
                if (key.Int("th", 0) != 2)
                    ui::SoftShadow(art, o, 0, 3, w, h, 34, 2, ui::CardShadowInk());
                draw::Paste(o, out, 0, 0);
                out = o;
            }
        } else
            return false;
        return true;
    }
    if (g == "icon") {
        const double s = key.Num("s", 0);
        if (n == "mile")
            out = draw::CropAlpha(art.Tex("LMenuDeviceBtn", "DeviceIconMile^x"));
        else if (n == "miles") { // the shop list's Nook Miles ticket (LBtnListShopBtn Icon_Mile_S^t), v5 Home's rows
            out = draw::CropAlpha(art.Tex("LBtnListShopBtn", "Icon_Mile_S^t"));
            if (out.w == 0)
                out = draw::CropAlpha(art.Tex("LMenuDeviceBtn", "DeviceIconMile^x"));
        }
        else if (n == "bell")
            out = art.Tex("LPocketMenuBellBtn", "IconBell^w");
        else if (n == "bellc") // the Bells bag of the game's counter (Nook's Cranny moment), cropped to the bag
            out = draw::CropAlpha(art.Tex("LBellCounterRT", "IconBell^w")); // as the mock: s = the bag's height
        else if (n == "bellr") { // the same bag centred on a square canvas, the bag 80% of its side: a 64 row icon box stretches
                                 // its picture to the box (dropoff "Sell it at the counter": mock bag 50 of 64)
            const Image bag = draw::CropAlpha(art.Tex("LBellCounterRT", "IconBell^w"));
            const int side = static_cast<int>(std::max(bag.w, bag.h) * 1.25 + 0.5);
            const int x0 = -(side - bag.w) / 2, y0 = -(side - bag.h) / 2;
            out = draw::Crop(bag, x0, y0, x0 + side, y0 + side);
        }
        else if (n == "turnip")
            out = art.Tex("SwkbdTextAreaKaburiba", "IconKabu^w");
        else if (n == "daisy")
            out = art.Tex("SwkbdTextAreaKaburiba", "SwkbdTextAreaIconKaburiba^w");
        else if (n == "milepict")
            out = draw::MaskTint(art.Tex("LPointBtn", "IconMilePict^s"), key.Col("c", C("8c735b")));
        else if (n == "island")
            out = draw::MaskTint(art.Tex("LProfileBtn", "ProfileIconIsland^s"),
                                 key.Col("c", C("0d4627")));
        else if (n == "owl")
            out =
                draw::MaskTint(art.Tex("LBookItemName", "IconMuseum^s"), key.Col("c", C("2d2a1e")));
        else if (n == "pocket" || n == "storage")
            out = draw::Tint(art.Tex("LRecipeBtn", n == "pocket" ? "WorkBenchPocketMark^t"
                                                                 : "WorkBenchCardStorage^t"),
                             C("d5c79c00"), key.Col("c", C("3e1c05ff")));
        // v5 progress2 (acnh_publish_progress2.cpp): the hotel ticket in its own colours, the map's hotel disc
        // (a grey mask, its dark part tinted), a museum stamp (w = i, f, o, a), the drop-off box, the house
        else if (n == "ticket")
            out = draw::CropAlpha(art.Tex("LHotelTicket", "HotelTicket^q"));
        else if (n == "hotel") {
            Rgba c = key.Col("c", C("3f8fa0ff"));
            c.a = 0;
            out = draw::CropAlpha(draw::Tint(art.Tex("LMapIconHotel", "FullMapIconHotel01^t"), c, C("ffffffff")));
        } else if (n == "stamp") {
            const std::string w = key.Str("w", "i");
            const char* t = w == "f" ? "StampFishA^s" : w == "o" ? "StampFossilA^s" : w == "a" ? "StampArtA^s"
                                                                                               : "StampIsectA^s";
            const Rgba c = key.Col("c", C("4f8f3a"));
            out = draw::MaskTint(art.Tex("LMuseumStamp", t), c);
            // shops14d (r5: the Art gallery stamp square beside three round ones): the game's square StampArtA is
            // cut to the same disc, its frame redrawn as the round stamps' rim (12 px of 300)
            if (w == "a" && !out.Empty()) {
                const double cx = out.w / 2.0, cy = out.h / 2.0, r = std::min(out.w, out.h) / 2.0 - 1;
                for (int y = 0; y < out.h; ++y)
                    for (int x = 0; x < out.w; ++x) {
                        uint8_t* q = out.At(x, y);
                        const double d = std::hypot(x + 0.5 - cx, y + 0.5 - cy);
                        if (d > r)
                            q[3] = 0;
                        else if (d > r - 12)
                            q[0] = c.r, q[1] = c.g, q[2] = c.b, q[3] = 255;
                        else if (d > r - 22)
                            q[3] = 0;
                    }
            }
            out = draw::CropAlpha(out);
        } else if (n == "box")
            out = draw::CropAlpha(art.Tex("LPostBtn", "Icon_Box^w"));
        else if (n == "timer") // the stopwatch before a Home bar countdown (FIX-online-r2, mock TIMER)
            out = draw::CropAlpha(art.Tex("LTimer", "IconTimer^w"));
        // the map's player house as the full map draws it (LMapIconPlayerHouse FullMapIconPlyHs02, black with its
        // white outline; p3_home2.py office kicker), cropped to the house
        // the coloured Nook Miles mark (LSonkatsu IconMileColor^w, p3_mo.py MILEC: the ABD Miles row)
        else if (n == "milec")
            out = draw::CropAlpha(art.Tex("LSonkatsu", "IconMileColor^w"));
        else if (n == "plyhs") {
            out = draw::CropAlpha(art.Tex("LMapIconPlayerHouse", "FullMapIconPlyHs02^t"));
            if (theme::Look() == 3) // C2 (FIX-night-c2 item 5): the black house turns C2's ink, its white outline the wall
                for (int y = 0; y < out.h; ++y)
                    for (int x = 0; x < out.w; ++x) {
                        uint8_t* q = out.At(x, y);
                        const bool dark = q[0] + q[1] + q[2] < 384;
                        q[0] = dark ? 0xff : 0x1c, q[1] = dark ? 0xf6 : 0x21, q[2] = dark ? 0xdc : 0x48;
                    }
        }
        else if (n == "house")
            out = draw::CropAlpha(
                draw::MaskTint(art.Tex("LCustomHomeCatBtn", "IconCatHome^s"), key.Col("c", C("9a7a4a"))));
        else
            return false;
        if (out.Empty())
            return false;
        if (s > 0)
            out = draw::Fit(out, s, s);
        return true;
    }
    // ---------------- BAG (page_bag)
    if (g == "bag") {
        constexpr double k = 0.95, sc = 1.13 * k;
        if (n ==
            "blob") { // P_Base40_00 = PocketMenuBaseB^s (left half, mirrored), LIVE cream #fffbe8
            out = draw::MaskFill(
                draw::Resize(draw::MirrorH(art.Tex("PocketMenu", "PocketMenuBaseB^s")),
                             R(key.Num("w", 1133 * 1.13 * k)), R(key.Num("h", 492 * 1.13 * k))),
                key.Col("c", C("fffbe8")));
            if (key.Num("full", 0) > 0) // the pockets page: fuller shoulders, the same underside
                out = FullShoulders(out, key.Num("full", 0));
            return true;
        }
        if (n == "slotsel") { // LPocketBtn_Select P_BaseInvBlue_00 (Maru64_00^s) #007765, alpha
                              // LIVE-matched
            out = Disc(art, key.Num("d", 113 * 0.9 * sc), C("007765b8"));
            return true;
        }
        if (n == "empty") { // P_BaseInvBlue_00 #d9c095 dot
            // dark looks: the dot in the palette's lightest ramp stop (Paper() would sink it into the page)
            out = Disc(art, key.Num("d", 34),
                       theme::Look() == 3 ? theme::Fill(C("7a8f98c7")) // C2: the slate through the night table
                                          : C(theme::Mode() == 2 ? "8a8164c7" : theme::Mode() == 1 ? "7a8f98c7" : "d9c095a0"));
            return true;
        }
        if (n ==
            "fav") { // P_FavoriteBase_00 #fff1c3 + P_Favorite_00 #ff9400, 44x44 / 36x36 (x scale)
            const double s = key.Num("s", sc);
            const Image mk = art.Tex("LPocketBtn", "PocketMenuFavoriteMark^_A");
            out = draw::Resize(draw::Tint(mk, C("fff1c300"), C("fff1c3ff")), R(44 * s), R(44 * s));
            draw::PasteC(
                out,
                draw::Resize(draw::Tint(mk, C("fff1c300"), C("ff9400ff")), R(36 * s), R(36 * s)),
                out.w / 2.0, out.h / 2.0);
            return true;
        }
        if (n == "equip") { // the held-item mark: LPocketBtn PocketMenuEquipIcon^_A (alpha = disc,
                            // RGB black disc / white check) as a #00b6a9 disc with a cream check
                            // on a cream rim, LIVE-matched (pocket menu)
            const double d = key.Num("d", 40);
            const Image mk = art.Tex("LPocketBtn", "PocketMenuEquipIcon^_A");
            // Tint interpolates every channel: rgb black -> disc colour, white -> check colour,
            // alpha 0 -> the texture's alpha
            Rgba disc = key.Col("c", C("00b6a9ff"));
            disc.a = 0;
            out = draw::Resize(draw::Tint(mk, C("fff9e300"), C("fff9e3ff")), R(d), R(d));
            draw::PasteC(out,
                         draw::Resize(draw::Tint(mk, disc, C("fff9e3ff")), R(d * 0.8), R(d * 0.8)),
                         out.w / 2.0, out.h / 2.0);
            return true;
        }
        if (n ==
            "balloon") { // LPocketBalloon W_NameBase_00 (MsgWinNameBase^s caps), LIVE teal #45b6a6
            const Image body = draw::Pill(art.Tex("MsgWin", "MsgWinNameBase^s"), key.Num("w", 300),
                                          key.Num("h", 76));
            if (!key.params.contains("beak") && !key.params.contains("tip")) {
                out = draw::MaskTint(body, key.Col("c", C("45b6a6")));
                return true;
            }
            // r9 (owner): ONE shape, as the game's LPocketBalloon draws its window and P_Beak_00 in
            // one material colour: the body pill and the beak (LMsgBalloon BalloonBeak^s 60 x 24,
            // overlapping the body's visible bottom edge, its left edge `beak` px from the body's)
            // merged into one coverage mask (the larger coverage per pixel: no seam where their
            // edges meet), tinted once, over one drop shadow of the whole outline (#04554f40, 4 px
            // lower). Picture: w x (h + 24) = body, beak below it, shadow.
            const int bw = body.w, bh = body.h;
            const Image beak = draw::Resize(art.Tex("LMsgBalloon", "BalloonBeak^s"), 60, 24);
            // The native beak is asymmetric. Anchor its lowest covered pixel to the item,
            // rather than centering the texture rectangle (which shifts the visible tip right).
            int tip_x = beak.w / 2;
            for (int y = beak.h - 1; y >= 0; --y) {
                int sum = 0, count = 0;
                for (int x = 0; x < beak.w; ++x)
                    if (beak.At(x, y)[3] >= 128) {
                        sum += x;
                        ++count;
                    }
                if (count) {
                    tip_x = sum / count;
                    break;
                }
            }
            const int bx = std::clamp(key.params.contains("tip") ? key.Int("tip", bw / 2) - tip_x
                                                                 : key.Int("beak", (bw - 60) / 2),
                                      0, std::max(0, bw - 60));
            // MsgWinNameBase has transparent padding below its visible pill. Join to its
            // alpha boundary rather than the image rectangle, otherwise a gap survives even
            // though body and beak are in one bitmap. Overlap two covered rows for antialiasing.
            int bottom = bh - 1;
            while (bottom > 0 && body.At(bw / 2, bottom)[3] < 128)
                --bottom;
            const int beak_y = std::max(0, bottom - 2);
            Image mask{bw, bh + 20};
            for (int y = 0; y < bh; ++y)
                for (int x = 0; x < bw; ++x)
                    mask.At(x, y)[3] = body.At(x, y)[3];
            for (int y = 0; y < beak.h; ++y)
                for (int x = 0; x < beak.w && bx + x < bw; ++x) {
                    uint8_t* m = mask.At(bx + x, beak_y + y);
                    m[3] = std::max(m[3], beak.At(x, y)[3]);
                }
            for (size_t p = 0; p < mask.rgba.size(); p += 4)
                mask.rgba[p] = mask.rgba[p + 1] = mask.rgba[p + 2] = 0xFF;
            out = Image{bw, bh + 24};
            draw::Paste(out, draw::MaskTint(mask, key.Col("c", C("45b6a6"))), 0, 0, C("04554f40"),
                        4);
            return true;
        }
        if (n == "beak") { // LMsgBalloon P_Beak (crisp variant)
            out = draw::MaskTint(draw::Resize(art.Tex("LMsgBalloon", "BalloonBeak^s"),
                                              key.Int("w", 60), key.Int("h", 24)),
                                 key.Col("c", C("45b6a6")));
            return true;
        }
        if (n == "chip") { // BellUnitBase^s capsule (companion strip, LAYOUT)
            out = draw::MaskFill(draw::Pill(art.Tex("LPocketMenuBellBtn", "BellUnitBase^s"),
                                            key.Num("w", 438), key.Num("h", 80)),
                                 key.Col("c", C(ui::Cream)));
            return true;
        }
        return false;
    }
    // ---------------- CRITTERS (page_critters)
    if (g == "crit") {
        if (n ==
            "cloud") { // W_CategoryBase_00 CmnCategoryBase_L^s, LIVE #f5f7e0 (material #e9edbf)
            out = draw::MaskFill(draw::Pill(art.Tex("MenuBook", "CmnCategoryBase_L^s"),
                                            key.Num("w", 330), key.Num("h", 112)),
                                 key.Col("c", C("f5f7e0")));
            return true;
        }
        if (n == "cat") { // LBookCatBtnS_00 P_Icon_00: idle LIVE #8a7b67, selected cream on the
                          // orange tab
            const int k = num(3, -1);
            if (k < 0 || k > 2)
                return false;
            // without its empty border, so that the gap to the tab's word is the drawn one
            const int s = key.Int("s", 72);
            const Image icon =
                draw::CropAlpha(draw::MaskTint(art.Tex("LBookCatBtnS_00", CritCatIcons[k]),
                                               key.Col("c", C(key.Flag("on") ? "fffbe7" : "8a7b67"))));
            if (icon.Empty())
                return false;
            out = Image(s, s);
            draw::PasteC(out, draw::Fit(icon, s, s), s / 2.0, s / 2.0);
            return true;
        }
        if (n == "cell" ||
            n ==
                "focus") { // BookBtnMatrixFrame^z / Focus^z (quarter, mirrored) b #19180d w #9e8c46
            const Image t = draw::Tint(
                draw::Mirror4(art.Tex("LBookBtnMatrix", n == "cell" ? "BookBtnMatrixFrame^z"
                                                                    : "BookBtnMatrixFocus^z")),
                C("19180d00"), C("9e8c46ff"));
            out = draw::Resize(t, key.Int("w", n == "cell" ? 141 : 149),
                               key.Int("h", n == "cell" ? 120 : 128));
            if (n == "cell")
                out = draw::Fade(out, 0.55);
            return true;
        }
        if (n == "inv") { // BookBtnInv* silhouette (frame texmap 1), colour LAYOUT #b3a57a
            const int k = num(3, -1);
            if (k < 0 || k > 2)
                return false;
            out = draw::Fit(draw::MaskTint(draw::AlphaMask(art.Tex("LBookBtnMatrix", CritInv[k])),
                                           key.Col("c", C("b3a57a"))),
                            key.Num("s", 65), key.Num("s", 65));
            // a = strength in percent: the game's mask is only about 20 % opaque
            if (const int a = key.Int("a", 0); a > 0) {
                int peak = 1;
                for (size_t i = 3; i < out.rgba.size(); i += 4)
                    peak = std::max<int>(peak, out.rgba[i]);
                for (size_t i = 3; i < out.rgba.size(); i += 4)
                    out.rgba[i] = static_cast<uint8_t>(out.rgba[i] * 255 * std::min(a, 100) / 100 / peak);
            }
            return true;
        }
        if (n ==
            "caption") { // LBookItemName P_InfoBase_00 BookCaptionBaseMatrix^t b #6d6253 w #ffffff
            out = draw::Pill(draw::Tint(art.Tex("LBookItemName", "BookCaptionBaseMatrix^t"),
                                        C("6d625300"), theme::Fill(C("ffffffff"))),
                             key.Num("w", 300), key.Num("h", 80));
            return true;
        }
        return BuildCritterArt(art, key, n, out);
    }
    // ---------------- DIY (page_diy)
    if (g == "diy") {
        if (n == "sizegrid") {
            const auto l = art.Lyt("MenuRecipe");
            if (!l)
                return true;
            // Native P_Size_00 is bottom-left at (-21.5,-21.5) under a 60px frame.
            // SizeW/SizeH animate the fill dimensions in half-grid units (0..6).
            const auto extent = [&](std::string_view anim, int target, double units) {
                const auto* a = l->Anim(anim);
                if (!a)
                    return 0.0;
                const auto v = a->At("P_Size_00", "FLPA", 0, target,
                                     static_cast<float>(std::clamp(units, 0.0, 6.0)));
                return v ? static_cast<double>(*v) : 0.0;
            };
            Image grid(60, 60);
            // Whole-pixel edges: the native 8.5 / 51.5 half-pixel edges left a half-alpha column that
            // Fit() turned into a faint hairline beside the "1 x 1" label (T9d check, x ~60).
            draw::FillRect(grid, 9.0, std::round(51.5 - extent("MenuRecipe_SizeH", 9, key.Num("z", 0))),
                           std::round(8.5 + extent("MenuRecipe_SizeW", 8, key.Num("x", 0))), 51.0, C("ff6600"));
            draw::Composite(
                grid,
                draw::Resize(draw::Tint(art.Tex("MenuRecipe", "WorkBenchUnitSizeMark^s"),
                                        C("d5c79c00"), C("3e1c05")),
                             60, 60),
                0, 0);
            out = draw::Fit(grid, key.Num("s", 44), key.Num("s", 44));
            if (key.Flag("tile")) { // collect11b: on the facts' card-face tile, as the marks beside it (night contrast)
                const double d = key.Num("s", 44);
                Image t = Card(art, d, d, C("e9dcb2"), d * 0.22);
                draw::PasteC(t, draw::Fit(grid, d * 0.8, d * 0.8), t.w / 2.0, t.h / 2.0);
                out = t;
            }
            return true;
        }
        if (n == "cloud") { // MenuRecipe W_CategoryBase_00 CmnCategoryBase_L^s #e9edbf
            out = draw::MaskFill(draw::Pill(art.Tex("MenuRecipe", "CmnCategoryBase_L^s"),
                                            key.Num("w", 1138), key.Num("h", 104)),
                                 key.Col("c", C("e9edbf")));
            return true;
        }
        if (n ==
            "cat") { // LRecipeCategory#IconCat*^s #413223, selected ink #32261a (pairing to names LEAD)
            const int k = num(3, -1);
            if (k < 0 || k >= static_cast<int>(std::size(RecipeCatIcons)))
                return false;
            out = draw::Fit(draw::MaskTint(art.Tex("LRecipeCategory", RecipeCatIcons[k]),
                                           key.Flag("on") ? C("32261a") : C("413223")),
                            key.Num("s", 62), key.Num("s", 62));
            return !out.Empty();
        }
        if (n == "panel") {
            out = ui::DiyPanel(art, key.Num("w", 1192), key.Num("h", 265));
            return true;
        }
        if (n == "card") {
            const int uid = num(3, -1);
            return uid >= 0 && uid < 0x10000 &&
                   RecipeCard(art, key, static_cast<uint16_t>(uid), out);
        }
        if (n == "mark") { // v5 DIY key: one of the card's own marks (ui::ItemBadge) on a small card-face tile
            const double d = key.Num("s", 48);
            const std::string k = key.Str("k", "made");
            // the glyph fills its tile as the design's 40 px card-corner crop does: about 30 px seen on a 40 px tile
            // (the textures keep a rim of air; FIX-pages2-r4 DIY 1)
            out = Card(art, d, d, C("e9dcb2"), d * 0.22);
            if (k == "none") // collect11b: the empty box (a recipe not made yet)
                return true;
            const Image mk = ui::ItemBadge(art, k, d * (k == "can" || k == "both" ? 0.98 : 0.95));
            if (mk.Empty())
                return false;
            draw::PasteC(out, mk, out.w / 2.0, out.h / 2.0);
            return true;
        }
        if (n == "ring") { // the one focus look: DIY's gold ring (ui::SelRing), 4 px outside a w x h tile of corner r
            const double w = key.Num("w", 121), h = key.Num("h", 84);
            out = Image{static_cast<int>(w) + 8, static_cast<int>(h) + 8};
            ui::SelRing(art, out, 4, 4, w, h, key.Num("r", 14));
            return true;
        }
        if (n == "badge") { // v5 Art: the round marks (ui::ItemBadge): donated, yours, a character's face disc
            out = ui::ItemBadge(art, key.Str("k", "done"), key.Num("s", 34));
            return !out.Empty();
        }
        if (n == "canmake") { // N_CanMake_00: WorkBenchCardNewBase^s #ffa100 + IconCatCanMake_64^s
                              // / ...Both^s #281f0b
            const double d = key.Num("d", 96);
            out = draw::Resize(
                draw::MaskTint(art.Tex("LRecipeBtn", "WorkBenchCardNewBase^s"), C("ffa100f0")),
                R(d), R(d));
            const Image gi = key.Flag("both") ? art.Tex("LRecipeCategory", "IconCatCanMakeBoth^s")
                                              : art.Tex("LRecipeBtn", "IconCatCanMake_64^s");
            draw::PasteC(out, draw::Fit(draw::MaskTint(gi, C("281f0b")), d * 54 / 96, d * 54 / 96),
                         d / 2, d / 2);
            return true;
        }
        if (n == "star") { // r9: the detail pane's Favorite button: a cream disc with the DIY
                           // card's own favourite mark (LRecipeBtn PocketMenuFavoriteMark^t, the
                           // card's #ff9400) when starred, the same mark in the card frame's
                           // muted #c9b98c when not
            const double d = key.Num("d", 72);
            const Image mk = art.Tex("LRecipeBtn", "PocketMenuFavoriteMark^t");
            out = Disc(art, d, C(ui::Cream));
            draw::PasteC(out, Disc(art, d - 8, C("fffbe8")), out.w / 2.0, out.h / 2.0);
            draw::PasteC(out,
                         draw::Resize(draw::Tint(mk, C(key.Flag("on") ? "6d3f0000" : "9c8c6000"),
                                                 C(key.Flag("on") ? "ff9400ff" : "c9b98cff")),
                                      R(d * 0.66), R(d * 0.66)),
                         out.w / 2.0, out.h / 2.0);
            return true;
        }
        if (n == "catsq") { // detail panel: category icon #d5c48f on a #3e1c05 square
            const int k =
                std::clamp(key.Int("k", 0), 0, static_cast<int>(std::size(RecipeCatIcons)) - 1);
            const double s = key.Num("s", 44);
            out = Card(art, s, s, C("3e1c05"), 10);
            draw::PasteC(out,
                         draw::Fit(draw::MaskTint(art.Tex("LRecipeCategory", RecipeCatIcons[k]),
                                                  C("d5c48f")),
                                   s * 36 / 44, s * 36 / 44),
                         s / 2, s / 2);
            return true;
        }
        if (n == "dotline") { // MenuRecipe WorkBenchDotLineBold^s #3e1c05
            out = draw::Tile(key.Int("w", 400), 8,
                             draw::MaskTint(art.Tex("MenuRecipe", "WorkBenchDotLineBold^s"),
                                            key.Col("c", C("3e1c05"))));
            return true;
        }
        return false;
    }
    // ---------------- TODAY (page_today)
    if (g == "today") {
        if (n == "clockcard") { // LAYOUT card #37ab7f + map wave pattern #12907040
            const double w = key.Num("w", 600), h = key.Num("h", 250);
            out = Card(art, w, h, C("2b8a63"), 40); // the digits read 4:1 on it
            const Image waves = draw::Tile(
                R(w), R(h),
                draw::MaskTint(draw::Resize(art.Tex("MenuMapFull", "MapBGPattern00^s"), 40, 28),
                               C("12907040")));
            draw::Composite(out, draw::Masked(waves, Card(art, w, h, C("ffffff"), 40)), 0, 0);
            return true;
        }
        if (n == "colon") { // LClock ClockColon^s
            const int s = key.Int("s", 18);
            out = draw::Resize(
                draw::MaskTint(art.Tex("LClock", "ClockColon^s"), key.Col("c", C("faffe6"))), s, s);
            return true;
        }
        if (n == "weekpill") { // W_WeekBase_00 ClockWeekBase^s (white)
            out = draw::Pill(art.Tex("LClock", "ClockWeekBase^s"), key.Num("w", 120),
                             key.Num("h", 58));
            if (theme::Mode()) // the sign keeps its light face and its dark text, a little softer
                out = draw::Tint(out, C("00000000"), C(theme::Mode() == 2 ? "f7efd2" : "fdfbeb"));
            return true;
        }
        if (n == "weather") {
            const int pat = num(3, -1);
            return pat >= 0 && WeatherIcon(art, pat, key.Num("s", 110), out);
        }
        if (n == "wx") // ui/today/wx/<type>?s=110&n=1 (night): acnh_ui_day.cpp
            return BuildDayArt(key, "wx", out);
        if (n == "five") // ui/today/five?w=<card w>: the x5 burst badge
            return FiveBadge(art, key, out);
        if (n == "passport")
            return PassportCard(art, key, out);
        if (n == "sign") { // zodiac BirthdayIcon<Sign>^s, colour from LProfileBtn_BirthdayType
                           // (P_BirthdayIcon)
            const auto l = art.Lyt("LProfileBtn");
            if (!l)
                return false;
            const std::string sign = Zodiac(key.Int("m", 1), key.Int("d", 1));
            const std::string tex = "BirthdayIcon" + sign + "^s";
            Rgba b = C("76725f00"), icol = C("76725fff");
            l->AnimMaterial("LProfileBtn_BirthdayType",
                            static_cast<float>(FrameForTexture(*l, "LProfileBtn_BirthdayType",
                                                               "P_BirthdayIcon", tex)),
                            "P_BirthdayIcon", b, icol);
            const Rgba c = key.Col("c", draw::WithAlpha(icol, 255));
            out = draw::Fit(draw::MaskTint(art.Tex("LProfileBtn", tex), c), key.Num("s", 38),
                            key.Num("s", 38));
            return !out.Empty();
        }
        if (n == "photoframe") { // ProfilePhotoBtnBase^s (quarter, mirrored) #f8f8d1; ?c= recolours
                                 // (its drop shadow: c=2e2b1c40)
            const int d = key.Int("d", 166);
            out = draw::MaskTint(
                draw::Resize(draw::Mirror4(art.Tex("LProfileBtn", "ProfilePhotoBtnBase^s")), d, d),
                key.Col("c", C("f8f8d1")));
            return true;
        }
        if (n == "fruit") { // LProfileBtn_FruitType frame whose P_Fruit_00 texture is the fruit,
                            // its colour
            const int item = num(3, -1);
            const auto l = art.Lyt("LProfileBtn");
            const auto* it = item >= 0 ? art.Cat().FindItem(static_cast<uint16_t>(item)) : nullptr;
            if (!l || !it)
                return false;
            for (int f = 0; f < 5; ++f) {
                const std::string tex =
                    l->AnimTexture("LProfileBtn_FruitType", static_cast<float>(f), "P_Fruit_00");
                if (!IEquals(tex, "ProfileFruitIcon" + it->label + "^s"))
                    continue;
                Rgba b = C("00000000"), fcol = C("ff4141ff");
                l->AnimMaterial("LProfileBtn_FruitType", static_cast<float>(f), "P_Fruit_00", b,
                                fcol);
                out = draw::Fit(
                    draw::MaskTint(art.Tex("LProfileBtn", tex), draw::WithAlpha(fcol, 255)),
                    key.Num("s", 38), key.Num("s", 38));
                return !out.Empty();
            }
            return false;
        }
        if (n == "quest") {
            const int uid = num(3, -1);
            return uid >= 0 && QuestCard(art, key, static_cast<uint16_t>(uid), out);
        }
        if (n == "questpic") {
            const int uid = num(3, -1);
            return uid >= 0 && QuestPic(art, key, static_cast<uint16_t>(uid), out);
        }
        return false;
    }
    // ---------------- PHONE (page_phone)
    if (g == "phone") {
        if (n == "frame")
            return PhoneFrame(art, key, out);
        if (n == "dot") { // LMenuDeviceIndicator: Maru64_00^s #007b68 current / #a09e8a
            const int s = key.Int("s", 22);
            out = draw::MaskTint(draw::Resize(art.Tex("LMenuDeviceIndicator", "Maru64_00^s"), s, s),
                                 C(key.Flag("on") ? "007b68" : "a09e8a"));
            return true;
        }
        if (n == "sel") { // LAYOUT selection: cream ring + orange stripes in a squircle
            const double s = key.Num("s", 176);
            out = Card(art, s, s, C(ui::Cream), 50 * s / 176);
            draw::PasteC(out,
                         ui::Stripes(art, Card(art, s - 8, s - 8, C("ffffff"), 48 * s / 176), 48),
                         s / 2, s / 2);
            return true;
        }
        return false;
    }
    // ---------------- MAP chrome (page_map; the island itself is module:acnh/map/...)
    if (g == "mapui") {
        if (n == "panel") { // residents panel: real-size rounded rect #1e857740 x
                            // MapBasePattern^r (stretching MapBtnBase^s squashed its corners)
            const double w = key.Num("w", 318), h = key.Num("h", 912);
            Image shape{std::max(1, R(w)), std::max(1, R(h))};
            draw::FillRoundRect(shape, 0, 0, R(w), R(h), 40, C("ffffff"));
            out = draw::MaskTint(shape, C("1e857740"));
            const Image pat = draw::Tint(
                draw::Tile(R(w), R(h),
                           draw::Resize(art.Tex("MenuMapFull", "MapBasePattern^r"), 260, 183)),
                C("1e857700"), C("0f6f6230"));
            draw::Composite(out, draw::Masked(pat, shape), 0, 0);
            return true;
        }
        if (n == "plate") { // "Residents" plate MapSubTitleBase^s (left half, mirrored) #1c7b74
            out = draw::MaskTint(
                draw::Resize(draw::MirrorH(art.Tex("MenuMapFull", "MapSubTitleBase^s")),
                             key.Int("w", 278), key.Int("h", 70)),
                C("1c7b7488"));
            return true;
        }
        if (n == "resbtn") { // LMapBtn MapNPCBtnBase^s: idle #04554f64; selected stripes
                             // #e55f00->#e96f00 + line #fff1c3
            // ?w=&h= (r7 mapfix): drawn at that size (the 3-column residents layouts show the
            // 130 x 108 button smaller); every part is laid out at the size, no picture scaling
            const double bw = std::clamp(key.Num("w", 130), 8.0, 520.0),
                         bh = std::clamp(key.Num("h", 108), 8.0, 432.0);
            const double sx = bw / 130.0, sy = bh / 108.0;
            const Image hb =
                draw::Resize(art.Tex("LMapBtn", "MapNPCBtnBase^s"), R(118 * sx), R(94 * sy));
            out = Blank(R(bw), R(bh));
            if (key.Flag("on")) {
                draw::PasteC(out,
                             draw::MaskTint(draw::Resize(art.Tex("LMapBtn", "MapNPCBtnLine^s"),
                                                         R(130 * sx), R(104 * sy)),
                                            C(ui::Cream)),
                             65 * sx, (52 - 2) * sy);
                draw::PasteC(out, ui::Stripes(art, hb, 36 * sx, C("e55f00ff"), C("e96f00ff")),
                             65 * sx, 52 * sy, C("04554f50"), 4 * sy);
            } else {
                draw::PasteC(out, draw::MaskTint(hb, C("04554f64")), 65 * sx, 52 * sy);
            }
            return true;
        }
        if (n == "house") { // T9d map plots: the 20 px house outline before a resident's plot
                            // (build.py house_glyph: roof (0,9)-(10,0)-(20,9), body 3..17 x 8..19,
                            // door 8..12 x 12..19 cut out), drawn 4x and area-reduced; ?c= colour
            const int S = 4, n20 = 20 * S;
            const Rgba c = key.Col("c", C("e2f4ec"));
            Image big{n20, n20};
            for (int y = 0; y < n20; ++y)
                for (int x = 0; x < n20; ++x) {
                    const double px = (x + 0.5) / S, py = (y + 0.5) / S;
                    const bool roof = py <= 9 && py >= 9 - 0.9 * std::min(px, 20 - px);
                    const bool body = px >= 3 && px <= 17 && py >= 8;
                    const bool door = px >= 8 && px <= 12 && py >= 12;
                    if ((roof || body) && !door) {
                        uint8_t* q = big.At(x, y);
                        q[0] = c.r; q[1] = c.g; q[2] = c.b; q[3] = c.a;
                    }
                }
            const int s = std::clamp(key.Int("s", 20), 4, 200);
            out = draw::ResizeArea(big, s, s);
            return true;
        }
        if (n == "bannerend") { // W_TopFrame_01 MapFullBase^t ribbon end b #6d4e11 w #ffcf11
            const Image e = draw::CropAlpha(
                draw::Tint(art.Tex("MenuMapFull", "MapFullBase^t"), C("6d4e1100"), C("ffcf11ff")));
            const double h = key.Num("h", 92);
            out = draw::Resize(e, R(e.w * h / e.h), R(h));
            if (key.Flag("flip"))
                out = draw::FlipH(out);
            return true;
        }
        if (n == "banner") { // body LIVE #ffec4c
            out = Card(art, key.Num("w", 400), key.Num("h", 76), key.Col("c", C("ffec4c")), 12);
            return true;
        }
        return false;
    }
    // ---------------- TOOL RING picker + blocking card (star lane, page_bag)
    if (g == "ring") {
        const double d = key.Num("d", 120);
        if (n ==
            "slot") { // LRingMenuToolsBtn P_Base_01 (ClosetBalloon^s + KumoPat^s): LIVE #fff9e3;
                      // on=1 = N_ActiveReg_01 P_Base_00 #fbd558 (the Favorite picker's balloon)
            const bool on = key.Flag("on");
            out = Disc(art, d, C(on ? "fbd558" : "fff9e3"));
            const Image kumo =
                draw::Tile(out.w, out.h,
                           draw::MaskTint(draw::Resize(art.Tex("LRingMenuToolsBtn", "KumoPat^s"),
                                                       R(d * 0.5), R(d * 0.5)),
                                          C(on ? "e8b83030" : "d9cfa830")));
            draw::Composite(out, draw::Masked(kumo, out), 0, 0);
            return true;
        }
        if (n == "back") { // the picker's circle backdrop (owner 2026-10-02, LAYOUT):
                           // LPocketBtn#Maru128_00^s cropped to its ink (the texture has a wide
                           // transparent margin), a cream rim #fff1c3 of `rim` px around a warm
                           // dark disc (c), one static image
            const Image m = draw::CropAlpha(art.Tex("LPocketBtn", "Maru128_00^s"), 128);
            const int rim = key.Int("rim", 8);
            if (m.Empty())
                return false;
            out = draw::MaskTint(draw::Resize(m, R(d), R(d)), C(ui::Cream));
            draw::PasteC(out,
                         draw::MaskFill(draw::Resize(m, R(d) - 2 * rim, R(d) - 2 * rim),
                                        key.Col("c", C("5a4630"))),
                         out.w / 2.0, out.h / 2.0);
            return true;
        }
        if (n == "empty") { // N_Invalid_00: P_CaptureInv_00 #010203 (translucent) + P_IconInv_00
                            // RingMenuToolsIconInv^s 106/192 of the button; LIVE #1c1d1f / #969696
            out = Disc(art, d, key.Col("c", C("1c1d1fd0")));
            draw::PasteC(
                out,
                draw::Fit(draw::MaskTint(art.Tex("LRingMenuToolsBtn", "RingMenuToolsIconInv^s"),
                                         key.Col("g", C("969696"))),
                          d * 106 / 192, d * 106 / 192),
                out.w / 2.0, out.h / 2.0);
            return true;
        }
        if (n == "star") { // the star button: cream disc + the pocket menu's favourite mark
                           // (PocketMenuFavoriteMark^_A, P_FavoriteBase_00 #fff1c3 / P_Favorite_00
                           // #ff9400)
            const Image mk = art.Tex("LPocketBtn", "PocketMenuFavoriteMark^_A");
            out = Disc(art, d, C(ui::Cream));
            draw::PasteC(out, Disc(art, d - 10, C("fffbe8")), out.w / 2.0, out.h / 2.0);
            draw::PasteC(out,
                         draw::Resize(draw::Tint(mk, C("ff940000"), C("ff9400ff")), R(d * 0.62),
                                      R(d * 0.62)),
                         out.w / 2.0, out.h / 2.0);
            return true;
        }
        if (n == "label") { // LRingMenuItemName-style balloon (MsgWin#MsgWinNameBase^s, LIVE teal
                            // #45b6a6, text #fff5ab) with a game text baked in the game language:
                            // t=title STR_Common 974 "Tool Ring", fav CmnSubWin 0146 "Favorite",
                            // clear CmnSubWin 0147 "Clear Favorite"
            // lang=de: German although the game runs in another language (the pages' language)
            const std::string t = key.Str("t", "title");
            const bool de = key.Str("lang", "") == "de";
            const Lang l = de ? Lang::EUde : art.Language();
            std::string txt;
            if (t == "title")
                txt = art.Cat().Text(l, "String/STR_Common", "974");
            else if (t == "fav")
                txt = art.Cat().Text(l, "LayoutMsg/CmnSubWin", "0146");
            else if (t == "clear")
                txt = art.Cat().Text(l, "LayoutMsg/CmnSubWin", "0147");
            if (de && (txt.empty() || txt == "Tool Ring"))
                txt = t == "title" ? "Werkzeugring" : t == "fav" ? "Favorit" : "Favorit entfernen";
            if (txt.empty())
                return false;
            const double w = key.Num("w", 360), h = key.Num("h", 76);
            // pad=N: the balloon (7 px inside its picture) ends N px beside the text, whatever the
            // language, centred in the w x h picture
            const double pad = key.Num("pad", 0), side = pad > 0 ? pad + 7 : h * 0.35;
            Image ti = TextImg(art, txt, key.Num("px", h * 0.5), key.Col("tc", C(t == "clear" ? "fffbe9" : "fff5ab")));
            if (ti.w > w - 2 * side)
                ti = draw::Fit(ti, w - 2 * side, ti.h);
            const double bw = pad > 0 ? ti.w + 2 * side : w;
            // "Tool Ring" the green name plate; "Clear" a striped brown capsule (it is a button; the one brown
            // c87a1e, its stripe gives c0751d / d07f1f as on pg-dial)
            Image base = t == "clear" ? Capsule(art, bw, h, key.Col("c", C("c87a1e")))
                                      : ui::NamePlate(art, R(bw), R(h), theme::Fill(key.Col("c", C("2f7a5e"))), false);
            if (t == "clear")
                ui::ButtonStripe(art, base);
            draw::PasteC(base, ti, base.w / 2.0, base.h / 2.0);
            if (pad > 0) {
                out = Image(R(w), R(h));
                draw::PasteC(out, base, out.w / 2.0, out.h / 2.0);
            } else {
                out = std::move(base);
            }
            return true;
        }
        return false;
    }
    if (g == "block") {
        if (n ==
            "win") { // CmnDialog P_Base_00 CmnDialogWinBase^s (left half, mirrored), P_Capture_00
                     // #fff1c3; msg=1 bakes T_Text_00 (#3a2b18) = DIALOG_WherearenMsg 4009
                     // ("You can't do that right now.") in the game language at y = ty x h
            const double w = key.Num("w", 760), h = key.Num("h", 420);
            const double pad = key.Num("pad", 0); // free px all round: the outline never ends at the edge
            out = draw::MaskFill(draw::Resize(draw::MirrorH(art.Tex("CmnDialog", "CmnDialogWinBase^s")),
                                              R(w - 2 * pad), R(h - 2 * pad)),
                                 key.Col("c", C(ui::Cream)));
            if (pad > 0) {
                Image framed = Blank(w, h);
                draw::Paste(framed, out, pad, pad);
                out = std::move(framed);
            }
            if (key.Flag("msg")) {
                const std::string txt =
                    art.Cat().Text(art.Language(), "Dialog/DIALOG_WherearenMsg", "4009");
                std::vector<Image> lines;
                size_t a = 0;
                const double px = key.Num("px", 44);
                while (a <= txt.size()) {
                    const size_t b = std::min(txt.find('\n', a), txt.size());
                    Image li = TextImg(art, txt.substr(a, b - a), px, theme::Ink(C("3a2b18")));
                    if (li.w > w * 0.8)
                        li = draw::Fit(li, w * 0.8, li.h);
                    if (!li.Empty())
                        lines.push_back(std::move(li));
                    a = b + 1;
                }
                const double pitch = px * 1.35, cy = h * key.Num("ty", 0.7);
                for (size_t i = 0; i < lines.size(); ++i)
                    draw::PasteC(out, lines[i], w / 2,
                                 cy + (static_cast<double>(i) - (lines.size() - 1) / 2.0) * pitch);
            }
            return true;
        }
        if (n == "icon") { // the reason, wordless: game art only
            const std::string r = p.size() > 3 ? p[3] : "";
            const double s = key.Num("s", 150);
            Image ic;
            bool slash = false;
            if (r == "loading") {
                ArtKey lk;
                if (ArtKey::Parse("ui/wait/loadicon?w=" + std::to_string(R(s)), lk))
                    Recipe(art, lk, ic);
            } else if (r == "menu" || r == "phone") {
                ic = TabIcon(art, r == "menu" ? 1 : 5, s * 0.82);
                slash = true;
            } else if (r == "ring") { // a ring menu open (round 7): the tool ring's own empty-slot
                                      // icon, as the ring draws it (N_Invalid_00: dark disc #1c1d1f
                                      // + RingMenuToolsIconInv^s #969696, 106/192 of the button)
                const double d = s * 0.82;
                ic = Disc(art, d, C("1c1d1fe8"));
                draw::PasteC(
                    ic,
                    draw::Fit(draw::MaskTint(art.Tex("LRingMenuToolsBtn", "RingMenuToolsIconInv^s"),
                                             C("969696")),
                              d * 106 / 192, d * 106 / 192),
                    ic.w / 2.0, ic.h / 2.0);
                slash = true;
            } else if (r == "online") {
                BuildAppButton(art, 13, ic); // Best Friends list (LMenuDeviceBtn_Type frame 13)
                ic = draw::Fit(ic, s * 0.82, s * 0.82);
                slash = true;
            } else if (r == "busy") {
                ic = draw::Fit(art.ModelIcon("Layout_ManpuIcon_Hesitate"), s, s);
            } else if (r == "refused") {
                ic = draw::Fit(art.ModelIcon("Layout_ManpuIcon_Aha"), s, s); // the game's "!"
            } else if (r == "unusable") {
                ic = draw::Fit(art.ModelIcon("Layout_ManpuIcon_QuestionMark"), s, s);
            }
            if (ic.Empty())
                return false;
            out = Blank(s, s);
            draw::PasteC(out, ic, s / 2, s / 2);
            if (slash) { // LRingMenuToolsBtn P_NoEquip_00: PocketMenuNoEquipIcon^s #ff0909 on a
                         // cream disc
                const double sd = s * 0.46;
                const double cx = s - sd / 2 - 1, cy = s - sd / 2 - 1;
                draw::PasteC(out, Disc(art, sd, C(ui::Cream)), cx, cy);
                draw::PasteC(out,
                             draw::Resize(draw::MaskTint(art.Tex("LRingMenuToolsBtn",
                                                                 "PocketMenuNoEquipIcon^s"),
                                                         C("ff0909")),
                                          R(sd * 0.86), R(sd * 0.86)),
                             cx, cy);
            }
            return true;
        }
        return false;
    }
    // ---------------- WAITING / WRONG VERSION
    if (g == "wait" && n == "loadicon") { // MenuMapFull P_LoadIcon_01 (b #130f0a w #e7dfbf) +
                                          // P_LoadIcon_00 (#ff3708)
        // ?w= scales the whole 300 x 200 composition (default 300; h follows); ?part= map or pin: one
        // of the two alone, cropped, ?c= its colour (the start screen, where the pin hops)
        if (const std::string part = key.Str("part", ""); !part.empty()) {
            const bool pin = part == "pin";
            const int w = std::clamp(key.Int("w", pin ? 120 : 240), 16, 600);
            const Image src = art.Tex("MenuMapFull", pin ? "MapLoadIcon00^t" : "MapLoadIcon01^t");
            const Rgba c = key.Col("c", C(pin ? "ff3708" : "c4ac78"));
            Image t = draw::Tint(src, C("00000000"), c);
            // home14e: the map's dark end (gametex MapLoadIcon01^t: 1,944 of 5,899 opaque texels are dark, the
            // game's b #130f0a layer) drew an opaque black strip on the start card; alone in one colour, the
            // texel's grey is its coverage (the pin has no dark opaque texels and is unchanged)
            if (!pin && !t.Empty()) {
                for (size_t p = 0; p + 3 < t.rgba.size() && p + 3 < src.rgba.size(); p += 4)
                    t.rgba[p] = c.r, t.rgba[p + 1] = c.g, t.rgba[p + 2] = c.b,
                    t.rgba[p + 3] = static_cast<uint8_t>(src.rgba[p + 3] * src.rgba[p] / 255);
            }
            out = draw::Resize(t, w, static_cast<int>(std::lround(w * (pin ? 107.0 / 150 : 105.0 / 300))));
            return !out.Empty();
        }
        const double k = std::clamp(key.Num("w", 300), 30.0, 1200.0) / 300.0;
        const auto px = [k](double v) { return static_cast<int>(std::lround(v * k)); };
        out = Blank(px(300), px(200));
        draw::PasteC(out,
                     draw::Resize(draw::Tint(art.Tex("MenuMapFull", "MapLoadIcon01^t"),
                                             C("130f0a00"), C("e7dfbfff")),
                                  px(300), px(105)),
                     px(150), px(140));
        draw::PasteC(out,
                     draw::Resize(draw::Tint(art.Tex("MenuMapFull", "MapLoadIcon00^t"),
                                             C("00000000"), C("ff3708ff")),
                                  px(150), px(107)),
                     px(150), px(60), C("13110a30"), px(10));
        return true;
    }
    // ---------------- T9d tabs band (piece 1): the panel texture sheet and its picker tiles
    if (g == "nav" && (n == "sheet" || n == "panel")) {
        // tex: 0 Dots (LCmnBg), 1 Paper (the DIY paper panel), 2 Light (theme 3, TexPaper),
        // 3 Clear (a 33% cream veil over the wallpaper)
        const int tex = std::clamp(key.Int("tex", 0), 0, 3);
        const auto texture = [&](int w, int h) -> Image {
            if (tex == 1)
                return ui::PanelPaper(art, w, h);
            if (tex == 2) {
                Image o;
                ArtKey k;
                if (ArtKey::Parse("bg/3/all?w=" + std::to_string(w) + "&h=" + std::to_string(h), k) &&
                    BuildBackground(art, k, o))
                    return o;
                return {};
            }
            if (tex == 3) {
                Image o{w, h};
                draw::FillRect(o, 0, 0, w, h, C("fff9e555"));
                return o;
            }
            return ui::LcmnBg(art, w, h);
        };
        const Rgba white = C("ffffffff");
        if (n == "panel") { // ui/nav/panel?tex&w&h&r: a picker tile
            const int w = std::clamp(key.Int("w", 262), 16, 1240), h = std::clamp(key.Int("h", 112), 16, 1080);
            Image mask{w, h};
            draw::FillRoundRect(mask, 0, 0, w, h, key.Num("r", 22), white);
            const Image t = texture(w, h);
            if (t.Empty())
                return false;
            out = draw::Masked(t, mask);
            return !out.Empty();
        }
        // ui/nav/sheet?tab=0..2&tex: the page sheet (0..964, r28) plus the current tab hanging from
        // it to y 1068 in its 394 px slot (x 14 + 409 tab), with 12 px concave fillets at the joins.
        // full=1 (v5, no tab row): the paper fills the whole 1240 x 1080 page, square, no tab
        const bool full = key.Int("full", 0) != 0;
        constexpr int W = 1240, SY1 = 964, FIL = 12;
        const int H = full ? 1080 : 1068;
        const int tab = full ? -1 : key.Int("tab", -1);
        Image mask{W, H};
        if (full)
            draw::FillRect(mask, 0, 0, W, H, white);
        else
            draw::FillRoundRect(mask, 0, 0, W, SY1, 28, white);
        if (tab >= 0 && tab <= 2) {
            const int x0 = 14 + 409 * tab, x1 = x0 + 394;
            draw::FillRoundRect(mask, x0, SY1 - 60, x1, H, 44, white);
            for (const int side : {0, 1}) {
                const int fx0 = side == 0 ? x0 - FIL : x1; // fillet box, outside the tab edge
                const double cx = side == 0 ? x0 - FIL : x1 + FIL, cy = SY1 + FIL;
                for (int y = SY1; y < SY1 + FIL; ++y)
                    for (int x = fx0; x < fx0 + FIL; ++x) {
                        if (x < 0 || x >= W)
                            continue;
                        const double d = std::hypot(x + 0.5 - cx, y + 0.5 - cy);
                        const int a = static_cast<int>(std::clamp(d - FIL + 0.5, 0.0, 1.0) * 255);
                        uint8_t* px = mask.At(x, y);
                        if (a > px[3]) {
                            px[0] = px[1] = px[2] = 255;
                            px[3] = static_cast<uint8_t>(a);
                        }
                    }
            }
        }
        const Image t = texture(W, H);
        if (t.Empty())
            return false;
        out = draw::Masked(t, mask);
        return !out.Empty();
    }
    // ---------------- THEME sheet (page_theme)
    if (g ==
        "swatch") { // a crop of the page background (same scale), most varied position, squircle
        const int theme = num(2, -1);
        const double w = key.Num("w", 250), h = key.Num("h", 120);
        Image full;
        ArtKey bg;
        if (theme < 0 || !ArtKey::Parse("bg/" + std::to_string(theme) + "/theme", bg) ||
            !BuildBackground(art, bg, full))
            return false;
        int bx = 0, by = 0;
        double best = -1;
        // fix14 (r5 look): a 40 px search step, so a clamped stripe band (BACKGROUNDS.tsv 32 Nt_Stripe_00 white
        // 80c928ff, 33 the same stripe white 71be13ff, both on base c5ff72) is found; at 160 px both crops were the
        // plain base, two identical lime swatches
        for (int ox = 0; ox < full.w - static_cast<int>(w); ox += 40)
            for (int oy = 0; oy < full.h - static_cast<int>(h); oy += 40) {
                double s = 0, s2 = 0;
                int nn = 0;
                for (int y = oy; y < oy + static_cast<int>(h); y += 2)
                    for (int x = ox; x < ox + static_cast<int>(w); x += 2) {
                        const uint8_t* q = full.At(x, y);
                        const double lum = (q[0] * 299 + q[1] * 587 + q[2] * 114) / 1000.0;
                        s += lum;
                        s2 += lum * lum;
                        ++nn;
                    }
                const double var = nn ? s2 / nn - (s / nn) * (s / nn) : 0;
                if (var > best) {
                    best = var;
                    bx = ox;
                    by = oy;
                }
            }
        // fix14 (r5 look: cream swatches had no edge on the day sheet, Dark and AMOLED merged with the indigo):
        // a 2 px rim, dark ink by day, pale at night, round the crop
        const double r = key.Num("r", 26);
        out = Card(art, w, h, C(key.Int("th", 0) == 0 ? "6b5a3e66" : "c8cdf080"), r);
        draw::Composite(out, draw::Masked(draw::Crop(full, bx + 2, by + 2, bx + static_cast<int>(w) - 2, by + static_cast<int>(h) - 2),
                                          Card(art, w - 4, h - 4, C("ffffff"), std::max(r - 2, 0.0))), 2, 2);
        return true;
    }
    if (g == "swatchframe") { // selected: #210 stripe frame; idle: #e2d6b0 squircle (LAYOUT)
        const double w = key.Num("w", 250), h = key.Num("h", 120);
        if (key.Flag("on"))
            out = ui::Stripes(art, Card(art, w + 20, h + 20, C("ffffff"), 34), 40);
        else
            out = Card(art, w + 8, h + 8, C("e2d6b0"), 30);
        return true;
    }
    return false;
}
} // namespace

bool BuildAppButton(Art& art, int frame, Image& out) {
    out = draw::CropAlpha(AppButtonRaw(art, frame));
    return !out.Empty() && out.w > 8;
}

bool BuildUi(Art& art, const ArtKey& key, Image& out) {
    if (key.parts.size() < 2 || !Recipe(art, key, out) || out.Empty())
        return false;
    // sc=<rgba>: the element's silhouette in one colour (acnh_mock.shadow_of: rgb = sc, alpha =
    // element alpha x sc alpha), for a shadow drawn as its own widget under any recipe.
    if (key.params.contains("sc"))
        out = draw::ShadowOf(out, key.Col("sc", C("00000040")));
    if (key.params.contains("sh")) {
        const int dy = std::clamp(key.Int("dy", 6), -64, 64);
        Image framed{out.w, out.h + std::abs(dy)};
        const int y0 = dy < 0 ? -dy : 0;
        draw::Composite(framed, draw::ShadowOf(out, key.Col("sh", C("00000040"))), 0, y0 + dy);
        draw::Composite(framed, out, 0, y0);
        out = std::move(framed);
    }
    return true;
}

} // namespace acnh
