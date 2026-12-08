// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_ribbon.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <utility>
#include <mutex>
#include <vector>

#include "acnh_draw.h"
#include "acnh_romfs.h"
#include "acnh_tex.h"
#include "acnh_ui_art.h"
#include "acnh_ui_prims.h"
#include "acnh_ui_theme.h"

namespace acnh::ribbon {
namespace {

// Gold is left out: next to the board's own yellow (Default) it reads the same.
constexpr std::array<Preset, Count> Presets{{
    {"default", "Default", nullptr},
    {"cottage", "Cottage", "LightGreen"},
    {"forest", "Forest", "Green"},
    {"tropical", "Tropical", "Mint"},
    {"ocean", "Ocean", "Blue"},
    {"winter", "Winter", "LightBlue"},
    {"starry", "Starry", "Navy"},
    {"fairy", "Fairy", "Purple"},
    {"blossom", "Blossom", "Pink"},
    {"coral", "Coral", "Red"},
    {"autumn", "Autumn", "Orange"},
    {"rustic", "Rustic", "Brown"},
    {"neutral", "Neutral", "White"},
    {"city", "City", "Gray"},
    {"spooky", "Spooky", "Black"},
}};

constexpr Rgba Body{0xff, 0xec, 0x4c, 255}; // the map banner's body (acnh_ui_pages.cpp mapui/banner)
constexpr Rgba EndDark{0x6d, 0x4e, 0x11, 0}, EndLight{0xff, 0xcf, 0x11, 255}; // mapui/bannerend
constexpr Rgba Ink{0x3a, 0x2b, 0x18, 255}, Cream{0xff, 0xfb, 0xe9, 255};
constexpr Rgba Gold{0xf2, 0xc2, 0x30, 255};

// Hue, saturation, value on Pillow's 0-255 scale (Image.convert("HSV")).
struct Hsv {
    double h, s, v;
};
Hsv ToHsv(double r, double g, double b) {
    const double mx = std::max({r, g, b}), mn = std::min({r, g, b});
    Hsv o{0, mx > 0 ? (mx - mn) / mx * 255.0 : 0, mx};
    if (mx > mn) {
        const double d = mx - mn;
        double h = mx == r ? (g - b) / d : mx == g ? 2.0 + (b - r) / d : 4.0 + (r - g) / d;
        h = std::fmod(h / 6.0 + 1.0, 1.0);
        o.h = h * 255.0;
    }
    return o;
}
void FromHsv(Hsv c, uint8_t* p) {
    const double h = std::fmod(c.h / 255.0, 1.0) * 6.0, s = std::clamp(c.s, 0.0, 255.0) / 255.0,
                 v = std::clamp(c.v, 0.0, 255.0);
    const int i = static_cast<int>(std::floor(h)) % 6;
    const double f = h - std::floor(h), a = v * (1 - s), b = v * (1 - s * f), d = v * (1 - s * (1 - f));
    double r = v, g = d, bl = a;
    switch (i) {
    case 1: r = b, g = v, bl = a; break;
    case 2: r = a, g = v, bl = d; break;
    case 3: r = a, g = b, bl = v; break;
    case 4: r = d, g = a, bl = v; break;
    case 5: r = v, g = a, bl = b; break;
    default: break;
    }
    p[0] = static_cast<uint8_t>(std::lround(r));
    p[1] = static_cast<uint8_t>(std::lround(g));
    p[2] = static_cast<uint8_t>(std::lround(bl));
}
bool IsRibbon(const Hsv& c) {
    return c.h >= 8 && c.h <= 54 && c.s > 60;
}

double Lum(Rgba c) {
    const auto f = [](uint8_t v) {
        const double x = v / 255.0;
        return x <= 0.03928 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b);
}

/// The recolour of one pixel (rgb in place), the ribbon's own pixels only.
struct Recolour {
    Hsv to{};      ///< the paper
    Hsv from{};    ///< the body before
    double k = 1;  ///< darkening
    bool on = false;
    void Apply(uint8_t* p) const {
        if (!on || !p[3])
            return;
        const Hsv c = ToHsv(p[0], p[1], p[2]);
        if (!IsRibbon(c))
            return;
        FromHsv({to.h, c.s * to.s / std::max(from.s, 1.0), c.v * to.v / std::max(from.v, 1.0) * k}, p);
    }
};

struct Entry {
    bool done = false;
    Look look;
    Recolour rc;
};
std::mutex g_mutex;
std::array<Entry, Count> g_table;

Image PaperIcon(Romfs& romfs, const char* paper) {
    const auto arc = romfs.Model(std::string{"Layout_MenuIcon_WPaper"} + paper);
    if (!arc)
        return {};
    for (const auto& [name, bytes] : arc->members) {
        Image img;
        if (BfresBntxDecode(bytes, {}, img))
            return img;
    }
    return {};
}

Entry Compute(Romfs* romfs, int k) {
    Entry e;
    const Preset& p = Presets[k];
    e.look.body = Body;
    Image icon;
    if (p.paper && romfs)
        icon = PaperIcon(*romfs, p.paper);
    const Rgba paper = icon.Empty() ? Rgba{0, 0, 0, 0} : SamplePaper(icon);
    if (paper.a) {
        e.look.sampled = true;
        e.look.paper = paper;
        e.rc.on = true;
        e.rc.to = ToHsv(paper.r, paper.g, paper.b);
        e.rc.from = ToHsv(Body.r, Body.g, Body.b);
    }
    const auto body = [&] {
        uint8_t px[4]{Body.r, Body.g, Body.b, 255};
        e.rc.Apply(px);
        return Rgba{px[0], px[1], px[2], 255};
    };
    Rgba b = body();
    bool cream = Contrast(Cream, b) > Contrast(Ink, b);
    double cr = Contrast(cream ? Cream : Ink, b);
    while (e.rc.on && cr < 4.5 && e.rc.k > 0.7 + 1e-9) { // a mid colour (the navy paper): a step darker, hue kept
        e.rc.k -= 0.03;
        b = body();
        cream = true;
        cr = Contrast(Cream, b);
    }
    e.look.body = b;
    e.look.cream = cream;
    e.look.darker = 1.0 - e.rc.k;
    e.look.contrast = cr;
    e.done = true;
    return e;
}

/// A copy: the art thread and the publisher both ask. A paper that could not be read is tried again a few hundred
/// times (the romfs may not be open yet), then Default's yellow stays.
Entry EntryOf(Romfs* romfs, int k) {
    k = k >= 0 && k < Count ? k : 0;
    static std::array<int, Count> tries{};
    std::scoped_lock lock{g_mutex};
    if (!g_table[k].done || (!g_table[k].look.sampled && Presets[k].paper && romfs && tries[k] < 300)) {
        if (romfs)
            ++tries[k];
        g_table[k] = Compute(romfs, k);
    }
    return g_table[k];
}

/// Coverage of a rounded box of w x h, radius r, at the pixel centre (x, y).
double BoxCov(double x, double y, double w, double h, double r) {
    const double qx = std::abs(x - w / 2) - (w / 2 - r), qy = std::abs(y - h / 2) - (h / 2 - r);
    const double d = std::hypot(std::max(qx, 0.0), std::max(qy, 0.0)) + std::min(std::max(qx, qy), 0.0) - r;
    return std::clamp(0.5 - d, 0.0, 1.0);
}

} // namespace

const Preset& At(int k) {
    return Presets[k >= 0 && k < Count ? k : 0];
}

double Contrast(Rgba a, Rgba b) {
    const double la = Lum(a), lb = Lum(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

Rgba SamplePaper(const Image& icon) {
    if (icon.Empty())
        return {0, 0, 0, 0};
    const double sx = icon.w / 128.0, sy = icon.h / 128.0;
    const int y0 = static_cast<int>(44 * sy), y1 = static_cast<int>(80 * sy);
    const int x0 = static_cast<int>(30 * sx), x1 = static_cast<int>(62 * sx);
    std::vector<std::array<int, 3>> px;
    for (int y = y0; y < std::min(y1, icon.h); ++y)
        for (int x = x0; x < std::min(x1, icon.w); ++x) {
            const uint8_t* p = &icon.rgba[(static_cast<size_t>(y) * icon.w + x) * 4];
            if (p[3] > 240)
                px.push_back({p[0], p[1], p[2]});
        }
    if (px.empty())
        return {0, 0, 0, 0};
    // numpy percentile (linear) of the brightness sums, then the median of what lies strictly between
    std::vector<double> l;
    l.reserve(px.size());
    for (const auto& c : px)
        l.push_back(c[0] + c[1] + c[2]);
    std::vector<double> s = l;
    std::sort(s.begin(), s.end());
    const auto pct = [&](double q) {
        const double at = q / 100.0 * (s.size() - 1);
        const size_t i = static_cast<size_t>(std::floor(at));
        const size_t j = std::min(i + 1, s.size() - 1);
        return s[i] + (s[j] - s[i]) * (at - i);
    };
    const double lo = pct(30), hi = pct(85);
    std::array<std::vector<int>, 3> ch;
    for (size_t i = 0; i < px.size(); ++i)
        if (l[i] > lo && l[i] < hi)
            for (int c = 0; c < 3; ++c)
                ch[c].push_back(px[i][c]);
    if (ch[0].empty())
        return {0, 0, 0, 0};
    uint8_t out[3];
    for (int c = 0; c < 3; ++c) {
        auto& v = ch[c];
        std::sort(v.begin(), v.end());
        const size_t n = v.size();
        const double m = n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2.0;
        out[c] = static_cast<uint8_t>(m); // numpy median then astype(int): truncated
    }
    return {out[0], out[1], out[2], 255};
}

Look LookOf(Romfs* romfs, int k) {
    return EntryOf(romfs, k).look;
}

int BandWidth(int64_t name_w) {
    // the map banner's buckets (manifest ui.wb.island_name_w.44.*): le 114.29, then every 57.14 up to 457.14
    static constexpr std::array<int, 8> body{230, 260, 300, 340, 380, 410, 450, 450};
    int b = 0;
    while (b < 7 && name_w > 114.29 + 57.142857 * b)
        ++b;
    return body[b] + 76;
}

std::string BandKey(int pick, int64_t name_w) {
    return std::string{"module:acnh/ui/ribbon/band?k="} + At(pick).key + "&w=" + std::to_string(BandWidth(name_w));
}

namespace {
/// x1000 value at age along (frame, value) keys of 30 fps frames, linear between them, the last value after.
int Keys(uint64_t age_ms, std::initializer_list<std::pair<double, int>> keys) {
    const double f = static_cast<double>(age_ms) * 30.0 / 1000.0;
    auto prev = *keys.begin();
    for (const auto& k : keys) {
        if (f <= k.first) {
            if (k.first <= prev.first)
                return k.second;
            const double t = (f - prev.first) / (k.first - prev.first);
            return static_cast<int>(std::lround(prev.second + (k.second - prev.second) * t));
        }
        prev = k;
    }
    return prev.second;
}
} // namespace

int SheetScale(uint64_t age_ms) {
    return Keys(age_ms, {{0, 944}, {5, 1030}, {8, 1000}});
}
bool SheetShown(uint64_t age_ms) {
    return age_ms * 30 >= 1000;
}
int Dip(uint64_t age_ms) {
    return Keys(age_ms, {{0, 1000}, {2, 900}, {4, 962}, {6, 1000}});
}

namespace {
std::mutex colour_mu;
Rgba colour = NoColour;
bool colour_cream = false;
} // namespace

void SetColour(Rgba body, bool cream) {
    std::lock_guard lk{colour_mu};
    colour = body;
    colour_cream = cream;
}

uint64_t ColourKey() {
    std::lock_guard lk{colour_mu};
    return (uint64_t(colour.r) << 32) | (uint64_t(colour.g) << 24) | (uint64_t(colour.b) << 16) |
           (uint64_t(colour.a) << 8) | uint64_t(colour_cream);
}

bool State::Action(std::string_view n, int64_t a) {
    if (n == "rib_open") {
        open = true;
        return true;
    }
    if (n == "rib_close") {
        open = false;
        return true;
    }
    if (n == "rib_toggle") {
        open = !open;
        return true;
    }
    if (n == "rib_pick") {
        if (a < 0 || a >= Count || !loaded)
            return false;
        if (pick != a)
            ++seq;
        pick = static_cast<int>(a);
        return true;
    }
    return false;
}

bool Build(Art& art, const ArtKey& key, const std::string& piece, Image& out) {
    int k = 0;
    const std::string want = key.Str("k", "default");
    for (int i = 0; i < Count; ++i)
        if (want == Presets[i].key)
            k = i;
    if (piece == "band") {
        const int w = std::clamp(key.Int("w", 306), 140, 1200);
        Image band{w, Height};
        const Image e = draw::CropAlpha(draw::Tint(art.Tex("MenuMapFull", "MapFullBase^t"), EndDark, EndLight));
        if (e.Empty())
            return false;
        const Image end = draw::Resize(e, static_cast<int>(std::lround(e.w * 92.0 / e.h)), 92);
        const Image flip = draw::FlipH(end);
        // the map's banner as Home lays it: shadow ends (the end times #406d4e11) 10 px down, the ends 6 px down,
        // the body 76 high over them, inset 38 px
        const auto shadow = [](const Image& src) {
            Image s = src;
            for (size_t i = 0; i + 3 < s.rgba.size(); i += 4) {
                s.rgba[i] = static_cast<uint8_t>(s.rgba[i] * 0x6d / 255);
                s.rgba[i + 1] = static_cast<uint8_t>(s.rgba[i + 1] * 0x4e / 255);
                s.rgba[i + 2] = static_cast<uint8_t>(s.rgba[i + 2] * 0x11 / 255);
                s.rgba[i + 3] = static_cast<uint8_t>(s.rgba[i + 3] * 0x40 / 255);
            }
            return s;
        };
        draw::Composite(band, shadow(end), 0, 10);
        draw::Composite(band, end, 0, 6);
        draw::Composite(band, shadow(flip), w - flip.w, 10);
        draw::Composite(band, flip, w - flip.w, 6);
        draw::Composite(band, ui::Card(art, w - 76, 76, Body, 12), 38, 0);
        const Entry en = EntryOf(&art.Rom(), k);
        for (size_t i = 0; i + 3 < band.rgba.size(); i += 4)
            en.rc.Apply(&band.rgba[i]);
        out = std::move(band);
        return true;
    }
    if (piece == "paper") {
        const char* paper = Presets[k].paper ? Presets[k].paper : "Yellow"; // Default: the yellow paper
        const Image icon = art.ModelIcon(std::string{"Layout_MenuIcon_WPaper"} + paper);
        if (icon.Empty())
            return false;
        const double s = std::clamp(key.Num("s", 76), 8.0, 256.0);
        out = draw::Fit(draw::CropAlpha(icon), s, s);
        return true;
    }
    if (piece == "ring") { // r3's menu cursor: 4 px gold, radius 22 outside and 18 inside, 4 px off the tile
        const double w = std::clamp(key.Num("w", 120), 8.0, 1200.0), h = std::clamp(key.Num("h", 120), 8.0, 1200.0);
        const int W = static_cast<int>(std::lround(w)) + 8, H = static_cast<int>(std::lround(h)) + 8;
        out = Image{W, H};
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const double a = BoxCov(x + 0.5, y + 0.5, W, H, 22) * (1 - BoxCov(x + 0.5 - 4, y + 0.5 - 4, W - 8, H - 8, 18));
                if (a <= 0)
                    continue;
                uint8_t* p = out.At(x, y);
                p[0] = Gold.r, p[1] = Gold.g, p[2] = Gold.b, p[3] = static_cast<uint8_t>(std::lround(255 * a));
            }
        return true;
    }
    return false;
}

} // namespace acnh::ribbon

namespace acnh {
namespace {
int FaceWidth(int name_w10) {
    const int name7 = name_w10 * 7 / 10;
    const int face = std::max(240, (name7 + 80 + 39) / 40 * 40);
    return std::min(face, RibbonCanvasW - 88);
}
std::string Key(int face, const std::string& hex) {
    return "module:acnh/ui/v5/ribbon?w=" + std::to_string(face) + "&c=" + hex;
}
} // namespace

void RibbonRecolour(Image& img, Rgba from, Rgba to) {
    if (from.r == to.r && from.g == to.g && from.b == to.b)
        return;
    ribbon::Recolour rc;
    rc.on = true;
    rc.from = ribbon::ToHsv(from.r, from.g, from.b);
    rc.to = ribbon::ToHsv(to.r, to.g, to.b);
    for (size_t i = 0; i + 3 < img.rgba.size(); i += 4)
        rc.Apply(&img.rgba[i]);
}

std::string RibbonDefaultKey() {
    return Key(400, RibbonYellow);
}

void PublishRibbon(const std::string& island, int name_w10,
                   const std::function<void(const char*, const std::string&)>& text,
                   const std::function<void(const char*, int64_t)>& integer) {
    Rgba c;
    bool cream;
    {
        std::lock_guard lk{ribbon::colour_mu};
        c = ribbon::colour;
        cream = ribbon::colour_cream;
    }
    std::string hex = RibbonYellow;
    if (c.a) {
        char b[8];
        std::snprintf(b, sizeof b, "%02x%02x%02x", c.r, c.g, c.b);
        hex = b;
    }
    const int face = island.empty() ? 400 : FaceWidth(name_w10);
    text("rib.src", Key(face, hex));
    integer("rib.w", face + 88);
    // home14b (r5 M5): the dark and black looks (theme Active 1 / 2) dim the ribbon to an olive the brown name
    // reads on at about 2:1, so the name goes in cream there
    const int look = theme::Active();
    integer("rib.ink", (c.a && cream) || look == 1 || look == 2 ? 1 : 0);
}
} // namespace acnh
