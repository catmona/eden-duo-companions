// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_crit_day.h"
#include "acnh_crit_table.h"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

using namespace acnh;

static int fails = 0;
static void Want(const std::string& what, uint32_t want, uint32_t got) {
    if (want == got)
        return;
    ++fails;
    std::printf("FAIL %s: want %06x, module %06x\n", what.c_str(), want, got);
}

namespace {
void Put(std::vector<uint8_t>& b, uint32_t v, int bytes) {
    for (int i = 0; i < bytes; ++i)
        b.push_back(static_cast<uint8_t>(v >> (8 * i)));
}

struct Column {
    uint32_t key;
    int width;
};
Bcsv Table(const std::vector<Column>& cols, const std::vector<std::vector<uint32_t>>& rows) {
    std::vector<uint8_t> b;
    uint32_t len = 0;
    for (const Column& c : cols)
        len += static_cast<uint32_t>(c.width);
    Put(b, static_cast<uint32_t>(rows.size()), 4), Put(b, len, 4), Put(b, static_cast<uint32_t>(cols.size()), 2), Put(b, 0, 2);
    uint32_t at = 0;
    for (const Column& c : cols)
        Put(b, c.key, 4), Put(b, at, 4), at += static_cast<uint32_t>(c.width);
    for (const auto& r : rows)
        for (size_t i = 0; i < cols.size(); ++i)
            Put(b, r[i], cols[i].width);
    Bcsv t;
    if (!t.Parse(b))
        ++fails, std::printf("FAIL the made table does not parse\n");
    return t;
}

// WHY: the branches of the game's spawn code, version 3.0.3, hour by hour: insects 0x18558e0, fish 0x12f65d8, sea creatures 0x2856784
const char* InsectSlot(int h) {
    if (h >= 4 && h <= 7)
        return "Morning";
    if (h >= 8 && h <= 15)
        return "Daytime";
    if (h == 16)
        return "Evening1";
    if (h == 17 || h == 18)
        return "Evening2";
    return h >= 19 && h <= 22 ? "Night" : "Midnight";
}
const char* WaterSlot(int h) {
    if ((h >= 4 && h <= 8) || (h >= 16 && h <= 20))
        return "MorningAndEvening";
    return h >= 9 && h <= 15 ? "Daytime" : "Night";
}
constexpr const char* InsectMonths[] = {"January", "Februay", "March",     "April",   "May",      "June",
                                        "July",    "August",  "September", "October", "November", "December"};
constexpr const char* WaterMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
} // namespace

int main() {
    // WHY: two of the game's own column keys, as its code names them (0x186a3a8, 0x12ef740)
    Want("key of insects, January, morning", 0x93d99c53, Bcsv::Key("ProbJanuaryMorning", "u16"));
    Want("key of fish, January, morning and evening", 0x51bcedfa, Bcsv::Key("ProbJanMorningAndEvening", "u16"));

    for (int kind = 0; kind < 3; ++kind)
        for (const bool word : {false, true}) {
            const std::vector<std::string> slots = kind == 0 ? std::vector<std::string>{"Morning", "Daytime", "Evening1", "Evening2", "Night", "Midnight"}
                                                             : std::vector<std::string>{"MorningAndEvening", "Daytime", "Night"};
            std::vector<Column> cols{{Bcsv::Key("ItemID", "u16"), 2}, {word ? 0x64330cb0u : Bcsv::Key("AppearArea", "u8"), word ? 4 : 1}};
            for (const char* month : kind == 0 ? InsectMonths : WaterMonths)
                for (const std::string& slot : slots)
                    cols.push_back({Bcsv::Key(std::string{"Prob"} + month + slot, "u16"), 2});
            std::vector<std::vector<uint32_t>> rows;
            const auto place = [&](int hemi) { return word ? Crc32(hemi ? "South" : "North") : static_cast<uint32_t>(hemi); };
            const auto add = [&](uint32_t item, int hemi, int mo, size_t slot) {
                std::vector<uint32_t> r(cols.size(), 0);
                r[0] = item, r[1] = place(hemi), r[2 + static_cast<size_t>(mo - 1) * slots.size() + slot] = 7;
                rows.push_back(r);
            };
            for (int mo = 1; mo <= 12; ++mo)
                for (size_t i = 0; i < slots.size(); ++i) {
                    const uint32_t item = 1000 + static_cast<uint32_t>(mo) * 10 + static_cast<uint32_t>(i);
                    add(item, 0, mo, i);
                    add(item, 1, (mo + 5) % 12 + 1, i);
                }
            add(99, 0, 6, 0), add(99, 0, 6, 1), add(99, 1, 7, 1);
            const Bcsv t = Table(cols, rows);
            for (int hemi = 0; hemi < 2; ++hemi)
                for (int own = 1; own <= 12; ++own)
                    for (size_t i = 0; i < slots.size(); ++i)
                        for (int mo = 0; mo <= 13; ++mo) {
                            uint32_t want = 0;
                            if (mo == (hemi ? (own + 5) % 12 + 1 : own))
                                for (int h = 0; h < 24; ++h)
                                    want |= slots[i] == (kind == 0 ? InsectSlot(h) : WaterSlot(h)) ? 1u << h : 0;
                            const auto item = static_cast<uint16_t>(1000 + own * 10 + static_cast<int>(i));
                            Want("kind " + std::to_string(kind) + (hemi ? " south" : " north") + " month " + std::to_string(mo) + " " + slots[i], want,
                                 critday::TableHours(t, kind, item, mo, hemi));
                        }
            const auto at = [&](int slot) {
                uint32_t m = 0;
                for (int h = 0; h < 24; ++h)
                    m |= slots[static_cast<size_t>(slot)] == (kind == 0 ? InsectSlot(h) : WaterSlot(h)) ? 1u << h : 0;
                return m;
            };
            for (const int d : {28, 29, 30}) {
                for (int hemi = 0; hemi < 2; ++hemi) {
                    const critday::Months m = critday::MonthsOn(6, d, 30, [&](int mo) { return critday::TableHours(t, kind, 99, mo, hemi); });
                    const uint32_t june = hemi ? 0 : at(0) | at(1), july = hemi ? at(1) : 0;
                    const std::string what = "June " + std::to_string(d) + (hemi ? " south" : " north");
                    Want(what + " today", june, m.is);
                    Want(what + " tomorrow", d == 30 ? july : june, m.next);
                    Want(what + " the day after", d >= 29 ? july : june, m.after);
                }
            }
            Want("a creature not in the table", 0, critday::TableHours(t, kind, 5, 6, 0));
        }
    std::printf("%s\n", fails ? "FAIL" : "acnh_crit_table_test ok");
    return fails ? 1 : 0;
}
