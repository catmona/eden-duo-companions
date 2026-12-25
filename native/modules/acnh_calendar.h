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
#include "acnh_facts.h"
#include "acnh_lang.h"

namespace acnh::cal {

struct Date {
    int y = 0, m = 0, d = 0;
};
int64_t DayOf(int y, int m, int d);
Date DateOf(int64_t day);
int WeekdayOf(int64_t day);
int MonthDays(int y, int m);
/// the day a birthday is kept on in year y: the game keeps February 29 on February 28 in a year without it
int BirthdayIn(int y, int m, int d);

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
    int begin = -1, end = -1;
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

enum class Tongue : int { En, De, Fr, Ja };
Tongue TongueOf(Lang l);
std::string HourWord(int h, Tongue t);
std::string NowWord(Tongue t);

struct Names {
    Tongue tongue = Tongue::En;
    std::string Say(const char* en, const char* de, const char* fr, const char* ja) const {
        const char* const w[] = {en, de, fr, ja};
        return w[static_cast<int>(tongue)];
    }
    int year = 0;
    std::function<std::string(const std::string& label)> villager, npc;
    std::function<std::string(int m)> month;
    std::function<std::string(int wday)> weekday;
    std::function<std::string(int m, int d)> date;
    std::function<std::string()> me;
    std::function<int(const std::string&)> width;
};

struct DaySign {
    std::string pic, name;
};
DaySign SignOf(std::string_view label, Tongue t);
/// "All day", "Rest of the night": how long a sky lasts that changes no more; `after` a word of the weather in one line: "Rain all day".
std::string Lasts(Tongue t, facts::Held held, bool after = false);

struct Weather {
    int now = -1, next = -1, hour = 0, clock = -1;
    facts::Held held = facts::Held::Day; ///< with no change to come
    bool night = false;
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
    int64_t sel_ms = 0, month_ms = 0, press_ms = 0, pick_ms = 0;
    int dir = 0;
    uint32_t change = 1;
    int plate_slot = -1;
    std::array<int, 6> row_slot{-1, -1, -1, -1, -1, -1};
    int64_t today = 0, turn_ms = 0;
    bool list = false;
    std::array<int64_t, Slots> tile{};
    std::array<std::array<int, 2>, Slots> tile_at{};
    int touch = -1, touch_x = 0, touch_y = 0;
    int64_t touch_ms = 0;

    bool Loaded() const {
        return loaded == (1u << Slots) - 1;
    }
    void Turn(int64_t game_day, int64_t now_ms);
    void Tiles(bool fresh);
    int Finger(bool down, double x, double y, int64_t now_ms);
    bool Do(std::string_view action, int64_t a, int64_t today, int64_t now_ms);
    int FreeSlot(int64_t today) const;
    int64_t Day() const;
    std::vector<int> On(int64_t day) const;
};

constexpr int HoldDayMs = 500, TurnDrawMs = 200, HoldTileMs = 600, HoldSlop = 12, RingFromMs = 100, RingFullMs = 150;
constexpr int TileX = 106, TileY = 198, TileW = 245, TileH = 144, TileDx = 261, TileDy = 156, TileCols = 4, TileRows = 4, HintDy = 34;
constexpr int Pitch5 = 157, Pitch6 = 130;
// WHY: the manifest's day-sheet event line (cal.sh.ev, checked by patch_r1221fu19.py SHEET_EV_W) is one 26 px line this wide
inline constexpr int SheetEvW = 822;
// WHY: the manifest's legend names (cal.k.*.t, checked by patch_r1221fu22.py LEGEND_W) are one 26 px line this wide
inline constexpr int LegendW = 290;
void BuildFacts(View& v, const Month& mo, int64_t today, const Weather& wx, const Names& n, Facts& out);
std::string NextLead(const Names& n);
std::string InDays(const Names& n, int64_t gap);
std::string List(const Names& n);
/// The first labelled mark after today in this month or the next, as "Next: Sterling's birthday";
/// empty when there is none.
std::string NextMark(const Month& a, const Month& b, int64_t today, const Names& n);
/// the day of the next labelled mark after today in a or b, -1 = none
int64_t NextMarkDay(const Month& a, const Month& b, int64_t today);

struct Motion {
    int slide = 0, pop = 1000, plate = 1000, press = 1000, pick = 1000;
};
Motion MotionOf(const View& v, int64_t now_ms);

}
