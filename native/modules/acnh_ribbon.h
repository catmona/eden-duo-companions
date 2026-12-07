// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The island-name ribbon on Home in the player's colour (owner ask A74).
//
// The colours are the game's wrapping papers (Model/Layout_MenuIcon_WPaper<Colour>), each read from the paper roll
// of its menu icon at runtime, never typed: rows 44-80, cols 30-62 of the 128 px icon, the opaque pixels whose
// brightness lies between the 30th and 85th percentile, their median (mocks/pilot3/home.py paper_hex). The table
// below only says which paper each theme name stands for (a design choice, mocks/pilot3/NOTES.md section 5).
//
// The ribbon (the map's banner: two MapFullBase ends and the yellow body between them) is recoloured by hue: every
// ribbon pixel (hue 8-54 and saturation over 60 on the 0-255 scale) takes the paper's hue, its saturation and value
// scaled by paper / body, so the folds keep their shading. The name goes in cream fffbe9 or INK 3a2b18, whichever
// contrasts more with the body; when neither reaches 4.5:1 the ribbon is darkened in 3 % steps (at most 30 %) under
// cream. Default is the board's own yellow, untouched.
//
// Pictures (never themed: the player's colour stays the same in the dark and black looks):
//   ui/ribbon/band?k=<preset>&w=<px>   the whole ribbon, w x 102 (body 76 high at the top, ends and their shadow below)
//   ui/ribbon/paper?k=<preset>&s=<px>  the preset's paper icon, cropped to its picture, fitted to s (Default = Yellow)
//   ui/ribbon/ring?w=<px>&h=<px>       the menu cursor: a 4 px gold ring around a w x h tile (outside it by 4 px)
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "acnh_types.h"

namespace acnh {
class Art;
struct ArtKey;
} // namespace acnh

namespace acnh::ribbon {

struct Preset {
    const char* key;   ///< picture key value
    const char* name;  ///< the theme name under its tile
    const char* paper; ///< WPaper<paper>, null = Default (the board's yellow)
};
constexpr int Count = 15;
const Preset& At(int k); ///< k outside 0..Count-1 = Default

constexpr int Slot = 354; ///< kept-flag slot (keptflags.py; after the notebook's 18-353)
constexpr int Height = 102;

/// How a preset looks, from its paper.
struct Look {
    bool sampled = false; ///< the paper was read (false: Default's yellow stands in)
    Rgba paper{};         ///< the paper roll's colour
    Rgba body{};          ///< the ribbon body under the name, after the recolour and any darkening
    bool cream = false;   ///< name ink: true cream fffbe9, false INK 3a2b18
    double darker = 0;    ///< how much the ribbon was darkened, 0 .. 0.3
    double contrast = 0;  ///< name ink against body (WCAG)
};
/// Cached per preset; reads the paper icon from `romfs` the first time (thread-safe).
Look LookOf(Romfs* romfs, int k);
/// The paper roll's colour of a 128 px WPaper icon (scaled boxes for other sizes); a = 0 when it has none.
Rgba SamplePaper(const Image& icon);
double Contrast(Rgba a, Rgba b);
/// Band width for an island name of `name_w` (TextWidth units at text_scale 10, island.name.w): the body widths of
/// the map's banner buckets (230 .. 450) plus its two 38 px ends.
int BandWidth(int64_t name_w);

/// ui/ribbon/* pictures. False when not one of them.
bool Build(Art& art, const ArtKey& key, const std::string& piece, Image& out);

/// The player's pick: kept in the persist flag rib.keep (manifest patch_v5ribbon.py), the sheet open or not.
struct State {
    int pick = 0;
    bool open = false;
    bool loaded = false;
    int seq = 0; ///< goes up with every pick (the press dip and the picture swap)
    // motion clocks (live::NowMs, set by the publisher when it sees the change; 0 = none yet)
    bool seen_open = false;
    int seen_seq = 0;
    uint64_t open_ms = 0; ///< the sheet came in (CmnDialog_In)
    uint64_t dip_ms = 0;  ///< the last press dip began (the hold that opened the sheet, or a pick)

    void Load(int64_t v) {
        if (!loaded && v >= 0 && v < Count)
            pick = static_cast<int>(v);
        loaded = true;
    }
    /// rib_open, rib_close, rib_pick <k>, rib_toggle. False = not ours or refused.
    bool Action(std::string_view n, int64_t a);
};

/// CmnDialog_In (the game's bflan, 30 fps frames): scale x1000 .944 at f0, 1.03 at f5, 1 from f8.
int SheetScale(uint64_t age_ms);
/// CmnDialog_In alpha: 0 in f0, 1 from f1.
bool SheetShown(uint64_t age_ms);
/// LCmnDecideBtnPlus_Decide press dip, scale x1000: 1 at f0, .9 at f2, .962 at f4, 1 from f6.
int Dip(uint64_t age_ms);

/// "No picked colour": Default's yellow. Spelled out because acnh::Rgba{} is opaque black (a defaults to 255), which
/// SetColour would take as a real colour (the black Default ribbon on the Thor, v5-ribbon2).
inline constexpr Rgba NoColour{0, 0, 0, 0};
/// The colour Home's ribbon takes (a = 0: the default yellow) and its name ink; set by the publisher every tick.
void SetColour(Rgba body, bool cream);
/// The colour and ink packed, for the map's cache key.
uint64_t ColourKey();

/// The key of the band picture for `pick` and the island name width.
std::string BandKey(int pick, int64_t name_w);

} // namespace acnh::ribbon

namespace acnh {
// Home's ribbon (v5 Home, acnh_ui_pages.cpp ui/v5/ribbon): the face in the picked colour on a 720 x 118 canvas
inline constexpr int RibbonH = 118;
inline constexpr int RibbonCanvasW = 720;
inline constexpr const char* RibbonYellow = "ffec4c"; ///< the default ribbon colour (the game's map banner)
std::string RibbonDefaultKey();
/// Recolours the ribbon's own pixels of `img` (hue 8-54, saturation over 60) from the yellow body `from` to `to` as the
/// band does (mocks/pilot3/home.py board_ribbon): hue set to to's, saturation and value scaled by to / from, so the
/// ends and their folds keep their shading. No change when to equals from.
void RibbonRecolour(Image& img, Rgba from, Rgba to);
/// rib.src (ui/v5/ribbon?w=<face>&c=<the pick's colour>), rib.w (face + 88), rib.ink (1 = cream name)
void PublishRibbon(const std::string& island, int name_w10,
                   const std::function<void(const char*, const std::string&)>& text,
                   const std::function<void(const char*, int64_t)>& integer);
} // namespace acnh
