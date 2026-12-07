// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Every image the ACNH companion serves as module:acnh/<key>, built at runtime from the player's
// romfs (nothing shipped). The recipes come from the round 3 mock-ups; colour literals there are
// material/FLMC colours of the named
// panes (DATA), samples of the game's screen (LIVE) or our composition (LAYOUT), as tagged in
// the comments next to each recipe.
//
// Key grammar: "<path>[?<k>=<v>&...]". Sizes are canvas pixels; colours are "rrggbb[aa]" without
// '#'. Unknown parameters are ignored; a malformed key yields no image. Full list with defaults:
// Art::Keys() (used by tests/tools).
//
//   icon/item/<id>              pocket icon (Model/Layout_MenuIcon_<ItemMenuIcon.ResName>)
//   icon/itemart/<id>           full item art (FtrIcon/ClosetIcon/DIYRecipeIcon/...; else pocket)
//   icon/crit/<kind>/<uid>      critter's pocket icon (kind 0 insect, 1 fish, 2 sea; StatusParam
//   uid) icon/critbook/<kind>/<uid>  Critterpedia illustration icon/npc/<label>            villager
//   icon (Layout_NpcIcon_<label>) icon/app/<frame>            NookPhone app button
//   (LMenuDeviceBtn_Type frame 1..20) icon/quest/<genre>          Nook Miles+ task icon
//   (Layout_DailyQuestIcon_DailyQuest<NN>) num/outline/<digits>        SystemBOutline_00 digits
//   (?h=25&fill=312a1fc0&line=fff1c3ff) font/<spec>                 the font atlas (acnh_font.h
//   spec; also served as load_data bytes) photo/passport              the passport photo (?d=<px>
//   square; ?mask=1 ProfilePhotoMaskView) bg/<theme>/<page>           page background at canvas
//   size (?w=1240&h=1080); theme 0 =
//                               "Original" (round-2 per-page look), 1.. = the round-3 swatches
//   ui/<recipe>                 chrome elements (acnh_ui_pages.cpp)
//   icon/player/<18 hex>        a player's face (LPlayerIcon parts from the CharaMake look bytes)
//
// Display size (the runtime draws images nearest-neighbour, so keys ask for the widget size):
// icon/* and map/icon/* take ?s=<px> (fit, centred on an s x s square) or ?w=/?h= (exact; one
// alone keeps the aspect), via draw::SizeTo (linear-light area average). map/icon/<kind>?rot=90
// rotates counter-clockwise first. num/*/<digits>?w=<px> = fixed-width box, digits right-aligned.
// ui/today/photoframe takes ?c=; ui/wait/loadicon takes ?w= (the 300 x 200
// composition scaled); any ui/ key takes ?sc=<rgba> (its shadow_of silhouette, for a separate
// shadow widget).
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "acnh_lang.h"
#include "acnh_types.h"

namespace acnh {

class Romfs;
class Catalog;
class Fonts;
class Layout;

/// Parsed "<path>?k=v&k=v".
struct ArtKey {
    std::string path;
    std::vector<std::string> parts; ///< path split on '/'
    std::map<std::string, std::string, std::less<>> params;
    static bool Parse(std::string_view key, ArtKey& out);
    double Num(std::string_view k, double fallback) const;
    int Int(std::string_view k, int fallback) const;
    Rgba Col(std::string_view k, Rgba fallback) const;
    bool Flag(std::string_view k) const {
        return Int(k, 0) != 0;
    }
    std::string Str(std::string_view k, std::string fallback = {}) const;
};

class Art {
public:
    struct Sources {
        std::function<bool(std::vector<uint8_t>&, uint64_t&)> passport_jpeg;
        std::function<Lang()> language;
    };
    Art(Romfs& romfs, Catalog& catalog, Fonts& fonts, Sources sources);
    ~Art();

    /// Any key above (without "module:acnh/"). Thread-safe; results cached (LRU by bytes).
    bool Load(std::string_view key, Image& out);
    /// Representative keys of every recipe family (tests, the debug page, tools).
    static std::vector<std::string> Keys();

    // ---- shared helpers for the recipe files (acnh_ui_pages.cpp, acnh_ui_bg.cpp) ----
    /// A layout texture (selectors applied) or an empty image.
    Image Tex(std::string_view layout, std::string_view tex);
    std::shared_ptr<Layout> Lyt(std::string_view layout);
    /// First texture of Model/<archive> (icon archives); empty when missing.
    Image ModelIcon(std::string_view archive);
    Romfs& Rom() {
        return romfs;
    }
    Catalog& Cat() {
        return catalog;
    }
    Fonts& Font() {
        return fonts;
    }
    Lang Language();
    /// The passport photo, decoded (cached by revision); false when not available.
    bool Passport(Image& out);

    size_t CachedBytes();

private:
    bool Build(const ArtKey& key, Image& out);
    bool BuildKey(const ArtKey& key, Image& out);

    Romfs& romfs;
    Catalog& catalog;
    Fonts& fonts;
    Sources sources;
    std::mutex mutex;
    std::map<std::string, std::shared_ptr<const Image>> cache;
    std::vector<std::string> lru;
    size_t cached = 0;
    std::shared_ptr<const Image> photo;
    uint64_t photo_rev = 0;
};

// Recipe families (defined in acnh_ui_pages.cpp / acnh_ui_bg.cpp).
bool BuildUi(Art& art, const ArtKey& key, Image& out);
/// ui/today/wx (`piece` wx) and ui/day/<piece>: weather, cake, ring, plus, plate (acnh_ui_day.cpp).
bool BuildDayArt(const ArtKey& key, const std::string& piece, Image& out);
/// ui/sec/<piece>: the checklist's panels and their title plates (acnh_ui_section.cpp).
bool BuildSectionArt(Art& art, const ArtKey& key, const std::string& piece, Image& out);

/// ui/cal/<piece>: the calendar page (acnh_ui_calendar.cpp).
bool BuildCalendarArt(Art& art, const ArtKey& key, const std::string& piece, Image& out);
bool BuildTurnipArt(Art& art, const ArtKey& key, const std::string& piece, Image& out); // ui/turn/*
bool BuildWardrobeArt(Art& art, const ArtKey& key, const std::string& piece, Image& out); // ui/ward/*
bool BuildNotebookArt(const ArtKey& key, const std::string& piece, Image& out); // ui/note/*
/// ui/coll/<piece>, ui/coll/tab/<name>: the Collection (acnh_ui_collection.cpp).
bool BuildCollectionArt(Art& art, const ArtKey& key, const std::string& piece, const std::string& name, Image& out);
bool BuildFlowerArt(Art& art, const ArtKey& key, const std::string& piece, int id, Image& out); // ui/flow/*
/// ui/crit/<piece>: sheet, cells, critters, name plate, hours bar (acnh_ui_critters.cpp).
bool BuildCritterArt(Art& art, const ArtKey& key, const std::string& piece, Image& out);
/// ui/pockets/<piece>: ring, close, sel, savings, diy (acnh_ui_pockets.cpp).
bool BuildPocketsArt(const ArtKey& key, const std::string& piece, Image& out);
/// The pocket bubble with its top half widened to a fuller curve (exponent n).
Image FullShoulders(const Image& in, double n);
/// ui/sheet/* (acnh_ui_sheets.cpp)
bool BuildSheetArt(const ArtKey& key, const std::string& piece, Image& out);
/// ui/tboard, tposter, tpin, tribbon, tfact, tsheet, tart, tglyph (`piece`): the talk card's pictures (acnh_ui_tcard.cpp).
bool BuildTalkCard(Art& art, const ArtKey& key, const std::string& piece, Image& out);
#if EDEN_ACNH_DIAGNOSTICS
/// One line per talk card picture built since the last call: piece, size, build ms, poster source.
std::string TakeTalkCardLog();
#endif
/// ui/map/marker: the Map badge around `face` (acnh_ui_marker.cpp).
/// ui/map/ring?w=&h=: the ground ring under a selected villager (acnh_ui_marker.cpp).
bool BuildMapRing(const ArtKey& key, Image& out);
/// acnh_ui_board.cpp: ui/board/a?k=&c= the Map page's board at an angle, ui/board/ring?w=&h= the mark of a picked resident.
bool BuildBoard(Art& art, const ArtKey& key, const std::string& piece, Image& out);
/// acnh_ui_map.cpp: ui/map/<piece>, the Map page's zoom frame.
bool BuildMapArt(const ArtKey& key, const std::string& piece, Image& out);
bool BuildMapMarker(const Image& face, const ArtKey& key, Image& out);
bool BuildBackground(Art& art, const ArtKey& key, Image& out);
bool BuildAppButton(Art& art, int frame, Image& out);
/// "icon/player/<18 hex>" for a player's CharaMake look bytes (acnh_live.h P::Look, n >= 9): the
/// face the game's LPlayerIcon composes, as acnh_ui_art.cpp draws it. "" when an index is out of
/// the game's tables (the caller keeps its fallback picture).
std::string PlayerFaceKey(const uint8_t* look, size_t n);
/// The theme list: index -> BACKGROUNDS.tsv catalog number (0 = Original, not a catalog row).
const std::vector<int>& ThemeCatalogNumbers();

} // namespace acnh
