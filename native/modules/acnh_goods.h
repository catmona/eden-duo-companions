// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <climits>
#include <initializer_list>
#include <string>
#include <vector>

#include "acnh_publish.h"

namespace acnh::pub {

struct Good {
    std::string icon, name, price, tag;
    bool real = false, dim = false;
};

constexpr int GoodsMax = 10, GoodsInk = 3, GoodsPad = 14, BellW = 23, TicketW = 34;

constexpr int GoodsTileW(int cols) {
    return cols <= 3 ? 374 : cols == 4 ? 280 : cols == 5 ? 222 : 185;
}

inline int LineW(TextWidth& w, const std::string& t, int px) {
    // WHY: the device draws a line up to 6 % wider than TextWidth measures it
    return DrawnW(w, t, px) * 106 / 100;
}

inline std::string EvenBreak(TextWidth& w, const std::string& name, int px, int room) {
    if (LineW(w, name, px) <= room)
        return name;
    for (const char mark : {' ', '-'}) {
        std::string best;
        int least = INT_MAX;
        for (size_t at = name.find(mark); at != std::string::npos; at = name.find(mark, at + 1)) {
            const std::string a = name.substr(0, mark == '-' ? at + 1 : at), b = name.substr(at + 1);
            const int wide = std::max(LineW(w, a, px), LineW(w, b, px));
            if (!a.empty() && !b.empty() && wide < least)
                least = wide, best = a + "\n" + b;
        }
        if (least <= room)
            return best;
    }
    return {};
}

/// A name with a word too long for the tile: BreakName splits the word at a syllable.
inline std::string LongWordBreak(TextWidth& w, const std::string& name, int px, int room) {
    int extra = 0;
    const std::string two = BreakName(w, name, px, room, &extra, true);
    return extra <= 1 ? two : name;
}

template <class O>
void GoodsTiles(O& o, TextWidth& w, const std::string& pre, std::initializer_list<const char*> forms,
                const std::string& form, int cols, int coin_w, const std::vector<Good>& goods) {
    const int n = std::min(GoodsMax, static_cast<int>(goods.size()));
    for (const char* f : forms)
        o.I(pre + ".n." + f, form == f ? n : 0);
    const int ink = GoodsTileW(cols) - 2 * GoodsInk, room = ink - 2 * GoodsPad;
    for (int k = 0; k < GoodsMax; ++k) {
        const std::string p = pre + "." + std::to_string(k) + ".";
        const Good g = k < n ? goods[static_cast<size_t>(k)] : Good{};
        std::string big = EvenBreak(w, g.name, 26, room);
        // WHY: the three-column ring is 104 px: under its tag there is room for one line of 26 px, not for two
        if (cols <= 3 && !g.tag.empty() && big.find('\n') != std::string::npos)
            big.clear();
        std::string small = big.empty() ? EvenBreak(w, g.name, 20, room) : std::string{};
        if (big.empty() && small.empty())
            small = LongWordBreak(w, g.name, 20, room);
        o.T(p + "icon", g.icon);
        o.T(p + "name", big);
        o.T(p + "small", small);
        o.T(p + "price", g.price);
        o.I(p + "on", k < n && !g.price.empty() ? 1 : 0);
        o.I(p + "x", g.price.empty() ? 0 : -(coin_w + 8 + DrawnW(w, g.price, 26)) / 2);
        o.T(p + "tag", g.tag);
        o.I(p + "brown", !g.tag.empty() && !g.real ? 1 : 0);
        o.I(p + "green", !g.tag.empty() && g.real ? 1 : 0);
        o.I(p + "dim", k < n && g.dim ? 1 : 0);
    }
}

}
