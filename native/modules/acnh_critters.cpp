// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: the tables' values are the game's own words (cells hold their CRC32); the places were checked against all 200 entries of the 1.6.0 tables

#include "acnh_critters.h"

#include <iterator>
#include <string>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"

namespace acnh {
namespace {

// WHY: named-value columns: CRC32 of "<column>.hshCstringRef"
constexpr uint32_t ColShadow = 0xac0ebe24, ColFishPlace = 0x0de2a3be, ColInsectKind = 0x9b7aa0a0,
                   ColInsectWeather = 0xa103c985, ColCaptureLevel = 0xafeb1bf1, ColActionType = 0xfbace208;

struct Place {
    const char *value, *en, *de, *en_near, *de_near;
};
constexpr Place FishPlaces[] = {{"River", "River", "Fluss", "River", "Fluss"},
                                {"RiverCliffTop", "River, on the clifftop", "Fluss, auf der Klippe", "Cliff", "Klippe"},
                                {"BrackishWater", "River mouth", "Flussmündung", "Mouth", "Mündung"},
                                {"Pond", "Pond", "Teich", "Pond", "Teich"},
                                {"Sea", "Sea", "Meer", "Sea", "Meer"},
                                {"SeaBeachBridge", "Pier", "Pier", "Pier", "Pier"}};

// WHY: InsectStatusParam.AppearFg: the classes of FgMainParam.InsectParam
enum Fg : uint32_t {
    White = 1 << 0,
    Dark = 1 << 2,
    Yellow = 1 << 4,
    Rock = 1 << 6,
    Oak = 1 << 11,
    Palm = 1 << 13,
};
struct InsectPlace {
    const char* kind;
    uint32_t with, without;
    const char *en, *de, *en_near, *de_near;
};
constexpr InsectPlace InsectPlaces[] = {
    {"Butterfly", Dark, Yellow, "By black, blue or purple flowers", "Schwarze, blaue, lila Blumen", "Dark flowers", "Dunkle Blumen"},
    {"Butterfly", Yellow, 0, "Flying by flowers", "Fliegt bei Blumen", "Flowers", "Blumen"},
    {"Butterfly", 0, 0, "Flying about", "Fliegt umher", "Flying", "Fliegt"},
    {"HoneyBee", 0, 0, "Flying by flowers", "Fliegt bei Blumen", "Flowers", "Blumen"},
    {"Mosquito", 0, 0, "Flying about", "Fliegt umher", "Flying", "Fliegt"},
    {"Moth", 0, 0, "Flying by lights", "Fliegt bei Licht", "Lights", "Licht"},
    {"Dragonfly", 0, 0, "Flying by water", "Fliegt am Wasser", "Water", "Wasser"},
    {"Firefly", 0, 0, "Flying by water", "Fliegt am Wasser", "Water", "Wasser"},
    {"Fly", 0, 0, "By trash or rotten turnips", "Bei Müll oder faulen Rüben", "Trash", "Müll"},
    {"Ant", 0, 0, "On rotten turnips or candy", "An faulen Rüben oder Bonbons", "Turnips", "Rüben"},
    {"Flower", Rock, 0, "On rocks and bushes", "Auf Steinen und Büschen", "Bushes", "Büsche"},
    {"Flower", White, Yellow, "On white flowers", "Auf weißen Blumen", "White flowers", "Weiße Blumen"},
    {"Flower", 0, 0, "On flowers", "Auf Blumen", "Flowers", "Blumen"},
    {"Beetle", Palm, Oak, "On palm trees", "An Palmen", "Palms", "Palmen"},
    {"Beetle", 0, 0, "On trees of any kind", "An allen Bäumen", "Trees", "Bäume"},
    {"Cicada", 0, 0, "On hardwood trees and cedars", "An Laub- und Nadelbäumen", "Trees", "Bäume"},
    {"CastOffSkin", 0, 0, "On hardwood trees and cedars", "An Laub- und Nadelbäumen", "Trees", "Bäume"},
    {"Stump", 0, 0, "On tree stumps", "Auf Baumstümpfen", "Stumps", "Stümpfe"},
    {"Spider", 0, 0, "Shake a tree", "Bäume schütteln", "Trees", "Bäume"},
    {"Hornet", 0, 0, "Shake a tree", "Bäume schütteln", "Trees", "Bäume"},
    {"Leaf", 0, 0, "Under trees, looks like a leaf", "Unter Bäumen, als Blatt getarnt", "Trees", "Bäume"},
    {"PillBug", 0, 0, "Hit a rock", "Auf Steine schlagen", "Rocks", "Steine"},
    {"Locust", 0, 0, "On the ground", "Auf dem Boden", "Ground", "Boden"},
    {"TigerBeetle", 0, 0, "On the ground", "Auf dem Boden", "Ground", "Boden"},
    {"Scorpion", 0, 0, "On the ground", "Auf dem Boden", "Ground", "Boden"},
    {"Tumblebug", 0, 0, "Rolling a snowball", "Rollt einen Schneeball", "Snowballs", "Schneebälle"},
    {"MoleCricket", 0, 0, "Dig where it chirps", "Unter der Erde, wo es zirpt", "Digging", "Graben"},
    {"WaterStrider", 0, 0, "On rivers and ponds", "Auf Flüssen und Teichen", "Water", "Wasser"},
    {"WaterBeetle", 0, 0, "On rivers and ponds", "Auf Flüssen und Teichen", "Water", "Wasser"},
    {"HermitCrab", 0, 0, "On the beach, looks like a shell", "Am Strand, als Muschel getarnt", "Beach", "Strand"},
    {"SeaSlater", 0, 0, "On rocks at the beach", "Auf Felsen am Strand", "Beach", "Strand"},
    {"Flea", 0, 0, "On residents", "Auf Bewohnern", "Residents", "Bewohner"},
};

constexpr const char* Shadows[] = {"SS", "S", "M", "L", "LL", "LLL", "U", "J", "K"}; // WHY: shadow sizes J and K: a fin

constexpr uint16_t Coelacanth = 2284; // WHY: the coelacanth is the one fish with a weather rule, and the game has it in code, not in the table

int Row(const Bcsv* t, uint16_t item) {
    const uint32_t key = Bcsv::Key("ItemID", "u16");
    for (size_t r = 0; t && r < t->Rows(); ++r)
        if (t->U(r, key) == item)
            return static_cast<int>(r);
    return -1;
}

int Shadow(const Bcsv& t, int row) {
    if (t.Has(ColShadow))
        for (int i = 0; i < static_cast<int>(std::size(Shadows)); ++i)
            if (t.U(row, ColShadow) == Crc32(Shadows[i]))
                return i < 7 ? i : 7;
    return -1;
}

void Insect(const Bcsv& t, int row, CritterInfo& o) {
    if (t.Has(ColInsectWeather)) {
        const uint32_t w = t.U(row, ColInsectWeather);
        o.weather = w == Crc32("AlwaysAppear")      ? 7
                    : w == Crc32("NotAppearInRain") ? 3
                    : w == Crc32("AppearInRain")    ? 4
                                                    : -1;
    }
    const uint32_t fg_key = Bcsv::Key("AppearFg", "u8");
    if (!t.Has(ColInsectKind) || !t.Has(fg_key))
        return;
    const auto cell = t.Cell(row, fg_key);
    if (cell.size() < 3)
        return;
    const uint32_t fg = cell[0] | uint32_t{cell[1]} << 8 | uint32_t{cell[2]} << 16;
    for (const auto& p : InsectPlaces)
        if (t.U(row, ColInsectKind) == Crc32(p.kind) && (fg & p.with) == p.with && !(fg & p.without)) {
            o.place[0] = p.en;
            o.place[1] = p.de;
            o.near[0] = p.en_near;
            o.near[1] = p.de_near;
            break;
        }
    if ((fg & Dark) && !(fg & Yellow))
        o.flowers = {2903, 2959, 2899}; // WHY: black tulips, blue roses, purple tulips
    else if ((fg & White) && !(fg & Yellow))
        o.flowers = {2931, 2979, 2305}; // WHY: white roses, lilies, cosmos
}

}

CritterInfo FindCritterInfo(Catalog& cat, int kind, uint16_t item) {
    static const char* const Tables[] = {"InsectStatusParam", "FishStatusParam", "SeafoodStatusParam"};
    CritterInfo o;
    const Bcsv* t = kind >= 0 && kind < 3 ? cat.Table(Tables[kind]) : nullptr;
    const int row = Row(t, item);
    if (row < 0)
        return o;
    if (kind == 0) {
        Insect(*t, row, o);
        return o;
    }
    o.shadow = Shadow(*t, row);
    if (kind == 2) {
        // WHY: CaptureLevel '1'..'5' is how it swims when you dive at it; ActionType Stop = it stays where it is
        if (t->Has(ColActionType) && t->U(row, ColActionType) == Crc32("Stop"))
            o.speed = 0;
        else if (t->Has(ColCaptureLevel))
            for (int lv = 1; lv <= 5; ++lv)
                if (t->U(row, ColCaptureLevel) == Crc32(std::to_string(lv)))
                    o.speed = lv;
        o.place[0] = "On the sea floor";
        o.place[1] = "Auf dem Meeresgrund";
        o.near[0] = "Sea floor";
        o.near[1] = "Meeresgrund";
    } else if (item == Coelacanth) {
        o.place[0] = "Sea, only in the rain";
        o.place[1] = "Meer, nur bei Regen";
        o.near[0] = "Sea";
        o.near[1] = "Meer";
    } else if (t->Has(ColFishPlace)) {
        for (const auto& p : FishPlaces)
            if (t->U(row, ColFishPlace) == Crc32(p.value)) {
                o.place[0] = p.en;
                o.place[1] = p.de;
                o.near[0] = p.en_near;
                o.near[1] = p.de_near;
            }
    }
    return o;
}

int CritterWeather(Catalog& cat, int kind, uint16_t item) {
    if (kind == 0)
        return FindCritterInfo(cat, kind, item).weather;
    return kind == 1 && item == Coelacanth ? 4 : 7;
}

}
