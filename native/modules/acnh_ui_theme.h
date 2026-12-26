// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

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
/// Mode() with C2 told apart: 3 = C2, the light theme at night (indigo paper 3b3872, wall 1c2148,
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
void Grain(Image& img, int first_row = 0);
/// C2's card face 3b3872 with a cream tint: the night colour of the yellow strips and the counter's chip.
inline constexpr uint32_t kNightStrip = 0x56527e;
/// The green and pink strips' calm night tones, kept apart from kNightStrip so a done or warning band still reads.
inline constexpr uint32_t kNightGreen = 0x3e5e6c, kNightPink = 0x64507a;
/// The night colour of a strip or chip (kNightStrip at C2), the cream chip f6ebcb's own mapping otherwise.
Rgba Strip();
/// The page of a night theme at (x, y) of 1240 x 1080: slate with a dot every 40 px, or plain black; 3 (C2):
/// the wall 1c2148 with the Original wallpaper's dots.
Rgba Page(int mode, double x, double y);

/// The module cannot read a package flag, so the manifest asks for the picture
/// "ui/th?n=<1 + theme + 4 * th.seq>" and this takes the theme out of it. th.seq (published every
/// tick) goes up with each change, so a theme that was shown before asks again.
bool Sentinel(std::string_view logical, Image& out);
int Active();
int MapLook(bool clock_night);
int Sequence();

/// A copy of the host api whose publish_text adds the active theme to the picture keys it publishes.
EdenDsmodHostApi Wrap(const EdenDsmodHostApi& host);
/// The key with its theme, or the key itself (light theme, not one of ours, game picture).
std::string Themed(std::string_view key, int mode);

}
