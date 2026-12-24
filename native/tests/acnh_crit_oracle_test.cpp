// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_crit_sky.h"

#include <cstdio>
#include <string>
#include <vector>

namespace day = acnh::critday;

namespace {

struct Date {
    int y, mo, d, h;
};
int Days(int y, int mo) {
    return mo == 2 ? (y % 4 == 0 ? 29 : 28) : mo == 4 || mo == 6 || mo == 9 || mo == 11 ? 30 : 31;
}
void OneHour(Date& t) {
    if (++t.h < 24)
        return;
    t.h = 0;
    if (++t.d <= Days(t.y, t.mo))
        return;
    t.d = 1;
    if (++t.mo > 12)
        t.mo = 1, ++t.y;
}

enum Sky { Any = 7, Dry = 3, Wet = 4 };
enum class Is { Away, Out, Unsure };

// WHY: the real hours one by one from the clock on, in own code, so a mistake of the module cannot be in both; hours[mo - 1] is a month's bit mask
struct Hour {
    int clock, month, midnights, turns;
    bool own;
    Is is;
};
constexpr int Walk = 54;
void RealHours(const uint32_t* hours, int need, const std::vector<int>& sky, Date t, Hour* v) {
    int midnights = 0, turns = 0;
    for (int n = 0; n < Walk; ++n) {
        turns += n && t.h == 5;
        const bool own = hours[t.mo - 1] >> t.h & 1;
        Is is = own ? Is::Out : Is::Away;
        if (own && need != Any) {
            if (sky.empty())
                is = Is::Unsure;
            else if (turns)
                is = Is::Unsure;
            else {
                const int w = sky[static_cast<size_t>(t.h)];
                const bool snow = w == 6 || w == 7, rain = w == 4 || w == 5;
                is = snow ? Is::Unsure : rain == (need == Wet) ? Is::Out : Is::Away;
            }
        }
        v[n] = {t.h, t.mo, midnights, turns, own, is};
        const int d = t.d;
        OneHour(t);
        midnights += t.d != d;
    }
}

struct End {
    bool all_day = false, by_sky = false;
    int clock = -1;
};
End EndOf(const Hour* v, int from, int need) {
    for (int n = from + 1; n < from + 24; ++n) {
        if (need != Any && v[n].clock == 5 && v[n].own)
            return {false, true, -1};
        if (v[n].is == Is::Unsure)
            return {false, true, -1};
        if (v[n].is == Is::Away)
            return {false, false, v[n].clock};
    }
    return {true, false, -1};
}

int fails = 0, asked = 0;
const char* const Names[] = {"out now", "until", "names the clock's hour as an end", "first hour", "list", "tomorrow", "label", "absent", "what comes next", "next month"};
int by_kind[std::size(Names)] = {};
void Say(int kind, const Date& t, const uint32_t* hours, int need, const char* sky, const std::string& want, const std::string& got) {
    ++fails;
    if (++by_kind[kind] > 3)
        return;
    std::printf("FAIL %s: %d-%d %d:00, hours was %06x is %06x next %06x, need %d, sky %s: want %s, module %s\n", Names[kind], t.mo, t.d, t.h,
                hours[(t.mo + 10) % 12], hours[t.mo - 1], hours[t.mo % 12], need, sky, want.c_str(), got.c_str());
}
std::string Text(const End& e) {
    return e.all_day ? "all day" : e.by_sky ? "by the weather" : "until " + std::to_string(e.clock);
}
End Of(const day::Stay& s) {
    return {s.all_day, s.by_sky, s.all_day || s.by_sky ? -1 : s.to % 24};
}

const char* Says(day::Then t) {
    return t == day::Then::Later         ? "later today"
           : t == day::Then::Tomorrow    ? "tomorrow"
           : t == day::Then::AtLatest    ? "tomorrow at the latest"
           : t == day::Then::MaybeToday  ? "perhaps today"
           : t == day::Then::MaybeTomorrow ? "perhaps tomorrow"
                                         : "nothing";
}

uint32_t Span(int a, int b) {
    uint32_t m = 0;
    for (int h = a; h != b; h = (h + 1) % 24)
        m |= 1u << h;
    return m;
}

void One(const uint32_t* hours, int need, const std::vector<int>& sky, const char* sky_name, const Date& t) {
    ++asked;
    Hour v[Walk];
    RealHours(hours, need, sky, t, v);
    const auto first = [&](auto test) {
        for (int n = 0; n < Walk; ++n)
            if (test(v[n], n))
                return n;
        return -1;
    };
    const day::Months m = day::MonthsOn(t.mo, t.d, Days(t.y, t.mo), [&](int mo) { return hours[mo - 1]; });
    const auto bad = [&](int kind, const std::string& want, const std::string& got) { Say(kind, t, hours, need, sky_name, want, got); };

    const bool now = v[0].is == Is::Out;
    const int today = first([](const Hour& h, int n) { return n && !h.midnights && h.is == Is::Out; });
    const int next = first([](const Hour& h, int) { return h.midnights == 1 && h.is == Is::Out; });

    const day::Stay s = day::Next(m, need, sky, t.h, t.h, t.h + 1);
    if (static_cast<bool>(s) != now)
        bad(0, now ? "yes" : "no", s ? "yes" : "no");
    if (now && s) {
        const std::string want = Text(EndOf(v, 0, need)), got = Text(Of(s));
        if (want != got)
            bad(1, want, got);
        if (!s.all_day && !s.by_sky && s.to % 24 == t.h)
            bad(2, want, got);
    }
    const day::Stay later = day::Next(m, need, sky, t.h, t.h, 24);
    const int start = now ? 0 : today;
    if ((later ? later.from - t.h : -1) != start)
        bad(3, std::to_string(start), std::to_string(later ? later.from - t.h : -1));
    else if (later && Text(Of(later)) != Text(EndOf(v, start, need)))
        bad(1, Text(EndOf(v, start, need)), Text(Of(later)));

    const int hour_open = first([](const Hour& h, int n) { return n && !h.midnights && h.is == Is::Unsure; });
    std::string want = now                      ? "now"
                       : today >= 0             ? "later"
                       : v[0].is == Is::Unsure  ? "unsure"
                       : v[0].own               ? (need == Wet ? "wet" : "dry")
                       : hour_open >= 0         ? "open"
                                                : "";
    if (!now && today < 0 && next >= 0)
        want += want.empty() ? "tomorrow" : "+tomorrow";
    if (want.empty())
        want = "none";
    day::Split sp = day::Classify({0}, t.h, [&](int) { return m; });
    const day::Waits w = day::UnderSky(sp, sky, t.h, [&](int) { return need; });
    std::string got;
    const auto in = [&](bool is, const char* name) { got += is ? (got.empty() ? "" : "+") + std::string{name} : ""; };
    in(!sp.now.empty(), "now");
    in(!sp.later.empty(), "later");
    in(!sp.later.empty() ? false : w.unsure > 0, "unsure");
    in(w.wet > 0, "wet");
    in(w.dry > 0, "dry");
    in(w.open > 0 && !w.unsure && !w.wet && !w.dry, "open");
    in(!sp.tomorrow.empty(), "tomorrow");
    if (got.empty())
        got = "none";
    if (want != got)
        bad(4, want, got);
    if (!now && today < 0 && next >= 0) {
        const day::Morrow o = day::NextDay(m, need, sky, t.h);
        const End e = EndOf(v, next, need);
        const bool night = !e.all_day && !e.by_sky && v[next].clock < 5 && e.clock > v[next].clock && e.clock <= 5;
        const uint32_t shown = hours[v[next].month - 1];
        const auto say = [](int h, bool n, uint32_t mask) { return std::to_string(h) + (n ? " night " : " ") + std::to_string(mask); };
        if (say(v[next].clock, night, shown) != say(o.stay.from % 24, o.night, o.hours))
            bad(5, say(v[next].clock, night, shown), say(o.stay.from % 24, o.night, o.hours));
    }

    const int perhaps = first([](const Hour& h, int n) { return n && h.midnights < 2 && h.is == Is::Unsure; });
    const bool absent = !now && today < 0 && (!hours[t.mo - 1] || (next < 0 && perhaps < 0));
    if (absent != !sp.absent.empty())
        bad(7, absent ? "absent" : "here", sp.absent.empty() ? "here" : "absent");
    const std::string soon = now                                  ? "nothing"
                             : today >= 0                         ? "later today"
                             : next >= 0                          ? (perhaps >= 0 && perhaps < next ? "tomorrow at the latest" : "tomorrow")
                             : perhaps < 0                        ? "nothing"
                             : v[perhaps].midnights               ? "perhaps tomorrow"
                                                                  : "perhaps today";
    if (soon != Says(day::Ahead(sp, w)))
        bad(8, soon, Says(day::Ahead(sp, w)));

    if (want == "now" || want == "later") {
        std::string label;
        if (!now) {
            const int own = first([](const Hour& h, int) { return !h.midnights && h.own; });
            const int at = first([&](const Hour& h, int) { return !h.midnights && (h.is == Is::Out || (h.own && t.h < 5 && h.turns)); });
            bool kept = own >= 0 && at > own;
            for (int n = own; kept && n < at; ++n)
                kept = v[n].own;
            if (kept) {
                const int before = sky[static_cast<size_t>(v[at - 1].clock)];
                label = need == Wet ? "rain" : before == 6 || before == 7 ? "snow" : "rain ends";
            }
        }
        if (label.empty())
            label = hours[t.mo % 12] ? "" : "last month";
        const day::Mark g = day::Label(m, hours[t.mo % 12] != 0, need, sky, t.h, now);
        const std::string said = g == day::Mark::Rain        ? "rain"
                                 : g == day::Mark::Snow      ? "snow"
                                 : g == day::Mark::RainEnds  ? "rain ends"
                                 : g == day::Mark::LastMonth ? "last month"
                                                             : "";
        if (label != said)
            bad(6, label, said);
    }
}

} // namespace

int main() {
    // WHY: every mix of the hour columns the game's three creature tables have
    std::vector<uint32_t> kinds;
    const auto mixes = [&](const std::vector<uint32_t>& slots) {
        for (uint32_t pick = 0; pick < 1u << slots.size(); ++pick) {
            uint32_t m = 0;
            for (size_t i = 0; i < slots.size(); ++i)
                m |= pick >> i & 1 ? slots[i] : 0;
            bool have = false;
            for (const uint32_t k : kinds)
                have |= k == m;
            if (!have)
                kinds.push_back(m);
        }
    };
    mixes({Span(4, 9) | Span(16, 21), Span(9, 16), Span(21, 4)});
    mixes({Span(4, 8), Span(8, 16), Span(16, 17), Span(17, 19), Span(19, 23), Span(23, 4)});
    for (const uint32_t m : {Span(3, 4), Span(4, 5), Span(5, 6), Span(4, 5) | Span(6, 4), Span(6, 5), Span(0, 5), Span(5, 0)})
        kinds.push_back(m);

    static const Date Edges[] = {{2027, 7, 15, 0}, {2027, 12, 31, 0}, {2028, 1, 1, 0}, {2028, 2, 28, 0},
                                 {2028, 2, 29, 0}, {2028, 3, 1, 0},   {2027, 2, 28, 0}};
    int turn = 0;
    for (const uint32_t a : kinds)
        for (const uint32_t b : kinds) {
            // WHY: south has the same hours half a year apart, so any pair of months can meet at any edge
            std::vector<Date> days{{2027, 6, 30, 0}};
            if (a == kinds[0])
                days.push_back({2027, 7, 1, 0});
            if (++turn % 3 == 0)
                days.push_back({2027, 6, 29, 0});
            if (turn % 5 == 0)
                days.push_back(Edges[turn / 5 % std::size(Edges)]);
            for (const Date& base : days) {
                const int old_month = base.d == 1 ? (base.mo + 10) % 12 + 1 : base.mo;
                uint32_t hours[12];
                for (int mo = 1; mo <= 12; ++mo)
                    hours[mo - 1] = mo == old_month ? a : b;
                for (int h = 0; h < 24; ++h) {
                    Date t = base;
                    t.h = h;
                    const auto weather = [&](int from, int to, int type) {
                        std::vector<int> sky(24, 1);
                        for (int n = from; n < to; ++n)
                            sky[static_cast<size_t>((h + n) % 24)] = type;
                        return sky;
                    };
                    One(hours, Any, weather(0, 0, 1), "dry", t);
                    for (const int need : {Dry, Wet}) {
                        One(hours, need, {}, "unread", t);
                        One(hours, need, weather(0, 0, 1), "dry", t);
                        One(hours, need, weather(0, 24, 5), "rain all day", t);
                        One(hours, need, weather(0, 3, 4), "rain now", t);
                        One(hours, need, weather(2, 6, 4), "rain later", t);
                        One(hours, need, weather(0, 2, 6), "snow now", t);
                        One(hours, need, weather(3, 5, 7), "snow later", t);
                    }
                }
            }
        }
    // WHY: the title names one next time for a whole list, so creatures that differ have to meet: {hours this month, next month, weather}
    struct Mixed {
        const char* name;
        std::vector<std::pair<std::pair<uint32_t, uint32_t>, int>> list;
        int d, h;
        std::vector<int> sky;
        const char* want;
    };
    const uint32_t All = 0xffffff;
    const std::vector<int> fair(24, 1);
    std::vector<int> wet_night(24, 1);
    wet_night[1] = 4;
    const Mixed lists[] = {
        {"a dry-only bug and one new in May, April 10, 9 PM", {{{Span(8, 16), Span(8, 16)}, Dry}, {{0, All}, Any}}, 10, 21, fair, "perhaps tomorrow"},
        {"the coelacanth waits for rain, a fish is new next month", {{{All, All}, Wet}, {{0, All}, Any}}, 10, 12, fair, "perhaps tomorrow"},
        {"the same with the weather not read", {{{All, All}, Wet}, {{0, All}, Any}}, 10, 12, {}, "perhaps today"},
        {"a dry-only bug at 8 AM, a sure one at 9 AM", {{{Span(8, 16), Span(8, 16)}, Dry}, {{Span(9, 16), Span(9, 16)}, Any}}, 10, 21, fair, "tomorrow at the latest"},
        {"a sure one at 4 AM before a dry-only bug at 8 AM", {{{Span(8, 16), Span(8, 16)}, Dry}, {{Span(4, 19), Span(4, 19)}, Any}}, 10, 21, fair, "tomorrow"},
        {"the coelacanth, rain read for 1 AM", {{{All, All}, Wet}}, 10, 12, wet_night, "tomorrow"},
        {"only a fish that is new next month", {{{0, All}, Any}}, 10, 12, fair, "nothing"},
        {"the same on the month's last day", {{{0, All}, Any}}, 30, 12, fair, "tomorrow"},
        {"one more today and a dry-only bug", {{{Span(8, 16), Span(8, 16)}, Dry}, {{Span(23, 4), Span(23, 4)}, Any}}, 10, 21, fair, "later today"}};
    for (const Mixed& x : lists) {
        ++asked;
        std::vector<int> todo;
        for (size_t i = 0; i < x.list.size(); ++i)
            todo.push_back(static_cast<int>(i));
        day::Split sp = day::Classify(todo, x.h, [&](int i) {
            const auto& c = x.list[static_cast<size_t>(i)].first;
            return day::MonthsOn(4, x.d, 30, [&](int mo) { return mo == 4 ? c.first : c.second; });
        });
        const day::Waits w = day::UnderSky(sp, x.sky, x.h, [&](int i) { return x.list[static_cast<size_t>(i)].second; });
        const std::string got = Says(day::Ahead(sp, w));
        if (got != x.want) {
            ++fails, ++by_kind[8];
            std::printf("FAIL what comes next, %s: want %s, module %s\n", x.name, x.want, got.c_str());
        }
    }
    // WHY: the next month of a creature for every set of months there can be, so south is in it too, on every evening of a year, by walking the days
    std::vector<Date> year;
    for (Date t{2027, 1, 1, 0}; t.y < 2030; t.h = 23, OneHour(t))
        year.push_back(t);
    const uint32_t Noon = Span(8, 16);
    const auto next_month = [&](const std::vector<uint32_t>& sets, size_t at) {
        ++asked;
        const Date t = year[at], morning = year[at + 1];
        const auto in = [&](size_t i, int mo) { return (sets[i] >> (mo - 1) & 1) != 0; };
        std::string want;
        for (size_t n = at + 1, found = 0; n <= at + 367 && !found; ++n) {
            bool first = false, again = false;
            for (size_t i = 0; i < sets.size(); ++i) {
                if ((in(i, t.mo) && in(i, morning.mo)) || !in(i, year[n].mo) || year[n].mo == t.mo && n < at + 32)
                    continue;
                bool seen = false;
                for (size_t back = 0; back <= at; ++back)
                    seen |= in(i, year[back].mo);
                (seen ? again : first) = true;
                want += (want.empty() ? std::to_string(year[n].mo) + ":" : ",") + std::to_string(i);
                found = 1;
            }
            want += first && again ? " both" : first ? " first" : again ? " again" : "";
        }
        std::vector<int> todo;
        for (size_t i = 0; i < sets.size(); ++i)
            todo.push_back(static_cast<int>(i));
        const auto hours = [&](int i, int mo) { return in(static_cast<size_t>(i), mo) ? Noon : 0; };
        day::Split sp = day::Classify(todo, 20, [&](int i) { return day::MonthsOn(t.mo, t.d, Days(t.y, t.mo), [&](int mo) { return hours(i, mo); }); });
        day::UnderSky(sp, fair, 20, [](int) { return 7; });
        const day::Coming c = day::NextMonth(sp.absent, t.mo, hours);
        std::string got;
        for (const int i : c.who)
            got += (got.empty() ? std::to_string(c.month) + ":" : ",") + std::to_string(i);
        got += c.first && c.again ? " both" : c.first ? " first" : c.again ? " again" : "";
        if (want == got)
            return;
        ++fails;
        if (++by_kind[9] <= 3)
            std::printf("FAIL next month: %d-%d, 8 PM, month sets %03x %03x: want %s, module %s\n", t.mo, t.d, sets[0], sets.back(), want.c_str(), got.c_str());
    };
    for (uint32_t set = 0; set < 4096; ++set)
        for (size_t at = 0; at < 365; ++at)
            if (set % 16 == at % 16 || year[at + 1].d <= 2)
                next_month({set}, at);
    for (uint32_t a = 0; a < 4096; a += 37)
        for (uint32_t b = 0; b < 4096; b += 41)
            for (size_t at = 0; at < 365; ++at)
                if (year[at + 1].d == 1)
                    next_month({a, b}, at);
    for (size_t i = 0; i < std::size(Names); ++i)
        if (by_kind[i])
            std::printf("%s: %d wrong\n", Names[i], by_kind[i]);
    std::printf("%s asked=%d wrong=%d\n", fails ? "FAIL" : "acnh_crit_oracle_test ok", asked, fails);
    return fails ? 1 : 0;
}
