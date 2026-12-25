// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "acnh_diy_panel.h"
#include "acnh_publish.h"

namespace acnh::pub {

struct Good {
    std::string icon, name, price, tag;
    bool real = false, donated = false, dim = false;
    std::string fact = {};
    int count = 1;
};

struct GoodsForm {
    const char* id;
    int cols, room, lines, lines_tagged;
    int h, row, trim = 0;
    constexpr bool CountApart() const { return cols == 2; }
    constexpr int Height(int n) const { return h + (n - 1) / cols * row; }
};

constexpr int GoodsMax = 10, BellW = 23, TicketW = 34;
constexpr GoodsForm GoodsBig3{"f3", 3, 340, 1, 1, 242, 260}, GoodsTall3{"g3", 3, 340, 2, 2, 260, 276},
    GoodsTickets3{"t3", 3, 340, 1, 1, 242, 260}, GoodsBig5{"f5", 5, 204, 3, 2, 262, 274, 20}, GoodsMid5{"m5", 5, 204, 2, 2, 232, 246},
    GoodsWide3{"h3", 3, 228, 2, 2, 142, 160}, GoodsLow3{"p3", 3, 254, 1, 1, 98, 108}, GoodsRow2{"r2", 2, 320, 1, 1, 62, 70}, GoodsShelf4{"s4", 4, 244, 2, 2, 214, 232};

inline int LineW(TextWidth& w, const std::string& t, int px) {
    // WHY: the device draws a line up to 6 % wider than TextWidth measures it
    return DrawnW(w, t, px) * 106 / 100;
}

inline size_t Letters(const std::string& t) {
    return static_cast<size_t>(std::count_if(t.begin(), t.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
}

inline std::string BeforeSpace(const std::string& t, size_t at) {
    return t.substr(0, t.find_last_not_of(' ', at) + 1);
}

struct Broken {
    int cost = 0;
    std::string text;
};

inline Broken EvenBreaks(TextWidth& w, const std::string& name, int px, int room, int lines, bool hyphens) {
    if (const int wide = LineW(w, name, px); wide <= room || lines <= 1)
        return wide <= room ? Broken{wide, name} : Broken{};
    Broken best;
    const auto part = [&](const std::string& a, const std::string& b, int extra) {
        const int wide = LineW(w, a, px);
        if (a.empty() || b.empty() || wide > room)
            return;
        const Broken rest = EvenBreaks(w, b, px, room, lines - 1, hyphens);
        const int cost = std::max(wide, rest.cost) + extra;
        if (!rest.text.empty() && (best.text.empty() || cost < best.cost))
            best = {cost, a + "\n" + rest.text};
    };
    for (size_t at = name.find_first_of(" -"); at != std::string::npos; at = name.find_first_of(" -", at + 1)) {
        const bool space = name[at] == ' ';
        const std::string a = space ? BeforeSpace(name, at) : name.substr(0, at + 1), b = name.substr(at + 1);
        if (a.empty() || b.starts_with(' '))
            continue;
        const bool after_dash = space && a.ends_with(" -");
        const size_t last = Letters(a.substr(0, at)) - (at == 0 ? 0 : Letters(a.substr(0, a.find_last_of(" -", at - 1) + 1)));
        const bool dash = !space && at > 0 && name[at - 1] == ' ';
        if (space ? !b.starts_with('-') : dash || (last >= 3 && Letters(b.substr(0, b.find_first_of(" -"))) >= 4))
            part(a, b, (space || dash ? 0 : 500) + (space && last < 3 && !after_dash ? 1000 : 0) - (space && b.starts_with('(') ? 2000 : 0));
    }
    for (const WordCut& c : WordStarts(name))
        part(name.substr(0, c.at), name.substr(c.at), c.clear ? 100 : 300);
    const bool unspaced = WithoutSpaces(name);
    if (!hyphens && !unspaced)
        return best;
    for (const auto& [cuts, extra_cost] : {std::pair{NameCuts::Seams, 600}, std::pair{NameCuts::Syllables, 2000}}) {
        int extra = 0;
        const std::string cut = BreakName(w, name, px, room, &extra, cuts);
        const size_t nl = cut.find('\n');
        if ((unspaced && cuts == NameCuts::Seams) || extra < 1 || extra >= lines || nl == std::string::npos ||
            (cut[nl - 1] == '-' && name.starts_with(cut.substr(0, nl))))
            continue;
        int wide = 0;
        for (size_t a = 0, e; a <= cut.size(); a = e + 1) {
            e = std::min(cut.find('\n', a), cut.size());
            wide = std::max(wide, LineW(w, cut.substr(a, e - a), px));
        }
        if (wide <= room && (best.text.empty() || wide + extra_cost < best.cost))
            best = {wide + extra_cost, cut};
    }
    return best;
}

inline std::string FitName(TextWidth& w, const std::string& name, int px, int room, int lines, bool last_try) {
    Broken best;
    for (int n = 1; n <= (last_try ? 2 : lines); ++n)
        if (const Broken b = EvenBreaks(w, name, px, room, n, !WithoutSpaces(name)); !b.text.empty() && (best.text.empty() || b.cost + 400 * (n - 1) < best.cost))
            best = {b.cost + 400 * (n - 1), b.text};
    if (!best.text.empty() || !last_try)
        return best.text;
    int extra = 0;
    const std::string cut = BreakName(w, name, px, room, &extra, NameCuts::Syllables);
    const size_t nl = cut.find('\n');
    const bool fits = extra == 1 && nl != std::string::npos && LineW(w, cut.substr(0, nl), px) <= room && LineW(w, cut.substr(nl + 1), px) <= room;
    return fits ? cut : name;
}

struct SizedName {
    std::string text;
    int px = 0, lines = 0;
};

inline std::vector<std::pair<int, int>> NameSizes(const diy::Form& f) {
    std::vector<std::pair<int, int>> out{{f.name.px, f.name.lines}};
    if (f.small.px)
        out.emplace_back(f.small.px, f.small.lines);
    return out;
}

/// The name at the largest of the sizes at which it stands in the room; at the last one an uneven cut is taken too.
inline SizedName FitSizes(TextWidth& w, const std::string& name, const std::vector<std::pair<int, int>>& sizes, int room) {
    for (size_t k = 0; k < sizes.size(); ++k) {
        const auto [px, lines] = sizes[k];
        std::string t = FitName(w, name, px, room, lines, false);
        if (t.empty() && k + 1 == sizes.size())
            t = FitName(w, name, px, room, 2, true);
        if (!t.empty())
            return {t, px, 1 + static_cast<int>(std::count(t.begin(), t.end(), '\n'))};
    }
    return {name, sizes.back().first, sizes.back().second};
}

/// "You have 4 + 12 stored", or its sum, or the shortest form, whichever stands in the tile's one line.
inline std::string HaveWords(TextWidth& w, const diy::Form& form, bool de, const std::string& carried, const std::string& stored, const std::string& sum) {
    const std::string you = de ? "Du hast " : "You have ";
    const std::string forms[] = {stored.empty() ? you + carried : you + carried + " + " + stored + (de ? " im Lager" : " stored"), you + sum,
                                 de ? sum + " da" : "Have " + sum};
    for (const std::string& t : forms)
        if (!form.have_room || LineW(w, t, form.have_px) <= form.have_room)
            return t;
    return forms[2];
}

/// The two-column rows have the count on the picture, so every name of the game stands on their one line; the other tiles have it after the name.
inline std::string NameIn(const Good& g, const GoodsForm& form) {
    return g.count > 1 && !form.CountApart() ? g.name + " x" + std::to_string(g.count) : g.name;
}

inline bool AllFit(TextWidth& w, const std::vector<Good>& goods, const GoodsForm& form) {
    return std::all_of(goods.begin(), goods.end(), [&](const Good& g) {
        return g.name.empty() || !FitName(w, NameIn(g, form), 26, form.room, g.tag.empty() ? form.lines : form.lines_tagged, false).empty();
    });
}

inline GoodsForm GoodsPick(TextWidth& w, const std::vector<Good>& goods, const GoodsForm& form, const GoodsForm& taller) {
    return AllFit(w, goods, form) ? form : taller;
}

inline GoodsForm GoodsListForm(TextWidth& w, const std::vector<Good>& goods) {
    return goods.size() <= 3 ? GoodsPick(w, goods, GoodsBig3, GoodsTall3) : goods.size() <= 9 ? GoodsWide3 : GoodsMid5;
}

template <class O>
int GoodsTiles(O& o, TextWidth& w, const std::string& pre, const std::vector<GoodsForm>& forms, const GoodsForm& form,
               int coin_w, std::vector<Good> goods, int lift = 0) {
    for (Good& g : goods)
        g.name = NameIn(g, form);
    const int n = std::min(GoodsMax, static_cast<int>(goods.size()));
    for (const GoodsForm& f : forms)
        o.I(pre + ".n." + f.id, std::string_view(form.id) == f.id ? n : 0);
    std::vector<std::string> big(GoodsMax), shown(GoodsMax);
    bool fits = true;
    for (int k = 0; k < n; ++k) {
        const Good& g = goods[static_cast<size_t>(k)];
        big[static_cast<size_t>(k)] = FitName(w, g.name, 26, form.room, g.tag.empty() ? form.lines : form.lines_tagged, false);
        fits = fits && (g.name.empty() || !big[static_cast<size_t>(k)].empty());
    }
    if (!fits)
        std::fill(big.begin(), big.end(), std::string{});
    for (int k = 0; k < n; ++k)
        shown[static_cast<size_t>(k)] = fits ? big[static_cast<size_t>(k)] : FitName(w, goods[static_cast<size_t>(k)].name, 20, form.room, 2, true);
    o.I(pre + ".up", std::any_of(goods.begin(), goods.begin() + n, [](const Good& g) { return !g.tag.empty(); }) ? 0 : -4);
    const bool trims = std::any_of(forms.begin(), forms.end(), [](const GoodsForm& f) { return f.trim > 0; });
    const bool counts = std::any_of(forms.begin(), forms.end(), [](const GoodsForm& f) { return f.CountApart(); });
    const auto low = [&](int row) {
        for (int k = row * form.cols; k < std::min(n, (row + 1) * form.cols); ++k)
            if (std::count(shown[static_cast<size_t>(k)].begin(), shown[static_cast<size_t>(k)].end(), '\n') >=
                (goods[static_cast<size_t>(k)].tag.empty() ? 2 : 1))
                return false;
        return form.trim > 0;
    };
    int cut = 0;
    for (int k = 0; k < GoodsMax; ++k) {
        const std::string p = pre + "." + std::to_string(k) + ".";
        const Good g = k < n ? goods[static_cast<size_t>(k)] : Good{};
        const std::string& name = big[static_cast<size_t>(k)];
        o.T(p + "icon", g.icon);
        o.T(p + "name", name);
        o.T(p + "small", name.empty() ? shown[static_cast<size_t>(k)] : std::string{});
        o.T(p + "price", g.price);
        o.I(p + "on", k < n && !g.price.empty() ? 1 : 0);
        o.T(p + "fact", g.price.empty() ? g.fact : std::string{});
        o.I(p + "fon", g.price.empty() && !g.fact.empty() ? 1 : 0);
        o.I(p + "x", g.price.empty() ? 0 : -(coin_w + 8 + DrawnW(w, g.price, 26)) / 2);
        o.T(p + "tag", g.donated ? std::string{} : g.tag);
        o.T(p + "owl", g.donated ? g.tag : std::string{});
        o.I(p + "own", g.donated ? 1 : 0);
        o.I(p + "brown", !g.tag.empty() && !g.real && g.tag != "New" && g.tag != "Fake" ? 1 : 0);
        o.I(p + "red", g.tag == "New" ? 1 : 0);
        o.I(p + "grey", g.tag == "Fake" ? 1 : 0);
        o.I(p + "green", !g.tag.empty() && g.real ? 1 : 0);
        o.I(p + "dim", k < n && g.dim ? 1 : 0);
        if (counts) {
            const std::string many = g.count > 1 && form.CountApart() ? (g.count < 1000 ? "x" : "") + std::to_string(g.count) : std::string{};
            o.T(p + "cnt", many);
            o.I(p + "con", many.empty() ? 0 : many.size() < 4 ? 1 : 2);
        }
        if (!trims)
            continue;
        const int less = k < n && low(k / form.cols) ? form.trim : 0;
        o.I(p + "low", less > 0 ? 1 : 0);
        o.I(p + "tall", k < n && less == 0 ? 1 : 0);
        o.I(p + "y", lift - cut);
        o.I(p + "ny", lift - cut - less / 2);
        o.I(p + "py", lift - cut - less);
        if ((k + 1) % form.cols == 0 || k + 1 == n)
            cut += less;
    }
    return cut;
}

}
