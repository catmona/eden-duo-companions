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

Page Show(const Bcsv& t, int y, int m, int64_t today, int hemi = 1, const std::vector<Birthday>& born = {}, const Weather& wx = {}) {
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
    BuildFacts(v, Compute(in), today, wx, English(), f);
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

    const std::vector<Birthday> july = {{7, 8, "Jeremiah"}, {7, 10, "Toby"}, {7, 31, "Julianna"}};
    const auto cakes = [&](int64_t day) { return When(Show(Table({}), 2026, 7, day, 1, july), "A birthday"); };
    CHECK(cakes(DayOf(2026, 7, 10)) == "Toby Jul 10, Julianna Jul 31");
    CHECK(cakes(DayOf(2026, 7, 1)) == "Jeremiah 8, Toby 10, 1 more");
    CHECK(cakes(DayOf(2026, 7, 31)) == "Julianna Jul 31");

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

    const auto card = [&](const std::vector<Birthday>& born, const char* key) { return Show(t, 2026, 6, DayOf(2026, 6, 10), 1, born).at(key); };
    const std::vector<Birthday> ann = {{6, 10, "Ann"}}, bob = {{6, 10, "Ann"}, {6, 10, "Bob"}}, cid = {{6, 10, "Ann"}, {6, 10, "Bob"}, {6, 10, "Cid"}};
    CHECK(card(ann, "cal.t.more").empty());
    CHECK(card(bob, "cal.t.1.sub") == "until Jun 21" && card(bob, "cal.t.more") == "1 more");
    Weather rain;
    rain.now = 0;
    CHECK(Show(t, 2026, 6, DayOf(2026, 6, 10), 1, cid, rain).at("cal.t.more") == "2 more");
    CHECK(card(cid, "cal.t.1.sub") == "Birthday" && card(cid, "cal.t.more") == "2 more");

    std::printf("%s\n", fails ? "FAIL" : "acnh_calendar_test ok");
    return fails ? 1 : 0;
}
