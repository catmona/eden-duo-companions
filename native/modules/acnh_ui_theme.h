// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Dark and AMOLED: one colour rule for every picture the module draws itself.
//
// A picture key carries its theme as `th` (1 dark, 2 AMOLED; absent = the light look, bytes
// unchanged). While such a key is built, a theme::Scope is open on the worker thread and the drawing
// primitives pass their colours through here:
//   Fill  surfaces (card, capsule, disc): light paper turns dark, strong colours get deep enough for
//         cream text, dark ones stay
//   Ink   text, glyphs and masks on them: dark turns cream, light stays
//   Draw  flat shapes: light turns dark and dark lines turn light
// Game pictures (items, critters, faces, photos, the island) are never built with `th`.
#pragma once

#include <string>
#include <string_view>

#include "acnh_types.h"

struct EdenDsmodHostApi;

namespace acnh {
struct ArtKey;
}

namespace acnh::theme {

int Mode(); ///< 0 light, 1 dark, 2 AMOLED: of the picture being built on this thread (C2 builds as 1)
/// Mode() with C2 told apart: 3 = C2, the light theme at night (owner pick A63: indigo paper 3b3872, wall 1c2148,
/// the wallpaper's dot grain on the card faces). A key with th=3 builds as the dark look in C2's colours.
int Look();

class Scope {
public:
    explicit Scope(int mode);
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

private:
    int before;
};

Rgba Fill(Rgba c);
Rgba Ink(Rgba c);
Rgba Draw(Rgba c);
/// The round plate behind a game icon (item, critter, menu picture): on the night looks one mid slate for
/// every plate, so that dark icons (statue, sea creature, fish) and white ones both stand off it by 2:1 or
/// more (3.1 and 3.2); `light` itself on the light look. Use it wherever a game icon sits on a plate.
Rgba IconPlate(Rgba light);
/// The thin line around a surface of this light colour; a = 0 = none.
Rgba Edge(Rgba light);

enum class Kind { Parts, Surface, Picture };
/// Parts: the colours of its primitives are mapped. Surface: a texture without text, mapped pixel by
/// pixel. Picture: keeps its colours.
Kind KindOf(const ArtKey& key);
/// A game icon (icon/...) or a small game picture: at C2 a mostly dark one takes a cream sticker edge (Art::Build).
bool NightIconKey(const ArtKey& key);
void MapSurface(Image& img, bool page = false);
/// C2 only: the wallpaper's dot grain (alpha 0.10) on the pixels of the card face colour.
void Grain(Image& img);
/// The page of a night theme at (x, y) of 1240 x 1080: slate with a dot every 40 px, or plain black; 3 (C2):
/// the wall 1c2148 with the Original wallpaper's dots.
Rgba Page(int mode, double x, double y);

/// The module cannot read a package flag, so the manifest asks for the picture
/// "ui/th?n=<1 + theme + 4 * th.seq>" and this takes the theme out of it. th.seq (published every
/// tick) goes up with each change, so a theme that was shown before asks again.
bool Sentinel(std::string_view logical, Image& out);
int Active();
int Sequence();

/// A copy of the host api whose publish_text adds the active theme to the picture keys it publishes.
EdenDsmodHostApi Wrap(const EdenDsmodHostApi& host);
/// The key with its theme, or the key itself (light theme, not one of ours, game picture).
std::string Themed(std::string_view key, int mode);

} // namespace acnh::theme
