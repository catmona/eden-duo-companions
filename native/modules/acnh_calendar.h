// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The calendar: what stands on which day, the side panel's list and the reminders. No game memory
// and no drawing in here: the publisher hands in the two game tables and the names, the PC host test
// hands in the same tables built from the JSON exports.
//
// Seasons that follow SeasonCalendar (Season, Sakura, Snow, Bush) are read from it; a missing column
// leaves that season out. Fixed lists, because no table has them: zodiac fragments and ornaments
// (same days in both hemispheres), mushrooms and plumeria (six months apart).
// Reminders are the companion's own: (day number * 10 + repeat) * 100 + to-do, 0 = free slot, kept in
// the flags cal.r0..15. "Every month" on the 29th-31st falls on the last day of a shorter month.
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
int64_t DayOf(int y, int m, int d); // days since 1970-01-01
Date DateOf(int64_t day);
int WeekdayOf(int64_t day); // 0 = Sunday
int MonthDays(int y, int m);

/// Does the CalendarEventParam row fall on that day? hemi 0 north, 1 south, -1 unknown (then only
/// rows that are the same in both).
bool EventOn(const Bcsv& t, size_t row, int64_t day, int hemi);

constexpr int Slots = 16;
constexpr int Todos = 15;
// nightc6 (p3 cal-add): the sheet's 8 tiles, 2 rows of 4, by to-do id (Send a gift, Sell turnips, K.K. Slider,
// Shooting stars, A visitor, Craft a DIY, Water flowers, Pay the loan); the other ids stay readable in old saves
constexpr int SheetTodos[8] = {10, 12, 8, 4, 13, 11, 14, 15};
enum Repeat { Once, Weekly, Monthly, Yearly }; // the sheet offers Once, Weekly, Yearly (Monthly: older saves)
constexpr int64_t Pack(int64_t day, int rep, int todo) {
    return (day * 10 + rep) * 100 + todo;
}
bool ReminderOn(int64_t packed, int64_t day);

enum class Kind { None, Event, Birthday, MyBirthday, Kk, Daisy, Season, Term, Reminder };
struct Entry {
    Kind kind = Kind::None;
    int id = 0;               // event / season index, to-do, own birthday: month * 100 + day
    int slot = -1;            // reminder slot
    int64_t from = 0, to = 0; // seasons and terms; a reminder: from = how often
    std::string who;          // villager label
};

struct Birthday {
    int m = 0, d = 0;
    std::string who; // villager label, empty = the player
};

struct Input {
    int y = 0, m = 0;
    int hemi = -1;
    const Bcsv* events = nullptr; // CalendarEventParam
    const Bcsv* season = nullptr; // SeasonCalendar
    std::vector<Birthday> birthdays;
    bool kk = false;                      // he plays on this island
    std::function<bool(size_t row)> gate; // is this event row unlocked here (K.K. gives way to it)
    std::array<int64_t, Slots> reminders{};
};

struct Month {
    int y = 0, m = 0, lead = 0, days = 0, rows = 5;
    std::array<std::vector<Entry>, 32> day; // what falls on the day, the most important first
    std::vector<Entry> seasons;             // every window that touches the month, by end date
};
Month Compute(const Input& in);

/// English / German own names; the others through the game's words.
struct Names {
    bool de = false;
    int year = 0; // the year today is in: another one is written behind the month
    std::function<std::string(const std::string& label)> villager, npc;
    std::function<std::string(int m)> month;       // "December"
    std::function<std::string(int wday)> weekday;  // "Thursday"
    std::function<std::string(int m, int d)> date; // "Feb 24"
    std::function<std::string()> me;               // the player
    std::function<int(const std::string&)> width;  // drawn width at 26 px (text_scale 4); empty = not measured
};

struct Weather { // today's, now < 0 = unknown
    int now = -1, next = -1, hour = 0;
    bool night = false; // now is 7 PM to 6 AM: the sky is a moon's, and "Sunny" reads "Clear" (collect10 cal)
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
    int ym = 0; // year * 12 + month - 1, 0 = not set yet
    int sel = 1;
    bool sheet = false;
    int pick = 1, rep = Once;
    int64_t date = 0;
    std::array<int64_t, Slots> slot{};
    uint32_t loaded = 0;
    int64_t sel_ms = 0, month_ms = 0, press_ms = 0, pick_ms = 0;
    int dir = 0;
    uint32_t change = 1; // counts up with every change the facts depend on
    int plate_slot = -1;
    std::array<int, 6> row_slot{-1, -1, -1, -1, -1, -1};

    bool Loaded() const {
        return loaded == (1u << Slots) - 1;
    }
    /// the module actions cal_*
    bool Do(std::string_view action, int64_t a, int64_t today, int64_t now_ms);
    int FreeSlot(int64_t today) const;
};

constexpr int Pitch5 = 157, Pitch6 = 130; // row height of the grid
void BuildFacts(View& v, const Month& mo, int64_t today, const Weather& wx, const Names& n, Facts& out);
/// v5 header (pilot 3 cal.png): "Next: Sterling's birthday, Dec. 11", the first labelled mark after today in this
/// month or the next; empty when there is none.
std::string NextMark(const Month& a, const Month& b, int64_t today, const Names& n);
/// the day of the next labelled mark after today in a or b, -1 = none (collect10: the month card's "next in N days")
int64_t NextMarkDay(const Month& a, const Month& b, int64_t today);

struct Motion { // thousandths / pixels, every tick
    int slide = 0, pop = 1000, plate = 1000, press = 1000, pick = 1000;
};
Motion MotionOf(const View& v, int64_t now_ms);

} // namespace acnh::cal
