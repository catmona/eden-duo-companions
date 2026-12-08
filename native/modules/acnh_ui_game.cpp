// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_draw.h"
#include "acnh_game_icons.h"
#include "acnh_msbt.h"
#include "acnh_shape.h"
#include "acnh_ui_theme.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace acnh::gameicons {

namespace {

using shape::C;

constexpr Rgba Cream = C(255, 251, 233), White = C(255, 255, 250), Sun = C(255, 206, 60), Drop = C(134, 208, 248);
// the symbol font (ParkExt)
constexpr char32_t Plus = 0xE0F1, ChevUp = 0xE147, ChevDown = 0xE148, Cross = 0xE14C, RainDrop = 0xE214, Dash = 0xE221;

struct Pen {
    const Source& src;
    const ArtKey& key;
    Image& out;
    double k; ///< output px per unit
    bool ok = true;

    void New(double side) {
        const int n = std::max(1, static_cast<int>(std::lround(side)));
        out = Image(n, n);
    }
    /// `img` within w x h units, its ink centred at (x, y); an empty one fails the whole icon.
    void Put(const Image& img, double x, double y, double w, double h = 0) {
        const Image ink = img.Empty() ? img : draw::CropAlpha(img);
        if (ink.Empty()) {
            ok = false;
            return;
        }
        draw::PasteC(out, draw::Fit(ink, w * k, (h > 0 ? h : w) * k), x * k, y * k);
    }
    /// A flat colour through the theme as the drawn shapes had it (shape::Shape).
    static Image Coloured(const Image& t, Rgba c) {
        c = theme::Draw(c);
        const theme::Scope raw{0};
        return t.Empty() ? t : draw::MaskTint(t, c);
    }
    Image Mask(const char* layout, const char* tex, Rgba c) const {
        return Coloured(src.tex(layout, tex), c);
    }
    void Disc(double x, double y, double d, Rgba c) {
        Put(Mask("LPocketBtn", "Maru128_00^s", c), x, y, d);
    }
    void Sign(char32_t cp, double x, double y, double s, Rgba c, double h = 0) {
        std::string t;
        AppendUtf8(t, cp);
        Put(src.text("parkext", t, std::max(8.0, s * k * 1.3), theme::Draw(c)), x, y, s, h);
    }
    /// The same sign with `t` units more on every side.
    void Bold(char32_t cp, double x, double y, double s, double t, Rgba c) {
        for (int i = 0; i < 12; ++i)
            Sign(cp, x + t * std::cos(i * 0.5235988), y + t * std::sin(i * 0.5235988), s, c);
    }
    void Check(double x, double y, double s, Rgba c) { Put(Mask("BtnOpt_Root", "IconCatCheck_64^s", c), x, y, s); }
};

struct Pic {
    const char *group, *piece, *model;
};
/// One picture of the game, fitted to the key's size.
constexpr Pic Pics[] = {
    {"day", "cake", "Layout_MenuIcon_Present"},       {"day", "note", "Layout_MenuIcon_LostQuestMemo"},
    {"cal", "party", "Layout_MenuIcon_Cracker"},      {"cal", "bells", "Layout_MenuIcon_MoneyBag069"},
    {"cal", "fossil", "Layout_MenuIcon_Fossil"},      {"cal", "calm", "Layout_FtrIcon_FtrCafeCupsaucer"},
    {"cal", "bday", "Layout_FtrIcon_FtrBirthdayCake_Remake_0_0"}, {"note", "book", "Layout_MenuIcon_Book"},
    {"day", "react", "Layout_ManpuIcon_HappyFlower"},
    {"flow", "bag", "Layout_MenuIcon_SeedPaperbag0"}, {"pockets", "savings", "Layout_FtrIcon_FtrATM_Remake_0_0"},
};

/// The pictures on the Flowers and Art tabs of the collection: ui/coll/tab/<name>.
const char* TabPicture(std::string_view name) {
    return name == "flowers" ? "Layout_MenuIcon_Cosmos1" : name == "art" ? "Layout_FtrIcon_FtrArtSunflower" : nullptr;
}

Image Shade(Image img, int r, int g, int b) { // of 255
    for (size_t i = 0; i + 3 < img.rgba.size(); i += 4) {
        img.rgba[i] = static_cast<uint8_t>(std::min(255, img.rgba[i] * r / 255));
        img.rgba[i + 1] = static_cast<uint8_t>(std::min(255, img.rgba[i + 1] * g / 255));
        img.rgba[i + 2] = static_cast<uint8_t>(std::min(255, img.rgba[i + 2] * b / 255));
    }
    return img;
}

/// The weather of ui/today/wx: 0 clear, 1 sunny, 2 cloudy, 3 rain clouds, 4 rain, 5 heavy rain, 6 snow, 7 heavy snow.
void Weather(Pen& p, int type, bool night) {
    const bool sky = p.key.Flag("sky");
    if (sky)
        p.Disc(50, 50, 100, night ? C(62, 78, 126) : type <= 1 ? C(98, 186, 232) : type == 2 ? C(126, 182, 214) : C(112, 140, 164));
    const double z = sky ? 1 : 1.24; // without its sky the symbol fills the picture
    const auto put = [&](const Image& i, double x, double y, double s) { p.Put(i, 50 + (x - 50) * z, 50 + (y - 50) * z, s * z); };
    const auto light = [&](double x, double y, double s) {
        put(night ? p.src.model("Layout_FtrIcon_FtrMoon") : p.Mask("LRoomGuide", "IconCatTimeEdit^s", Sun), x, y, night ? s * 0.8 : s);
    };
    if (type == 0) {
        if (!night)
            return light(50, 50, 66);
        const Image star = p.src.model("Layout_MenuIcon_StarPiece");
        light(45, 52, 84);
        put(star, 81, 24, 22);
        put(star, 15, 18, 13);
        put(star, 85, 60, 12);
        return;
    }
    const Image cloud = Shade(p.src.model("Layout_FtrIcon_RugOtherCloudM00"), 282, 284, 298); // a little whiter
    if (type == 1) {
        light(60, 39, 54);
        return put(cloud, 42, 64, 66);
    }
    const bool dark = type == 3 || type == 5 || type == 7, wet = type >= 4;
    const double y = wet ? 45 : 55;
    if (dark)
        put(Shade(cloud, 150, 163, 178), 64, y - 13, 56);
    else
        light(wet ? 66 : 68, y - (wet ? 14 : 17), wet ? 38 : 42);
    put(dark ? Shade(cloud, 205, 214, 224) : cloud, 47, y, 76);
    const int n = !wet ? 0 : type == 5 || type == 7 ? 5 : 3;
    const Image flake = type >= 6 ? p.src.model("Layout_MenuIcon_SnowCrystalLarge") : Image{};
    for (int i = 0; i < n; ++i) {
        const double x = 50 + (i - (n - 1) / 2.0) * (n == 3 ? 20 : 14), v = i % 2 ? 84 : 74;
        if (type >= 6)
            put(flake, x, v, n == 3 ? 20 : 16);
        else
            p.Sign(RainDrop, 50 + (x - 50) * z, 50 + (v - 50) * z, 15 * z, Drop);
    }
}

void Plate(Image& o, double r, double edge, Rgba rim, Rgba fill) {
    const auto box = [&](double in) {
        return [&o, r, in](double x, double y) { return shape::Box(x, y, in, in, o.w - in, o.h - in, r - in); };
    };
    if (edge > 0)
        shape::Shape(o, 1, rim, box(0));
    shape::Shape(o, 1, fill, box(edge));
}

/// The scalloped border of the game's phone menus along the plate's top edge, `low` px of it, cut to the plate.
bool Scallop(Pen& p, double r, double edge, int low, Rgba c) {
    const Image t = p.Mask("LMenuDeviceBtn", "DeviceAppPattern06^s", c);
    if (t.Empty())
        return false;
    const Image one = draw::CropAlpha(draw::Resize(draw::FlipV(draw::CropAlpha(t)), 48, 36), 12);
    Image& o = p.out;
    Image row = draw::Tile(o.w, low, draw::Crop(one, 0, one.h - low, one.w, one.h));
    for (int y = 0; y < row.h; ++y)
        for (int x = 0; x < row.w; ++x) {
            const double d = shape::Box(x + 0.5, y + edge + 0.5, edge, edge, o.w - edge, o.h - edge, r - edge);
            uint8_t* a = row.At(x, y) + 3;
            *a = static_cast<uint8_t>(std::lround(*a * std::clamp(0.5 - d, 0.0, 1.0)));
        }
    draw::Paste(o, row, 0, edge);
    return true;
}

/// The game's paper grain over what is drawn: `amount` of the light per deviation, mirrored where it repeats.
bool Grain(Pen& p, double amount) {
    const Image t = p.src.tex("DateInput", "TexPaper^r");
    if (t.Empty())
        return false;
    double sum = 0, sq = 0;
    const size_t n = static_cast<size_t>(t.w) * t.h;
    for (size_t i = 0; i < n; ++i) {
        const double v = t.rgba[i * 4];
        sum += v;
        sq += v * v;
    }
    const double mean = sum / n, dev = std::sqrt(std::max(sq / n - mean * mean, 1e-6));
    const auto fold = [](int v, int size) { return (v %= 2 * size) < size ? v : 2 * size - 1 - v; };
    for (int y = 0; y < p.out.h; ++y)
        for (int x = 0; x < p.out.w; ++x) {
            const double v = std::clamp((t.At(fold(x, t.w), fold(y, t.h))[0] - mean) / dev, -2.0, 2.0);
            uint8_t* q = p.out.At(x, y);
            for (int c = 0; c < 3; ++c)
                q[c] = static_cast<uint8_t>(std::clamp(std::lround(q[c] * (1 + v * amount)), 0L, 255L));
        }
    return true;
}

/// A round-cornered box of w x h px made of the game's round button, in the theme's `c`.
Image Round(Pen& p, double w, double h, double r, Rgba c) {
    const Image t = p.Mask("LPocketBtn", "Maru128_00^s", c);
    if (t.Empty()) {
        p.ok = false;
        return {};
    }
    const Image d = draw::CropAlpha(t);
    return draw::Nine(d, std::min(d.w, d.h) / 2 - 1, w, h, std::min({r, w / 2, h / 2}));
}

/// The same box open in the middle: a line `t` px thick.
Image Hoop(Pen& p, double w, double h, double r, double t, Rgba c) {
    Image o = Round(p, w, h, r, c);
    const Image in = Round(p, w - 2 * t, h - 2 * t, std::max(1.0, r - t), c);
    const int d = static_cast<int>(std::lround(t));
    if (!o.Empty() && !in.Empty())
        for (int y = 0; y < in.h && y + d < o.h; ++y)
            for (int x = 0; x < in.w && x + d < o.w; ++x) {
                uint8_t* a = o.At(x + d, y + d) + 3;
                *a = static_cast<uint8_t>(*a * (255 - in.At(x, y)[3]) / 255);
            }
    return o;
}

/// The dotted line of the recipes and the catalogue, `len` x `thick` px, one dash every `step` px; bold = longer dashes.
Image DotLine(Pen& p, int len, int thick, int step, bool bold, Rgba c) {
    const Image t = bold ? p.Mask("KitchenInfo", "WorkBenchDotLineBold^s", c) : p.Mask("LCatalogBtn", "WorkBenchDotLine^s", c);
    if (t.Empty() || len < 1 || thick < 1) {
        p.ok = false;
        return {};
    }
    const Image ink = draw::CropAlpha(t, 140); // five dashes
    return draw::Tile(len, thick, draw::Resize(draw::Crop(ink, 0, 0, t.w / 5, ink.h), step, thick));
}

/// The soft shadow of the game's recipe card, `s` px of fade from each edge, w x h px.
Image SoftBox(const Image& corner, int s, double w, double h, Rgba c) {
    const Image m = draw::Nine(draw::Mirror4(corner), corner.w - 1, w, h, s);
    return draw::Tint(m, {c.r, c.g, c.b, 0}, c);
}

/// The pencil frame of a critterpedia cell, w x h px, from its corner; `lap` px of its edge are the neighbour's.
/// `focus` = the chosen cell's, a light line with a dark one inside it.
Image PencilFrame(Pen& p, int w, int h, int lap, bool focus, Rgba dark, Rgba light) {
    Image t = focus ? p.src.tex("LBookBtnMatrix", "BookBtnMatrixFocus^z") : p.src.tex("LBookBtnMatrix", "BookBtnMatrixFrame^z");
    t = t.Empty() ? t : draw::CropAlpha(t, 40);
    if (t.Empty()) {
        p.ok = false;
        return {};
    }
    const int cw = (w + 1) / 2, ch = (h + 1) / 2;
    t = draw::Crop(t, lap, lap, std::min(t.w, lap + cw), std::min(t.h, lap + ch));
    dark = theme::Draw(dark), light = theme::Draw(light);
    for (size_t i = 0; i + 3 < t.rgba.size(); i += 4) { // red runs from the dark line to the light one
        const Rgba c = draw::Mix(dark, light, t.rgba[i] / 255.0f);
        t.rgba[i] = c.r, t.rgba[i + 1] = c.g, t.rgba[i + 2] = c.b;
    }
    if (t.w < cw || t.h < ch) { // a cell larger than the game's: the last pixels of each arm go on
        Image big(cw, ch);
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x)
                std::copy_n(t.At(x < t.w ? x : t.w - 1 - (x - t.w) % 24, y < t.h ? y : t.h - 1 - (y - t.h) % 24), 4, big.At(x, y));
        t = std::move(big);
    }
    return draw::Crop(draw::Mirror4(t), 0, 0, w, h);
}

/// `img` stretched to w x h px with its corner at (x, y).
void Stretch(Pen& p, const Image& img, double x, double y, double w, double h) {
    if (img.Empty())
        p.ok = false;
    else
        draw::Paste(p.out, draw::Resize(img, std::max(1, static_cast<int>(std::lround(w))), std::max(1, static_cast<int>(std::lround(h)))), x, y);
}

/// The fish of the loading screen, facing left: its outline in one colour; `fin` = half a tail on its back.
Image Fish(Pen& p, Rgba c, bool fin) {
    const Image t = p.src.tex("LLoadIsland", "LoadIslandFishBody^t"); // red: the body without its fins, a hole for the eye
    Image tail = draw::CropAlpha(p.src.tex("LLoadIsland", "LoadIslandFishTail_00^s"));
    if (t.Empty() || tail.Empty()) {
        p.ok = false;
        return {};
    }
    tail = draw::Resize(tail, tail.w * 5 / 4, tail.h * 4 / 3);
    Image body = t;
    for (int y = 0; y < t.h; ++y) {
        int a = t.w, b = -1;
        const auto red = [&](int x) { return t.At(x, y)[0] * t.At(x, y)[3] / 255; };
        for (int x = 0; x < t.w; ++x)
            if (red(x) > 100)
                a = std::min(a, x), b = x;
        for (int x = 0; x < t.w; ++x)
            body.At(x, y)[3] = static_cast<uint8_t>(x > a && x < b ? 255 : red(x));
    }
    body = draw::CropAlpha(body);
    const int top = fin ? 8 : 0, over = 7;
    Image o(body.w + tail.w - over, body.h + top);
    draw::Paste(o, body, 0, top);
    draw::Paste(o, tail, body.w - over, top + (body.h - tail.h) / 2.0);
    if (fin)
        draw::Paste(o, draw::Resize(draw::Crop(tail, 0, 0, tail.w, tail.h / 2), 18, 14), 12, 0);
    for (size_t i = 0; i + 3 < o.rgba.size(); i += 4)
        o.rgba[i] = c.r, o.rgba[i + 1] = c.g, o.rgba[i + 2] = c.b;
    return o;
}

/// The grid pages (Critterpedia, fossils, art, songs): cells, the chosen cell, its rings and discs.
bool Cells(Pen& p, const std::string& g, const std::string& n) {
    const ArtKey& key = p.key;
    const int w = key.Int("w", 142), h = key.Int("h", 84);
    if (w < 12 || h < 12)
        return false;
    constexpr Rgba ink = C(75, 67, 53);
    if (n == "rule") {
        p.out = PencilFrame(p, w, h, 1, false, {}, C(196, 177, 126));
        return true;
    }
    if (n == "cell") { // its right and lower line; the page draws the frame
        p.out = Image(w, h);
        draw::FillRect(p.out, 0, 0, w, h, C(249, 242, 212));
        const Image f = PencilFrame(p, 2 * w, 2 * h, 0, false, {}, C(195, 183, 138));
        if (!f.Empty())
            draw::Paste(p.out, draw::Crop(f, w, h, 2 * w, 2 * h), 0, 0);
        return true;
    }
    if (n == "sel") {
        p.out = Image(w, h);
        draw::Paste(p.out, Round(p, w - 6, h - 6, 4, g == "coll" ? C(251, 245, 185) : C(255, 246, 178)), 3, 3);
        const Image f = PencilFrame(p, w, h, 6, true, g == "coll" ? C(50, 38, 26) : ink, C(255, 251, 231)); // its dark line only
        for (int i = 0; i < 2; ++i)
            draw::Paste(p.out, f, 0, 0);
        return true;
    }
    if (n == "ring") {
        p.out = Hoop(p, w, h, h / 2.0, 4, key.Col("c", ink));
        return true;
    }
    if (n == "wx") {
        p.New(key.Num("s", 80));
        p.Disc(p.out.w / 2.0, p.out.h / 2.0, p.out.w, key.Flag("on") ? C(229, 237, 213) : C(243, 227, 210));
        return true;
    }
    if (n == "sheet") {
        p.out = Round(p, w, h, 8, C(168, 145, 90));
        draw::Paste(p.out, Round(p, w - 6, h - 6, 5, C(250, 241, 209)), 3, 3);
        return true;
    }
    return false;
}

bool Critter(Pen& p, const std::string& n) {
    const ArtKey& key = p.key;
    if (n == "now") { // the time mark of the game's hour bar, with a cream rim
        const int w = key.Int("w", 10), h = key.Int("h", 36);
        p.out = Image(w, h);
        const auto mark = [&](double in, Rgba c) { // its foot keeps its shape, the stem takes the rest
            const Image t = draw::CropAlpha(p.Mask("LBookDetail", "BookTimeNow^s", c));
            if (t.Empty())
                return void(p.ok = false);
            const int foot = t.h - 8;
            const double fh = 8.0 * (w - 2 * in) / t.w;
            Stretch(p, draw::CropAlpha(draw::Crop(t, 0, 0, t.w, foot), 60), w / 2.0 - 2, in, 4, h - 2 * in - fh + 1);
            Stretch(p, draw::Crop(t, 0, foot, t.w, t.h), in, h - in - fh, w - 2 * in, fh);
        };
        draw::Paste(p.out, Round(p, w, h, w / 2.0, C(255, 251, 231)), 0, 0);
        mark(1.5, C(214, 64, 52));
        return true;
    }
    if (n == "hours") { // the hours a critter is out, on a ruler of 24
        const int w = key.Int("w", 1056), h = key.Int("h", 28), cap = 12;
        const unsigned long bits = std::strtoul(std::string{key.Str("m")}.c_str(), nullptr, 16);
        p.out = Image(w, h);
        draw::Paste(p.out, Round(p, w, h, h / 2.0, C(176, 154, 100)), 0, 0);
        draw::Paste(p.out, Round(p, w - 4, h - 4, h / 2.0 - 2, C(240, 230, 196)), 2, 2);
        const double step = (w - 2.0 * cap) / 24;
        const Image ruler = p.Mask("LBookDetail", "BookTimeLine^s", C(196, 177, 126));
        if (ruler.Empty())
            return false;
        const Image line = draw::Crop(ruler, 126, 24, 129, 54); // one of its long lines
        const int every = std::clamp(key.Int("every", 3), 1, 12); // 2: twelve month cells (the catch card)
        for (int i = every; i < 24; i += every)
            Stretch(p, line, std::lround(cap + i * step) - 1, 8, 2, h - 16);
        Image end = p.src.tex("LBookDetail", "BookTimeBarA^r"); // red is the shape
        if (end.Empty())
            return false;
        for (size_t i = 0; i + 3 < end.rgba.size(); i += 4)
            end.rgba[i + 3] = end.rgba[i], end.rgba[i] = end.rgba[i + 1] = end.rgba[i + 2] = 255;
        end = Pen::Coloured(draw::CropAlpha(end), C(111, 174, 72));
        for (int a = 0; a < 24; ++a) {
            if (!(bits >> a & 1) || (a && bits >> (a - 1) & 1))
                continue;
            int b = a;
            while (b < 24 && bits >> b & 1)
                ++b;
            const double x0 = a == 0 ? 4 : cap + a * step, x1 = b == 24 ? w - 4 : cap + b * step;
            draw::Paste(p.out, draw::Pill(end, x1 - x0, h - 8), std::lround(x0), 4);
        }
        return true;
    }
    if (n == "card") { // the detail panel: its card, the field behind the picture, the dotted line
        const int kind = key.parts.size() > 3 ? std::atoi(key.parts[3].c_str()) : 0, w = key.Int("w", 1160), h = key.Int("h", 202);
        if (w < 260 || h < 80)
            return false;
        p.out = Round(p, w, h, 26, C(226, 211, 166));
        draw::Paste(p.out, Round(p, w - 4, h - 4, 24, C(253, 251, 235)), 2, 2);
        draw::Paste(p.out, Round(p, h - 32, h - 32, 26, kind == 0 ? C(224, 236, 203) : C(207, 230, 238)), 16, 16);
        draw::Paste(p.out, DotLine(p, w - 18 - 222, 4, 16, true, C(203, 185, 141)), 222, 67);
        return true;
    }
    if (n == "shadow") { // in the water: 0-5 fish by size, 6 eel, 7 with a fin; `sea` = a sea creature's
        constexpr int size[][2] = {{26, 12}, {36, 15}, {48, 19}, {60, 23}, {74, 28}, {92, 34}, {96, 14}, {80, 28}};
        const int i = key.parts.size() > 3 ? std::atoi(key.parts[3].c_str()) : -1;
        if (i < 0 || i > 7)
            return false;
        const int w = key.Int("w", 0), h = key.Int("h", 0);
        if (w <= 0 || h <= 0)
            return false;
        const bool on = key.Flag("on");
        p.out = Image(w, h);
        if (on) {
            draw::Paste(p.out, Round(p, w, h, 18, C(35, 80, 110)), 0, 0);
            draw::Paste(p.out, Round(p, w - 6, h - 6, 15, C(207, 230, 238)), 3, 3);
        }
        const Rgba c = on ? C(35, 80, 110) : C(159, 192, 204);
        const double l = size[i][0], t = size[i][1], fin = i == 7 ? 10 : 0;
        if (key.Flag("sea"))
            Stretch(p, draw::CropAlpha(p.Mask("LPocketBtn", "Maru128_00^s", c)), w / 2.0 - l * 0.42, h / 2.0 - l * 0.3, l * 0.84, l * 0.6);
        else
            Stretch(p, Fish(p, theme::Draw(c), i == 7), (w - l) / 2, (h - t - fin) / 2, l, t + fin);
        return true;
    }
    return false;
}

bool Draw(Pen& p, const std::string& g, const std::string& n) {
    const ArtKey& key = p.key;
    const auto square = [&](double side, double units) {
        p.New(side);
        p.k = side / units;
    };
    for (const Pic& i : Pics)
        if (g == i.group && n == i.piece) {
            square(key.Num("s", 40), 100);
            const Image pic = p.src.model(i.model);
            const double t = key.params.count("o") ? std::clamp(key.Num("t", 3), 1.0, 8.0) : 0;
            if (t > 0 && !pic.Empty()) { // a rim of colour o, t units wide (the Pages tile's book on the night disc)
                const Rgba o = key.Col("o", C(251, 243, 213));
                Image rim = pic;
                for (size_t q = 0; q + 3 < rim.rgba.size(); q += 4)
                    rim.rgba[q] = o.r, rim.rgba[q + 1] = o.g, rim.rgba[q + 2] = o.b;
                for (int d = 0; d < 16; ++d)
                    p.Put(rim, 50 + t * std::cos(d * 0.3926991), 50 + t * std::sin(d * 0.3926991), 100 - 2 * t);
            }
            p.Put(pic, 50, 50, 100 - 2 * t);
            return true;
        }
    if (g == "arrow") { // a chevron on a disc: dir l or r, c the disc, g the sign
        const double d = std::clamp(key.Num("d", 58), 16.0, 200.0);
        square(d, d);
        const Rgba disc = theme::Fill(key.Col("c", C(237, 154, 33))), ink = key.params.contains("g") ? theme::Draw(key.Col("g", White)) : White;
        const theme::Scope raw{0}; // both are final, the sign stays white on a coloured disc
        Image half = p.Mask("LDateArrowBtn", "ListArrowS^s", ink);
        half = half.Empty() ? half : draw::CropAlpha(half);
        if (half.Empty())
            return false;
        Image sign(half.w, half.h * 2); // the texture holds the upper half
        draw::Composite(sign, half, 0, 0);
        draw::Composite(sign, draw::FlipV(half), 0, half.h);
        if (key.Str("dir", "r") != "l") // it points left
            sign = draw::FlipH(sign);
        p.Disc(d / 2, d / 2, d * 0.76, disc);
        const double t = d / 48;
        for (const auto& [x, y] : {std::pair{0.0, 0.0}, {t, 0.0}, {-t, 0.0}, {0.0, t}, {0.0, -t}})
            p.Put(sign, d / 2 + x, d / 2 + y, d * 0.38);
        return true;
    }
    if (g == "today" && n == "wx") {
        const int type = key.parts.size() > 3 ? std::atoi(key.parts[3].c_str()) : -1;
        if (type < 0 || type > 7)
            return false;
        square(key.Num("s", 110), 100);
        Weather(p, type, key.Flag("n"));
        return true;
    }
    if (g == "day") {
        if (n == "bday") { // Today's birthday strip, one flat pink (yellow on the day itself): no line, no bunting
            const bool on = key.Flag("on");
            p.out = Image(std::clamp(key.Int("w", 540), 8, 1240), std::clamp(key.Int("h", 58), 8, 400));
            Plate(p.out, std::min(20.0, p.out.h / 2.0), 0, {}, on ? C(255, 226, 132) : C(248, 225, 215));
            return true;
        }
        if (n == "page") { // the passport's registration date
            square(key.Num("s", 34), 100);
            p.Put(p.Mask("LCatalogShoppingOnlineCatBtn", "IconCat_LimitedTime^s", C(90, 66, 38)), 50, 50, 88);
            return true;
        }
        if (n == "box") { // the Storage row of Pockets
            square(key.Num("s", 38), 100);
            p.Put(p.src.tex("LPostBtn", "Icon_Box^w"), 50, 50, 100);
            return true;
        }
        if (n == "miles" || n == "crit" || n == "list") { // cream marks on title pills: Nook Miles+, Critterpedia, Checklist
            square(key.Num("s", 34), 100);
            p.Put(n == "miles"  ? p.Mask("LShopSonkatsuCatBtn", "IconCatSpecial^s", Cream)
                  : n == "crit" ? p.Mask("LStorageCategory", "IconCatFishInsectDiveFish^s", Cream)
                                : p.Mask("BtnOpt_Root", "IconCatCheck_64^s", Cream),
                  50, 50, 100);
            return true;
        }
        if (n == "sun") {
            square(key.Num("s", 18), 100);
            p.Put(p.Mask("LRoomGuide", "IconCatTimeEdit^s", key.Col("c", Sun)), 50, 50, 100);
            return true;
        }
        if (n == "tick") { // 30 px of orange, 3 of cream ring, 2 of orange ring a side
            square(key.Num("d", 32), 40);
            const Rgba orange = C(232, 138, 45);
            p.Disc(20, 20, 40, orange);
            p.Disc(20, 20, 36, Cream);
            p.Disc(20, 20, 30, orange);
            p.Check(20, 20, 18, White);
            return true;
        }
        if (n == "open") { // the way into a sheet: a cream button with a tan rim
            square(key.Num("d", 34), 100);
            p.Disc(50, 50, 100, C(164, 140, 84));
            p.Disc(50, 50, 80, C(255, 250, 232));
            return true;
        }
        if (n == "plus") {
            square(key.Num("d", 32), 100);
            p.Disc(50, 50, 100, White);
            p.Sign(Plus, 50, 50, 54, key.Col("c", C(200, 122, 30)));
            return true;
        }
        return false;
    }
    if (g == "cal") {
        if (n == "page") {
            square(key.Num("s", 38), 100);
            p.Put(p.Mask("LCatalogShoppingOnlineCatBtn", "IconCat_LimitedTime^s", key.Col("c", Cream)), 50, 50, 96);
            return true;
        }
        if (n == "crit") { // the Pages tile's Critterpedia mark in c (ui/day/crit is cream only: it vanished by day)
            square(key.Num("s", 38), 100);
            p.Put(p.Mask("LStorageCategory", "IconCatFishInsectDiveFish^s", key.Col("c", Cream)), 50, 50, 100);
            return true;
        }
        if (n == "box") { // a chip: c in an edge of e, t px thick
            const int w = key.Int("w", 72), h = key.Int("h", 72);
            const double r = key.Num("r", 16), t = key.Num("t", 0);
            if (w < 4 || h < 4 || w <= 2 * t || h <= 2 * t)
                return false;
            p.out = Image(w, h);
            if (t > 0)
                draw::Paste(p.out, Round(p, w, h, r, key.Col("e", C(75, 67, 53))), 0, 0);
            draw::Paste(p.out, Round(p, w - 2 * t, h - 2 * t, std::max(1.0, r - t), key.Col("c", White)), t, t);
            return true;
        }
        // x, dash, cell and plate: acnh_ui_calendar.cpp
        return false;
    }
    if (g == "note") {
        if (n == "cap" || n == "down") { // a key: the face over a lip of 5 px; pressed, 4 px lower without it
            const int w = key.Int("w", 0), h = key.Int("h", 0);
            if (w <= 0 || h <= 8)
                return false;
            const double r = key.Num("r", 18);
            const Rgba face = key.Col("c", C(255, 253, 240));
            Image corner = p.src.tex("SwkbdBaseKeytop50on", "SwkbdCornerNmlLU^s");
            corner = corner.Empty() ? corner : draw::CropAlpha(corner);
            if (corner.Empty())
                return false;
            const int cr = std::max(1, static_cast<int>(std::lround(std::min({r, w / 2.0, (h - 5) / 2.0}))));
            corner = draw::Resize(corner, cr, cr);
            const auto box = [&](int bh, Rgba c) {
                c = theme::Draw(c);
                const theme::Scope raw{0};
                return draw::Win(corner, w, bh, c);
            };
            p.out = Image(w, h);
            if (n == "cap")
                draw::Paste(p.out, box(h - 4, key.Col("e", C(203, 188, 140))), 0, 4);
            draw::Paste(p.out, box(n == "cap" ? h - 5 : h - 4, face), 0, n == "cap" ? 0 : 4);
            return true;
        }
        if (n == "line") { // the writing line: a search field's underline
            const int w = key.Int("w", 740), h = key.Int("h", 3);
            const Image t = p.Mask("LMyDesignExchSearchSwkbdBtn", "SwkbdTextAreaUnderLine^s", key.Col("c", C(122, 106, 80)));
            if (t.Empty() || w < 12 || h < 1)
                return false;
            if (const int step = key.Int("step", 0), tw = key.Int("tw", 0); step > 0 && tw > 0 && w >= step) { // ticks as the design draws them: tw wide, h tall, one every step px
                p.out = Image(w, h);
                // the design's pitch is 61.4 px (its ticks sit at 61 122 183 245 307 368 429 491 553 from the rule's left)
                static constexpr int Extra[] = {0, 0, 0, 1, 2, 2, 2, 3, 4};
                for (int k = 1; k <= 9; ++k) {
                    const int x0 = k * step + Extra[k - 1];
                    if (x0 + tw >= w)
                        break;
                    draw::FillRect(p.out, x0, 0, x0 + tw, h, key.Col("c", C(201, 180, 131)));
                }
                return true;
            }
            if (const int step = key.Int("step", 0); step > 0 && w >= step) { // dotted rule: short ticks `step` apart (the to-do editor)
                const int on = key.Int("on", 22), lead = (step - on) / 2;
                const Image cap = draw::Crop(draw::CropAlpha(t), 0, 0, draw::CropAlpha(t).w / 2, draw::CropAlpha(t).h);
                const Image tick = draw::Pill(cap, on, h);
                p.out = Image(w, h);
                for (int x0 = lead; x0 + on <= w; x0 += step)
                    draw::Paste(p.out, tick, x0, 0);
                return true;
            }
            p.out = draw::Pill(draw::Crop(draw::CropAlpha(t), 0, 0, draw::CropAlpha(t).w / 2, draw::CropAlpha(t).h), w, h);
            return true;
        }
        const Rgba col = key.Col("c", Cream);
        if (!(n == "back" || n == "enter" || n == "shift" || n == "chev"))
            return false;
        square(key.Num("s", 40), 40);
        // "bin" stays drawn: every bin of the game is a piece of furniture and reads as something else at this size
        if (n == "back") { // a little bolder than the game's line, which is made for a bigger key
            const Image t = p.Mask("SwkbdBtnBS", "IcoBS_64^s", col);
            for (const auto& [dx, dy] : {std::pair{-0.4, -0.4}, {0.4, -0.4}, {-0.4, 0.4}, {0.4, 0.4}})
                p.Put(t, 20 + dx, 20 + dy, 38);
        } else if (n == "enter") {
            const Image t = p.Mask("LBoardToolUndoBtn", "BoardEditUndo^s", col);
            p.Put(t.Empty() ? t : draw::FlipV(t), 20, 20, 30);
        } else if (n == "shift") { // 0 off, 1 once, 2 held
            const int on = key.Int("n", 0);
            p.Put(on ? p.Mask("SwkbdBtnShift", "IcoShiftRev_64^s", col) : p.Mask("SwkbdBtnShift", "IcoShift_64^s", col), 20, on == 2 ? 17 : 20, on == 2 ? 30 : 34);
            if (on == 2)
                p.Sign(Dash, 20, 37, 18, col);
        } else { // more lines above (d=0) or below (d=1)
            if (key.Int("bare", 0)) { // the dark "v" alone, no disc (the "more notes" line)
                p.Bold(key.Num("d", 0) > 0 ? ChevDown : ChevUp, 20, 20, 26, 1.6, col);
            } else {
                p.Disc(20, 20, 38, key.Col("g", C(200, 122, 30)));
                p.Bold(key.Num("d", 0) > 0 ? ChevDown : ChevUp, 20, 20, 18, 1.2, Cream);
            }
        }
        return true;
    }
    if (g == "flow" && (n == "step" || n == "tick")) {
        square(key.Num("s", 42), 42);
        p.Disc(21, 21, 41, White);
        p.Disc(21, 21, 35, n == "tick" ? C(63, 158, 104) : C(189, 127, 54));
        if (n == "tick")
            p.Check(21, 21, 22, White);
        else
            p.Put(p.src.text("ui", std::to_string(std::clamp(key.Int("n", 1), 0, 99)), 40 * p.k, theme::Draw(White)), 21, 21, 24, 19);
        return true;
    }
    if (g == "coll" && n == "tab") {
        const char* pic = key.parts.size() > 3 ? TabPicture(key.parts[3]) : nullptr;
        if (!pic)
            return false;
        square(key.Num("s", 40), 100);
        p.Put(p.src.model(pic), 50, 50, 100);
        return true;
    }
    if (g == "map" && n == "zoomframe") { // a rim of b px with a round-cornered hole and the recipe card's shadow inside it
        // tall=H&top=T: the w x H frame as its top T rows over its bottom h-T-1 rows (the rows between repeat
        // row T-1, drawn stretched from it)
        const bool cut = key.params.contains("tall");
        const int w = key.Int("w", 784), h = key.Int(cut ? "tall" : "h", 766), b = std::clamp(key.Int("b", 6), 2, 40);
        const Image corner = p.src.tex("LRecipeBtn", "WorkBenchCardCornerR12Sh^s");
        if (corner.Empty() || w < 8 * b + 48 || h < 8 * b + 48 || w > 1240 || h > 1080)
            return false;
        const Rgba rim = theme::Draw(C(255, 248, 227));
        const Image outer = Round(p, w, h, b * 3.2, rim), hole = Round(p, w - 2 * b, h - 2 * b, 24, rim);
        if (outer.Empty() || hole.Empty())
            return false;
        Image lit;
        {
            const theme::Scope raw{0};
            lit = SoftBox(corner, 36, w - 2 * b, h - 2 * b, C(255, 255, 255));
        }
        p.out = Image(w, h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const bool in = x >= b && y >= b && x < w - b && y < h - b;
                const int open = in ? hole.At(x - b, y - b)[3] : 0, ring = outer.At(x, y)[3] * (255 - open) / 255;
                const double d = in ? 1 - lit.At(x - b, y - b)[3] / 255.0 : 0;
                const int sh = static_cast<int>(120 * d * d * d * open / 255), sum = ring + sh * (255 - ring) / 255;
                uint8_t* q = p.out.At(x, y);
                const auto mix = [&](int c, int s) { return static_cast<uint8_t>(sum ? (c * ring + s * (sum - ring)) / sum : c); };
                q[0] = mix(rim.r, 10), q[1] = mix(rim.g, 70), q[2] = mix(rim.b, 64), q[3] = static_cast<uint8_t>(sum);
            }
        if (!cut)
            return true;
        // one clear row last: a src_rect ending at 1.0 loses a row to float32
        const int top = key.Int("top", 0), bot = key.Int("h", 0) - top - 1, row = static_cast<int>(w) * 4;
        if (top < 1 || bot < 1 || top + bot > h)
            return false;
        for (int y = top; y < h - bot; ++y) // the rows left out must repeat row top-1, or the bands would not add up
            if (std::memcmp(p.out.At(0, y), p.out.At(0, top - 1), row) != 0)
                return false;
        Image bands(w, top + bot + 1);
        std::memcpy(bands.At(0, 0), p.out.At(0, 0), static_cast<size_t>(row) * top);
        std::memcpy(bands.At(0, top), p.out.At(0, h - bot), static_cast<size_t>(row) * bot);
        p.out = std::move(bands);
        return true;
    }
    if (g == "crit" && (n == "now" || n == "hours" || n == "shadow" || n == "card"))
        return Critter(p, n);
    if ((g == "crit" && (n == "rule" || n == "sel" || n == "ring" || n == "wx" || n == "sheet")) || (g == "coll" && (n == "cell" || n == "sel")))
        return Cells(p, g, n);
    if (g == "crit" && n == "no") {
        square(key.Num("s", 80), 80); // a badge in the corner, as on fake art: the weather under it stays readable
        p.Disc(65, 65, 30, Cream);
        p.Disc(65, 65, 25.5, C(216, 54, 42));
        p.Bold(Cross, 65, 65, 11.5, 1.2, White);
        return true;
    }
    if (g == "crit" && n == "pin") {
        square(key.Num("s", 34), 34);
        const Image t = p.src.tex("LMenuDeviceBtn", "DeviceIconMapPoint^_A"); // its left half
        if (t.Empty())
            return false;
        const Image pin = draw::MirrorH(t);
        const Rgba green = C(63, 154, 90);
        p.Disc(17, 17, 34, green);
        Image drawn = draw::Tint(pin, theme::Draw(Cream), theme::Draw(green));
        for (size_t i = 3; i < pin.rgba.size(); i += 4) // the tint takes the alpha from its colours
            drawn.rgba[i] = pin.rgba[i];
        p.Put(drawn, 17, 17, 22);
        return true;
    }
    if (g == "pockets" && n == "diy") {
        square(key.Num("s", 36), 100);
        p.Put(p.src.tex("LMenuDeviceBtn", "DeviceIconRecipe^x"), 50, 50, 100);
        return true;
    }
    const theme::Scope plain{g == "pockets" && (n == "ring" || n == "sel") ? 0 : theme::Mode()}; // the item dial keeps its colours
    if (g == "pockets" && n == "ring") { // the cream ring round the chosen item and the disc in it; rim 0 = one disc
        const double d = std::clamp(key.Num("d", 652), 16.0, 1024.0), rim = key.Num("rim", 8);
        square(d, d);
        const double c = d / 2; // drawn, not a 128 px disc blown up: the edge stays smooth at 652
        if (rim > 0)
            shape::Shape(p.out, 1, C(255, 241, 195), [c, d](double x, double y) { return shape::Circle(x, y, c, c, d / 2 - 2); });
        shape::Shape(p.out, 1, key.Col("c", C(90, 70, 48)),
                     [c, d, rim](double x, double y) { return shape::Circle(x, y, c, c, d / 2 - 2 - rim); });
        return true;
    }
    if (g == "pockets" && n == "sel") {
        const double d = key.Num("d", 136), r = std::floor(d * 0.375);
        square(d, d);
        draw::PasteC(p.out, Hoop(p, 2 * r, 2 * r, r, key.Num("w", 4), C(75, 67, 53)), d / 2, d / 2);
        return true;
    }
    if (g == "pockets" && n == "close") {
        const double d = std::clamp(key.Int("d", 84), 24, 256);
        square(d, d);
        const double c = d / 2, r = c - 6, y = c - 2;
        const Image t = p.src.tex("LPocketBtn", "Maru128_00^s");
        p.Put(t.Empty() ? t : draw::Tint(t, {0, 0, 0, 0}, {0, 0, 0, 64}), c, y + 4, 2 * r);
        p.Disc(c, y, 2 * r, C(255, 241, 195));
        p.Disc(c, y, 2 * r - 8, C(255, 251, 232));
        p.Bold(Cross, c, y, r * 0.74, r * 0.06, C(90, 70, 48));
        return true;
    }
    return false;
}

} // namespace

bool Build(const Source& src, const ArtKey& key, const std::string& group, const std::string& piece, Image& out) {
    Image o;
    Pen p{src, key, o, 1};
    if (!Draw(p, group, piece) || !p.ok || o.Empty())
        return false;
    out = std::move(o);
    return true;
}

Image Mark(const Source& src, int id, double s, Rgba c) {
    struct Def {
        int id;
        const char *layout, *tex;
        char32_t sign;
    };
    static constexpr Def defs[] = {
        {1, "KitchenInfo", "IconCatDessert^s", 0},
        {2, "LConstructionPortfolioCategory", "IconCatBuilding^s", 0}, // a shop
        {4, "LMenuDeviceBtn", "DeviceIconMapPoint^_A", 0}, // its left half
        {5, "ConstructionPortfolioWherearenInspectLoad", "IconCatHome^s", 0},
        {6, nullptr, nullptr, 0xE21A}, // speech bubble
        {7, nullptr, nullptr, 0xE210}, // flag
        {8, "LPostCategory", "IconCatResidents^s", 0},
        {9, nullptr, nullptr, 0xE25D}, // a shirt on its stand
        {10, "LCatalogShoppingOnlineCatBtn", "IconCat_Poster^s", 0},
        {11, "BtnOpt_Root", "IconCatCheck_64^s", 0},
        {12, "LMenuDeviceBtn", "DeviceIconShopLeaf^s", 0},
        {15, "Audio", "IconCatMusic^s", 0},
        {16, nullptr, nullptr, 0xE253}, // book
        {17, "Catalog", "IconCatClothes^s", 0},
        {18, "LClosetBtn", "InteriorPocketMark^s", 0},             // your pockets
        {19, "LMyDesignCategory", "IconCatPro^s", 0},              // custom designs
        {20, "LDIYCategory", "IconCatCanMake^s", 0},               // remakes
        {21, "LPostCategory", "IconCatPresent^s", 0},              // prizes
        {22, "LoadGoOut", "IconArrival^s", 0},                     // flights
        {23, "LCatalogShoppingACatBtn", "IconCatGoods^s", 0},      // coffee
        {24, "LAddresseeFriendBtn", "ProfileIconIsland^s", 0},     // islands
        {25, "LHotelRoomPhoto", "IconNoPhoto^s", 0},               // photos
        {26, "LTimeBar", "TimeEditorIcon00^s", 0},                 // night
        {27, "LDIYCategory", "IconCatFavorite^s", 0},              // wishes
        {28, "LBookCatBtnS_00", "IconCatFish^s", 0},               // fish
        {29, "LCatalogShoppingOnlineCatBtn", "IconCat_LimitedTime^s", 0}, // a date
        {30, "HotelCatalog", "IconHotelTicket^s", 0},              // tickets
    };
    const theme::Scope raw{0}; // `c` is final
    for (const Def& d : defs) {
        if (d.id != id)
            continue;
        Image t;
        if (d.sign) {
            std::string sign;
            AppendUtf8(sign, d.sign);
            t = src.text("parkext", sign, s * 1.4, c);
        } else {
            t = src.tex(d.layout, d.tex);
            if (id == 4 && !t.Empty()) {
                t = draw::MirrorH(t);
                for (size_t i = 0; i + 3 < t.rgba.size(); i += 4) // a hole where the light is, as the drawn one
                    t.rgba[i + 3] = static_cast<uint8_t>(t.rgba[i + 3] * (255 - t.rgba[i]) / 255);
            }
            if (!t.Empty())
                t = draw::MaskTint(t, c);
        }
        t = t.Empty() ? t : draw::CropAlpha(t);
        if (id == 10 && !t.Empty()) { // the poster is a solid sheet with the face cut out: a frame with a light face in it
            const int b = std::max(2, t.w / 13);
            for (int y = b; y < t.h - b; ++y)
                for (int x = b; x < t.w - b; ++x) {
                    uint8_t* q = t.At(x, y);
                    q[0] = c.r, q[1] = c.g, q[2] = c.b, q[3] = static_cast<uint8_t>(255 - q[3]);
                }
        }
        return t.Empty() ? Image{} : draw::Fit(t, s, s);
    }
    return {};
}

bool Pushpin(const Source& src, Image& out, double x, double y, double s, Rgba c, bool shadow) {
    Image pin = src.tex("LBoardMsgInfoBtn", "BoardPinBase^t"); // red is the light at its rim
    const Image shade = src.tex("LBoardMsgInfoBtn", "BoardPinSdw^s"), light = src.tex("LBoardMsgInfoBtn", "BoardPinLight^s");
    if (pin.Empty() || shade.Empty() || light.Empty())
        return false;
    const theme::Scope raw{0};
    const int n = static_cast<int>(std::lround(s));
    if (shadow) {
        const int m = static_cast<int>(std::lround(s * 1.2));
        draw::Paste(out, draw::Resize(draw::MaskTint(shade, {120, 96, 60, 210}), m, m), x + s * 0.06 - (m - s) / 2, y + s * 0.18 - (m - s) / 2);
    }
    for (size_t i = 0; i + 3 < pin.rgba.size(); i += 4) {
        const Rgba q = draw::Mix(c, C(255, 255, 255), pin.rgba[i] / 255.0f * 0.3f);
        pin.rgba[i] = q.r, pin.rgba[i + 1] = q.g, pin.rgba[i + 2] = q.b;
    }
    draw::Paste(out, draw::Resize(pin, n, n), x, y);
    const int l = std::max(2, static_cast<int>(std::lround(s * 0.62)));
    draw::Paste(out, draw::Resize(draw::MaskTint(light, {255, 255, 255, 190}), l, l), x + s * 0.36 - l / 2.0, y + s * 0.32 - l / 2.0);
    return true;
}

Image RibbonTail(const Source& src, int w, int h, Rgba c) {
    const Image t = src.tex("CameraGuide", "CornerRibbonSimple^s");
    if (t.Empty())
        return {};
    const theme::Scope raw{0};
    const Image ink = draw::CropAlpha(t);
    return draw::MaskTint(draw::Resize(draw::Crop(ink, 0, 0, std::min(ink.w, ink.h * w / h), ink.h), w, h), c);
}

void CardShadow(const Source& src, Image& out, double x, double y, double w, double h, double r, double blur, Rgba c) {
    const Image t = src.tex("LRecipeBtn", "WorkBenchCardCornerR12Sh^s");
    if (t.Empty())
        return;
    const theme::Scope raw{0};
    const int s = static_cast<int>(std::lround(std::max(2 * blur, r + blur)));
    draw::Paste(out, SoftBox(t, s, w + 2 * blur, h + 2 * blur, c), x - blur, y - blur);
}

Image NewFlag(const Source& src, const Image& text, Rgba c) {
    const Image l = src.tex("LCmnNew", "WorkBenchNewBaseL^s"), r = src.tex("LCmnNew", "WorkBenchNewBaseR^s");
    if (l.Empty() || r.Empty())
        return {};
    const theme::Scope raw{0};
    const int h = text.h + 16;
    const auto part = [&](const Image& t) {
        const Image ink = draw::CropAlpha(t);
        return draw::MaskTint(draw::Resize(ink, std::max(1, ink.w * h / ink.h), h), c);
    };
    const Image a = part(l), b = part(r);
    const int in = a.w / 3, mid = std::max(0, text.w + in + 4 - a.w), w = a.w + mid + b.w;
    Image o(w, h);
    draw::Paste(o, a, 0, 0);
    if (mid > 0)
        draw::Paste(o, draw::Resize(draw::Crop(a, a.w - 2, 0, a.w, h), mid, h), a.w, 0);
    draw::Paste(o, b, a.w + mid, 0);
    draw::PasteC(o, text, in + 2 + text.w / 2.0, h / 2.0);
    return o;
}

Image Dashes(const Source& src, int len, int thick, int step, Rgba c) {
    const theme::Scope raw{0};
    const ArtKey none;
    Image o;
    Pen p{src, none, o, 1};
    return DotLine(p, len, thick, step, true, c);
}

bool Stitch(const Source& src, Image& out, double x0, double y0, double x1, double y1, double r, double sw, double on, double off, Rgba c) {
    Image t = src.tex("KitchenInfo", "WorkBenchDotLineBold^s");
    if (t.Empty())
        return false;
    const theme::Scope raw{0};
    t = draw::CropAlpha(t, 140);
    t = draw::CropAlpha(draw::Crop(t, 0, 0, std::max(1, t.w / 5), t.h), 140);
    const double w = x1 - x0 - 2 * r, h = y1 - y0 - 2 * r, q = 1.5707963 * r, side[] = {w, h, w, h}, total = 2 * (w + h) + 4 * q;
    const int n = std::max(1, static_cast<int>(std::lround(total / (on + off))));
    const double step = total / n, half = sw / 2 + 0.5, cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
    const auto ink = [&](double u, double v) { // the dash's cover, u and v 0 to 1 along and across it
        const double tx = std::clamp(u * t.w - 0.5, 0.0, t.w - 1.0), ty = std::clamp(v * t.h - 0.5, 0.0, t.h - 1.0);
        const int ix = std::min(static_cast<int>(tx), t.w - 2), iy = std::min(static_cast<int>(ty), t.h - 2);
        const double fx = tx - ix, fy = ty - iy;
        return ((t.At(ix, iy)[3] * (1 - fx) + t.At(ix + 1, iy)[3] * fx) * (1 - fy) + (t.At(ix, iy + 1)[3] * (1 - fx) + t.At(ix + 1, iy + 1)[3] * fx) * fy) / 255;
    };
    if (t.w < 2 || t.h < 2)
        return false;
    Image seam(out.w, out.h);
    for (int y = std::max(0, static_cast<int>(y0 - half)); y < std::min<int>(out.h, static_cast<int>(y1 + half) + 1); ++y)
        for (int x = std::max(0, static_cast<int>(x0 - half)); x < std::min<int>(out.w, static_cast<int>(x1 + half) + 1); ++x) {
            double dx = x + 0.5 - cx, dy = y + 0.5 - cy; // turned until the edge it is nearest to lies on top
            const double d = shape::Box(x + 0.5, y + 0.5, x0, y0, x1, y1, r);
            if (std::abs(d) > half)
                continue;
            double s = 0, hw = w / 2, hh = h / 2;
            for (int e = 0; e < 4; ++e) {
                if (dy <= -hh && dx >= -hw && dx < hw) { // the straight part
                    s += dx + hw;
                    break;
                }
                if (dx >= hw && dy < -hh) { // the corner after it
                    s += 2 * hw + r * std::atan2(dx - hw, -(dy + hh));
                    break;
                }
                s += side[e] + q;
                const double nx = dy, ny = -dx;
                dx = nx, dy = ny;
                std::swap(hw, hh);
            }
            const double u = (std::fmod(s, step) - (step - on) / 2) / on, v = (d + sw / 2) / sw;
            const double cover = std::clamp(0.5 + sw / 2 - std::abs(d), 0.0, 1.0) * std::clamp(0.5 + on * (0.5 - std::abs(u - 0.5)), 0.0, 1.0);
            uint8_t* o = seam.At(x, y);
            o[0] = c.r, o[1] = c.g, o[2] = c.b, o[3] = static_cast<uint8_t>(std::lround(c.a * ink(u, v) * cover));
        }
    draw::Composite(out, seam, 0, 0);
    return true;
}

bool IsPicture(std::string_view g, std::string_view n) {
    for (const Pic& i : Pics)
        if (g == i.group && n == i.piece)
            return true;
    return (g == "cal" && (n == "page" || n == "crit")) || (g == "coll" && n == "tab") || (g == "pockets" && n == "diy") ||
           (g == "day" && (n == "miles" || n == "crit" || n == "list" || n == "box"));
}

} // namespace acnh::gameicons
