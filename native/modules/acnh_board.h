// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The Map page's board: a wooden board on an upright pin, the residents on one side and the shops on the other.
// The publisher says what is written on each side and at which angle it stands; acnh_ui_board.cpp draws a whole
// board (wood, texts, faces, thickness, knob, shadow) per angle, because the runtime cannot squeeze a picture in
// width alone.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "acnh_types.h"

namespace acnh::board {

struct Row {
    std::string name, line;
    std::string icon; ///< picture key up to its size ("icon/npc/ant00?"), "leaf" = Nook's leaf
    int tone = 0;     ///< shops: 0 closed, 1 open, 2 closes within the hour
    int a = 0, b = 0; ///< shops: hours as minutes of the game day
    bool operator==(const Row&) const = default;
};
struct Side {
    bool shops = false;
    std::string title;
    int now = -1; ///< shops: minute of the game day for the bars' marker, -1 = none
    std::vector<Row> rows;
    bool operator==(const Side&) const = default;
};
/// Number of this content; another content gets another number and a number never comes back.
int Put(const Side& s);

// ---- the turn ------------------------------------------------------------------------------------
/// Angles the board is drawn at, in degrees: 0 = residents, 180 = shops, a little past both for the swing.
inline constexpr std::array<double, 21> Angles{-7, -3.5, 0,   8,   17,  28,  40,  52,    65,  78, 90,
                                               102, 115, 128, 140, 152, 163, 172, 180, 183.5, 187};
inline constexpr int RestA = 2, Edge = 10, RestB = 18, Steps = 21;
inline constexpr int CanvasW = 428, CanvasH = 896; ///< at rest; the board's axis is the middle column
inline constexpr int AxisX = 1006, TopY = 20; ///< where the manifest puts that column and the picture's top
/// Width of the picture at an angle; always even, so the axis stays put.
int Width(int k);

struct Turn {
    double from = 0, to = 0;
    uint64_t t0 = 0;
    static constexpr double RunMs = 420, SwingMs = 160, Over = 7;
    double At(uint64_t now) const;
    bool Moving(uint64_t now) const {
        return from != to && now - t0 < static_cast<uint64_t>(RunMs + SwingMs);
    }
    void Go(bool shops, uint64_t now); ///< from the angle it has now
};
int Nearest(double angle);

/// "ui/board/a?k=<angle>&c=<content>", the content only where a side can be seen.
std::string Key(int k, int residents, int shops);
/// True from 34 ms after this picture was drawn (the host has it by then).
bool Drawn(int k, int content, uint64_t now);
/// The residents' side as the map last wrote it (publisher only): its content and how many it lists.
inline int res_content = 0, res_count = 0;

// ---- layout of the residents' side (board px, also the manifest's tap areas) ------------------------
struct Cell {
    int x, y, w, h;
};
inline constexpr int BoardW = 396, BoardH = 794, BoardX = 16, BoardY = 28;
inline constexpr int RowsTop = 74, RowsH = 712;
/// Layout class: 0 up to 3 (face over name), 1 up to 6, 2 up to 10 (a row each), 3 up to 18 (two columns).
constexpr int Class(int n) {
    return n <= 3 ? 0 : n <= 6 ? 1 : n <= 10 ? 2 : 3;
}
inline constexpr std::array<int, 4> CellW{BoardW - 16, BoardW - 16, BoardW - 16, (BoardW - 20) / 2}; ///< per class
Cell CellOf(int n, int i);

// ---- drawing ---------------------------------------------------------------------------------------
/// The game's own pictures the board is made of, out of the player's romfs; an empty one is drawn instead.
struct Game {
    Image wood; ///< WorkBenchBG: the planks of the DIY workbench, BoardH high
    Image home; ///< IconCatHome, white
    Image leaf; ///< DeviceIconShopLeaf, white
    Image pin;  ///< BoardPinBase: the pin of the bulletin board, r = light, a = shape
    Image rope; ///< FencePegRope: the rope of the rope fence, one repeat lying along x
};

struct Env {
    std::function<Image(std::string_view text, double em, Rgba c)> text; ///< tight to its ink
    std::function<double(std::string_view text, double em)> width;
    std::function<Image(const std::string& key, int s)> icon; ///< s x s
    const Game* game = nullptr;
    int mode = 0;                                             ///< 0 light, 1 dark, 2 AMOLED
};
Image Face(const Env& env, const Side& s);
Image Draw(const Image& face, int k, int mode, const Game& g);
Image Ring(int w, int h);

} // namespace acnh::board
