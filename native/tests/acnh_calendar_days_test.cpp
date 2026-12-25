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
    int days, m, d, week = 0, wday = 0;
    int ym = 0, yd = 0;
};

Bcsv Table(const std::vector<Row>& rows) {
    std::vector<uint8_t> b;
    const auto put = [&](uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i)
            b.push_back(static_cast<uint8_t>(v >> (8 * i)));
    };
    const char* const small[] = {"MainDays",  "MonthNorth", "DayNorth",  "WeekNorth", "WdayNorth",
                                 "MonthSouth", "DaySouth",  "WeekSouth", "WdaySouth",
                                 "Month2028", "Day2028"};
    constexpr uint32_t KeyType = 0x70703269, LabelBytes = 64, Small = 11, RowBytes = LabelBytes + 4 + Small;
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
        for (const int v : {r.days, r.m, r.d, r.week, r.wday, r.m, r.d, r.week, r.wday, r.ym, r.yd})
            put(static_cast<uint32_t>(v), 1);
    }
    Bcsv t;
    CHECK(t.Parse(std::move(b)));
    return t;
}

Names English() {
    static const char* const mon[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    Names n;
    n.villager = n.npc = [](const std::string& l) { return l; };
    n.month = [](int m) { return std::string{mon[m - 1]}; };
    n.weekday = [](int w) { return std::to_string(w); };
    n.date = [](int m, int d) { return std::string{mon[m - 1]} + " " + std::to_string(d); };
    n.me = [] { return std::string{"me"}; };
    n.width = [](const std::string& s) { return static_cast<int>(s.size()); };
    return n;
}

using Page = std::map<std::string, std::string>;

Page Show(const Bcsv& t, int y, int m, int64_t today, int hemi = 1, const Weather& wx = {}) {
    Input in;
    in.y = y;
    in.m = m;
    in.hemi = hemi;
    in.events = &t;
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

std::string Today(const Page& p, const std::string& name) {
    for (const std::string row : {"cal.t.", "cal.t.0.", "cal.t.1.", "cal.t.2."})
        if (const auto it = p.find(row + "name"); it != p.end() && it->second == name)
            return p.at(row + "sub");
    return "not today";
}

std::string Carded(const Page& p, const std::string& name) {
    if (p.at("cal.p.name") == name)
        return p.at("cal.p.sub");
    for (int i = 0; i < 6; ++i)
        if (const std::string row = "cal.l." + std::to_string(i) + "."; p.at(row + "name") == name)
            return p.at(row + "sub");
    return "not on the card";
}

int Listed(const Page& p, const std::string& name) {
    int n = p.at("cal.p.name") == name;
    for (int i = 0; i < 6; ++i)
        n += p.at("cal.l." + std::to_string(i) + ".name") == name;
    return n;
}
} // namespace

int main() {
    const Bcsv t = Table({{"MayDay", "Term", 7, 5, 1}, {"MayDay", "Term", 9, 4, 29}, {"Carnival", "Global", 0, 0, 0, 0, 0, 2, 28}});
    for (const int hemi : {0, 1}) {
        const auto on = [&](int m, int d) { return Show(t, 2028, m, DayOf(2028, m, d), hemi); };
        CHECK(When(on(4, 28), "May Day") == "Apr 29");
        CHECK(When(on(4, 29), "May Day") == "until May 7");
        for (const int d : {1, 7}) {
            const Page p = on(5, d);
            CHECK(Today(p, "May Day") == "until May 7");
        }
        for (const int d : {1, 3, 7})
            CHECK(When(on(5, d), "May Day") == "until May 7");
        for (const int d : {8, 20, 31})
            CHECK(When(on(5, d), "May Day") == "Apr 29 - May 7");
        for (const int d : {21, 22}) {
            const Page p = Show(t, 2028, 5, DayOf(2028, 6, d), hemi);
            CHECK(Carded(p, "Gemini") == "from May 21" && Carded(p, "Taurus") == "until May 20" && When(p, "Gemini") == "May 21");
        }
        for (const int d : {1, 20, 21}) {
            CHECK(Today(on(6, d), "Gemini") == "until Jun 21");
            CHECK(Carded(on(6, d), "Gemini") == "until Jun 21");
        }
        CHECK(Today(on(6, 22), "Gemini") == "not today" && Carded(on(6, 22), "Gemini") == "not on the card");
        CHECK(on(5, 1).at(hemi ? "cal.v.2.pic" : "cal.v.1.pic").find("PlaneTicket") != std::string::npos);
        CHECK(on(4, 28).at("cal.v.34.pic").find("PlaneTicket") != std::string::npos);
        const auto month = [&](int mm) {
            Input i;
            i.y = 2028, i.m = mm, i.hemi = hemi, i.events = &t;
            return Compute(i);
        };
        CHECK(NextMarkDay(month(4), month(5), DayOf(2028, 4, 28)) == DayOf(2028, 4, 29));
        CHECK(NextMarkDay(month(4), month(5), DayOf(2028, 4, 30)) == DayOf(2028, 5, hemi ? 1 : 21));
        CHECK(NextMark(month(4), month(5), DayOf(2028, 4, 30), English()).find("May Day") == std::string::npos);
        CHECK(Listed(on(5, 1), "May Day") == 1);
        CHECK(Listed(on(5, 8), "May Day") == 0);

        CHECK(When(on(2, 27), "Festivale") == "Feb 28");
        CHECK(When(on(2, 28), "Festivale") == "Feb 28");
        CHECK(Listed(on(2, 28), "Festivale") == 1);
        Weather sunny;
        sunny.now = 1;
        const Page party = Show(t, 2028, 2, DayOf(2028, 2, 28), hemi, sunny);
        CHECK(party.at("cal.t.name") == "Festivale" && Today(party, "Sunny") == "All day");
        sunny.held = acnh::facts::Held::RestOfDay;
        CHECK(Today(Show(t, 2028, 2, DayOf(2028, 2, 28), hemi, sunny), "Sunny") == "Rest of the day");
        Weather turns;
        turns.now = 2, turns.next = 1, turns.hour = 19;
        CHECK(Today(Show(t, 2028, 2, DayOf(2028, 2, 28), hemi, turns), "Cloudy") == "Clear at 7 PM");
        turns.hour = 7, turns.night = true;
        CHECK(Today(Show(t, 2028, 2, DayOf(2028, 2, 28), hemi, turns), "Cloudy") == "Sunny at 7 AM");
        CHECK(When(on(2, 29), "Festivale") == "Feb 28");
        CHECK(When(on(3, 1), "Festivale") == "no such mark");

        Input in;
        in.y = 2028, in.m = 5, in.hemi = hemi, in.events = &t;
        const Month m = Compute(in);
        int spans = 0, starts = 0;
        for (const Entry& e : m.seasons)
            spans += e.kind == Kind::Term && e.from == DayOf(2028, 4, 29) && e.to == DayOf(2028, 5, 7);
        for (const auto& day : m.day)
            for (const Entry& e : day)
                starts += e.kind == Kind::Term;
        CHECK(spans == 1 && starts == 1);
    }
    std::printf("%s\n", fails ? "FAIL" : "acnh_calendar_days_test ok");
    return fails ? 1 : 0;
}
