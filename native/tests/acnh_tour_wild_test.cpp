// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_tour_wild.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace acnh;

static int fails = 0;
static void Want(const std::string& what, int want, int got) {
    if (want == got)
        return;
    ++fails;
    std::printf("FAIL %s: want %d, module %d\n", what.c_str(), want, got);
}

namespace {
struct Column {
    uint32_t key;
    int width;
};
using Cells = std::vector<std::vector<uint8_t>>;
void Put(std::vector<uint8_t>& b, uint32_t v, int bytes) {
    for (int i = 0; i < bytes; ++i)
        b.push_back(static_cast<uint8_t>(v >> (8 * i)));
}
std::vector<uint8_t> Le(uint32_t v, int bytes) {
    std::vector<uint8_t> b;
    Put(b, v, bytes);
    return b;
}
Bcsv Table(const std::vector<Column>& cols, const std::vector<Cells>& rows) {
    std::vector<uint8_t> b;
    uint32_t len = 0;
    for (const Column& c : cols)
        len += static_cast<uint32_t>(c.width);
    Put(b, static_cast<uint32_t>(rows.size()), 4), Put(b, len, 4), Put(b, static_cast<uint32_t>(cols.size()), 2), Put(b, 0, 2);
    uint32_t at = 0;
    for (const Column& c : cols)
        Put(b, c.key, 4), Put(b, at, 4), at += static_cast<uint32_t>(c.width);
    for (const Cells& r : rows)
        for (const auto& cell : r)
            b.insert(b.end(), cell.begin(), cell.end());
    Bcsv t;
    if (!t.Parse(b))
        ++fails, std::printf("FAIL the made table does not parse\n");
    return t;
}
} // namespace

int main() {
    const auto tour = [](uint32_t id, int fish, int insect, uint32_t status) {
        return Cells{Le(static_cast<uint32_t>(fish), 2), Le(static_cast<uint32_t>(insect), 2), Le(id, 2), Le(status, 1)};
    };
    const std::vector<Column> tour_cols{{Bcsv::Key("FishPattern", "s16"), 2}, {Bcsv::Key("InsectPattern", "s16"), 2},
                                        {Bcsv::Key("UniqueID", "u16"), 2}, {Bcsv::Key("StatusPattern", "u8"), 1}};
    const Bcsv tours = Table(tour_cols, {tour(1, -1, -1, 0), tour(2, 5, -1, 0), tour(3, -1, 6, 0), tour(4, 7, 6, 0), tour(5, -1, -1, 3), tour(6, -1, -1, 1)});
    // WHY: the two pattern columns' keys as the game's own tables have them (3.0.3): 0xc35f78ed is two bytes wide, 0xd086a528 twelve
    const Bcsv fishes = Table({{Bcsv::Key("UniqueID", "u16"), 2}, {0xc35f78edu, 2}},
                              {{Le(5, 2), Le(0x180, 2)}, {Le(7, 2), Le(0, 2)}});
    std::vector<uint8_t> mask(12, 0);
    mask[1] = 0x02;
    const Bcsv insects = Table({{0xd086a528u, 12}, {Bcsv::Key("UniqueID", "u16"), 2}}, {{mask, Le(6, 2)}});
    const tourwild::Tables t{&tours, &fishes, &insects};

    const auto may = [&](int id, int kind, int bit) { return tourwild::Allowed(tourwild::Read(t, id), kind, bit) ? 1 : 0; };
    for (int kind = 0; kind < 3; ++kind)
        for (int bit = -1; bit < 96; ++bit) {
            const std::string at = " kind " + std::to_string(kind) + " bit " + std::to_string(bit);
            Want("a plain island," + at, 1, may(1, kind, bit));
            Want("an island without a row," + at, 1, may(90, kind, bit));
            Want("fins only," + at, kind != 1 || bit == 7 || bit == 8, may(2, kind, bit));
            Want("one insect only," + at, kind != 0 || bit == 9, may(3, kind, bit));
            Want("no fish and one insect," + at, kind == 2 || (kind == 0 && bit == 9), may(4, kind, bit));
            Want("neither insects nor fish," + at, kind == 2, may(5, kind, bit));
            Want("no insects," + at, kind != 0, may(6, kind, bit));
            Want("the tour is not read," + at, 0, may(-1, kind, bit));
        }
    Want("a missing table is not read", 0, tourwild::Read({&tours, &fishes, nullptr}, 1).read);

    // WHY: the order the game gives the shadows (0x12f84d0, 3.0.3)
    static constexpr const char* Shadows[] = {"SS", "S", "M", "L", "LL", "LLL", "U", "J", "K"};
    std::vector<Cells> rows;
    for (uint32_t i = 0; i < 9; ++i)
        rows.push_back({Le(100 + i, 2), Le(Crc32(Shadows[i]), 4)});
    rows.push_back({Le(200, 2), Le(Crc32("XX"), 4)});
    const Bcsv shape = Table({{Bcsv::Key("UniqueID", "u16"), 2}, {Crc32("ShadowType.hshCstringRef"), 4}}, rows);
    for (int i = 0; i < 9; ++i)
        Want(std::string{"shadow "} + Shadows[i], i, tourwild::ShadowBit(shape, static_cast<uint16_t>(100 + i)));
    Want("an unknown shadow", -1, tourwild::ShadowBit(shape, 200));
    Want("an unknown fish", -1, tourwild::ShadowBit(shape, 201));

    const Bcsv bugs = Table({{Bcsv::Key("UniqueID", "u16"), 2}}, {{Le(40, 2)}, {Le(7, 2)}, {Le(300, 2)}, {Le(12, 2)}});
    Want("insect 7", 0, tourwild::InsectBit(bugs, 7));
    Want("insect 12", 1, tourwild::InsectBit(bugs, 12));
    Want("insect 40", 2, tourwild::InsectBit(bugs, 40));
    Want("insect 300", 3, tourwild::InsectBit(bugs, 300));
    Want("an unknown insect", -1, tourwild::InsectBit(bugs, 41));

    for (int x = 0; x < 72; ++x) {
        Want("out for the whole stay", 1, tourwild::Fixed(true).Out(x));
        Want("never out", 0, tourwild::Fixed(false).Out(x));
    }
    // WHY: the hours at which the game changes a slot: insects 4, 8, 16, 17, 19, 23, fish and sea creatures 4, 9, 16, 21
    int differ = 0;
    for (int a = 0; a < 24; ++a)
        for (int b = 0; b < 24; ++b) {
            const auto part = [](int h) { return h < 4 || h == 23 ? 0 : h < 8 ? 1 : h == 8 ? 2 : h < 16 ? 3 : h == 16 ? 4 : h < 19 ? 5 : h < 21 ? 6 : 7; };
            Want("slots of " + std::to_string(a) + " and " + std::to_string(b), part(a) == part(b), tourwild::SameSlot(a, b));
            differ += part(a) != part(b);
        }

    Want("arrived", 1, tourwild::Arrive(t, 1, 12, 23).ok);
    Want("arrived on an island without a row", 1, tourwild::Arrive(t, 90, 1, 0).ok);
    Want("no date", 0, tourwild::Arrive(t, 1, 0, -1).ok);
    Want("no hour", 0, tourwild::Arrive(t, 1, 5, -1).ok);
    Want("no month", 0, tourwild::Arrive(t, 1, 13, 5).ok);
    Want("no tour", 0, tourwild::Arrive(t, -1, 5, 5).ok);
    Want("no tables", 0, tourwild::Arrive({}, 1, 5, 5).ok);
    Want("at home", 1, tourwild::Here{}.ok && !tourwild::Here{}.tour);

    std::printf(fails ? "%d FAILED\n" : "acnh_tour_wild_test ok\n", fails);
    return fails ? 1 : 0;
}
