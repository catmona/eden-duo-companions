// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The held-tool reader (acnh_held.h): a personal-save buffer with each tool id.
// Build: clang++ -std=c++20 -I native/modules native/tests/acnh_held_test.cpp

#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "acnh_held.h"

using namespace acnh::held;

// compile-time proof (no host compiler on the build PC: -fsyntax-only with the NDK clang checks these)
static_assert(ClassifyKind("Kind_FishingRod") == Rod && ClassifyKind("Net") == Net && ClassifyKind("Kind_Shovel") == Shovel);
static_assert(ClassifyKind("Kind_Axe") == Axe && ClassifyKind("Kind_AxeStone") == Axe && ClassifyKind("Kind_Watering") == Can);
static_assert(ClassifyKind("Kind_Slingshot") == Other && ClassifyKind("Kind_Ftr") == Other && ClassifyKind("") == Other);
constexpr std::array<uint8_t, 0x1400> kRodSave = [] {
    std::array<uint8_t, 0x1400> a{};
    a[0x12C0] = 0xE0, a[0x12C1] = 0x01;
    return a;
}();
static_assert(ItemId(kRodSave.data(), kRodSave.size()) == 0x1E0);
constexpr std::array<uint8_t, 0x1400> kEmptySave = [] {
    std::array<uint8_t, 0x1400> a{};
    a[0x12C0] = 0xFE, a[0x12C1] = 0xFF;
    return a;
}();
static_assert(ItemId(kEmptySave.data(), kEmptySave.size()) == 0);
static_assert(ItemId(kEmptySave.data(), 0x12C4) == 0);

static int fails = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                    \
            ++fails;                                                                                                   \
        }                                                                                                              \
    } while (0)

static std::vector<uint8_t> Save(uint16_t id) {
    std::vector<uint8_t> p(0x74A40, 0);
    p[0x12C0] = static_cast<uint8_t>(id), p[0x12C1] = static_cast<uint8_t>(id >> 8);
    return p;
}

int main() {
    // stand-in table: id -> ItemKind label (both spellings the game's labels may take)
    const std::unordered_map<uint16_t, std::string> kind = {
        {0x1E0, "Kind_FishingRod"}, {0x1E1, "FishingRod"}, {0x1E2, "Kind_Net"},     {0x1E3, "Kind_Shovel"},
        {0x1E4, "Kind_Axe"},        {0x1E5, "Kind_AxeStone"}, {0x1E6, "Kind_Watering"}, {0x1E7, "Kind_Slingshot"},
        {0x1E8, "Kind_Ladder"},     {0x9000, "Kind_Ftr"}};
    auto label = [&](uint16_t id) -> std::string_view {
        const auto f = kind.find(id);
        return f == kind.end() ? std::string_view{} : std::string_view{f->second};
    };
    auto cls = [&](uint16_t id) {
        const auto p = Save(id);
        return ToolClass(ItemId(p.data(), p.size()), label);
    };
    CHECK(cls(0x1E0) == Rod);
    CHECK(cls(0x1E1) == Rod);
    CHECK(cls(0x1E2) == Net);
    CHECK(cls(0x1E3) == Shovel);
    CHECK(cls(0x1E4) == Axe);
    CHECK(cls(0x1E5) == Axe);
    CHECK(cls(0x1E6) == Can);
    CHECK(cls(0x1E7) == Other);
    CHECK(cls(0x1E8) == Other);
    CHECK(cls(0x9000) == Other); // a non-tool kind in the hand slot
    CHECK(cls(0x7777) == Other); // id with no table row
    CHECK(cls(0xFFFE) == None);  // the game's empty item
    CHECK(cls(0) == None);
    const std::vector<uint8_t> tiny(0x100, 0);
    CHECK(ItemId(tiny.data(), tiny.size()) == 0);
    CHECK(ItemId(nullptr, 0) == 0);
    std::printf(fails ? "FAILED %d\n" : "ok\n", fails);
    return fails ? 1 : 0;
}
