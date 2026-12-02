// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Flower breeding: the genes of a plant, what stands on the island, the odds of a pair, and what the
// flowers page of the Collection shows. No game memory and no drawing in here.
//
// A genotype is r * 27 + y * 9 + w * 3 + s, each 0 to 2; a gene the species does not have is 0.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "acnh_flower_data.h"

namespace acnh::flowers {

inline constexpr int SpeciesCount = 8, MaxColours = 9, MaxSteps = 16;

/// The gene byte of a plant on the ground: two bits a gene, its value is the number of set bits. The sources do not
/// agree on the end the first gene sits at: order 0 = R Y W S from bit 0 up (NHSE), order 1 = the species' own genes,
/// the last one at bit 0 (Paleh, the datamine sheet). Island::Order finds the right one from the plants themselves.
constexpr int Genotype(int species, uint8_t byte, int order) {
    const auto two = [&](int at) { return (byte >> at & 1) + (byte >> (at + 1) & 1); };
    const data::SpeciesRow& s = data::Species[species];
    if (order == 0)
        return two(0) * 27 + two(2) * 9 + (s.w ? two(4) * 3 : 0) + (s.s ? two(6) : 0);
    const int first = s.w && s.s ? 6 : 4;
    return two(first) * 27 + two(first - 2) * 9 + (s.w ? two(first - 4) * 3 : 0) + (s.s ? two(0) : 0);
}

/// The flowers that stand on the island, by colour (its place in "rwypoukbgd") and by genotype.
struct Island {
    std::array<std::array<uint16_t, 10>, SpeciesCount> colour{};
    std::array<std::array<std::array<uint16_t, 81>, SpeciesCount>, 2> by{}; ///< genotypes, read in either order
    std::array<uint16_t, 2> fits{}; ///< plants whose colour only this order explains

    void Add(uint16_t id, uint8_t genes) {
        const int at = id - data::First;
        if (at < 0 || at > data::Last - data::First || !data::What[at])
            return;
        const int what = data::What[at] - 1, sp = what / 10;
        ++colour[sp][what % 10];
        std::array<bool, 2> ok{};
        for (int o = 0; o < 2; ++o) {
            const int g = Genotype(sp, genes, o);
            ++by[o][sp][g];
            ok[o] = data::Species[sp].table[0] && data::Species[sp].table[g] == "rwypoukbgd"[what % 10];
        }
        if (ok[0] != ok[1])
            ++fits[ok[1]];
    }
    /// The order the plants' colours prove, -1 while they do not: then only colours count.
    int Order() const {
        for (int o = 0; o < 2; ++o)
            if (fits[o] >= 4 && fits[o] >= 8 * fits[1 - o])
                return o;
        return -1;
    }
    bool operator==(const Island&) const = default;
};

/// The place of a colour letter in "rwypoukbgd".
int ColourAt(char letter);
/// The colour letter of a genotype, '.' when the species has no such genotype.
char ColourOf(int species, int genotype);
/// The chance (0 to 1) of every genotype among the children of two plants.
std::array<double, 81> Children(int a, int b);
/// The chance of what a step is after, in percent.
double Percent(const data::StepRow& step);
/// "50%", below 3 with one decimal.
std::string PercentText(double percent, bool comma);

class Page {
public:
    /// What the page shows from now on. `ok`: the island was read. `still`: the page was not on the screen.
    void Set(int species, bool ok, const Island& island, bool comma, int64_t ms, bool still);
    bool Moving(int64_t ms) const;
    /// Fills `ints` and `texts` for this moment.
    void Facts(int64_t ms);

    std::vector<std::pair<std::string, int64_t>> ints;
    std::vector<std::pair<std::string, std::string>> texts;

private:
    int species = 0;
    bool ok = false, comma = false, any = false;
    Island island;
    int64_t start = 0;                      ///< the steps came in
    std::array<int64_t, MaxColours> bump{}; ///< the count went up, 0 = never
    std::array<int64_t, MaxSteps> ticked{}; ///< the step was done while the page was open, 0 = never
    int lists = 0;
};

} // namespace acnh::flowers
