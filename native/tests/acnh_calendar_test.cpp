// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_calendar.h"

#include <cstdio>
#include <map>
#include <string>
#include <vector>

using namespace acnh;
using namespace acnh::cal;

static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #__VA_ARGS__);                      \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

namespace {
struct Row {
    const char* label;
    const char* type;
    int days, m, d, week, wday;
};

Bcsv Table(const std::vector<Row>& rows) {
    std::vector<uint8_t> b;
    const auto put = [&](uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i)
            b.push_back(static_cast<uint8_t>(v >> (8 * i)));
    };
    const char* const small[] = {"MainDays",  "MonthNorth", "DayNorth",  "WeekNorth", "WdayNorth",
                                 "MonthSouth", "DaySouth",  "WeekSouth", "WdaySouth"};
    constexpr uint32_t KeyType = 0x70703269, LabelBytes = 64, Small = 9, RowBytes = LabelBytes + 4 + Small;
    put(static_cast<uint32_t>(rows.size()), 4);
    put(RowBytes, 4);
    put(2 + Small, 2);
    put(0, 2);
    put(Bcsv::Key("LabelLong", "string64"), 4);
    put(0, 4);
    put(KeyType, 4);
    put(LabelBytes, 4);
    for (uint32_t i = 0; i < Small; ++i) {
        put(Bcsv::Key(small[i], "u8"), 4);
        put(LabelBytes + 4 + i, 4);
    }
    for (const Row& r : rows) {
        std::string label = r.label;
        label.resize(LabelBytes, '\0');
        b.insert(b.end(), label.begin(), label.end());
        put(Crc32(r.type), 4);
        for (const int v : {r.days, r.m, r.d, r.week, r.wday, r.m, r.d, r.week, r.wday})
            put(static_cast<uint32_t>(v), 1);
    }
    Bcsv t;
    CHECK(t.Parse(std::move(b)));
    return t;
}

int letter_px = 1;

Names English() {
    static const char* const mon[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    Names n;
    n.villager = n.npc = [](const std::string& l) { return l; };
    n.month = [](int m) { return std::string{mon[m - 1]}; };
    n.weekday = [](int w) { return std::to_string(w); };
    n.date = [](int m, int d) { return std::string{mon[m - 1]} + " " + std::to_string(d); };
    n.me = [] { return std::string{"me"}; };
    n.width = [](const std::string& s) { return static_cast<int>(s.size()) * letter_px; };
    return n;
}

using Page = std::map<std::string, std::string>;

Page Show(const Bcsv& t, int y, int m, int64_t today, int hemi = 1, const std::vector<Birthday>& born = {}) {
    Input in;
    in.y = y;
    in.m = m;
    in.hemi = hemi;
    in.events = &t;
    in.birthdays = born;
    View v;
    const Date at = DateOf(today);
    v.sel = at.y == y && at.m == m ? at.d : 1;
    Facts f;
    BuildFacts(v, Compute(in), today, Weather{}, English(), f);
    Page p;
    p.insert(f.texts.begin(), f.texts.end());
    return p;
}

std::string When(const Page& p, const std::string& name) {
    for (int i = 0; i < 8; ++i)
        if (p.at("cal.k." + std::to_string(i) + ".t") == name)
            return p.at("cal.k." + std::to_string(i) + ".s");
    return "no such mark";
}

void Load(View& v, std::vector<int64_t> packed) {
    packed.resize(Slots);
    for (int i = 0; i < Slots; ++i)
        v.Do("cal_load_" + std::to_string(i), packed[static_cast<size_t>(i)], 0, 0);
}

std::map<std::string, int64_t> Look(View& v, const Bcsv& t, int64_t today, Page* words = nullptr) {
    Input in;
    in.y = v.ym / 12;
    in.m = v.ym % 12 + 1;
    in.hemi = 1;
    in.events = &t;
    in.reminders = v.slot;
    Facts f;
    BuildFacts(v, Compute(in), today, Weather{}, English(), f);
    if (words)
        *words = Page(f.texts.begin(), f.texts.end());
    return {f.ints.begin(), f.ints.end()};
}

void HoldingADay(const Bcsv& t) {
    const int64_t today = DayOf(2026, 12, 7), lead = WeekdayOf(DayOf(2026, 12, 1));
    const auto cell = [&](int d) { return lead + d - 1; };
    const int64_t weekly = Pack(DayOf(2026, 12, 9), Weekly, 12), once = Pack(DayOf(2026, 12, 16), Once, 10);
    View v;
    v.Do("cal_open", 0, today, 0);
    Load(v, {weekly, once});
    Page words;
    auto o = Look(v, t, today, &words);
    CHECK(o.at("cal.d") == 0 && o.at("cal.v." + std::to_string(cell(9)) + ".ra1") == 1);
    CHECK(o.at("cal.v." + std::to_string(cell(23)) + ".ra1") == 1 && o.at("cal.v." + std::to_string(cell(10)) + ".ra1") == 0);

    const auto hold = [&](View& w, int c, int64_t now = 0) { w.Do("cal_hold", c, today, now); };
    hold(v, cell(16));
    o = Look(v, t, today, &words);
    CHECK(v.sel == 16 && !v.sheet && o.at("cal.d") == 1 && o.at("cal.d.n") == 2 && o.at("cal.d.rep") == 1 && o.at("cal.d.size") == 1);
    CHECK(words.at("cal.d.0.sub") == "Every week" && words.at("cal.d.1.sub") == "Once" && words.at("cal.d.2.name").empty());
    CHECK(o.at("cal.d.0.x") == TileX + TileDx && o.at("cal.d.1.x") == TileX + 2 * TileDx && o.at("cal.d.0.y") == o.at("cal.d.1.y"));
    CHECK(o.at("cal.v." + std::to_string(cell(16)) + ".ra2") == 1 && words.at("cal.v." + std::to_string(cell(16)) + ".rc") == "2");
    CHECK(o.at("cal.v." + std::to_string(cell(23)) + ".ra2") == 0 && words.at("cal.v." + std::to_string(cell(23)) + ".rc").empty());

    v.Do("cal_drop", 0, today, 0);
    CHECK(v.slot[0] == 0 && v.slot[1] == once && v.list);
    o = Look(v, t, today, &words);
    CHECK(o.at("cal.d") == 1 && o.at("cal.d.n") == 1 && o.at("cal.d.rep") == 0);
    CHECK(o.at("cal.d.0.on") == 0 && o.at("cal.d.0.gone") == 1 && o.at("cal.d.0.x") == TileX + TileDx);
    v.Do("cal_drop", 0, today, 0);
    v.Do("cal_drop", 7, today, 0);
    v.Do("cal_undo", 1, today, 0);
    v.Do("cal_undo", 7, today, 0);
    CHECK(v.slot[0] == 0 && v.slot[1] == once);
    v.Do("cal_undo", 0, today, 0);
    CHECK(v.slot[0] == weekly);

    v.Do("cal_sheet", 1, today, 0);
    o = Look(v, t, today);
    CHECK(o.at("cal.sh") == 1 && o.at("cal.d") == 0 && v.date == DayOf(2026, 12, 16));
    v.Do("cal_drop", 0, today, 0);
    CHECK(v.slot[0] == weekly);
    v.Do("cal_sheet", 0, today, 0);
    v.Do("cal_drop", 0, today, 0);
    v.Do("cal_drop", 1, today, 0);
    o = Look(v, t, today);
    CHECK(v.slot[0] == 0 && v.slot[1] == 0 && o.at("cal.d") == 1 && o.at("cal.d.n") == 0 && o.at("cal.d.1.gone") == 1);
    for (int i = 0; i < 42; ++i)
        CHECK(o.at("cal.v." + std::to_string(i) + ".ra1") == 0);
    v.Do("cal_sheet", 1, today, 0);
    v.Do("cal_pick", 10, today, 0);
    v.Do("cal_add", 0, today, 0);
    CHECK(v.slot[1] == once && v.slot[0] == 0 && v.slot[2] == 0);
    v.Do("cal_sheet", 1, today, 0);
    v.Do("cal_add", 0, today, 0);
    v.Do("cal_undo", 0, today, 0);
    CHECK(v.slot[0] == weekly);
    v.Do("cal_list", 0, today, 0);
    v.Do("cal_undo", 0, today, 0);

    hold(v, cell(12));
    CHECK(v.sheet && !v.list && v.date == DayOf(2026, 12, 12));
    v.Do("cal_sheet", 0, today, 0);
    hold(v, cell(3));
    CHECK(v.sheet && v.date == today);
    v.Do("cal_sheet", 0, today, 0);
    hold(v, 0);
    CHECK(!v.sheet && !v.list);

    std::vector<int64_t> full;
    for (int i = 0; i < Slots; ++i)
        full.push_back(Pack(today, i < Todos ? Once : Weekly, i % Todos + 1));
    View all;
    all.Do("cal_open", 0, today, 0);
    Load(all, full);
    hold(all, cell(7));
    o = Look(all, t, today, &words);
    CHECK(o.at("cal.d.n") == Slots && o.at("cal.d.size") == 7 && o.at("cal.d.cut") == 0 && o.at("cal.sh.full") == 1);
    CHECK(o.at("cal.d.15.x") == TileX + 3 * TileDx && o.at("cal.d.15.y") == TileY + 3 * TileDy);
    std::map<std::string, int> pics;
    for (int i = 0; i < Todos; ++i) {
        std::string pic = words.at("cal.d." + std::to_string(i) + ".pic");
        pic = pic.substr(0, pic.find('?'));
        CHECK(!pic.empty() && ++pics[pic.substr(pic.rfind('/') + 1)] == 1);
        CHECK(pic.find("bells") == std::string::npos);
    }
    all.Do("cal_drop", 3, today, 0);
    all.Do("cal_drop", 9, today, 0);
    CHECK(all.FreeSlot(today) == 3);
    all.slot[5] = Pack(today - 1, Once, 6);
    CHECK(all.FreeSlot(today) == 5);
    all.Do("cal_close", 0, today, 0);
    CHECK(!all.list);
}

void TheHintStandsInEmptyCells(const Bcsv& t) {
    for (int k = 0; k < 48; ++k) {
        const int y = 2026 + k / 12, m = 1 + k % 12;
        const int64_t today = DayOf(y, m, 1);
        View v;
        v.Do("cal_open", 0, today, 0);
        const auto o = Look(v, t, today);
        const int lead = WeekdayOf(today), days = MonthDays(y, m), dy = o.at("cal.n6") ? 72 : 88;
        const int row = static_cast<int>(o.at("cal.hint.y") - 254) / dy;
        for (const int64_t x : {o.at("cal.hint.x") - 145, o.at("cal.hint.x") + 145}) {
            const int cell = row * 7 + static_cast<int>(x - 44) / 166;
            CHECK(x >= 44 && x <= 44 + 7 * 166 && (cell < lead || cell >= lead + days));
        }
    }
}

void TheDayTurns(const Bcsv& t) {
    const int64_t eve = DayOf(2026, 12, 31), next = eve + 1, old = Pack(eve, Once, 10), fresh = Pack(next, Weekly, 12);
    View v;
    v.Turn(eve, 0);
    v.Do("cal_open", 0, eve, 0);
    Load(v, {old, fresh});
    v.Do("cal_hold", 32, eve, 1000);
    CHECK(Look(v, t, eve).at("cal.d.0.on") == 1 && v.list);
    v.Turn(next, 1300);
    CHECK(!v.list && v.sel == 1 && v.ym == 2027 * 12);
    v.Do("cal_drop", 0, next, 1500);
    v.Do("cal_drop", 1, next, 1500);
    v.Do("cal_undo", 0, next, 1500);
    CHECK(v.slot[0] == old && v.slot[1] == fresh);
    v.Do("cal_hold", 5, next, 1600);
    CHECK(!v.list && !v.sheet);
    v.Do("cal_hold", 5, next, 1990);
    CHECK(!v.list && !v.sheet);
    v.Do("cal_hold", 5, next, 2010);
    CHECK(v.list && !v.sheet);
    v.Turn(next, 2100);
    CHECK(v.list);

    View w;
    w.Turn(eve - 3, 0);
    w.Do("cal_open", 0, eve - 3, 0);
    Load(w, {old});
    w.Do("cal_hold", 32, eve - 3, 1000);
    CHECK(w.list);
    w.Turn(eve - 2, 5000);
    CHECK(!w.list && w.sel == 31 && w.ym == 2026 * 12 + 11);
}

void TheRing(const Bcsv& t) {
    const int64_t today = DayOf(2026, 12, 7);
    View v;
    v.Turn(today, 0);
    v.Do("cal_open", 0, today, 0);
    Load(v, {Pack(today, Once, 10), Pack(today, Once, 12)});
    CHECK(v.Finger(true, 400, 500, 900) == 0);
    v.Finger(false, 0, 0, 950);
    v.Do("cal_hold", 8, today, 1000);
    Look(v, t, today);
    const double x = v.tile_at[1][0] + 40, y = v.tile_at[1][1] + 40;
    CHECK(v.Finger(true, x, y, 2000) == 0 && v.touch == 1);
    CHECK(v.Finger(true, x + 5, y, 2350) == 50);
    CHECK(v.Finger(true, x, y, 2600) == 100);
    v.Do("cal_drop", 1, today, 2600);
    CHECK(v.Finger(true, x, y, 2700) == 0 && v.slot[1] == 0);
    v.Finger(false, 0, 0, 2800);
    CHECK(v.Finger(true, x, y, 3000) == 0 && v.Finger(true, x, y, 3400) == 0);
    v.Finger(false, 0, 0, 3500);
    v.Do("cal_undo", 1, today, 3500);
    v.Finger(true, x, y, 4000);
    CHECK(v.Finger(true, x, y, 4350) == 50);
    CHECK(v.Finger(true, x + 13, y, 4400) == 0 && v.Finger(true, x, y, 4500) == 0);
    v.Finger(false, 0, 0, 4600);
    v.Finger(true, 20, 20, 5000);
    CHECK(v.Finger(true, 20, 20, 5400) == 0);
    v.Finger(false, 0, 0, 5500);
    v.Finger(true, x, y, 6000);
    CHECK(v.Finger(true, x, y, 6600) == 100 && v.Finger(true, x, y, 6700) == 100);
    CHECK(v.Finger(true, x, y, 6800) == 0 && v.Finger(true, x, y, 7400) == 0 && v.slot[1] > 0);
    v.Finger(false, 0, 0, 7500);
    v.Finger(true, x, y, 8000);
    CHECK(v.Finger(true, x, y, 8350) == 50);
}

void OneSign() {
    const auto [toy, name] = SignOf("XmasEve", Tongue::En);
    const auto [tree, word] = SignOf("Ornaments", Tongue::De);
    CHECK(toy == "icon/menu/Present" && name == "Toy Day" && tree == "icon/menu/ChristmasOrnamentA" && word == "Christbaumkugeln");
    CHECK(SignOf("no such day", Tongue::En).name.empty());
}

std::vector<std::string> Card(const Page& p, const std::string& name) {
    std::vector<std::string> subs;
    for (const char* const row : {"cal.t.", "cal.t.0.", "cal.t.1."})
        if (p.at(std::string{row} + "name") == name)
            subs.push_back(p.at(std::string{row} + "sub"));
    return subs;
}

std::string Told(const Page& p, const std::string& name) {
    if (const auto on = Card(p, name); !on.empty())
        return on[0];
    for (int i = 0; i < 8; ++i) {
        const std::string row = "cal.k." + std::to_string(i) + ".", &t = p.at(row + "t");
        if (t == name)
            return p.at(row + "s");
        if (t.starts_with(name + ", "))
            return t.substr(name.size() + 2);
    }
    return "no such event";
}

int Listed(const Page& p, const std::string& name) {
    int n = p.at("cal.p.name") == name;
    for (int i = 0; i < 6; ++i)
        n += p.at("cal.l." + std::to_string(i) + ".name") == name;
    return n;
}
} // namespace

int main() {
    const Bcsv t = Table({{"JuneBride", "Term", 30, 6, 1, 0, 0},
                          {"JuneBride", "Term", 30, 6, 1, 0, 0},
                          {"JuneBride", "Term", 30, 6, 1, 0, 0},
                          {"MayDay", "Term", 7, 5, 1, 0, 0},
                          {"InternationalMuseum", "Term", 14, 5, 18, 0, 0},
                          {"Fireworks1", "Local", 0, 8, 0, 1, 0},
                          {"Fireworks1", "Local", 0, 8, 0, 1, 0},
                          {"Fireworks2", "Local", 0, 8, 0, 2, 0},
                          {"Fireworks3", "Local", 0, 8, 0, 3, 0},
                          {"Fireworks4", "Local", 0, 8, 0, 4, 0},
                          {"Fireworks5", "Local", 0, 8, 0, 5, 0}});

    for (const int d : {1, 15, 28, 30}) {
        const Page p = Show(t, 2026, 6, DayOf(2026, 6, d));
        CHECK(When(p, "Wedding Season") == "until Jun 30");
        CHECK(Listed(p, "Wedding Season") == 1);
    }

    const auto may = [&](int d) { return Show(t, 2026, 5, DayOf(2026, 5, d), 0); };
    using Subs = std::vector<std::string>;
    CHECK(Card(Show(t, 2026, 5, DayOf(2026, 4, 29), 0), "May Day") == Subs{"May 1"});
    const Page busy = Show(t, 2026, 5, DayOf(2026, 4, 29), 0, {{5, 3, "Ann"}, {5, 5, "Bob"}, {5, 18, "Cid"}});
    CHECK(Card(busy, "May Day") == Subs{"May 1"} && Card(busy, "Ann") == Subs{"May 3"} && Card(busy, "Bob") == Subs{"May 5"});
    CHECK(When(busy, "Museum Day") == "May 18");
    CHECK(When(busy, "A birthday") == "Cid May 18");
    CHECK(When(may(1), "May Day") == "until May 7");
    CHECK(When(may(7), "May Day") == "until May 7");
    CHECK(When(may(15), "Museum Day") == "in 3 days");
    CHECK(When(may(17), "Museum Day") == "tomorrow");
    CHECK(When(may(18), "Museum Day") == "until May 31");
    CHECK(When(may(28), "Museum Day") == "until May 31");

    const auto august = [&](int d) { return When(Show(t, 2026, 8, DayOf(2026, 8, d)), "Fireworks Show"); };
    CHECK(august(1) == "tomorrow");
    CHECK(august(2) == "today");
    CHECK(august(3) == "in 6 days");
    CHECK(august(15) == "tomorrow");
    CHECK(august(30) == "today");
    CHECK(august(31) == "Aug 30");
    CHECK(Card(Show(t, 2026, 8, DayOf(2026, 9, 2)), "Fireworks Show") == Subs{"Every Sunday"});
    CHECK(Card(Show(t, 2026, 8, DayOf(2026, 7, 31)), "Fireworks Show") == Subs{"Every Sunday"});

    const Bcsv two = Table({{"Fireworks1", "Local", 0, 8, 0, 1, 0}, {"Fireworks2", "Local", 0, 8, 0, 2, 0}});
    CHECK(Card(Show(two, 2026, 8, DayOf(2026, 7, 31)), "Fireworks Show") == Subs{"Aug 2, Aug 9"});

    CHECK(Told(Show(t, 2026, 2, DayOf(2026, 1, 25)), "Aquarius") == "until Feb 18");
    CHECK(Told(Show(t, 2026, 2, DayOf(2026, 1, 25)), "Pisces") == "Feb 19");

    const Page shared = Show(t, 2026, 5, DayOf(2026, 5, 10), 0, {{5, 18, "Cid"}});
    CHECK(When(shared, "Museum Day") == "in 8 days");
    CHECK(When(shared, "A birthday") == "Cid May 18");

    letter_px = 12;
    const std::vector<std::pair<const char*, const char*>> labels = {
        {"InsectConvention4", "Bug-Off"}, {"Halloween", "Halloween"}, {"XmasEve", "Toy Day"}, {"HarvestFestival", "Turkey Day"},
        {"Countdown", "Countdown"}, {"NewYear", "New Year's Day"}, {"FishingConventionAutumn", "Fishing Tourney"}, {"Easter", "Bunny Day"}};
    const auto october = [&](const std::vector<int>& days) {
        std::vector<Row> rows;
        for (size_t i = 0; i < days.size(); ++i)
            rows.push_back({labels[i].first, "Local", 0, 10, days[i], 0, 0});
        return Table(rows);
    };
    const std::vector<int> eight = {2, 3, 4, 5, 6, 7, 8, 9}, later = {10, 11, 12, 13, 14, 15};
    const Bcsv full = october(eight), six = october(later);
    for (const int64_t from : {DayOf(2026, 9, 20), DayOf(2026, 11, 3)}) {
        const Page p = Show(full, 2026, 10, from);
        for (size_t i = 0; i < eight.size(); ++i)
            CHECK(Told(p, labels[i].second) == "Oct " + std::to_string(eight[i]));
        CHECK(Told(p, "Scorpius") == "Oct 24" && Told(p, "Libra") == "until Oct 23");

        const Page q = Show(six, 2026, 10, from, 1, {{10, 2, "Ann"}, {10, 3, "Bob"}, {10, 4, "Cid"}, {10, 25, "Dan"}});
        for (size_t i = 0; i < later.size(); ++i)
            CHECK(Told(q, labels[i].second) == "Oct " + std::to_string(later[i]));
        CHECK(Told(q, "Scorpius") == "Oct 24" && Told(q, "Libra") == "until Oct 23");
        CHECK(Told(q, "A birthday") == "Ann 2, Bob 3, Cid 4, Dan 25");
    }

    const std::vector<int> now = {2, 3, 4, 5, 6, 10, 12};
    const Page p = Show(october(now), 2026, 10, DayOf(2026, 10, 1));
    const Subs said = {"tomorrow", "in 2 days", "in 3 days", "in 4 days", "in 5 days", "Oct 10", ""};
    for (size_t i = 0; i < now.size(); ++i)
        CHECK(Told(p, labels[i].second) == said[i]);
    CHECK(Told(p, "Scorpius") == "in 23 days");
    letter_px = 1;
    std::vector<Row> autumn;
    for (int i = 0; i < 7; ++i)
        autumn.push_back({labels[static_cast<size_t>(i)].first, "Local", 0, 11, 24 + i, 0, 0});
    const Page nine = Show(Table(autumn), 2026, 11, DayOf(2026, 11, 2), 0);
    CHECK(Told(nine, "Fishing Tourney") == "in 28 days" && Told(nine, "Sagittarius") == "in 21 days");
    CHECK(Listed(Show(t, 2026, 8, DayOf(2026, 8, 2)), "Fireworks Show") == 1);

    HoldingADay(t);
    TheHintStandsInEmptyCells(t);
    TheDayTurns(t);
    TheRing(t);
    OneSign();

    std::printf("%s\n", fails ? "FAIL" : "acnh_calendar_test ok");
    return fails ? 1 : 0;
}
