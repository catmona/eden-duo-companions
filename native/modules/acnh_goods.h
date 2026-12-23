// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "acnh_publish.h"

namespace acnh::pub {

struct Good {
    std::string icon, name, price, tag;
    bool real = false, dim = false;
};

struct GoodsForm {
    const char* id;
    int cols, room;
    bool two_lines, two_under_tag;
    int h, row;
    constexpr int Height(int n) const { return h + (n - 1) / cols * row; }
};

constexpr int GoodsMax = 10, BellW = 23, TicketW = 34, ShortTagPx = 72;
constexpr GoodsForm GoodsBig3{"f3", 3, 340, true, false, 242, 260}, GoodsTickets3{"t3", 3, 340, true, false, 242, 260},
    GoodsBig5{"f5", 5, 188, true, true, 242, 260}, GoodsMid5{"m5", 5, 188, true, true, 226, 244},
    GoodsWide3{"h3", 3, 204, true, true, 142, 160}, GoodsLow3{"p3", 3, 250, false, false, 104, 114},
    GoodsShelf4{"s4", 4, 250, false, false, 196, 214};

constexpr GoodsForm GoodsListForm(int n) { return n <= 3 ? GoodsBig3 : n <= 9 ? GoodsWide3 : GoodsMid5; }

inline int LineW(TextWidth& w, const std::string& t, int px) {
    // WHY: the device draws a line up to 6 % wider than TextWidth measures it
    return DrawnW(w, t, px) * 106 / 100;
}

inline std::string EvenBreak(TextWidth& w, const std::string& name, char mark, int px, int room) {
    std::string best;
    int least = room + 1;
    for (size_t at = name.find(mark); at != std::string::npos; at = name.find(mark, at + 1)) {
        const std::string a = name.substr(0, mark == '-' ? at + 1 : at), b = name.substr(at + 1);
        const int wide = std::max(LineW(w, a, px), LineW(w, b, px));
        if (!a.empty() && !b.empty() && wide < least)
            least = wide, best = a + "\n" + b;
    }
    return best;
}

inline std::string FitName(TextWidth& w, const std::string& name, int px, int room, bool two_lines, bool last_try) {
    if (LineW(w, name, px) <= room)
        return name;
    if (!two_lines && !last_try)
        return {};
    std::string fit = EvenBreak(w, name, ' ', px, room);
    if (fit.empty() && (last_try || name.find(' ') == std::string::npos))
        fit = EvenBreak(w, name, '-', px, room);
    if (fit.empty() && (last_try || BreaksAnywhere(name))) {
        int extra = 0;
        fit = BreakName(w, name, px, room, &extra, true);
        if (extra > 1 || (!last_try && fit.find('\n') == std::string::npos))
            fit = last_try ? name : std::string{};
    }
    return fit;
}

template <class O>
void GoodsTiles(O& o, TextWidth& w, const std::string& pre, const std::vector<GoodsForm>& forms, const GoodsForm& form,
                int coin_w, const std::vector<Good>& goods) {
    const int n = std::min(GoodsMax, static_cast<int>(goods.size()));
    for (const GoodsForm& f : forms)
        o.I(pre + ".n." + f.id, std::string_view(form.id) == f.id ? n : 0);
    std::vector<std::string> big(GoodsMax);
    for (int row = 0; row < n; row += form.cols) {
        const int end = std::min(n, row + form.cols);
        bool fits = true;
        for (int k = row; k < end; ++k) {
            const Good& g = goods[static_cast<size_t>(k)];
            const bool two = form.two_lines && (form.two_under_tag || g.tag.empty());
            big[static_cast<size_t>(k)] = FitName(w, g.name, 26, form.room, two, false);
            fits = fits && (g.name.empty() || !big[static_cast<size_t>(k)].empty());
        }
        if (!fits)
            std::fill(big.begin() + row, big.begin() + end, std::string{});
    }
    for (int k = 0; k < GoodsMax; ++k) {
        const std::string p = pre + "." + std::to_string(k) + ".";
        const Good g = k < n ? goods[static_cast<size_t>(k)] : Good{};
        const std::string& name = big[static_cast<size_t>(k)];
        const bool longer = DrawnW(w, g.tag, 20) > ShortTagPx;
        o.T(p + "icon", g.icon);
        o.T(p + "name", name);
        o.T(p + "small", name.empty() ? FitName(w, g.name, 20, form.room, true, true) : std::string{});
        o.T(p + "price", g.price);
        o.I(p + "on", k < n && !g.price.empty() ? 1 : 0);
        o.I(p + "x", g.price.empty() ? 0 : -(coin_w + 8 + DrawnW(w, g.price, 26)) / 2);
        o.T(p + "tag", g.tag);
        o.I(p + "brown", !g.tag.empty() && !g.real ? 1 : 0);
        o.I(p + "green", !g.tag.empty() && g.real && !longer ? 1 : 0);
        o.I(p + "wide", g.real && longer ? 1 : 0);
        o.I(p + "dim", k < n && g.dim ? 1 : 0);
    }
}

}
