// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "acnh_flowers.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

using namespace acnh::flowers;

static int Allele(int gene, int place, int which) {
    const int v = gene / place % 3;
    return which ? v == 2 : v >= 1;
}

static int Ways(int a, int b, const std::set<int>& wanted) {
    int n = 0;
    for (int pick = 0; pick < 256; ++pick) {
        int kid = 0, bit = 0;
        for (const int place : {27, 9, 3, 1}) {
            kid += place * (Allele(a, place, pick >> bit & 1) + Allele(b, place, pick >> (bit + 1) & 1));
            bit += 2;
        }
        n += wanted.contains(kid);
    }
    return n;
}

int main() {
    for (int sp = 0; sp < SpeciesCount; ++sp) {
        std::vector<data::StepRow> steps;
        for (const data::StepRow& r : data::Steps)
            if (r.species == sp)
                steps.push_back(r);
        const data::SpeciesRow& s = data::Species[sp];
        for (size_t i = 0; i < steps.size(); ++i) {
            const data::StepRow& r = steps[i];
            std::set<int> right, colour;
            for (const int8_t* g = r.gene; *g >= 0; ++g) {
                CHECK(ColourOf(sp, *g) == r.colour);
                CHECK(Ways(r.a.gene, r.b.gene, {*g}) > 0);
                for (size_t k = i + 1; k < steps.size(); ++k)
                    for (const data::Parent& p : {steps[k].a, steps[k].b})
                        if (p.special && p.gene == *g)
                            right.insert(*g);
            }
            for (int g = 0; g < 81; ++g)
                if (ColourOf(sp, g) == r.colour)
                    colour.insert(g);
            for (const data::Parent& p : {r.a, r.b}) {
                const char* at = std::strchr(s.order, p.colour);
                bool from = at && s.seed[at - s.order] == p.gene;
                for (size_t k = 0; k < i; ++k)
                    for (const int8_t* g = steps[k].gene; *g >= 0; ++g)
                        from = from || *g == p.gene;
                CHECK(ColourOf(sp, p.gene) == p.colour && from);
            }
            const int of_colour = Ways(r.a.gene, r.b.gene, colour);
            const int ways = right.empty() ? of_colour : Ways(r.a.gene, r.b.gene, right);
            const Odds o = OddsOf(sp, static_cast<int>(i));
            const std::string en = OddsLine(o, r.colour, false), de = OddsLine(o, r.colour, true);
            std::set<char> on;
            std::vector<std::set<int>> front{right};
            for (size_t f = 0; f < front.size(); ++f)
                for (size_t k = i + 1; k < steps.size(); ++k)
                    for (const data::Parent& p : {steps[k].a, steps[k].b})
                        if (p.special && front[f].contains(p.gene)) {
                            std::set<int> next;
                            for (size_t q = k + 1; q < steps.size(); ++q)
                                for (const data::Parent& pq : {steps[q].a, steps[q].b})
                                    for (const int8_t* g = steps[k].gene; pq.special && *g >= 0; ++g)
                                        if (*g == pq.gene)
                                            next.insert(*g);
                            if (next.empty())
                                on.insert(steps[k].colour);
                            else if (front.size() < 64)
                                front.push_back(next);
                        }
            const bool same = o.k * 256 == ways * o.n && (ways == of_colour ? o.leads == 0 : on.contains(o.leads)) &&
                              en.find("the right") == std::string::npos;
            const bool words = ways == 256 ? en.starts_with("Always ") && de.starts_with("Immer ")
                                           : en.starts_with(std::to_string(o.k) + " in ") && !en.starts_with("1 in 1 ") && !de.starts_with("1 von 1 ");
            std::printf("%s species %d step %d: %d of 256, shown %d in %d \"%s\" \"%s\"\n", same && words ? "ok" : "FAIL", sp,
                        static_cast<int>(i) + 1, ways, o.k, o.n, en.c_str(), de.c_str());
            fails += !(same && words);
        }
    }

    Island bred, other;
    for (int i = 0; i < 9; ++i)
        bred.fits[0] = other.fits[0] = 9;
    bred.colour[0][ColourAt('p')] = 1, bred.by[0][0][31] = 1;
    Page page;
    page.Set(0, true, bred, false, 0, true);
    page.Facts(100000);
    bool pink = false;
    for (const auto& [k, v] : page.texts)
        pink = pink || (k.ends_with(".line") && v.find("pink") != std::string::npos);
    CHECK(!pink);
    other.colour[0][ColourAt('r')] = 1, other.by[0][0][55] = 1;
    page.Set(0, true, other, false, 0, true);
    page.Facts(100000);
    int done = -1;
    for (const auto& [k, v] : page.ints)
        if (k == "flow.s.1.done")
            done = static_cast<int>(v);
    CHECK(done == 0);
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
