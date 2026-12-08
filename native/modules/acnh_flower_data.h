// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Made by gen_flowers.py out of flowers.json and the game's FgMainParam. Do not edit by hand.
#pragma once

#include <cstdint>

namespace acnh::flowers::data {

/// Plant id - 60015: 0 = no flower that is bred, else 1 + species * 10 + colour (seedling to bloom).
inline constexpr int First = 60015, Last = 60521;
inline constexpr uint8_t What[507] = {
    31, 31, 31, 32, 32, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 33, 33, 33, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 37, 35, 37, 34, 37, 35,
    35, 34, 34, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 12, 12, 12, 11, 11, 11,
    13, 13, 13, 14, 14, 14, 15, 15, 15, 16, 16, 16, 17, 17, 17, 22, 22, 22, 21, 21, 21, 23, 23, 23, 25, 25, 25,
    26, 26, 26, 28, 28, 28, 2, 2, 2, 1, 1, 1, 3, 3, 3, 4, 4, 4, 5, 5, 5, 6, 6, 6, 7, 7, 7, 8, 8, 8, 10, 10, 10, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 42, 42, 42, 41, 41, 41, 43, 43, 43, 44, 44, 44, 45, 45, 45, 47, 47, 47, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 51, 61, 71, 71, 71, 61, 61, 51, 51, 0, 52,
    52, 52, 53, 53, 53, 58, 54, 55, 56, 56, 56, 55, 54, 54, 58, 58, 55, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    72, 73, 76, 74, 72, 72, 73, 76, 74, 73, 76, 74, 0, 62, 62, 62, 68, 66, 64, 65, 68, 68, 66, 66, 64, 64, 65, 65,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 79, 79, 79, 0, 0, 0, 52, 0, 73, 53, 0, 0, 0, 51, 0, 0,
    61, 62, 0, 0, 0, 65, 71, 72, 13, 0, 0, 0, 0, 0, 22, 21, 23, 0, 0, 0, 2, 1, 3, 0, 0, 43, 0, 0, 0, 0, 42, 41,
    31, 11, 33, 32, 0, 0, 0, 12,};

/// `table`: the colour of every genotype, r * 27 + y * 9 + w * 3 + s (a gene the species lacks is 0), as a letter of
/// "rwypoukbgd". `order`: the colours as the page shows them, `item`: the picked flower of each,
/// `seed`: the genotype a seed bag gives, -1 without one.
struct SpeciesRow {
    bool w, s; ///< which of the last two genes it has
    const char* table;
    const char* order;
    uint16_t item[9];
    int8_t seed[9];
};
inline constexpr SpeciesRow Species[8] = {
    {true, true, "wwwwwwuuuyyywwwuuuyyyyyywwwrpwrpwrpuoyyrpwrpuoyyoyyrpwkrpkrpkrpooyrrwkruooyooybrw",
     "rwypoukbd", {2935, 2931, 2939, 2943, 2947, 2951, 2955, 2959, 2963}, {55, 3, 18, -1, -1, -1, -1, -1, -1}},
    {false, true, "www......yyw......yyy......rpw......oyy......oyy......krr......krr......uuu......",
     "rwypouk", {2883, 2879, 2887, 2891, 2895, 2899, 2903}, {55, 1, 18, -1, -1, -1, -1}},
    {true, false, "w..w..b..y..y..b..y..y..y..r..r..b..o..o..o..y..y..y..r..r..u..r..r..u..o..o..u..",
     "rwyoub", {2911, 2907, 2915, 2919, 2923, 2927}, {54, 3, 18, -1, -1, -1}},
    {false, true, "www......yyw......yyy......ppp......oop......ooo......rrr......oor......kkr......",
     "rwypok", {2304, 2305, 2863, 2867, 2871, 2875}, {54, 1, 19, -1, -1, -1}},
    {false, true, "www......yww......yyw......rpw......oyy......oyy......krp......krp......oow......",
     "rwypok", {2983, 2979, 2987, 2991, 2995, 2999}, {55, 2, 18, -1, -1, -1}},
    {true, false, "w..w..b..y..y..w..y..y..y..r..p..w..o..y..y..o..y..y..r..r..r..b..r..r..u..u..u..",
     "rwypoub", {3744, 3730, 3734, 3738, 3741, 3751, 3748}, {57, 3, 18, -1, -1, -1, -1}},
    {true, false, "w..w..b..o..o..b..o..o..o..r..r..b..p..p..p..o..o..o..r..r..u..r..r..u..p..p..u..",
     "rwpoub", {3723, 3709, 3720, 3713, 3727, 3717}, {54, 3, -1, 18, -1, -1}},
    {true, false, "w..w..u..y..y..w..y..y..y..p..p..p..y..r..p..u..u..u..r..r..r..u..u..r..g..g..r..",
     "rwypug", {3768, 3754, 3758, 3765, 3762, 5175}, {54, 3, 18, -1, -1, -1}},
};

/// A parent: its colour and genotype; `special`: a flower of that colour with other genes will not do.
struct Parent {
    char colour;
    int8_t gene;
    bool special;
};
struct StepRow {
    int8_t species;
    Parent a, b;
    char colour;
    bool special;     ///< only the genotypes in `gene` count, not every child of that colour
    int8_t gene[8];   ///< ends with -1
};
inline constexpr StepRow Steps[] = {
    {0, {'w', 3, false}, {'y', 18, false}, 'w', true, {12, -1}},
    {0, {'w', 3, false}, {'r', 55, false}, 'r', true, {30, -1}},
    {0, {'y', 18, false}, {'r', 55, false}, 'o', true, {36, -1}},
    {0, {'w', 3, false}, {'r', 55, false}, 'p', true, {28, -1}},
    {0, {'w', 3, false}, {'w', 3, false}, 'u', true, {6, -1}},
    {0, {'r', 55, false}, {'r', 55, false}, 'k', true, {54, -1}},
    {0, {'w', 12, true}, {'y', 18, false}, 'y', true, {21, -1}},
    {0, {'y', 21, true}, {'y', 21, true}, 'w', true, {24, -1}},
    {0, {'w', 24, true}, {'r', 30, true}, 'r', true, {42, -1}},
    {0, {'w', 24, true}, {'r', 42, true}, 'r', true, {51, -1}},
    {0, {'r', 51, true}, {'r', 51, true}, 'b', false, {78, -1}},
    {1, {'y', 18, false}, {'r', 55, false}, 'o', true, {36, -1}},
    {1, {'w', 1, false}, {'r', 55, false}, 'p', false, {28, -1}},
    {1, {'r', 55, false}, {'r', 55, false}, 'k', true, {54, -1}},
    {1, {'y', 18, false}, {'o', 36, true}, 'o', true, {45, -1}},
    {1, {'o', 45, true}, {'o', 45, true}, 'u', true, {72, -1}},
    {2, {'w', 3, false}, {'r', 54, false}, 'r', true, {30, -1}},
    {2, {'y', 18, false}, {'r', 54, false}, 'o', true, {36, -1}},
    {2, {'w', 3, false}, {'w', 3, false}, 'b', true, {6, -1}},
    {2, {'r', 30, true}, {'r', 54, false}, 'r', true, {57, -1}},
    {2, {'r', 57, true}, {'r', 57, true}, 'u', true, {60, -1}},
    {3, {'y', 19, false}, {'r', 54, false}, 'o', true, {36, -1}},
    {3, {'w', 1, false}, {'r', 54, false}, 'p', true, {27, -1}},
    {3, {'o', 36, true}, {'r', 54, false}, 'o', true, {63, -1}},
    {3, {'o', 63, true}, {'o', 63, true}, 'k', true, {72, -1}},
    {4, {'y', 18, false}, {'r', 55, false}, 'o', true, {36, -1}},
    {4, {'w', 2, false}, {'r', 55, false}, 'p', true, {28, -1}},
    {4, {'r', 55, false}, {'r', 55, false}, 'k', true, {54, -1}},
    {5, {'y', 18, false}, {'r', 57, false}, 'o', true, {36, -1}},
    {5, {'w', 3, false}, {'r', 57, false}, 'p', false, {30, -1}},
    {5, {'w', 3, false}, {'w', 3, false}, 'b', true, {6, -1}},
    {5, {'y', 18, false}, {'o', 36, true}, 'o', true, {45, -1}},
    {5, {'o', 45, true}, {'o', 45, true}, 'u', true, {72, -1}},
    {6, {'w', 3, false}, {'r', 54, false}, 'r', true, {30, -1}},
    {6, {'o', 18, false}, {'r', 54, false}, 'p', true, {36, -1}},
    {6, {'w', 3, false}, {'w', 3, false}, 'b', true, {6, -1}},
    {6, {'r', 30, true}, {'r', 54, false}, 'r', true, {57, -1}},
    {6, {'r', 57, true}, {'r', 57, true}, 'u', true, {60, -1}},
    {7, {'y', 18, false}, {'r', 54, false}, 'y', true, {36, -1}},
    {7, {'w', 3, false}, {'r', 54, false}, 'p', true, {27, -1}},
    {7, {'w', 3, false}, {'w', 3, false}, 'u', true, {6, -1}},
    {7, {'y', 18, false}, {'y', 36, true}, 'u', true, {45, -1}},
    {7, {'u', 45, true}, {'u', 45, true}, 'g', true, {72, -1}},
};

} // namespace acnh::flowers::data
