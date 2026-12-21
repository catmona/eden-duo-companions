// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: no game table has the zodiac fragments, ornaments, mushrooms and plumeria, so they are fixed lists; reminders are kept in flags cal.r0..15 as (day number * 10 + repeat) * 100 + to-do, 0 = free slot
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "acnh_bcsv.h"

namespace acnh::cal {

struct Date {
    int y = 0, m = 0, d = 0;
};
int64_t DayOf(int y, int m, int d);
Date DateOf(int64_t day);
int WeekdayOf(int64_t day);
int MonthDays(int y, int m);

/// Does the CalendarEventParam row fall on that day? hemi 0 north, 1 south, -1 unknown (then only
/// rows that are the same in both).
bool EventOn(const Bcsv& t, size_t row, int64_t day, int hemi);

constexpr int Slots = 16;
constexpr int Todos = 15;
constexpr int SheetTodos[8] = {10, 12, 8, 4, 13, 11, 14, 15};
enum Repeat { Once, Weekly, Monthly, Yearly }; // WHY: Monthly stays readable for reminders in older saves
constexpr int64_t Pack(int64_t day, int rep, int todo) {
    return (day * 10 + rep) * 100 + todo;
}
bool ReminderOn(int64_t packed, int64_t day);

enum class Kind { None, Event, Birthday, MyBirthday, Kk, Daisy, Season, Term, Reminder };
struct Entry {
    Kind kind = Kind::None;
    int id = 0;
    int slot = -1;
    int64_t from = 0, to = 0;
    std::string who;
};

struct Birthday {
    int m = 0, d = 0;
    std::string who;
};

struct Input {
    int y = 0, m = 0;
    int hemi = -1;
    const Bcsv* events = nullptr;
    const Bcsv* season = nullptr;
    std::vector<Birthday> birthdays;
    bool kk = false;
    std::function<bool(size_t row)> gate;
    std::array<int64_t, Slots> reminders{};
};

struct Month {
    int y = 0, m = 0, lead = 0, days = 0, rows = 5;
    std::array<std::vector<Entry>, 32> day;
    std::vector<Entry> seasons;
};
Month Compute(const Input& in);

/// English / German own names; the others through the game's words.
struct Names {
    bool de = false;
    int year = 0;
    std::function<std::string(const std::string& label)> villager, npc;
    std::function<std::string(int m)> month;
    std::function<std::string(int wday)> weekday;
    std::function<std::string(int m, int d)> date;
    std::function<std::string()> me;
    std::function<int(const std::string&)> width;
};

struct Weather {
    int now = -1, next = -1, hour = 0;
    bool night = false; // WHY: the game's night is 7 PM to 6 AM: a moon sky, and "Sunny" reads "Clear"
};

struct Facts {
    std::vector<std::pair<std::string, int64_t>> ints;
    std::vector<std::pair<std::string, std::string>> texts;
    void I(std::string k, int64_t v) {
        ints.emplace_back(std::move(k), v);
    }
    void T(std::string k, std::string v) {
        texts.emplace_back(std::move(k), std::move(v));
    }
};

/// What the player has opened and picked. Lives in the module; only the slots are kept (flags).
struct View {
    bool open = false, closed = false;
    int ym = 0;
    int sel = 1;
    bool sheet = false;
    int pick = 1, rep = Once;
    int64_t date = 0;
    std::array<int64_t, Slots> slot{};
    uint32_t loaded = 0;
    int64_t sel_ms = 0, month_ms = 0, press_ms = 0, pick_ms = 0, slide_ms = 0;
    int k_gone = 0, k_n = 0;
    int dir = 0;
    uint32_t change = 1;
    int plate_slot = -1;
    std::array<int, 6> row_slot{-1, -1, -1, -1, -1, -1};

    bool Loaded() const {
        return loaded == (1u << Slots) - 1;
    }
    /// the module actions cal_*
    bool Do(std::string_view action, int64_t a, int64_t today, int64_t now_ms);
    int FreeSlot(int64_t today) const;
};

constexpr int Pitch5 = 157, Pitch6 = 130;
void BuildFacts(View& v, const Month& mo, int64_t today, const Weather& wx, const Names& n, Facts& out);
/// The first labelled mark after today in this month or the next, as "Next: Sterling's birthday, Dec. 11";
/// empty when there is none.
std::string NextMark(const Month& a, const Month& b, int64_t today, const Names& n);
/// the day of the next labelled mark after today in a or b, -1 = none
int64_t NextMarkDay(const Month& a, const Month& b, int64_t today);

struct Motion {
    int slide = 0, pop = 1000, plate = 1000, press = 1000, pick = 1000;
};
Motion MotionOf(const View& v, int64_t now_ms);

/// the legend card's bottom on a month change: lands on its new place (ey, never below its tallest) with the month's
/// slide, start < 0 snaps, 0 holds; gd = the body variant that ends above it, en = the legend rows that fit above it
// WHY: the manifest's legend (patch_v5pagesA, patch_rdpages1) has rows of two marks 74 px apart, the name 15 px above the icon's centre line
inline constexpr int LegendPitchPx = 74;
struct Legend {
    int ey = 0, gd = 0, en = 0;
};
class LegendEase {
public:
    Legend Step(int gone, int n, int64_t now, int64_t start);

private:
    int from_ = 0, to_ = 0;
    int64_t ms_ = 0;
    bool set_ = false;
    int At(int64_t now) const;
};

}
