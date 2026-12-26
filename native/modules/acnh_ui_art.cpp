// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_ui_art.h"
#include "acnh_ui_prims.h"
#include "acnh_ui_theme.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <thread>

#include "acnh_ahead.h"
#include "acnh_catalog.h"
#include "acnh_draw.h"
#include "acnh_font.h"
#include "acnh_game_icons.h"
#include "acnh_joined.h"
#include "acnh_lyt.h"
#include "acnh_photo.h"
#include "acnh_ribbon.h"
#include "acnh_romfs.h"
#include "acnh_tex.h"

namespace acnh {
namespace {
// WHY: the host keeps its own copy of every delivered image and the module a packed one (acnh_pack.h)
constexpr size_t CacheBudget = 24u << 20;
// WHY: the host takes module images up to 4096 x 4096 and 16 MiB of RGBA
constexpr int MaxSide = 4096;
constexpr size_t MaxBytes = 16u << 20;
constexpr double MaxParam = 1u << 20;

bool SafeName(std::string_view s) {
    return !s.empty() && s.size() <= 96 && std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_' || c == '^' || c == '-' || c == '+';
    });
}

std::optional<int> Number(std::string_view s) {
    int v{};
    const auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || p != s.data() + s.size())
        return std::nullopt;
    return v;
}

// WHY: the game's LPlayerIcon (loader 0x301f5c0, colour anims 0x301ff40): one Model/Layout_PlayerIcon_PlayerIcon<Part><NN> texture per pic pane under N_Scale_00; Hair = look[0], Eye and Pupil from eye type look[2] (CharaMakeEyeTypeParam), Nose look[4], Mouth look[5], Cheek look[6]; HairColor look[1], FaceColor look[8], CheekColor look[7], EyeColor look[3]
constexpr int LookParts = 9;
constexpr uint8_t LookLimit[LookParts] = {48, 16, 52, 12, 3, 4, 3, 2, 12};

int EyeIcon(int eye_type) {
    if (eye_type < 21)
        return eye_type; // WHY: Eye0..20
    if (eye_type < 42)
        return eye_type - 21; // WHY: EyeBite0..20
    if (eye_type < 46)
        return eye_type - 21; // WHY: Eye21..24
    if (eye_type < 50)
        return eye_type - 25; // WHY: EyeBite21..24
    return 25;                // WHY: Eye25, EyeBite25
}

bool ParseLook(std::string_view hex, std::array<uint8_t, LookParts>& look) {
    if (hex.size() != LookParts * 2)
        return false;
    for (int i = 0; i < LookParts; ++i) {
        unsigned v = 0;
        const auto [p, ec] = std::from_chars(hex.data() + i * 2, hex.data() + i * 2 + 2, v, 16);
        if (ec != std::errc{} || p != hex.data() + i * 2 + 2 || v >= LookLimit[i])
            return false;
        look[static_cast<size_t>(i)] = static_cast<uint8_t>(v);
    }
    return true;
}

bool PlayerFace(Art& art, const std::array<uint8_t, LookParts>& look, Image& out) {
    const auto lyt = art.Lyt("LPlayerIcon");
    if (!lyt)
        return false;
    const Bflyt& tree = lyt->Tree();
    const int scale = tree.Find("N_Scale_00");
    if (scale < 0)
        return false;
    struct Anim {
        const char* name;
        int frame;
    };
    const Anim anims[] = {{"LPlayerIcon_HairColor", look[1]},
                          {"LPlayerIcon_FaceColor", look[8]},
                          {"LPlayerIcon_CheekColor", look[7]},
                          {"LPlayerIcon_EyeColor", look[3]}};
    const int eye = EyeIcon(look[2]);
    const std::pair<const char*, int> parts[] = {{"P_Face_00", -1},       {"P_Hair_00", look[0]},
                                                 {"P_Eye_00", eye},       {"P_Pupil_00", eye},
                                                 {"P_Nose_00", look[4]},  {"P_Mouth_00", look[5]},
                                                 {"P_Cheek_00", look[6]}, {"P_FaceLine_00", -2}};
    Image canvas;
    bool face = false;
    for (const int ci : tree.panes[static_cast<size_t>(scale)].children) {
        const LytPane& pane = tree.panes[static_cast<size_t>(ci)];
        const auto part = std::find_if(std::begin(parts), std::end(parts),
                                       [&](const auto& pr) { return pane.name == pr.first; });
        if (part == std::end(parts) || pane.material < 0 ||
            pane.material >= static_cast<int>(tree.materials.size()))
            continue;
        const LytMaterial& mat = tree.materials[static_cast<size_t>(pane.material)];
        Image tex;
        if (part->second == -2) {
            if (!mat.tex.empty())
                if (const auto t = lyt->Texture(mat.tex[0]))
                    tex = *t;
        } else {
            const std::string_view n{pane.name};
            const std::string base{n.substr(2, n.size() - 5)};
            char num[8];
            std::snprintf(num, sizeof num, "%02d", part->second < 0 ? 0 : part->second);
            tex = art.ModelIcon("Layout_PlayerIcon_PlayerIcon" + base + num);
        }
        if (tex.Empty())
            continue;
        if (canvas.Empty())
            canvas = Image{std::max(1, static_cast<int>(std::lround(pane.w))),
                           std::max(1, static_cast<int>(std::lround(pane.h)))};
        if (tex.w != canvas.w || tex.h != canvas.h)
            tex = draw::Resize(tex, canvas.w, canvas.h);
        Rgba black = mat.black, white = mat.white;
        float alpha = pane.alpha;
        for (const auto& a : anims) {
            lyt->AnimMaterial(a.name, static_cast<float>(a.frame), mat.name, black, white);
            if (const Bflan* an = lyt->Anim(a.name))
                if (const auto v = an->At(pane.name, "FLVC", 0, 16, static_cast<float>(a.frame)))
                    alpha = *v;
        }
        float vtx[4] = {0, 0, 0, 0};
        for (const Rgba& c : pane.vtx) {
            vtx[0] += c.r / 1020.0f, vtx[1] += c.g / 1020.0f;
            vtx[2] += c.b / 1020.0f, vtx[3] += c.a / 1020.0f;
        }
        tex = draw::TintVtx(tex, black, white, vtx);
        if (alpha < 255)
            tex = draw::Fade(tex, std::clamp(alpha, 0.0f, 255.0f) / 255.0);
        if (mat.blend_op == 3 && mat.blend_dst == 1) {
            // WHY: P_Cheek_00 blends by reverse subtract: canvas - colour x src alpha
            for (size_t p = 0; p + 3 < canvas.rgba.size() && p + 3 < tex.rgba.size(); p += 4) {
                const int a = mat.blend_src == 4 ? tex.rgba[p + 3] : 255;
                for (int c = 0; c < 3; ++c)
                    canvas.rgba[p + c] = static_cast<uint8_t>(
                        std::max(0, canvas.rgba[p + c] - tex.rgba[p + c] * a / 255));
            }
        } else {
            draw::Composite(canvas, tex, 0, 0);
        }
        face = face || part->second == -1;
    }
    if (!face)
        return false;
    // WHY: the player pane is 150 x 128 with an empty margin, the villagers' Layout_NpcIcon 128 square
    const Image tight = draw::CropAlpha(canvas, 8);
    if (tight.Empty()) {
        out = std::move(canvas);
        return true;
    }
    const int side = static_cast<int>(std::lround(std::max(tight.w, tight.h) * 1.08));
    out = Image{side, side};
    draw::Composite(out, tight, (side - tight.w) / 2, (side - tight.h) / 2);
    return true;
}
}

std::string PlayerFaceKey(const uint8_t* look, size_t n) {
    if (!look || n < static_cast<size_t>(LookParts))
        return {};
    std::string hex;
    for (int i = 0; i < LookParts; ++i) {
        if (look[i] >= LookLimit[i])
            return {};
        char b[3];
        std::snprintf(b, sizeof b, "%02x", look[i]);
        hex += b;
    }
    return "icon/player/" + hex;
}

bool ArtKey::Parse(std::string_view key, ArtKey& out) {
    out = {};
    if (key.empty() || key.size() > 512)
        return false;
    const auto q = key.find('?');
    out.path = std::string{key.substr(0, q)};
    std::string_view rest = out.path;
    while (!rest.empty()) {
        const auto slash = rest.find('/');
        out.parts.emplace_back(rest.substr(0, slash));
        if (slash == std::string_view::npos)
            break;
        rest.remove_prefix(slash + 1);
    }
    if (q != std::string_view::npos) {
        std::string_view params = key.substr(q + 1);
        while (!params.empty()) {
            const auto amp = params.find('&');
            const std::string_view kv = params.substr(0, amp);
            const auto eq = kv.find('=');
            if (eq != std::string_view::npos)
                out.params[std::string{kv.substr(0, eq)}] = std::string{kv.substr(eq + 1)};
            else if (!kv.empty())
                out.params[std::string{kv}] = "1";
            if (amp == std::string_view::npos)
                break;
            params.remove_prefix(amp + 1);
        }
    }
    return !out.parts.empty();
}

double ArtKey::Num(std::string_view k, double fallback) const {
    const auto it = params.find(k);
    if (it == params.end())
        return fallback;
    // WHY: the NDK's libc++ has no floating-point from_chars
    char* end = nullptr;
    const double v = std::strtod(it->second.c_str(), &end);
    return end && end != it->second.c_str() && *end == '\0' && std::isfinite(v) &&
                   std::abs(v) <= MaxParam
               ? v
               : fallback;
}

int ArtKey::Int(std::string_view k, int fallback) const {
    return static_cast<int>(std::clamp(Num(k, fallback), -MaxParam, MaxParam));
}

Rgba ArtKey::Col(std::string_view k, Rgba fallback) const {
    const auto it = params.find(k);
    if (it == params.end())
        return fallback;
    const Rgba c = draw::Color(it->second);
    return (c.a == 0 && it->second.size() != 8) ? fallback : c;
}

std::string ArtKey::Str(std::string_view k, std::string fallback) const {
    const auto it = params.find(k);
    return it == params.end() ? fallback : it->second;
}

Art::Art(Romfs& r, Catalog& c, Fonts& f, Sources s)
    : romfs{r}, catalog{c}, fonts{f}, sources{std::move(s)} {}
Art::~Art() = default;

Lang Art::Language() {
    return sources.language ? sources.language() : Lang::USen;
}

std::shared_ptr<Layout> Art::Lyt(std::string_view layout) {
    return SafeName(layout) ? LoadLayout(romfs, layout) : nullptr;
}

Image Art::Tex(std::string_view layout, std::string_view tex) {
    const auto l = Lyt(layout);
    if (!l)
        return {};
    const auto t = l->Texture(tex);
    return t ? *t : Image{};
}

Image Art::ModelIcon(std::string_view archive) {
    if (!SafeName(archive))
        return {};
    const auto arc = romfs.Model(archive);
    if (!arc)
        return {};
    for (const auto& [name, bytes] : arc->members) {
        Image img;
        if (BfresBntxDecode(bytes, {}, img))
            return img;
    }
    return {};
}

namespace {

constexpr double FaceRadius = 60.0 / 128;

Image RoundFace(const Image& img) {
    int x0 = img.w, y0 = img.h, x1 = -1, y1 = -1;
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x)
            if (img.At(x, y)[3] >= 128) {
                x0 = std::min(x0, x);
                y0 = std::min(y0, y);
                x1 = std::max(x1, x);
                y1 = std::max(y1, y);
            }
    if (x1 < 0)
        return img;
    const double cx = (x0 + x1 + 1) / 2.0, cy = (y0 + y1 + 1) / 2.0;
    double r2 = 0;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            if (img.At(x, y)[3] >= 128)
                r2 = std::max(r2, (x + 0.5 - cx) * (x + 0.5 - cx) + (y + 0.5 - cy) * (y + 0.5 - cy));
    const double k = std::min(1.0, FaceRadius * std::min(img.w, img.h) / std::sqrt(r2));
    if (k >= 1.0)
        return draw::InkCentre(img);
    const Image small = draw::ResizeArea(img, static_cast<int>(std::lround(img.w * k)),
                                         static_cast<int>(std::lround(img.h * k)));
    Image out{img.w, img.h};
    draw::Composite(out, small, (img.w - small.w) / 2, (img.h - small.h) / 2);
    return draw::InkCentre(out);
}

}

Image Art::NpcFace(std::string_view label) {
    if (label.empty())
        return {};
    // WHY: the game keeps one face per character: variant labels gstB, otgB and cmlB have no Layout_NpcIcon_ of their own (gametex/game-models.txt has gstA, otg, cml), while gulB, tkkB, ttlB, kp*B and pooB are other looks with their own
    std::vector<std::string> names{std::string{label}};
    if (label.size() == 4 && label[3] >= 'A' && label[3] <= 'Z') {
        names.emplace_back(label.substr(0, 3));
        names.push_back(std::string{label.substr(0, 3)} + "A");
    }
    for (const auto& n : names)
        if (Image img = ModelIcon("Layout_NpcIcon_" + n); !img.Empty())
            return img;
    return {};
}

Image Art::RingFace(std::string_view label) {
    const Image f = NpcFace(label);
    return f.Empty() ? f : RoundFace(f);
}

bool Art::Passport(Image& out) {
    std::vector<uint8_t> jpeg;
    uint64_t rev = 0;
    if (!sources.passport_jpeg || !sources.passport_jpeg(jpeg, rev) || jpeg.empty())
        return false;
    {
        std::scoped_lock lock{mutex};
        if (photo && rev == photo_rev) {
            out = *photo;
            return true;
        }
    }
    Image img;
    if (!DecodeJpeg(jpeg, img))
        return false;
    std::scoped_lock lock{mutex};
    photo = std::make_shared<const Image>(img);
    photo_rev = rev;
    out = std::move(img);
    return true;
}

std::vector<std::string> Art::Keys() {
    std::vector<std::string> keys{"icon/item/2286",
                                  "icon/itemart/2596",
                                  "icon/crit/1/24",
                                  "icon/critbook/1/24",
                                  "icon/npc/ant00",
                                  "icon/player/000000000000000000",
                                  "icon/quest/3",
                                  "num/outline/33",
                                  "font/ui:30",
                                  "ui/card?w=600&h=250&c=fffbe8&r=40",
                                  "ui/capsule?w=240&h=52&c=f5f7e0",
                                  "ui/disc?d=88&c=8847e5",
                                  "ui/arrow?d=58&c=ed9a21&dir=r",
                                  "ui/glyph?cp=e0e0&px=60&s=48&c=fff1c3",
                                  "ui/gear?d=96",
                                  "ui/gear?d=96&pressed=1",
                                  "ui/close?d=70",
                                  "ui/check?d=54",
                                  "ui/glow?d=110&c=ffbb00e0",
                                  "ui/cursor?d=82",
                                  "ui/dock?w=1224&h=102",
                                  "ui/tabsel?k=2&w=192&h=90",
                                  "ui/panel/map?w=1216&h=948",
                                  "ui/panel/critters?w=1216&h=948",
                                  "ui/panel/diy?w=1216&h=948",
                                  "ui/icon/mile?s=74",
                                  "ui/icon/bell?s=80",
                                  "ui/icon/turnip?s=60",
                                  "ui/icon/daisy?s=92",
                                  "ui/icon/milepict?s=34",
                                  "ui/icon/island?s=36",
                                  "ui/icon/owl?s=46",
                                  "ui/icon/pocket?s=44",
                                  "ui/icon/storage?s=44",
                                  "ui/bag/blob",
                                  "ui/bag/slotsel",
                                  "ui/bag/empty",
                                  "ui/bag/fav",
                                  "ui/bag/balloon?w=320&h=76",
                                  "ui/bag/beak",
                                  "ui/bag/chip?w=438&h=80",
                                  "ui/crit/cloud?w=330&h=112",
                                  "ui/crit/cell?w=141&h=120",
                                  "ui/crit/focus?w=149&h=128",
                                  "ui/crit/caption?w=300&h=80",
                                  "ui/crit/rule?w=142&h=112",
                                  "ui/crit/inv/0?s=72&a=62",
                                  "ui/crit/sheet?w=1142&h=566",
                                  "ui/crit/sel?w=142&h=112",
                                  "ui/crit/pic/1/24?w=128&h=76",
                                  "ui/crit/pic/1/24?w=148&h=148&icon=176&shade=2",
                                  "ui/crit/card/1?w=1160&h=202",
                                  "ui/crit/pin?s=34",
                                  "ui/crit/shadow/7?w=120&h=58&on=1",
                                  "ui/crit/wx?s=80&on=1",
                                  "ui/crit/no?s=80",
                                  "ui/crit/ring?w=91&h=44",
                                  "ui/crit/hours?m=ffffff&w=1056&h=28",
                                  "ui/crit/now?w=10&h=40",
                                  "ui/diy/cloud?w=1138&h=104",
                                  "ui/diy/card/6?w=120&made=1&fav=1&new=1&can=1",
                                  "ui/diy/canmake?d=96&both=1",
                                  "ui/diy/catsq?k=1&s=44",
                                  "ui/diy/star?d=72&on=1",
                                  "ui/diy/star?d=72",
                                  "ui/diy/dotline?w=400",
                                  "ui/today/clockcard?w=588&h=238",
                                  "ui/today/colon?s=18",
                                  "ui/today/weekpill?w=120&h=58",
                                  "ui/today/weather/6?s=110",
                                  "ui/today/weather/12?s=110",
                                  "ui/today/wx/0?s=136&sky=1",
                                  "ui/today/wx/2?s=136&sky=1",
                                  "ui/today/wx/4?s=136&sky=1",
                                  "ui/today/wx/6?s=136&sky=1",
                                  "ui/today/five?w=220",
                                  "ui/today/passport?w=588&h=238&m=9&d=25",
                                  "ui/today/sign?m=9&d=25&s=38",
                                  "ui/today/photoframe?d=166",
                                  "ui/today/fruit/2286?s=38",
                                  "ui/today/quest/3?w=220&bonus=1",
                                  "ui/phone/frame",
                                  "ui/phone/dot?on=1",
                                  "ui/phone/sel?s=176",
                                  "ui/mapui/panel?w=318&h=912",
                                  "ui/mapui/plate?w=278&h=70",
                                  "ui/mapui/resbtn?on=1",
                                  "ui/mapui/resbtn",
                                  "ui/mapui/resbtn?w=99&h=82",
                                  "ui/mapui/resbtn?on=1&w=99&h=82",
                                  "ui/mapui/bannerend?h=92",
                                  "ui/mapui/banner?w=400&h=76",
                                  "ui/ribbon/band?k=blossom&w=376",
                                  "ui/ribbon/paper?k=starry&s=76",
                                  "ui/ribbon/ring?w=124&h=168",
                                  "ui/ring/slot?d=120",
                                  "ui/ring/slot?d=120&on=1",
                                  "ui/ring/empty?d=120",
                                  "ui/ring/back?d=600",
                                  "ui/ring/star?d=96",
                                  "ui/ring/label?t=title&w=360&h=76",
                                  "ui/ring/label?t=clear&w=420&h=80&c=fff1c3&tc=3a2b18",
                                  "ui/block/win?w=760&h=420&msg=1",
                                  "ui/block/win?w=760&h=420",
                                  "ui/block/icon/loading?s=150",
                                  "ui/block/icon/menu?s=150",
                                  "ui/block/icon/phone?s=150",
                                  "ui/block/icon/online?s=150",
                                  "ui/block/icon/busy?s=150",
                                  "ui/block/icon/refused?s=150",
                                  "ui/block/icon/unusable?s=150",
                                  "ui/block/icon/ring?s=150",
                                  "ui/title/logo?w=900&h=600",
                                  "ui/diy/sizegrid?s=44",
                                  "ui/wait/loadicon",
                                  "ui/wait/loadicon?w=480",
                                  "ui/swatch/1?w=250&h=120",
                                  "ui/swatchframe?w=250&h=120&on=1",
                                  "ui/card?w=300&h=120&c=fffbe8&sh=82611040&dy=5",
                                  "icon/item/2286?s=101",
                                  "icon/npc/ant00?s=86",
                                  "icon/itemart/2596?s=190",
                                  "icon/app/3?s=132",
                                  "num/outline/33?h=25&w=71",
                                  "ui/today/photoframe?d=166&c=2e2b1c40",
                                  "ui/gear?d=96&sc=74614450",
                                  "ui/tex/CmnDialog/CmnDialogWinBase^s?m=h&w=400&h=200"};
    for (int k = 0; k < 6; ++k)
        keys.push_back("ui/tabicon/" + std::to_string(k) + "?s=58");
    for (int k = 0; k < 3; ++k) {
        keys.push_back("ui/crit/cat/" + std::to_string(k) + "?on=" + (k == 1 ? "1" : "0"));
        keys.push_back("ui/crit/inv/" + std::to_string(k) + "?s=65");
    }
    for (int k = 0; k < 11; ++k)
        keys.push_back("ui/diy/cat/" + std::to_string(k) + "?on=" + (k == 0 ? "1" : "0"));
    for (int f = 1; f <= 20; ++f)
        keys.push_back("icon/app/" + std::to_string(f));
    for (const char* piece : {"cell?k=0&w=108&h=149", "box?w=56&h=56&r=24&c=fdfbeb&e=e2d3a6&t=2",
                              "plate?k=1&w=322&h=144", "x?s=40", "party?s=76", "bells?s=76", "fossil?s=76",
                              "calm?s=124", "page?s=38", "bday?s=124"})
        keys.push_back(std::string{"ui/cal/"} + piece);
    for (const char* piece : {"bar?w=40&h=24&c=4ba482", "bar?w=40&h=24&c=58aa8b", "range?w=75&h=52", "cap?w=75&h=12", "back?w=100&h=36&p=60",
                              "dots?w=1092&h=3", "dash?w=1092&h=4&c=c9713a", "pat?w=110&h=72&k=0&c=4ba482", "sw?w=72&h=40&on=1"})
        keys.push_back(std::string{"ui/turn/"} + piece);
    for (const char* piece : {"disc?d=68&id=2883", "ring?d=68&id=2883", "cur?w=140&h=134&cw=400", "face?d=116"})
        keys.push_back(std::string{"ui/ward/"} + piece);
    for (const char* piece : {"card?on=1", "card?on=0", "bag?s=46", "step?s=42&n=2", "tick?s=46", "fade/2883?w=84&h=84"})
        keys.push_back(std::string{"ui/flow/"} + piece);
    static constexpr const char* pages[] = {"map",   "bag",   "critters", "diy",
                                            "today", "phone", "theme",    "waiting"};
    for (const char* p : pages)
        keys.push_back(std::string{"bg/0/"} + p);
    for (int t = 1; t <= 20; ++t)
        keys.push_back("bg/" + std::to_string(t) + "/map");
    return keys;
}

size_t Art::CachedBytes() {
    std::scoped_lock lock{mutex};
    return cached;
}

bool Art::Load(std::string_view key_text, Image& out) {
    const std::string k =
        std::string{key_text} + '#' + std::to_string(static_cast<int>(Language()));
    const bool volatile_key = key_text.starts_with("photo/");
    if (!volatile_key) {
        std::scoped_lock lock{mutex};
        if (const auto it = cache.find(k); it != cache.end()) {
            lru.erase(std::find(lru.begin(), lru.end(), k));
            lru.push_back(k);
            out = *it->second;
            return true;
        }
    }
    ArtKey key;
    if (!ArtKey::Parse(key_text, key))
        return false;
    for (const char* dim : {"w", "h", "d", "s", "l", "pw", "px"})
        if (std::abs(key.Num(dim, 0)) > MaxSide)
            return false;
    if (key.Num("w", 0) * key.Num("h", 0) * 4 > static_cast<double>(MaxBytes))
        return false;
    for (const char* dim : {"d", "s"}) {
        const double side = key.Num(dim, 0);
        if (side * side * 4 > static_cast<double>(MaxBytes))
            return false;
    }
    if (key.Num("r", 0) < 0)
        return false;
    Image img;
    if (!Build(key, img) || img.Empty() || img.w > MaxSide || img.h > MaxSide ||
        img.rgba.size() > MaxBytes)
        return false;
    if (!volatile_key && img.rgba.size() <= CacheBudget / 4 && Whole(key_text)) {
        std::scoped_lock lock{mutex};
        if (!cache.contains(k)) {
            auto shared = std::make_shared<const Image>(img);
            cached += shared->rgba.size();
            cache.emplace(k, std::move(shared));
            lru.push_back(k);
            while (cached > CacheBudget && lru.size() > 1) {
                const auto it = cache.find(lru.front());
                if (it != cache.end()) {
                    cached -= it->second->rgba.size();
                    cache.erase(it);
                }
                lru.erase(lru.begin());
            }
        }
    }
    out = std::move(img);
    return true;
}

namespace {
double Lum(const uint8_t* p) {
    const auto f = [](uint8_t v) { const double c = v / 255.0; return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
    return 0.2126 * f(p[0]) + 0.7152 * f(p[1]) + 0.0722 * f(p[2]);
}
constexpr double NightGround = 0.0173, BlackGround = 0;
/// The picture a little smaller inside a line of r px round its edge.
void Outline(Image& img, int r, Rgba c) {
    const Image small = draw::ResizeArea(img, img.w - 2 * r, img.h - 2 * r);
    Image out{img.w, img.h};
    for (int y = 0; y < small.h; ++y)
        for (int x = 0; x < small.w; ++x)
            std::memcpy(out.At(x + r, y + r), small.At(x, y), 4);
    const Image src = out;
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            uint8_t* q = out.At(x, y);
            if (q[3] >= 250)
                continue;
            int a = 0;
            for (int dy = -r; dy <= r; ++dy)
                for (int dx = -r; dx <= r; ++dx) {
                    const int qx = x + dx, qy = y + dy;
                    if (dx * dx + dy * dy <= r * r + r && qx >= 0 && qy >= 0 && qx < out.w && qy < out.h)
                        a = std::max<int>(a, src.At(qx, qy)[3]);
                }
            if (a <= q[3])
                continue;
            const double k = q[3] / 255.0;
            q[0] = static_cast<uint8_t>(std::lround(q[0] * k + c.r * (1 - k)));
            q[1] = static_cast<uint8_t>(std::lround(q[1] * k + c.g * (1 - k)));
            q[2] = static_cast<uint8_t>(std::lround(q[2] * k + c.b * (1 - k)));
            q[3] = static_cast<uint8_t>(a);
        }
    img = std::move(out);
}
void NightIcon(Image& img, bool head, bool force = false, double ground = NightGround) {
    if (img.w < 12 || img.h < 12)
        return;
    int shown = 0, dark = 0;
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x)
            if (const uint8_t* p = img.At(x, y); p[3] >= 128) {
                ++shown;
                dark += (Lum(p) + 0.05) / (ground + 0.05) < 3.0;
            }
    if (!force && (!shown || (!head && dark * 3 < shown)))
        return;
    Outline(img, std::max(2, (std::min(img.w, img.h) + 16) / 24), Rgba{0xff, 0xf6, 0xdc, 255});
}
/// By day a head as light at its edge as the disc it stands on (Gulliver, Franklin's hat) gets a line in the ring's brown.
void DayFace(Image& img) {
    if (img.w < 24 || img.h < 24 || img.w > 200 || img.h > 200)
        return;
    int edge = 0, light = 0;
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x) {
            const uint8_t* p = img.At(x, y);
            if (p[3] < 200)
                continue;
            bool rim = false;
            for (const auto& [dx, dy] : {std::pair{-2, 0}, std::pair{2, 0}, std::pair{0, -2}, std::pair{0, 2}})
                rim = rim || x + dx < 0 || y + dy < 0 || x + dx >= img.w || y + dy >= img.h || img.At(x + dx, y + dy)[3] < 128;
            edge += rim, light += rim && Lum(p) > 0.6;
        }
    if (edge && light * 3 >= edge)
        Outline(img, std::max(1, (std::min(img.w, img.h) + 20) / 40), Rgba{0xa5, 0x8c, 0x5c, 255});
}
/// A face for a disc: wide and tall ones look equally big on the canvas of side s.
Image OnDisc(const Image& face, int s) {
    const Image t = draw::CropAlpha(face, 8);
    Image out{s, s};
    if (t.Empty())
        return out;
    const double k = std::min({0.80 * s / t.h, 0.94 * s / t.w, 0.86 * s / std::sqrt(double(t.w) * t.h)});
    draw::PasteC(out, draw::SizeTo(t, 0, std::round(t.w * k), std::round(t.h * k)), s / 2.0, s / 2.0);
    return out;
}
}

bool Art::LoadRows(std::string_view text, int row_at, int rows, Image& out) {
    ArtKey key;
    if (ArtKey::Parse(text, key) && ui::CardRowsKnow(key)) {
        const double w = key.Num("w", 200), h = key.Num("h", 120);
        if (w < 1 || h < 1 || w > MaxSide || h > MaxSide || w * h * 4 > static_cast<double>(MaxBytes) || key.Num("r", 0) < 0)
            return false;
        const theme::Scope scope{std::clamp(key.Int("th", 0), 0, 3)};
        if (!ui::CardArt(*this, key, row_at, rows, out))
            return false;
        if (!key.Flag("smooth"))
            theme::Grain(out, row_at);
        return true;
    }
    Image whole;
    if (!Load(text, whole))
        return false;
    Image part{whole.w, std::min(rows, whole.h - row_at)};
    if (!part.Empty())
        std::memcpy(part.rgba.data(), whole.At(0, row_at), part.rgba.size());
    out = std::move(part);
    return true;
}

/// ui/joined/<name>?th=<look>: the fixed pictures a page draws when it opens, side by side in one (acnh_joined.h).
// WHY: the host lets four finished pictures through per tick, whatever their size (mod_module_services.cpp module_asset_completed)
bool Art::BuildJoined(std::string_view name, int look, Image& out) {
    const auto blank = [](const Image& img) {
        for (size_t p = 3; p < img.rgba.size(); p += 4)
            if (img.rgba[p])
                return false;
        return true;
    };
    const auto sheet = std::find_if(joined::Sheets.begin(), joined::Sheets.end(), [&](const joined::Sheet& s) { return s.name == name; });
    if (sheet == joined::Sheets.end())
        return false;
    out = Image{sheet->w, sheet->h};
    // WHY: the host asks for a failed picture again only when its widget is drawn anew, and it does not draw a page on which nothing changed (mod_redraw.cpp PublishUi), so a sheet is tried again here and always delivered
    constexpr auto Pause = std::chrono::milliseconds{20};
    int again = 5;
    bool whole = true;
    for (const joined::Part& part : sheet->parts) {
        std::string key = ahead::InLook(part.keys[part.keys[1].empty() ? 0 : static_cast<size_t>(look)], look);
        int row_at = 0;
        const size_t rows = key.find("rows=");
        if (rows != std::string::npos && rows > 0) {
            row_at = std::atoi(key.c_str() + rows + 5);
            key.resize(rows - 1);
        }
        const auto made = [&](Image& pic) {
            try {
                return (rows == std::string::npos ? Load(key, pic) : LoadRows(key, row_at, part.h, pic)) && pic.w == part.w && pic.h == part.h && !blank(pic);
            } catch (...) {
                return false;
            }
        };
        Image pic;
        bool ok = made(pic);
        for (; !ok && again > 0; --again) {
            Forget(key);
            std::this_thread::sleep_for(Pause);
            ok = made(pic);
        }
        if (!ok) {
            ui::NoteGap("ui/joined/" + std::string{name} + ": " + key);
            Forget(key);
            whole = false;
            continue;
        }
        for (int y = 0; y < part.h; ++y)
            std::memcpy(out.At(part.x, part.y + y), pic.At(0, y), static_cast<size_t>(part.w) * 4);
    }
    const std::string which = std::string{name} + '#' + std::to_string(look);
    std::scoped_lock lock{mutex};
    if (whole)
        joined_missing.erase(which);
    else
        joined_missing.insert(which);
    return true;
}

void Art::Forget(std::string_view key_text) {
    const std::string k = std::string{key_text} + '#' + std::to_string(static_cast<int>(Language()));
    std::scoped_lock lock{mutex};
    if (const auto it = cache.find(k); it != cache.end()) {
        cached -= it->second->rgba.size();
        cache.erase(it);
        std::erase(lru, k);
    }
}

bool Art::Whole(std::string_view key_text) {
    ArtKey key;
    if (!key_text.starts_with("ui/joined/") || !ArtKey::Parse(key_text, key) || key.parts.size() != 3)
        return true;
    std::scoped_lock lock{mutex};
    return !joined_missing.contains(key.parts[2] + '#' + std::to_string(std::clamp(key.Int("th", 0), 0, 3)));
}

bool Art::Build(const ArtKey& key, Image& out) {
    const int night = key.params.contains("th") ? std::clamp(key.Int("th", 0), 0, 3) : 0;
    if (key.parts.size() == 3 && key.parts[0] == "ui" && key.parts[1] == "joined")
        return BuildJoined(key.parts[2], night, out);
    if (night && key.params.contains("nc")) {
        ArtKey lit = key;
        lit.params["c"] = key.Str("nc");
        lit.params.erase("nc");
        lit.params.erase("th");
        return BuildKey(lit, out);
    }
    if (night && key.params.contains("edge")) {
        ArtKey day = key;
        day.params.erase("th");
        day.params.erase("edge");
        if (!BuildKey(day, out))
            return false;
        if (out.w <= 120 && out.h <= 120)
            NightIcon(out, false, true);
        return true;
    }
    if (night >= 2 && theme::NightIconKey(key)) {
        ArtKey day = key;
        day.params.erase("th");
        day.params.erase("bare");
        if (!BuildKey(day, out))
            return false;
        if (out.w <= 200 && out.h <= 200 && !key.Flag("bare"))
            NightIcon(out, night == 3 && key.parts.size() > 2 && key.parts[0] == "icon" && key.parts[1] == "npc", false, night == 3 ? NightGround : BlackGround);
        return true;
    }
    const auto kind = night ? theme::KindOf(key) : theme::Kind::Picture;
    const theme::Scope scope{kind == theme::Kind::Parts ? night : 0};
    if (kind == theme::Kind::Surface) {
        if (!BuildKey(key, out))
            return false;
        const theme::Scope surface{night};
        theme::MapSurface(out, key.parts.size() > 2 && key.parts[1] == "nav" && key.parts[2] == "sheet");
        if (!key.Flag("smooth"))
            theme::Grain(out);
        if (night == 2 && key.parts.size() > 2 && key.parts[1] == "nav" && key.parts[2] == "panel" && out.h <= 200) {
            const Image src = out;
            for (int y = 0; y < out.h; ++y)
                for (int x = 0; x < out.w; ++x) {
                    if (src.At(x, y)[3] < 128)
                        continue;
                    bool edge = false;
                    for (int dy = -3; dy <= 3 && !edge; ++dy)
                        for (int dx = -3; dx <= 3 && !edge; ++dx) {
                            const int qx = x + dx, qy = y + dy;
                            edge = dx * dx + dy * dy <= 10 &&
                                   (qx < 0 || qy < 0 || qx >= out.w || qy >= out.h || src.At(qx, qy)[3] < 128);
                        }
                    if (edge) {
                        uint8_t* q = out.At(x, y);
                        q[0] = 0x8a, q[1] = 0x81, q[2] = 0x64;
                    }
                }
        }
        if (key.Flag("stripe"))
            ui::ButtonStripe(*this, out);
        return true;
    }
    if (!BuildKey(key, out))
        return false;
    const bool card = key.parts.size() > 1 && key.parts[0] == "ui" &&
                      (key.parts[1] == "tboard" || key.parts[1] == "tfact" || key.parts[1] == "tribbon");
    if (!night && key.parts.size() > 2 && key.parts[0] == "icon" && key.parts[1] == "npc" && !key.params.empty())
        DayFace(out);
    if (!card && !key.Flag("smooth"))
        theme::Grain(out);
    if (key.Flag("stripe"))
        ui::ButtonStripe(*this, out);
    return true;
}

bool Art::BuildKey(const ArtKey& key, Image& out) {
    const auto& p = key.parts;
    const std::string_view family = p[0];
    if (const int disc = key.Int("disc", 0); disc > 0 && disc <= 256 && family == "ui") {
        ArtKey own = key;
        own.params.erase("disc");
        Image pic;
        if (!BuildKey(own, pic) || pic.Empty())
            return false;
        out = Image{disc, disc};
        draw::PasteC(out, pic, disc / 2.0, disc / 2.0);
        return true;
    }
    if (family == "icon" &&
        (key.params.contains("s") || key.params.contains("w") || key.params.contains("h"))) {
        // WHY: the runtime draws images nearest-neighbour, so the module delivers the exact widget size
        ArtKey base = key;
        base.params.clear();
        Image raw;
        if (!Build(base, raw) || raw.Empty())
            return false;
        if (const Image other = RingFace(key.Str("with")); !other.Empty()) {
            Image both{raw.w * 31 / 20, raw.h * 31 / 20};
            draw::Composite(both, raw, 0, 0);
            draw::Composite(both, draw::Fit(other, raw.w, raw.h), both.w - raw.w, both.h - raw.h);
            raw = std::move(both);
        }
        if (key.Num("trim", 0) > 0) {
            Image t = draw::CropAlpha(raw, 8);
            if (!t.Empty())
                raw = std::move(t);
        }
        if (key.params.contains("sil"))
            raw = draw::ShadowOf(raw, key.Col("sil", Rgba{0xfe, 0xfb, 0xea, 255}));
        if (key.params.contains("ink")) {
            const Rgba lo = key.Col("ink0", Rgba{0x96, 0x5c, 0x16, 255}), hi = key.Col("ink", Rgba{0xff, 0xfb, 0xe9, 255});
            for (size_t q = 0; q + 3 < raw.rgba.size(); q += 4) {
                const int lum = (raw.rgba[q] * 3 + raw.rgba[q + 1] * 6 + raw.rgba[q + 2]) / 10;
                const float t = std::clamp((lum - 110) / 60.0f, 0.0f, 1.0f);
                raw.rgba[q] = static_cast<uint8_t>(lo.r + (hi.r - lo.r) * t);
                raw.rgba[q + 1] = static_cast<uint8_t>(lo.g + (hi.g - lo.g) * t);
                raw.rgba[q + 2] = static_cast<uint8_t>(lo.b + (hi.b - lo.b) * t);
            }
        }
        out = draw::SizeTo(raw, key.Num("s", 0), key.Num("w", 0), key.Num("h", 0));
        return !out.Empty();
    }
    if (family == "icon" && p.size() >= 3) {
        const std::string_view kind = p[1];
        if (kind == "item" || kind == "itemart") {
            const auto id = Number(p[2]);
            if (!id || *id < 0 || *id > 0xFFFF)
                return false;
            for (const auto& name :
                 catalog.ItemIcons(static_cast<uint16_t>(*id), kind == "itemart")) {
                out = ModelIcon(name);
                if (!out.Empty())
                    return true;
            }
            ui::NoteGap(std::string{"icon/"} + std::string{kind} + "/" + std::to_string(*id));
            return false;
        }
        if ((kind == "crit" || kind == "critbook") && p.size() >= 4) {
            const auto k = Number(p[2]);
            const auto uid = Number(p[3]);
            if (!k || !uid)
                return false;
            const auto* c = catalog.FindCritter(*k, static_cast<uint16_t>(*uid));
            if (!c)
                return false;
            if (kind == "critbook") {
                out = ModelIcon(c->book_icon);
                return !out.Empty();
            }
            const auto* it = catalog.FindItem(c->item);
            if (!it || it->menu_icon.empty())
                return false;
            out = ModelIcon(it->menu_icon);
            return !out.Empty();
        }
        if (kind == "bookfish") {
            out = ModelIcon("Layout_BookFishIcon_" + std::string{p[2]});
            return !out.Empty();
        }
        if (kind == "ftr") {
            out = ModelIcon("Layout_FtrIcon_" + std::string{p[2]});
            return !out.Empty();
        }
        if (kind == "npc") {
            out = RingFace(p[2]);
            if (const int disc = key.Int("disc", 0); disc > 0 && disc <= 256 && !out.Empty())
                out = OnDisc(out, disc);
            return !out.Empty();
        }
        if (kind == "player") {
            std::array<uint8_t, LookParts> look{};
            return ParseLook(p[2], look) && PlayerFace(*this, look, out);
        }
        if (kind == "menu") {
            out = ModelIcon("Layout_MenuIcon_" + std::string{p[2]});
            if (out.Empty())
                out = NpcFace(p[2]);
            return !out.Empty();
        }
        if (kind == "app") {
            const auto f = Number(p[2]);
            return f && *f >= 0 && *f <= 64 && BuildAppButton(*this, *f, out);
        }
        if (kind == "quest") {
            const auto g = Number(p[2]);
            if (!g || *g < 0 || *g > 999)
                return false;
            char name[64];
            std::snprintf(name, sizeof name, "Layout_DailyQuestIcon_DailyQuest%02d", *g);
            out = ModelIcon(name);
            return !out.Empty();
        }
        return false;
    }
    if (family == "num" && p.size() == 3) {
        const std::string_view digits = p[2];
        if (digits.empty() || digits.size() > 12)
            return false;
        bool ok = false;
        if (p[1] == "outline")
            ok = fonts.Number("SystemBOutline_00", digits, key.Num("h", 25),
                              key.Col("fill", draw::Color("312a1fc0")),
                              key.Col("line", draw::Color("fff1c3ff")), out);
        if (!ok || out.Empty())
            return false;
        if (const int w = std::min(key.Int("w", 0), MaxSide); w > 0 && w != out.w) {
            Image digits_img = std::move(out);
            const int box_h = digits_img.h;
            if (digits_img.w > w)
                digits_img = draw::SizeTo(digits_img, 0, w, 0);
            out = Image{w, box_h};
            const int x0 = w - digits_img.w, y0 = (box_h - digits_img.h) / 2;
            for (int y = 0; y < digits_img.h; ++y)
                std::memcpy(out.At(x0, y0 + y), digits_img.At(0, y), size_t(digits_img.w) * 4);
        }
        return true;
    }
    if (family == "font" && p.size() >= 2) {
        std::string spec = key.path.substr(5);
        const auto atlas = fonts.Atlas(spec);
        if (!atlas || atlas->atlas.Empty())
            return false;
        out = atlas->atlas;
        return true;
    }
    if (family == "photo" && p.size() == 2 && p[1] == "passport") {
        Image ph;
        if (!Passport(ph))
            return false;
        const int d = key.Int("d", 0);
        if (d > 0)
            ph = draw::Resize(ph, d, d);
        if (key.Flag("mask")) {
            const Image m = Tex("LProfileBtn", "ProfilePhotoMaskView^s");
            if (!m.Empty())
                ph = draw::Masked(ph, draw::Resize(draw::Mirror4(m), ph.w, ph.h));
        } else if (key.Flag("disc")) {
            const Image m = Tex("LPocketBtn", "Maru128_00^s");
            if (!m.Empty())
                ph = draw::Masked(ph, draw::Resize(m, ph.w, ph.h));
        }
        out = std::move(ph);
        return true;
    }
    if (family == "bg")
        return BuildBackground(*this, key, out);
    if (family == "ui" && p.size() == 4 && p[1] == "tex") {
        Image t = Tex(p[2], p[3]);
        if (t.Empty())
            return false;
        const std::string m = key.Str("m");
        t = m == "h" ? draw::MirrorH(t) : m == "v" ? draw::MirrorV(t) : m == "4" ? draw::Mirror4(t) : t;
        if (key.params.contains("c"))
            t = key.params.contains("k")
                    ? draw::Tint(t, key.Col("k", {}), key.Col("c", {}))
                    : draw::MaskTint(t, key.Flag("ink") ? theme::Ink(key.Col("c", {})) : key.Col("c", {}));
        const int w = key.Int("w", 0) > 0 ? key.Int("w", 0) : t.w;
        const int h = key.Int("h", 0) > 0 ? key.Int("h", 0) : t.h;
        const std::string fill = key.Str("fill", "stretch");
        if (fill == "tile")
            out = draw::Tile(w, h, t, key.Int("ox", 0), key.Int("oy", 0));
        else if (fill == "pill")
            out = draw::Pill(t, w, h);
        else if (fill == "nine")
            out = draw::Nine(t, std::clamp(key.Int("b", std::min(t.w, t.h) / 3), 1, std::min(t.w, t.h) / 2),
                             w, h, key.Num("r", key.Int("b", std::min(t.w, t.h) / 3)));
        else if (fill == "fit") {
            out = Image{w, h};
            draw::PasteC(out, draw::Fit(t, w, h), w / 2.0, h / 2.0);
        } else
            out = (w == t.w && h == t.h) ? t : draw::Resize(t, w, h);
        return !out.Empty();
    }
    if (family == "ui" && p.size() == 3 && p[1] == "map" && p[2] == "ring")
        return BuildMapRing(key, out);
    if (family == "ui" && p.size() == 3 && p[1] == "map" && p[2] == "marker") {
        Image face;
        if (const std::string npc = key.Str("npc"); !npc.empty()) {
            face = NpcFace(npc);
        } else if (const std::string pl = key.Str("player"); !pl.empty()) {
            std::array<uint8_t, LookParts> look{};
            if (ParseLook(pl, look))
                PlayerFace(*this, look, face);
            if (face.Empty())
                face = draw::CropAlpha(Tex("LMapIconPlayer", "FullMapIconPly^t"));
        }
        return BuildMapMarker(face, key, out);
    }
    if (family == "ui" && p.size() == 2 &&
        (p[1] == "tboard" || p[1] == "tposter" || p[1] == "tframe" || p[1] == "tpin" || p[1] == "tribbon" || p[1] == "tfact" ||
         p[1] == "tsheet" || p[1] == "tart" || p[1] == "tglyph" || p[1] == "tnote" || p[1] == "tkeep" || p[1] == "tchip"))
        return BuildTalkCard(*this, key, std::string{p[1]}, out);
    if (family == "ui" && p.size() == 3 && p[1] == "board")
        return BuildBoard(*this, key, std::string{p[2]}, out);
    if (family == "ui" && p.size() == 3 && p[1] == "ribbon")
        return ribbon::Build(*this, key, std::string{p[2]}, out);
    if (family == "ui" && (p.size() >= 3 || (p.size() == 2 && p[1] == "arrow"))) {
        if (gameicons::Build(gameicons::From(*this), key, std::string{p[1]}, p.size() > 2 ? std::string{p[2]} : std::string{}, out))
            return true;
    }
    if (family == "ui" && p.size() == 3 && p[1] == "map")
        return BuildMapArt(key, std::string{p[2]}, out);
    if (family == "ui" && p.size() == 3 && p[1] == "sec")
        return BuildSectionArt(*this, key, std::string{p[2]}, out);
    if (family == "ui" && p.size() == 3 && p[1] == "day")
        return BuildDayArt(*this, key, std::string{p[2]}, out);
    if (family == "ui" && p.size() == 3 && p[1] == "cal")
        return BuildCalendarArt(*this, key, std::string{p[2]}, out);
    if (family == "ui" && (p.size() == 3 || p.size() == 4) && p[1] == "coll")
        return BuildCollectionArt(*this, key, std::string{p[2]}, p.size() == 4 ? std::string{p[3]} : "", out);
    if (family == "ui" && p.size() == 3 && p[1] == "turn")
        return BuildTurnipArt(*this, key, std::string{p[2]}, out);
    if (family == "ui" && p.size() == 3 && p[1] == "ward")
        return BuildWardrobeArt(*this, key, std::string{p[2]}, out);
    if (family == "ui" && p.size() == 3 && p[1] == "note")
        return BuildNotebookArt(key, std::string{p[2]}, out);
    if (family == "ui" && (p.size() == 3 || p.size() == 4) && p[1] == "flow")
        return BuildFlowerArt(*this, key, std::string{p[2]}, p.size() == 4 ? static_cast<int>(Number(p[3]).value_or(0)) : 0, out);
    if (family == "ui" && p.size() == 3 && p[1] == "pockets")
        return BuildPocketsArt(key, std::string{p[2]}, out);
    if (family == "ui" && p.size() == 3 && p[1] == "sheet")
        return BuildSheetArt(key, std::string{p[2]}, out);
    if (family == "ui" && p.size() == 2 && p[1] == "solid") {
        // WHY: the rect type has no tint_bind
        out = Image(1, 1);
        out.rgba.assign(4, 255);
        return true;
    }
    if (family == "ui")
        return BuildUi(*this, key, out);
    return false;
}

gameicons::Source gameicons::From(Art& art) {
    return {[&art](const char* l, const char* t) { return art.Tex(l, t); },
            [&art](const char* n) { return art.ModelIcon(n); },
            [&art](const char* face, const std::string& t, double px, Rgba c) {
                Image i;
                art.Font().Text(face, t, px, c, i);
                return i;
            }};
}

}
