// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Where critters are found, from InsectStatusParam, FishStatusParam and SeafoodStatusParam.
// The names of the tables' values are the game's own words (the cells hold their CRC32); the
// places they stand for were checked against all 200 entries of the 1.6.0 tables.

#include "acnh_critters.h"

#include <iterator>
#include <string>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"

namespace acnh {
namespace {

// Columns of named values: CRC32 of "<column>.hshCstringRef".
constexpr uint32_t ColShadow = 0xac0ebe24, ColFishPlace = 0x0de2a3be, ColInsectKind = 0x9b7aa0a0,
                   ColInsectWeather = 0xa103c985, ColCaptureLevel = 0xafeb1bf1, ColActionType = 0xfbace208;

struct Place {
    const char *value, *en, *de;
};
constexpr Place FishPlaces[] = {{"River", "River", "Fluss"},
                                {"RiverCliffTop", "River, on the clifftop", "Fluss, auf der Klippe"},
                                {"BrackishWater", "River mouth", "Flussmündung"},
                                {"Pond", "Pond", "Teich"},
                                {"Sea", "Sea", "Meer"},
                                {"SeaBeachBridge", "Pier", "Pier"}};

// InsectStatusParam.AppearFg: the things on the ground an insect sits on or flies around (the
// classes of FgMainParam.InsectParam).
enum Fg : uint32_t {
    White = 1 << 0,
    Dark = 1 << 2, // blue, purple and black flowers
    Yellow = 1 << 4,
    Rock = 1 << 6,
    Oak = 1 << 11,
    Palm = 1 << 13,
};
struct InsectPlace {
    const char* kind;
    uint32_t with, without; // bits that have to be there / must not be there
    const char *en, *de;
};
// The first row that fits counts.
constexpr InsectPlace InsectPlaces[] = {
    {"Butterfly", Dark, Yellow, "By black, blue or purple flowers", "Bei schwarzen, blauen, lila Blumen"},
    {"Butterfly", Yellow, 0, "Flying by flowers", "Fliegt bei Blumen"},
    {"Butterfly", 0, 0, "Flying about", "Fliegt umher"},
    {"HoneyBee", 0, 0, "Flying by flowers", "Fliegt bei Blumen"},
    {"Mosquito", 0, 0, "Flying about", "Fliegt umher"},
    {"Moth", 0, 0, "Flying by lights", "Fliegt bei Licht"},
    {"Dragonfly", 0, 0, "Flying by water", "Fliegt am Wasser"},
    {"Firefly", 0, 0, "Flying by water", "Fliegt am Wasser"},
    {"Fly", 0, 0, "By trash or rotten turnips", "Bei Müll oder faulen Rüben"},
    {"Ant", 0, 0, "On rotten turnips or candy", "An faulen Rüben oder Bonbons"},
    {"Flower", Rock, 0, "On rocks and bushes", "Auf Steinen und Büschen"},
    {"Flower", White, Yellow, "On white flowers", "Auf weißen Blumen"},
    {"Flower", 0, 0, "On flowers", "Auf Blumen"},
    {"Beetle", Palm, Oak, "On palm trees", "An Palmen"},
    {"Beetle", 0, 0, "On trees of any kind", "An allen Bäumen"},
    {"Cicada", 0, 0, "On hardwood trees and cedars", "An Laub- und Nadelbäumen"},
    {"CastOffSkin", 0, 0, "On hardwood trees and cedars", "An Laub- und Nadelbäumen"},
    {"Stump", 0, 0, "On tree stumps", "Auf Baumstümpfen"},
    {"Spider", 0, 0, "Shake a tree", "Bäume schütteln"},
    {"Hornet", 0, 0, "Shake a tree", "Bäume schütteln"},
    {"Leaf", 0, 0, "Under trees, looks like a leaf", "Unter Bäumen, als Blatt getarnt"},
    {"PillBug", 0, 0, "Hit a rock", "Auf Steine schlagen"},
    {"Locust", 0, 0, "On the ground", "Auf dem Boden"},
    {"TigerBeetle", 0, 0, "On the ground", "Auf dem Boden"},
    {"Scorpion", 0, 0, "On the ground", "Auf dem Boden"},
    {"Tumblebug", 0, 0, "Rolling a snowball", "Rollt einen Schneeball"},
    {"MoleCricket", 0, 0, "Underground, dig where it chirps", "Unter der Erde, wo es zirpt"},
    {"WaterStrider", 0, 0, "On rivers and ponds", "Auf Flüssen und Teichen"},
    {"WaterBeetle", 0, 0, "On rivers and ponds", "Auf Flüssen und Teichen"},
    {"HermitCrab", 0, 0, "On the beach, looks like a shell", "Am Strand, als Muschel getarnt"},
    {"SeaSlater", 0, 0, "On rocks at the beach", "Auf Felsen am Strand"},
    {"Flea", 0, 0, "On residents", "Auf Bewohnern"},
};

constexpr const char* Shadows[] = {"SS", "S", "M", "L", "LL", "LLL", "U", "J", "K"}; // J, K: a fin

constexpr uint16_t Coelacanth = 2284; // the one fish with a weather; the game has that in its code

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
    const uint32_t fg_key = Bcsv::Key("AppearFg", "u8"); // three bytes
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
            break;
        }
    if ((fg & Dark) && !(fg & Yellow))
        o.flowers = {2903, 2959, 2899}; // black tulips, blue roses, purple tulips
    else if ((fg & White) && !(fg & Yellow))
        o.flowers = {2931, 2979, 2305}; // white roses, lilies, cosmos
}

} // namespace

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
        // how it swims when you dive at it: CaptureLevel '1'..'5', ActionType Stop = it stays where it is
        if (t->Has(ColActionType) && t->U(row, ColActionType) == Crc32("Stop"))
            o.speed = 0;
        else if (t->Has(ColCaptureLevel))
            for (int lv = 1; lv <= 5; ++lv)
                if (t->U(row, ColCaptureLevel) == Crc32(std::to_string(lv)))
                    o.speed = lv;
        o.place[0] = "On the sea floor";
        o.place[1] = "Auf dem Meeresgrund";
    } else if (item == Coelacanth) {
        o.place[0] = "Sea, only in rain or snow";
        o.place[1] = "Meer, nur bei Regen oder Schnee";
    } else if (t->Has(ColFishPlace)) {
        for (const auto& p : FishPlaces)
            if (t->U(row, ColFishPlace) == Crc32(p.value)) {
                o.place[0] = p.en;
                o.place[1] = p.de;
            }
    }
    return o;
}

} // namespace acnh
