// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The companion's small icons, made of the game's own pictures, icon masks and symbol font, all read from the
// player's romfs while the companion runs. Tried before the drawn pieces of the same keys (acnh_ui_art.cpp); a
// missing picture answers false and the drawn piece stands in.
#pragma once

#include "acnh_types.h"
#include "acnh_ui_art.h"

#include <functional>
#include <string>

namespace acnh::gameicons {

struct Source {
    std::function<Image(const char* layout, const char* texture)> tex;
    std::function<Image(const char* name)> model;                                   ///< Layout_MenuIcon_X, Layout_FtrIcon_X
    std::function<Image(const char* face, const std::string& text, double px, Rgba c)> text; ///< tight to its ink
};

/// `group`/`piece` of ui/<group>/<piece>; ui/today/wx/<type> is ("today", "wx").
bool Build(const Source& src, const ArtKey& key, const std::string& group, const std::string& piece, Image& out);
/// What the pieces read through the art builder of a page (acnh_ui_art.cpp).
Source From(Art& art);
/// Talk card mark `id` (InGlyph's numbers) within s px in `c` as it is; empty = the game has none.
Image Mark(const Source& src, int id, double s, Rgba c);
/// The bulletin board's pin, s px wide with its corner at (x, y); false (nothing drawn) without its pictures.
bool Pushpin(const Source& src, Image& out, double x, double y, double s, Rgba c, bool shadow);
/// The left end of the camera's ribbon, cut to w x h px.
Image RibbonTail(const Source& src, int w, int h, Rgba c);
/// The recipe card's soft shadow under a box of w x h px at (x, y); nothing without its picture.
void CardShadow(const Source& src, Image& out, double x, double y, double w, double h, double r, double blur, Rgba c);
/// The workbench's "New" flag round `text`, flat; empty without its pictures.
Image NewFlag(const Source& src, const Image& text, Rgba c);
/// A line of the recipes' long dashes, `len` x `thick` px, one every `step` px, in `c` as it is.
Image Dashes(const Source& src, int len, int thick, int step, Rgba c);
/// The same dashes round a box, `sw` thick on its edge; false (nothing drawn) without the picture.
bool Stitch(const Source& src, Image& out, double x0, double y0, double x1, double y1, double r, double sw, double on, double off, Rgba c);
/// Whether the key is one of the full-colour pictures no theme recolours.
bool IsPicture(std::string_view group, std::string_view piece);

} // namespace acnh::gameicons
