// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_ui_theme.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "acnh_game_icons.h"
#include "acnh_ui_art.h"
#include "core/mods/dsmod_module_abi.h"

namespace acnh::theme {
namespace {

thread_local int t_mode = 0;
// C2 (owner pick A63, "Use C2"): the light theme at night (game hours 19-4). Built as the dark look (t_mode 1, so every
// rule that tells light from night keeps working), with its own colours: the light paper times the night paper tint
// (context/mocks/tod-mock.py night-c2: fefbea -> 3b3872), the wall 1c2148, inks fff6dc / c8cdf0 / ffe07a.
thread_local bool t_c2 = false;
std::atomic<int> g_active{0};
// not 0: after a module restart the runtime still has the old pictures of "ui/th"
std::atomic<int> g_seq{static_cast<int>(std::chrono::steady_clock::now().time_since_epoch().count() / 1000000 & 0x7fffff)};
std::atomic<void (*)(void*, const char*, const char*)> g_publish{nullptr};

constexpr Rgba H(uint32_t v) {
    return {static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v), 255};
}
constexpr uint32_t Num(Rgba c) {
    return static_cast<uint32_t>(c.r) << 16 | static_cast<uint32_t>(c.g) << 8 | c.b;
}
double Lum(Rgba c) {
    return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b;
}
int Chroma(Rgba c) {
    return std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b});
}
Rgba Lerp(Rgba a, Rgba b, double t) {
    const auto f = [t](int x, int y) { return static_cast<uint8_t>(std::lround(x + (y - x) * t)); };
    return {f(a.r, b.r), f(a.g, b.g), f(a.b, b.b), a.a};
}

/// The drawn palette (companion v3 mocks): surface colour -> dark, AMOLED.
struct Pair {
    uint32_t light, dark, amoled;
};
constexpr Pair Surfaces[] = {
    {0xeedfb4, 0x1d2a33, 0x000000}, {0xfff1c3, 0x1d2a33, 0x000000}, // the page
    {0xe2cca0, 0x3a4f5b, 0x4a4536}, {0xe2d3a6, 0x3a4f5b, 0x4a4536}, // edges
    {0xfdfbeb, 0x2b3c47, 0x000000}, {0xfffbe8, 0x2b3c47, 0x000000}, {0xfefbea, 0x2b3c47, 0x000000},
    {0xe5edd5, 0x3b5a55, 0x16352b}, {0xe4edd2, 0x3b5a55, 0x16352b}, // header pills
    {0xf6ecd2, 0x354853, 0x15130e}, {0xf7eed4, 0x354853, 0x15130e}, // rows, chips
    {0xebdfc7, 0x425663, 0x1d1b15}, {0xeadebc, 0x425663, 0x1d1b15}, {0xbfae88, 0x7a8f98, 0x6f674f}, // badges
    {0xd1dafc, 0x3a4672, 0x11163a},                                 // quest bubbles
    {0xf5eecb, 0x263641, 0x000000}, {0xbeb184, 0x4c6370, 0x4a4536}, // book paper and grid
    {0xf9f2d4, 0x2d3f4a, 0x000000}, {0xfbf5b9, 0x5d6240, 0x3d3a17}, // book cells
    {0xe6d8b8, 0x44545c, 0x2a271e}, {0xcbb98c, 0x5a717d, 0x5c553f}, // tracks, lines
    {0xf8f8d1, 0x2d463f, 0x000000},                                 // passport
    {0x2b8a63, 0x2b6a51, 0x0c2c20},                                 // clock card
    {0x2f7a5e, 0x2f7a5e, 0x1d5c45}, {0xc87a1e, 0x9a5c16, 0x7a4d1c}, // capsules
    {0xbd7f36, 0x9a6426, 0x7a4d1c}, {0x4154df, 0x4150c9, 0x1a2273}, {0x3d49d6, 0x4150c9, 0x1a2273},
    {0xfde0d6, 0x5a3440, 0x24090f}, {0xfbdcd8, 0x5a3440, 0x24090f}, {0xf0b2a6, 0xb06a78, 0xa5485c}, // birthday
    {0x4ba482, 0x4ba482, 0x3f8f70},                                 // the green of bars and marks
    {0x58aa8b, 0x58aa8b, 0x4a9579},                                 // the turnip price bars, 4.9:1 under the ink
    {0xffe284, 0x6a5420, 0x33270a}, {0xecac2c, 0xc79a3a, 0xa37a22}, // ... today
    {0xd45b26, 0xaa491f, 0x903e1a}, {0xf5d35c, 0xf5d35c, 0xf5d35c}, // the chosen orange and yellow
    {0xeee2c0, 0x141d24, 0x0c0c0b}, {0xcdb688, 0x3f5462, 0x3c382c},                                 // dock
    {0xb8a56c, 0x8a9fa8, 0x686868},                                 // stitched seam of a section box (3:1 on its ground)
};

struct Stop {
    double y;
    uint32_t dark, amoled;
};
bool OneOfNum(uint32_t v, std::initializer_list<uint32_t> list) {
    return std::find(list.begin(), list.end(), v) != list.end();
}

constexpr Stop Ramp[] = {{252, 0x2b3c47, 0x000000}, {236, 0x354853, 0x15130e}, {222, 0x425663, 0x1d1b15},
                         {205, 0x44586a, 0x3a3629}, {182, 0x5a717d, 0x5c553f}, {140, 0x7a8f98, 0x8a8164}};

/// C2: the light paper times the night paper tint (the mock's multiply: CREAM fefbea -> 3b3872)
Rgba Night(Rgba c) {
    const auto f = [](int v, double k) { return static_cast<uint8_t>(std::lround(v * k)); };
    return {f(c.r, 59.0 / 254), f(c.g, 56.0 / 251), f(c.b, 114.0 / 234), c.a};
}
bool IsPaper(Rgba c);
uint32_t C2Of(const Pair& p) {
    if (p.light == 0xeedfb4 || p.light == 0xfff1c3)
        return 0x1c2148; // the wall (the Original wallpaper's ground at night)
    if (p.light == 0xeee2c0)
        return 0x161a3a; // the dock: a step off the wall
    if (OneOfNum(p.light, {0xfde0d6, 0xfbdcd8, 0xf0b2a6, 0xfbf5b9}) || !IsPaper(H(p.light)))
        return p.dark;   // strong colours (capsules, bars, today) and the birthday rose keep the dark look's
    return Num(Night(H(p.light)));
}

bool Find(Rgba c, Rgba& out) {
    for (const auto& p : Surfaces)
        if (p.light == Num(c)) {
            out = H(t_c2 ? C2Of(p) : t_mode == 2 ? p.amoled : p.dark);
            out.a = c.a;
            return true;
        }
    return false;
}

/// Paper of any tint, light enough to hold dark text.
bool IsPaper(Rgba c) {
    return Lum(c) >= 140 && Chroma(c) <= 100;
}

/// The same as a share without a step: finished pictures hold smoothed edges, and a step in the
/// rule would tear them.
double PaperShare(Rgba c) {
    const double k = std::clamp((Lum(c) - 115) / 50.0, 0.0, 1.0) * std::clamp((125 - Chroma(c)) / 50.0, 0.0, 1.0);
    return k * k * (3 - 2 * k);
}

Rgba Paper(Rgba c) {
    const double y = Lum(c);
    if (t_c2 && !(c.r - c.b >= 60 && y > 215)) // C2: the paper keeps its tint under the night multiply (a selection's yellow: the dark rule)
        return Night(c);
    const bool am = t_mode == 2;
    Rgba o = H(am ? Ramp[0].amoled : Ramp[0].dark);
    for (size_t i = 0; i + 1 < std::size(Ramp); ++i)
        if (y <= Ramp[i].y) {
            const double t = std::clamp((Ramp[i].y - y) / (Ramp[i].y - Ramp[i + 1].y), 0.0, 1.0);
            o = Lerp(H(am ? Ramp[i].amoled : Ramp[i].dark), H(am ? Ramp[i + 1].amoled : Ramp[i + 1].dark), t);
        }
    // the tint of the paper stays as a tint
    const int r = c.r, g = c.g, b = c.b;
    const auto mix = [&](double k, uint32_t dark, uint32_t amoled) {
        o = Lerp(o, H(am ? amoled : dark), std::clamp(k, 0.0, 1.0) * 0.8);
    };
    if (b >= r && b > g && r >= g - 8)
        mix((b - r) / 24.0, 0x3a4672, 0x11163a); // lavender
    else if (b >= r)
        mix((b - r) / 24.0, 0x2c5062, 0x0c2733); // sky
    else if (g >= r)
        mix((g - r) / 10.0 + 0.2, 0x3b5a55, 0x16352b); // leaf
    else if (g - b <= 14 && r - g >= 8)
        mix((r - g) / 28.0, 0x5a3440, 0x24090f); // rose
    else if (r - b >= 60 && y > 215)
        mix((r - b - 55) / 20.0, 0x5d6240, 0x3d3a17); // the yellow of a selection
    o.a = c.a;
    return o;
}

double Linear(int v) {
    const double s = v / 255.0;
    return s <= 0.03928 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
}
double Rel(Rgba c) {
    return 0.2126 * Linear(c.r) + 0.7152 * Linear(c.g) + 0.0722 * Linear(c.b);
}
/// A strong colour under text: down until cream reads 4.5:1 on it (AMOLED a step further).
Rgba Deep(Rgba c) {
    const double want = t_mode == 2 ? 0.095 : 0.135;
    const double y = Rel(c);
    if (y <= want)
        return c;
    double lo = 0, hi = 1;
    for (int i = 0; i < 12; ++i) {
        const double m = (lo + hi) / 2;
        (Rel(Lerp(H(0), c, m)) > want ? hi : lo) = m;
    }
    Rgba o = Lerp(H(0), c, lo);
    o.a = c.a;
    return o;
}

Rgba Lighten(Rgba c) {
    const bool am = t_mode == 2;
    const double y = Lum(c);
    const int ch = Chroma(c);
    Rgba o;
    if (t_c2 && ch >= 90 && c.r > 180 && c.g >= 110 && c.r > c.b)
        o = H(0xffe07a); // C2's gold: the orange of the light look
    else if (t_c2 && ch < 90 && !(c.g >= c.r && ch >= 40))
        o = H(y < 78 ? 0xfff6dc : 0xc8cdf0); // C2's INK and SUB
    else if (ch >= 90 && c.b > c.r && c.b > c.g)
        o = H(0xa3adff);
    else if (ch >= 90 && c.r > 180 && c.g < 110)
        o = H(0xff9a82);
    else if (ch >= 90 && c.r > c.b)
        o = H(0xf2b567);
    else if (c.g >= c.r && ch >= 40)
        o = H(0x8fd6b8);
    else
        o = y < 78 ? H(am ? 0xf7efd2 : 0xfbf3d5) : H(am ? 0xd4cbad : 0xc9d3c8);
    o.a = c.a;
    return o;
}
/// Dark enough to be text on paper; a faint or see-through dark is a shadow.
bool IsInk(Rgba c) {
    return c.a >= 120 && Lum(c) < 135 && !(Chroma(c) > 60 && Lum(c) > 125);
}

bool OneOf(std::string_view v, std::initializer_list<std::string_view> list) {
    return std::find(list.begin(), list.end(), v) != list.end();
}

/// Runtime text colours "{c:#AARRGGBB}" (a module's own markup) never pass through the page's
/// per-widget text colour; a dark ink in them is lightened the way a picture's ink is.
std::string InkMarkup(std::string_view text, int mode) {
    std::string out;
    const Scope scope{mode};
    for (size_t i = 0; i < text.size();) {
        uint32_t v = 0;
        if (text.compare(i, 4, "{c:#") == 0 && i + 13 <= text.size() && text[i + 12] == '}') {
            bool ok = true;
            for (size_t k = i + 4; k < i + 12 && ok; ++k) {
                const char ch = text[k];
                ok = std::isxdigit(static_cast<unsigned char>(ch)) != 0;
                if (ok)
                    v = v << 4 | static_cast<uint32_t>(ch <= '9' ? ch - '0' : (ch | 32) - 'a' + 10);
            }
            if (ok) {
                Rgba c = H(v & 0xffffff);
                c.a = 255;
                const Rgba o = Ink(c);
                char b[16];
                std::snprintf(b, sizeof b, "{c:#%02X%02X%02X%02X}", v >> 24, o.r, o.g, o.b);
                out += b;
                i += 13;
                continue;
            }
        }
        out += text[i++];
    }
    return out;
}

void PublishText(void* userdata, const char* name, const char* value) {
    const auto next = g_publish.load(std::memory_order_relaxed);
    if (!next)
        return;
    if (const int m = g_active.load(std::memory_order_relaxed);
        m && value && !std::string_view{value}.starts_with("module:") && std::strstr(value, "{c:#")) {
        next(userdata, name, InkMarkup(value, m).c_str());
        return;
    }
    if (const int m = g_active.load(std::memory_order_relaxed);
        m && value && (std::string_view{value}.starts_with("module:acnh/ui/") ||
                       (m == 3 && std::string_view{value}.starts_with("module:acnh/icon/")))) {
        next(userdata, name, Themed(value, m).c_str());
        return;
    }
    next(userdata, name, value);
}
} // namespace

int Mode() {
    return t_mode;
}
int Look() {
    return t_c2 ? 3 : t_mode;
}
Scope::Scope(int mode) : before(Look()) {
    t_mode = mode == 3 ? 1 : mode;
    t_c2 = mode == 3;
}
Scope::~Scope() {
    t_mode = before == 3 ? 1 : before;
    t_c2 = before == 3;
}

/// C2's night column for the hard-coded day accents (FIX-night-c2 item 5; the manifest side's twin is
/// h/type_table.py C2_ACCENT): the map card's sea frame, the peach band, the brown "?" badge.
bool C2Accent(Rgba c, Rgba& out) {
    if (!t_c2) {
        // home14 (r5 M5 b): the dark and black looks kept the day mint sea under the map (the page's sea, the map
        // card's frame, the tool maps); they take a deep sea of their own (the island's water: acnh_map_pin.h)
        if (t_mode && OneOfNum(Num(c), {0x94d6c2, 0x7fdcc4, 0x7fd8c1})) {
            out = H(t_mode == 2 ? 0x0c2230 : 0x26465a);
            out.a = c.a;
            return true;
        }
        return false;
    }
    static constexpr std::pair<uint32_t, uint32_t> kAccent[] = {
        {0x94d6c2, 0x3a5a9a}, {0x7fdcc4, 0x3a5a9a}, {0xfbe3d2, 0x7a3a5e}, {0x7a6444, 0xc8c4f0},
        // nightc3: the green and yellow bands take the night mocks' colours; the stitched seam (98bfa5), the plates
        // (2f7a5e), the island ribbon (ffec4c) and the dark yellow band (63502c) keep theirs at night, as in the mocks;
        // the slate frame (7a8f98) takes C2's plate slate (IconPlate)
        {0xdcefd9, 0x2f6656}, {0xfbe9b8, 0x63502c}, {0x63502c, 0x63502c}, {0x98bfa5, 0x98bfa5},
        {0x2f7a5e, 0x2f7a5e}, {0xffec4c, 0xffec4c}, {0x7a8f98, 0x7c78b4},
        // nightc4: the progress page's band colours (acnh_publish_progress2.cpp band(): total / done / alert); the alert
        // peach takes the plum of the night mocks (as the Ask K.K. peach), the done green the nightc3 green
        {0xdcebd2, 0x2f6656}, {0xfbe3c6, 0x7a3a5c},
        // nightc4 N2: the live sea of the map card and the tool maps (SeaLive, a near-miss of 7fdcc4)
        {0x7fd8c1, 0x3a5a9a}};
    for (const auto& [day, night] : kAccent)
        if (Num(c) == day) {
            out = H(night);
            out.a = c.a;
            return true;
        }
    return false;
}

Rgba Fill(Rgba c) {
    if (!t_mode || !c.a)
        return c;
    if (Rgba o; C2Accent(c, o) || Find(c, o))
        return o;
    if (IsPaper(c))
        return Paper(c);
    return c.a >= 200 ? Deep(c) : c;
}

Rgba Ink(Rgba c) {
    return t_mode && IsInk(c) ? Lighten(c) : c;
}

Rgba IconPlate(Rgba light) {
    if (t_c2)
        return {124, 120, 180, 255}; // the plate's mid slate, in C2's indigo
    return t_mode ? Rgba{118, 134, 142, 255} : light;
}

Rgba Draw(Rgba c) {
    if (!t_mode || !c.a)
        return c;
    if (Rgba o; C2Accent(c, o) || Find(c, o))
        return o;
    if (IsPaper(c))
        return Paper(c);
    return IsInk(c) && Lum(c) < 90 && Chroma(c) < 60 ? Lighten(c) : c;
}

Rgba Edge(Rgba light) {
    if (!t_mode || light.a < 200)
        return {0, 0, 0, 0};
    const Rgba o = Fill(light);
    if (t_mode == 2 && Num(light) == 0x2b8a63)
        return H(0x2f7a5e);
    if (t_mode == 2 && (Num(light) == 0x4154df || Num(light) == 0x3d49d6))
        return H(0x5964d8);
    if (IsPaper(light) && Lum(o) < (t_mode == 2 ? 24 : 60))
        return t_c2 ? Night(H(0xe2d3a6)) : H(t_mode == 2 ? 0x4a4536 : 0x3a4f5b);
    return {0, 0, 0, 0};
}

Kind KindOf(const ArtKey& key) {
    const auto& p = key.parts;
    if (p.size() < 2 || p[0] != "ui")
        return Kind::Picture;
    const std::string_view g = p[1], n = p.size() > 2 ? std::string_view{p[2]} : std::string_view{};
    if (g == "panel" || (g == "nav" && OneOf(n, {"sheet", "panel"})) || (g == "diy" && n == "panel") ||
        (g == "sheet" && n == "board") || g == "tboard")
        return Kind::Surface;
    if (gameicons::IsPicture(g, n))
        return Kind::Picture;
    if (OneOf(g, {"swatch", "title", "tpin", "tabicon", "cursor", "sparkle", "tex", "ribbon", "close"}) ||
        (g == "map" && !OneOf(n, {"zoomframe", "fortune", "fortunerow"})) ||
        (g == "day" && OneOf(n, {"wx", "sun", "moon", "cake", "note", "tick"})) ||
        (g == "cal" && OneOf(n, {"party", "bells", "fossil", "calm"})) ||
        (g == "flow" && OneOf(n, {"bag", "step", "tick"})) ||
        (g == "note" && OneOf(n, {"back", "bin", "book", "enter", "shift"})) ||
        (g == "crit" && OneOf(n, {"pin", "no"})) || (g == "icon" && OneOf(n, {"bell", "turnip", "daisy"})) ||
        // chrome14c (r5 M10): a clothing colour is the item's own colour, never the night palette's (Pink and Purple
        // drew dark indigo); a dark one takes the one night edge like any icon (NightIconKey)
        (g == "ward" && OneOf(n, {"disc", "ring"})) ||
        (g == "today" && OneOf(n, {"fruit", "questpic", "five", "sign", "wx", "photoframe"})))
        return Kind::Picture;
    return Kind::Parts;
}

bool NightIconKey(const ArtKey& key) {
    const auto& p = key.parts;
    if (p.size() < 2)
        return false;
    if (p[0] == "icon")
        return true;
    return p[0] == "ui" && KindOf(key) == Kind::Picture &&
           !OneOf(p[1], {"map", "tex", "title", "ribbon", "swatch", "sparkle", "cursor", "tpin", "close"});
}

Rgba Page(int mode, double x, double y) {
    if (mode == 3) { // the Original wallpaper at night: wall 1c2148, its 6 px dots (40 x 20) DOTC times the wall tint
        const double dx = std::fmod(x + 0.5, 40.0), dy = std::fmod(y + 0.5, 20.0);
        const double d = std::hypot(std::min(dx, 40 - dx), std::min(dy, 20 - dy));
        const double k = std::clamp(3.5 - d, 0.0, 1.0);
        const auto c = [k](int a, int b) { return static_cast<uint8_t>(a + (b - a) * k + 0.5); };
        return {c(0x1c, 0x1e), c(0x21, 0x24), c(0x48, 0x50), 255};
    }
    if (mode != 1)
        return {0, 0, 0, 255};
    const double d = std::hypot(std::fmod(x + 20, 40.0) - 29.5, std::fmod(y + 20, 40.0) - 29.5);
    const double k = std::clamp(3.1 - d, 0.0, 1.0);
    const auto c = [k](int a, int b) { return static_cast<uint8_t>(a + b * k + 0.5); };
    return {c(29, 13), c(42, 16), c(51, 19), 255};
}

void MapSurface(Image& img, bool page) {
    if (page && t_mode) { // the sheet under every page: the paper becomes the page itself
        const double s = 1240.0 / std::max(img.w, 1);
        for (int y = 0; y < img.h; ++y)
            for (int x = 0; x < img.w; ++x) {
                uint8_t* p = img.At(x, y);
                const Rgba to = Page(Look(), x * s, y * s);
                p[0] = to.r, p[1] = to.g, p[2] = to.b;
            }
        return;
    }
    uint32_t last = 0xffffffff;
    Rgba to{};
    for (size_t i = 0; i + 3 < img.rgba.size(); i += 4) {
        uint8_t* p = &img.rgba[i];
        if (!p[3])
            continue;
        const Rgba c{p[0], p[1], p[2], 255};
        if (Num(c) != last) {
            last = Num(c);
            if (!C2Accent(c, to))
                to = Lerp(Deep(c), Paper(c), PaperShare(c));
        }
        p[0] = to.r, p[1] = to.g, p[2] = to.b;
    }
}

bool Sentinel(std::string_view logical, Image& out) {
    constexpr std::string_view head = "ui/th?n=";
    if (!logical.starts_with(head))
        return false;
    const int n = std::atoi(std::string{logical.substr(head.size())}.c_str()) - 1;
    if (n >= 0 && g_active.exchange(n % 4) != n % 4)
        g_seq.fetch_add(1);
    out = Image{1, 1};
    return true;
}
void Grain(Image& img) {
    if (!t_c2)
        return;
    // C2's dot grain on the card faces (A63): the Original wallpaper's dot grid (6 px dots every 40 x 20) in its dot
    // colour fdf4c7 at alpha 0.10 over the face only (the face colour exactly: not the edge, rows, pills or text)
    const Rgba face = Night(H(0xfefbea)), face2 = Night(H(0xfffbe8)), face3 = Night(H(0xfdfbeb));
    for (int y = 0; y < img.h; ++y) {
        const double dy = std::fmod(y + 0.5, 20.0), ey = std::min(dy, 20 - dy);
        if (ey > 3.5)
            continue;
        for (int x = 0; x < img.w; ++x) {
            const double dx = std::fmod(x + 0.5, 40.0), ex = std::min(dx, 40 - dx);
            if (ex > 3.5)
                continue;
            uint8_t* p = img.At(x, y);
            const Rgba c{p[0], p[1], p[2], 255};
            if (p[3] < 250 || (Num(c) != Num(face) && Num(c) != Num(face2) && Num(c) != Num(face3)))
                continue;
            const double k = 0.10 * std::clamp(3.5 - std::hypot(ex, ey), 0.0, 1.0);
            p[0] = static_cast<uint8_t>(std::lround(p[0] + (0xfd - p[0]) * k));
            p[1] = static_cast<uint8_t>(std::lround(p[1] + (0xf4 - p[1]) * k));
            p[2] = static_cast<uint8_t>(std::lround(p[2] + (0xc7 - p[2]) * k));
        }
    }
}

int Active() {
    return g_active.load();
}
int Sequence() {
    return g_seq.load() & 0xffffff;
}

std::string Themed(std::string_view key, int mode) {
    constexpr std::string_view head = "module:acnh/";
    std::string out{key};
    if (mode <= 0 || !key.starts_with(head))
        return out;
    ArtKey parsed;
    if (!ArtKey::Parse(key.substr(head.size()), parsed) || parsed.params.contains("th"))
        return out;
    // game icons and small pictures keep their colours; only C2's dark ones take a sticker edge (Art::Build), so
    // only C2 asks
    if (NightIconKey(parsed) ? mode != 3 : KindOf(parsed) == Kind::Picture)
        return out;
    out += key.find('?') == std::string_view::npos ? "?th=" : "&th=";
    out += static_cast<char>('0' + mode);
    return out;
}

EdenDsmodHostApi Wrap(const EdenDsmodHostApi& host) {
    EdenDsmodHostApi out = host;
    if (host.publish_text && host.publish_text != &PublishText) {
        g_publish.store(host.publish_text, std::memory_order_relaxed);
        out.publish_text = &PublishText;
    }
    if (host.publish_i64)
        host.publish_i64(host.userdata, "th.seq", Sequence());
    return out;
}

} // namespace acnh::theme
