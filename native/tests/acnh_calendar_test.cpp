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
    const char* live = "";
};

Bcsv Table(const std::vector<Row>& rows) {
    std::vector<uint8_t> b;
    const auto put = [&](uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i)
            b.push_back(static_cast<uint8_t>(v >> (8 * i)));
    };
    const char* const small[] = {"MainDays",  "MonthNorth", "DayNorth",  "WeekNorth", "WdayNorth",
                                 "MonthSouth", "DaySouth",  "WeekSouth", "WdaySouth"};
    constexpr uint32_t KeyType = 0x70703269, KeyKkRule = 0x8c2aec6a, LabelBytes = 64, Small = 9, RowBytes = LabelBytes + 8 + Small;
    put(static_cast<uint32_t>(rows.size()), 4);
    put(RowBytes, 4);
    put(3 + Small, 2);
    put(0, 2);
    put(Bcsv::Key("LabelLong", "string64"), 4);
    put(0, 4);
    put(KeyType, 4);
    put(LabelBytes, 4);
    for (uint32_t i = 0; i < Small; ++i) {
        put(Bcsv::Key(small[i], "u8"), 4);
        put(LabelBytes + 4 + i, 4);
    }
    put(KeyKkRule, 4);
    put(LabelBytes + 4 + Small, 4);
    for (const Row& r : rows) {
        std::string label = r.label;
        label.resize(LabelBytes, '\0');
        b.insert(b.end(), label.begin(), label.end());
        put(Crc32(r.type), 4);
        for (const int v : {r.days, r.m, r.d, r.week, r.wday, r.m, r.d, r.week, r.wday})
            put(static_cast<uint32_t>(v), 1);
        put(Crc32(r.live), 4);
    }
    Bcsv t;
    CHECK(t.Parse(std::move(b)));
    return t;
}

int letter_px = 1;
Tongue tongue = Tongue::En;

Names English() {
    static const char* const mon[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    Names n;
    n.npc = [](const std::string& l) { return l; };
    n.villager = [](const std::string& l) { return l == "No Name" ? std::string{} : l; };
    n.month = [](int m) { return std::string{mon[m - 1]}; };
    n.weekday = [](int w) { return std::to_string(w); };
    n.date = [](int m, int d) { return std::string{mon[m - 1]} + " " + std::to_string(d); };
    n.tongue = tongue;
    n.me = [] { return std::string{"me"}; };
    n.width = [](const std::string& s) { return static_cast<int>(s.size()) * letter_px; };
    return n;
}

using Page = std::map<std::string, std::string>;

Page Show(const Bcsv& t, int y, int m, int64_t today, int hemi = 1, const std::vector<Birthday>& born = {}, bool kk = false) {
    Input in;
    in.y = y;
    in.m = m;
    in.hemi = hemi;
    in.events = &t;
    in.birthdays = born;
    in.kk = kk;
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
    CHECK(When(busy, "Cid's birthday") == "May 18");
    CHECK(When(may(1), "May Day") == "until May 7");
    CHECK(When(may(7), "May Day") == "until May 7");
    CHECK(When(may(15), "Museum Day") == "May 18");
    CHECK(When(may(17), "Museum Day") == "May 18");
    CHECK(When(may(18), "Museum Day") == "until May 31");
    CHECK(When(may(28), "Museum Day") == "until May 31");

    const auto august = [&](int d) { return When(Show(t, 2026, 8, DayOf(2026, 8, d)), "Fireworks Show"); };
    for (const int d : {1, 2, 3, 15, 30, 31})
        CHECK(august(d) == "Sundays");
    CHECK(Card(Show(t, 2026, 8, DayOf(2026, 9, 2)), "Fireworks Show") == Subs{"Sundays"});
    CHECK(Card(Show(t, 2026, 8, DayOf(2026, 7, 31)), "Fireworks Show") == Subs{"Sundays"});

    const Bcsv two = Table({{"Fireworks1", "Local", 0, 8, 0, 1, 0}, {"Fireworks2", "Local", 0, 8, 0, 2, 0}});
    CHECK(Card(Show(two, 2026, 8, DayOf(2026, 7, 31)), "Fireworks Show") == Subs{"Aug 2, Aug 9"});
    CHECK(When(Show(two, 2026, 8, DayOf(2026, 8, 1)), "Fireworks Show") == "Aug 2");

    CHECK(Told(Show(t, 2026, 2, DayOf(2026, 1, 25)), "Aquarius") == "until Feb 18");
    CHECK(Told(Show(t, 2026, 2, DayOf(2026, 1, 25)), "Pisces") == "Feb 19");

    const Page shared = Show(t, 2026, 5, DayOf(2026, 5, 10), 0, {{5, 18, "Cid"}});
    CHECK(When(shared, "Museum Day") == "May 18");
    CHECK(When(shared, "Cid's birthday") == "May 18");
    CHECK(When(Show(t, 2026, 5, DayOf(2026, 5, 10), 0, {{5, 18, "Cid"}, {5, 20, "Dan"}}), "Birthdays") == "Cid May 18, Dan May 20");
    CHECK(When(Show(t, 2026, 5, DayOf(2026, 5, 10), 0, {{5, 18, "No Name"}}), "A birthday") == "May 18");
    CHECK(When(Show(t, 2026, 5, DayOf(2026, 5, 10), 0, {{5, 18, "No Name"}, {5, 20, "Dan"}}), "Birthdays") == "May 18, Dan May 20");
    CHECK(Card(Show(t, 2026, 5, DayOf(2026, 5, 18), 0, {{5, 18, "No Name"}}), "A birthday") == Subs{""});

    CHECK(When(Show(t, 2026, 5, DayOf(2026, 5, 10), 0, {}, true), "tkkA") == "Saturdays");
    CHECK(When(Show(t, 2026, 2, DayOf(2026, 2, 1), 0, {{2, 29, ""}}), "Your birthday") == "Feb 28");
    CHECK(When(Show(t, 2028, 2, DayOf(2028, 2, 1), 0, {{2, 29, ""}}), "Your birthday") == "Feb 29");
    const Bcsv some = Table({{"FishingTourney", "Global", 0, 5, 0, 2, 6, "Skip"}, {"FishingTourney", "Global", 0, 5, 0, 4, 6, "Skip"}, {"FishingTourney", "Global", 0, 5, 0, 5, 6, "Skip"}});
    CHECK(When(Show(some, 2026, 5, DayOf(2026, 5, 10), 0, {}, true), "tkkA") == "May 2, May 16");

    // WHY: 11 px at 26 px is the mean letter of the game's font, and a line of the legend has room for 290 px
    letter_px = 11;
    const Bcsv quiet = Table({});
    const auto cakes = [&](const Bcsv& events, const std::vector<Birthday>& born) {
        const Page p = Show(events, 2026, 7, DayOf(2026, 7, 1), 0, born);
        std::vector<std::string> lines;
        for (int i = 0; i < 8; ++i)
            if (const std::string row = "cal.k." + std::to_string(i) + "."; p.at(row + "t").find("irthday") != std::string::npos) {
                lines.push_back(p.at(row + "t") + ": " + p.at(row + "s"));
                CHECK(static_cast<int>(p.at(row + "s").size()) * letter_px * 3 / 4 * 106 / 100 <= LegendW);
                CHECK(static_cast<int>(p.at(row + "t").size()) * letter_px * 106 / 100 <= LegendW);
            }
        return lines;
    };
    const std::vector<Birthday> three{{7, 5, "Roald"}, {7, 19, "Kohaku"}, {7, 23, "Miranda"}};
    const std::vector<Birthday> four{{7, 13, "Puddles"}, {7, 18, "Chelsea"}, {7, 22, "Francine"}, {7, 25, "Savannah"}};
    std::vector<Birthday> ten;
    for (int d = 10; d < 20; ++d)
        ten.push_back({7, d, "Savannah"});
    CHECK(cakes(quiet, {{7, 5, "Ann"}, {7, 9, "Bob"}, {7, 23, "Miranda"}}) == Subs{"Birthdays: Ann 5, Bob 9, Miranda 23"});
    CHECK(cakes(quiet, three) == Subs{"Birthdays: Roald 5, Kohaku 19, Miranda 23"});
    CHECK(cakes(quiet, four) == Subs{"Birthdays: Puddles Jul 13, Chelsea Jul 18", "Birthdays: Francine Jul 22, Savannah Jul 25"});
    CHECK(cakes(quiet, {{7, 13, "Puddles"}, {7, 18, "Chelsea"}, {7, 22, "Bartholomew Junior"}}) ==
          Subs{"Birthdays: Puddles Jul 13, Chelsea Jul 18", "A birthday: Bartholomew Junior, Jul 22"});
    std::vector<Row> crowd;
    for (int i = 0; i < 5; ++i)
        crowd.push_back({std::vector<const char*>{"Easter", "EarthDay", "Halloween", "NewYear", "Countdown"}[static_cast<size_t>(i)], "Local", 0, 7, 8 + i, 0, 0});
    const Bcsv full_month = Table(crowd);
    CHECK(cakes(full_month, three) == Subs{"Birthdays: Roald 5, Kohaku 19, Miranda 23"});
    CHECK(cakes(full_month, four) == Subs{"Birthdays: Jul 13, Jul 18, Jul 22, Jul 25"});
    CHECK(cakes(full_month, {{7, 5, "Roald"}, {7, 19, "Kohaku"}, {7, 21, "Francine"}, {7, 23, "Miranda"}, {7, 25, "Savannah"}}) == Subs{"Birthdays: Jul 5, 19, 21, 23, 25"});
    CHECK(cakes(full_month, ten) == Subs{"Birthdays: On 10 days, marked above"});
    letter_px = 1;
    CHECK(When(Show(t, 2026, 5, DayOf(2026, 5, 18), 0, {{5, 18, "Cid"}, {5, 20, "Dan"}}), "Dan's birthday") == "May 20");
    CHECK(When(Show(t, 2026, 5, DayOf(2026, 4, 29), 0, {{5, 18, ""}}), "Your birthday") == "May 18");
    tongue = Tongue::De;
    for (const auto& [name, whose] : std::vector<std::pair<const char*, const char*>>{
             {"Tanya", "Tanyas Geburtstag"}, {"Boris", "Boris' Geburtstag"}, {"Weiß", "Weiß' Geburtstag"}, {"Max", "Max' Geburtstag"}, {"Moritz", "Moritz' Geburtstag"},
             {"Alice", "Alice' Geburtstag"}, {"Elise", "Elises Geburtstag"}, {"Jo'", "Jo' Geburtstag"}, {"J.R.", "J.R. Geburtstag"}})
        CHECK(When(Show(t, 2026, 5, DayOf(2026, 5, 10), 0, {{5, 18, name}}), whose) == "May 18");
    CHECK(When(Show(t, 2026, 8, DayOf(2026, 8, 3)), "Feuerwerk") == "Sonntags");
    tongue = Tongue::En;
    letter_px = 20;
    CHECK(When(Show(t, 2026, 5, DayOf(2026, 5, 10), 0, {{5, 18, "Cidonia"}}), "A birthday") == "Cidonia, May 18");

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
        CHECK(Told(q, "Birthdays") == "Ann 2, Bob 3, Cid 4, Dan 25");
    }

    const std::vector<int> now = {2, 3, 4, 5, 6, 10, 12};
    const Page p = Show(october(now), 2026, 10, DayOf(2026, 10, 1));
    for (size_t i = 0; i < now.size(); ++i)
        CHECK(Told(p, labels[i].second) == "Oct " + std::to_string(now[i]));
    CHECK(Told(p, "Scorpius") == "Oct 24" && Told(p, "Libra") == "until Oct 23");
    letter_px = 1;
    std::vector<Row> autumn;
    for (int i = 0; i < 7; ++i)
        autumn.push_back({labels[static_cast<size_t>(i)].first, "Local", 0, 11, 24 + i, 0, 0});
    const Page nine = Show(Table(autumn), 2026, 11, DayOf(2026, 11, 2), 0);
    CHECK(Told(nine, "Fishing Tourney") == "Nov 30" && Told(nine, "Sagittarius") == "Nov 23");
    CHECK(Listed(Show(t, 2026, 8, DayOf(2026, 8, 2)), "Fireworks Show") == 1);

    std::printf("%s\n", fails ? "FAIL" : "acnh_calendar_test ok");
    return fails ? 1 : 0;
}
