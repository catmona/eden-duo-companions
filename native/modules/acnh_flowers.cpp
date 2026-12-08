// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_flowers.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace acnh::flowers {

namespace {

constexpr char Key[] = "module:acnh/";
constexpr char Letters[] = "rwypoukbgd";
constexpr const char* ColourKey[] = {"red",    "white", "yellow", "pink",  "orange",
                                     "purple", "black", "blue",   "green", "gold"};
/// The v5 page's colour words, by place in "rwypoukbgd": English, its plural, German.
struct Word {
    const char *en, *ens, *de;
};
constexpr Word Words[] = {{"red", "reds", "Rot"},          {"white", "whites", "Weiß"},   {"yellow", "yellows", "Gelb"},
                          {"pink", "pinks", "Rosa"},       {"orange", "oranges", "Orange"}, {"purple", "purples", "Lila"},
                          {"black", "blacks", "Schwarz"},  {"blue", "blues", "Blau"},     {"green", "greens", "Grün"},
                          {"gold", "golds", "Gold"}};
std::string Upper(std::string s) {
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z')
        s[0] = static_cast<char>(s[0] - 'a' + 'A');
    return s;
}
constexpr int64_t First = 120, Each = 140, Slide = 620, Pop = 600; // ms
constexpr int Out = 960;                                          // a card waits right of the screen

/// The spring of the companion's ticks: 0 to 1, a little over.
double Spring(double x) {
    return x <= 0 ? 0 : x >= 1 ? 1 : 1 - std::exp(-6 * x) * std::cos(9 * x);
}
/// For the way of a whole card: it goes only some 1 % too far.
double Settle(double x) {
    return x <= 0 ? 0 : x >= 1 ? 1 : 1 - std::exp(-7 * x) * std::cos(4 * x);
}
int Milli(double v) {
    return static_cast<int>(std::lround(v * 1000));
}

struct Steps {
    const data::StepRow* p = nullptr;
    int n = 0;
};
Steps Of(int species) {
    Steps s;
    for (const data::StepRow& r : data::Steps)
        if (r.species == species) {
            if (!s.p)
                s.p = &r;
            s.n = std::min(s.n + 1, MaxSteps);
        }
    return s;
}

bool Makes(const data::StepRow& r, int gene) {
    for (const int8_t* g = r.gene; *g >= 0; ++g)
        if (*g == gene)
            return true;
    return false;
}

int ItemOf(int species, char colour) {
    const data::SpeciesRow& s = data::Species[species];
    const char* at = std::strchr(s.order, colour);
    return at && *at ? s.item[at - s.order] : 0;
}

std::string Pic(int species, char colour, bool here, int w, int h) {
    const std::string id = std::to_string(ItemOf(species, colour));
    if (id == "0") // a species without data
        return {};
    return std::string{Key} + (here ? "ui/flow/pic/" + id + "?w=" : "ui/flow/fade/" + id + "?w=") +
           std::to_string(w) + "&h=" + std::to_string(h);
}

/// Which parents of a step stand on the island. Two of the same kind need two plants.
std::pair<bool, bool> Here(const data::StepRow& r, const Island& is) {
    const int order = is.Order();
    const auto have = [&](const data::Parent& p) -> int {
        return p.special && order >= 0 ? is.by[order][r.species][p.gene] : is.colour[r.species][ColourAt(p.colour)];
    };
    int a = have(r.a), b = have(r.b);
    if (r.a.colour == r.b.colour) {
        if (order < 0 || r.a.special == r.b.special) {
            if (order < 0 || !r.a.special || r.a.gene == r.b.gene)
                --b;
        } else if (r.a.special) {
            b -= a > 0;
        } else {
            a -= b > 0;
        }
    }
    return {a > 0, b > 0};
}

bool Done(const data::StepRow& r, const Island& is) {
    const int order = is.Order();
    if (!r.special || order < 0)
        return is.colour[r.species][ColourAt(r.colour)] > 0;
    for (const int8_t* g = r.gene; *g >= 0; ++g)
        if (is.by[order][r.species][*g])
            return true;
    return false;
}

/// The mark of a flower that looks like others: 0 = none, -1 = from a seed bag, else the step it comes from.
int Mark(const Steps& st, int n, const data::Parent& p) {
    if (!p.special)
        return 0;
    const data::SpeciesRow& s = data::Species[st.p[n].species];
    const char* at = std::strchr(s.order, p.colour);
    if (at && *at && s.seed[at - s.order] == p.gene)
        return -1;
    for (int i = n - 1; i >= 0; --i)
        if (Makes(st.p[i], p.gene))
            return i + 1;
    return 0;
}

std::string MarkPic(int mark) {
    return mark == 0  ? std::string{}
           : mark < 0 ? std::string{Key} + "ui/flow/bag?s=46"
                      : std::string{Key} + "ui/flow/step?s=42&n=" + std::to_string(mark);
}

} // namespace

int ColourAt(char letter) {
    const char* at = std::strchr(Letters, letter);
    return at && *at ? static_cast<int>(at - Letters) : 0;
}

char ColourOf(int species, int genotype) {
    const char* t = data::Species[species].table;
    return *t && genotype >= 0 && genotype < 81 ? t[genotype] : '.';
}

std::array<double, 81> Children(int a, int b) {
    std::array<double, 81> out{};
    out[0] = 1;
    for (const int m : {27, 9, 3, 1}) { // a parent gives one of its two alleles: value / 2 is its chance of a 1
        const double p = (a / m % 3) / 2.0, q = (b / m % 3) / 2.0;
        const double part[3] = {(1 - p) * (1 - q), p * (1 - q) + q * (1 - p), p * q};
        std::array<double, 81> next{};
        for (int g = 0; g < 81; ++g)
            for (int v = 0; out[g] > 0 && v < 3; ++v)
                if (part[v] > 0)
                    next[g + v * m] += out[g] * part[v];
        out = next;
    }
    return out;
}

double Percent(const data::StepRow& r) {
    const std::array<double, 81> kids = Children(r.a.gene, r.b.gene);
    double sum = 0;
    for (int g = 0; g < 81; ++g)
        if (kids[g] > 0 && (r.special ? Makes(r, g) : ColourOf(r.species, g) == r.colour))
            sum += kids[g];
    return sum * 100;
}

std::string PercentText(double v, bool comma) {
    char b[16];
    const bool whole = v >= 3 || std::fabs(v - std::round(v)) < 0.05;
    std::snprintf(b, sizeof b, whole ? "%.0f%%" : "%.1f%%", v);
    if (char* dot = comma ? std::strchr(b, '.') : nullptr)
        *dot = ',';
    return b;
}

void Page::Set(int sp, bool read, const Island& next, bool com, int64_t ms, bool still) {
    const Steps st = Of(sp);
    const bool other = !any || sp != species;
    if (other || still) {
        start = ms;
        bump = {};
        ticked = {};
        lists += other;
    } else if (ok && read) {
        const char* order = data::Species[sp].order;
        for (int i = 0; order[i]; ++i)
            if (next.colour[sp][ColourAt(order[i])] > island.colour[sp][ColourAt(order[i])])
                bump[i] = ms;
        for (int i = 0; i < st.n; ++i)
            if (Done(st.p[i], next) && !Done(st.p[i], island))
                ticked[i] = ms;
    }
    any = true;
    species = sp;
    ok = read;
    comma = com;
    if (read)
        island = next;
}

bool Page::Moving(int64_t ms) const {
    const auto runs = [&](int64_t from) { return from && ms - from < Pop; };
    return ms - start < First + Each * 6 + Slide + Pop || std::any_of(bump.begin(), bump.end(), runs) ||
           std::any_of(ticked.begin(), ticked.end(), runs);
}

void Page::Facts(int64_t ms) {
    ints.clear();
    texts.clear();
    const auto I = [&](std::string k, int64_t v) { ints.emplace_back("flow." + std::move(k), v); };
    const auto T = [&](std::string k, std::string v) { texts.emplace_back("flow." + std::move(k), std::move(v)); };
    const data::SpeciesRow& s = data::Species[species];
    const int n = static_cast<int>(std::strlen(s.order));
    I("sp", species);
    for (int i = 0; i < 8; ++i)
        T("icon." + std::to_string(i), Pic(i, data::Species[i].order[0], true, 54, 54));
    I("cn", n);
    for (int i = 0; i < n; ++i) {
        const std::string c = "c." + std::to_string(i) + ".";
        const int have = island.colour[species][ColourAt(s.order[i])];
        const double x = bump[i] ? static_cast<double>(ms - bump[i]) / Pop : 1;
        I(c + "x", 336 + 864 * (2 * i + 1) / (2 * n));
        T(c + "pic", Pic(species, s.order[i], !ok || have, 76, 76));
        T(c + "n", ok && have ? std::to_string(have) : "");
        T(c + "no", ok && !have ? "-" : "");
        // it starts smaller, swells past its size and comes back, and the number hops once
        I(c + "pop", Milli(0.7 + 0.3 * (1 + 1.6 * (Spring(x) - 1))));
        I(c + "hop", x >= 0.5 ? 0 : -std::lround(14 * std::sin(6.2831853 * x)));
    }

    const Steps st = Of(species);
    I("n", st.n);
    I("list", lists);
    for (int i = 0; i < st.n; ++i) {
        const data::StepRow& r = st.p[i];
        const std::string c = "s." + std::to_string(i) + ".";
        const auto [a, b] = ok ? Here(r, island) : std::pair{true, true};
        const bool done = ok && Done(r, island);
        const int row = std::min(i, 6); // what is below the screen comes with the last one
        const double in = static_cast<double>(ms - start - First - Each * row);
        I(c + "x", std::lround(Out * (1 - Settle(in / Slide))));
        T(c + "card", std::string{Key} + "ui/flow/card?w=864&h=146&on=" + (a && b ? "1" : "0"));
        T(c + "a", Pic(species, r.a.colour, a, 84, 84));
        T(c + "b", Pic(species, r.b.colour, b, 84, 84));
        T(c + "am", MarkPic(Mark(st, i, r.a)));
        T(c + "bm", MarkPic(Mark(st, i, r.b)));
        bool used = false; // a later step asks for exactly this flower
        for (int k = i + 1; k < st.n; ++k)
            used |= Mark(st, k, st.p[k].a) == i + 1 || Mark(st, k, st.p[k].b) == i + 1;
        T(c + "cm", MarkPic(used ? i + 1 : 0));
        T(c + "c", Pic(species, r.colour, true, 84, 84));
        I(c + "pop", Milli(Spring((in - 240) / Pop)));
        T(c + "name", ColourKey[ColourAt(r.colour)]); // the publisher puts the word in
        T(c + "pct", PercentText(Percent(r), comma));
        I(c + "done", done);
        I(c + "tick", Milli(!done       ? 0
                            : ticked[i] ? Spring(static_cast<double>(ms - ticked[i]) / Pop)
                                        : Spring((in - 420) / Pop)));
    }

    // v5 page (context/mocks/p3/flowers.png): grown colours, the next three pairs to try, the next goal
    int grown = 0;
    for (int i = 0; i < n; ++i) {
        const std::string c = "c." + std::to_string(i) + ".";
        const bool have = ok && island.colour[species][ColourAt(s.order[i])] > 0;
        grown += have;
        I(c + "on", have);
        T(c + "name", ColourKey[ColourAt(s.order[i])]); // the publisher puts the word in
        T(c + "v5", Pic(species, s.order[i], !ok || have, 72, 72));
    }
    I("v5.grown", ok ? grown : -1);
    // the tiles are laid out for 6, 7 and 9 colours: L<count>.<i> = 0 another layout, 1 grown, 2 not grown (yet)
    for (const int l : {6, 7, 9})
        for (int i = 0; i < l; ++i)
            I("L" + std::to_string(l) + "." + std::to_string(i),
              l != n ? 0 : (ok && island.colour[species][ColourAt(s.order[i])] > 0) || !ok ? 1 : 2);
    const auto word = [&](char colour, bool plural) -> std::string {
        const Word& w = Words[ColourAt(colour)];
        return comma ? w.de : plural ? w.ens : w.en;
    };
    const auto seed = [&](const data::Parent& p) {
        const char* at = std::strchr(s.order, p.colour);
        return at && *at && s.seed[at - s.order] == p.gene;
    };
    const auto crop = [](std::string pic) { return pic.empty() ? pic : pic + "&crop=1"; };
    const auto bought = [&](char colour) { // a colour sold as seeds: never a pair's aim, nor the goal
        const char* at = std::strchr(s.order, colour);
        return at && *at && s.seed[at - s.order] >= 0;
    };
    const auto both = [&](char x, char y) {
        return x == y ? (comma ? "zwei " + word(x, false) : "two " + word(x, true))
                      : word(x, false) + (comma ? " und " : " and ") + word(y, false);
    };
    // the pairs: first the steps that breed a colour no seed bag sells (roses: orange, pink, purple, black ...), then,
    // when fewer than three are left, the hybrid steps (a special white or red on the way to blue)
    int pick[3], shown = 0, goal = -1;
    for (const bool pass : {true, false})
        for (int i = 0; i < st.n && shown < 3; ++i) {
            const data::StepRow& r = st.p[i];
            if ((ok && Done(r, island)) || bought(r.colour) != !pass)
                continue;
            pick[shown++] = i;
        }
    // the goal is the far end of the chain: the last colour not grown that no seed bag sells (roses: blue), so it
    // does not repeat the first pair above (b05); `ahead` counts the steps not done on the way to it
    int ahead = 0;
    for (int i = st.n - 1; i >= 0 && goal < 0; --i)
        if (!(ok && Done(st.p[i], island)) && !bought(st.p[i].colour))
            goal = i;
    for (int i = 0; i <= goal; ++i)
        ahead += !(ok && Done(st.p[i], island)) && !bought(st.p[i].colour);
    bool seeds = true; // every pair shown is of seed-bag flowers
    for (int k = 0; k < shown; ++k) {
        const data::StepRow& r = st.p[pick[k]];
        const std::string c = "p." + std::to_string(k) + ".";
        const auto [a, b] = ok ? Here(r, island) : std::pair{true, true};
        I(c + "on", 1);
        // the parents in their own colours (what to look for), the flower filling its tile; the note says which are missing
        T(c + "a", crop(Pic(species, r.a.colour, true, 76, 76)));
        T(c + "b", crop(Pic(species, r.b.colour, true, 76, 76)));
        T(c + "c", crop(Pic(species, r.colour, true, 76, 76)));
        // the line says how many children wear the colour (white x red roses: pink 28 and 31, 1 in 2), not the odds of
        // the one genotype a later step keeps (b06: "1 in 4 will be pink")
        const std::array<double, 81> kids = Children(r.a.gene, r.b.gene);
        double pct = 0;
        for (int g = 0; g < 81; ++g)
            pct += ColourOf(species, g) == r.colour ? kids[g] * 100 : 0;
        const long in = pct > 0 ? std::max(1L, std::lround(100 / pct)) : 0;
        T(c + "line", (comma ? "1 von " : "1 in ") + std::to_string(in) + (comma ? " wird " : " will be ") + word(r.colour, false));
        const bool sa = seed(r.a), sb = seed(r.b);
        seeds &= sa && sb;
        std::string note;
        if (!ok)
            note = "";
        else if (a && b)
            note = comma ? "Beide auf deiner Insel" : "Both on your island";
        else {
            const bool one = a || b;
            const char need = !a ? r.a.colour : r.b.colour;
            const bool buy = (!a ? sa : true) && (!b ? sb : true);
            // seed bags: "Buy white seeds" for a pair of two whites, "Buy white and red seeds"
            const std::string what = one || (buy && r.a.colour == r.b.colour) ? word(need, false) : both(r.a.colour, r.b.colour);
            note = buy ? (comma ? "Samen: " + what : "Buy " + what + " seeds")
                       : (comma ? "Es fehlt: " + what : "Breed " + what + " first");
        }
        T(c + "note", note);
    }
    for (int j = shown; j < 3; ++j)
        I("p." + std::to_string(j) + ".on", 0);
    // the empty-tile rule is about the pairs, so it sits on their card (b05: it was under "Next goal")
    const std::string tile = comma ? " · neben jedem Paar ein Feld frei" : " · an empty tile beside each pair";
    T("v5.pnote", shown == 0 ? "" : (seeds ? (comma ? "Eltern aus Samen" : "parents from seed bags")
                                           : (comma ? "Samen- und gezüchtete Eltern" : "seed-bag and bred parents")) + tile);
    I("v5.goal", goal >= 0 ? 1 : 0);
    if (goal >= 0) {
        const data::StepRow& r = st.p[goal];
        T("v5.goal.pic", crop(Pic(species, r.colour, true, 56, 56)));
        const int ha = island.colour[species][ColourAt(r.a.colour)], hb = island.colour[species][ColourAt(r.b.colour)];
        const int pairs = r.a.colour == r.b.colour ? ha / 2 : std::min(ha, hb);
        const std::string what = Upper(word(r.colour, false)) + ": ";
        // with no pair ready, the goal says what makes one, not "0 pairs ready"
        const bool shownGoal = std::find(pick, pick + shown, goal) != pick + shown;
        const std::string steps = std::to_string(ahead) + (comma ? (ahead == 1 ? " Schritt entfernt" : " Schritte entfernt")
                                                                 : (ahead == 1 ? " step away" : " steps away"));
        const std::string from = (comma ? "aus " : "from ") + both(r.a.colour, r.b.colour) +
                                 (r.a.special || r.b.special ? (comma ? ", dafür gezüchtet" : " bred for it") : "");
        // the line under it says what the line above does not: the pair that makes it, or how far it is
        T("v5.goal.sub", !ok ? "" : pairs == 0 && !shownGoal ? from : pairs == 0 ? steps : from);
        T("v5.goal.line", !ok          ? what + (comma ? "die seltenste Farbe" : "the rarest color")
                          : pairs == 0 && !shownGoal ? what + std::to_string(ahead) + (comma ? (ahead == 1 ? " Schritt entfernt" : " Schritte entfernt")
                                                                                             : (ahead == 1 ? " step away" : " steps away"))
                          : pairs == 0 ? what + (comma ? "aus " : "from ") + both(r.a.colour, r.b.colour)
                                       : what + std::to_string(pairs) + (comma ? (pairs == 1 ? " Paar bereit" : " Paare bereit")
                                                                               : (pairs == 1 ? " pair ready" : " pairs ready")));
    } else {
        T("v5.goal.pic", Pic(species, s.order[n - 1], true, 56, 56));
        T("v5.goal.line", comma ? "Alle Farben gezüchtet" : "Every color grown");
        T("v5.goal.sub", "");
    }
}

} // namespace acnh::flowers
