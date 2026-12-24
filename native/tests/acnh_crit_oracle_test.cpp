// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_crit_sky.h"

#include <algorithm>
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
    // WHY: InsectAppearParam gives the wasp, the ant and the fly no hour in any month: a tree, old turnips or trash bring them, so they are out at any hour
    const bool any = std::all_of(hours, hours + 12, [](uint32_t m) { return !m; });
    for (int n = 0; n < Walk; ++n) {
        turns += n && t.h == 5;
        const bool own = any || hours[t.mo - 1] >> t.h & 1;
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
const char* const Names[] = {"out now", "until", "names the clock's hour as an end", "first hour", "list", "row", "label", "once each", "order", "next month", "been out"};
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

const char* Says(day::When w) {
    return w == day::When::Today ? "today " : w == day::When::Clock ? "sure " : w == day::When::Weather ? "perhaps " : "month ";
}
std::string Row(const day::Soon& c) {
    return Says(c.when) + std::to_string(c.when == day::When::Month ? c.month : c.at) + " " + std::to_string(c.hours);
}

// WHY: what the page has to say of one creature, from the walked hours alone; at sorts it: hours from midnight, a later month after them all
struct Want {
    bool now = false;
    std::string row;
    int at = -1;
};
Want WantOf(const Hour* v, const uint32_t* hours, const Date& t) {
    if (v[0].is == Is::Out)
        return {true, {}, -1};
    const auto say = [&](int n, const char* how) {
        const int at = 24 * v[n].midnights + v[n].clock;
        return Want{false, how + std::to_string(at) + " " + std::to_string(hours[v[n].month - 1] & 0xffffffu), at};
    };
    for (int n = 1; n < Walk && !v[n].midnights; ++n)
        if (v[n].is == Is::Out)
            return say(n, "today ");
    for (int n = 0; n < Walk && v[n].midnights < 2; ++n)
        if (v[n].is != Is::Away)
            return say(n, v[n].is == Is::Out ? "sure " : "perhaps ");
    for (int far = 1, mo = t.mo % 12 + 1; far <= 12; ++far, mo = mo % 12 + 1)
        if (hours[mo - 1])
            return {false, "month " + std::to_string(mo) + " " + std::to_string(hours[mo - 1] & 0xffffffu), 100 + far};
    return {};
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

    const day::Lists got = day::Sort({0}, t.mo, t.h, sky, [&](int) { return m; }, [&](int) { return need; }, [&](int, int mo) { return hours[mo - 1]; });
    const Want want = WantOf(v, hours, t);
    const std::string want_row = want.now ? "now" : want.row;
    const std::string got_row = !got.now.empty() ? "now" : got.soon.empty() ? "none" : Row(got.soon[0]);
    if (want_row != got_row || got.now.size() + got.soon.size() > 1)
        bad(5, want_row, got_row);
    else if (!got.soon.empty() && (got.soon[0].when == day::When::Today || got.soon[0].when == day::When::Clock)) {
        const int from = first([&](const Hour& h, int n) { return n && 24 * h.midnights + h.clock == got.soon[0].at; });
        if (Text(EndOf(v, from, need)) != Text(Of(got.soon[0].stay)))
            bad(1, Text(EndOf(v, from, need)), Text(Of(got.soon[0].stay)));
    }
    const bool kept_in = !now && today < 0 && v[0].own && v[0].is == Is::Away;
    const auto count = [](int unsure, int dry, int wet, int month) {
        return "unsure " + std::to_string(unsure) + " dry " + std::to_string(dry) + " wet " + std::to_string(wet) + " this month " + std::to_string(month);
    };
    const std::string want_n = count(v[0].is == Is::Unsure, kept_in && need == Dry, kept_in && need == Wet, hours[t.mo - 1] != 0 || m.any);
    if (const bool all = v[0].own && v[0].is == Is::Away && need == Dry; got.AllDry(1) != all)
        bad(4, all ? "waits for dry weather" : "does not wait for dry weather", got.AllDry(1) ? "waits for dry weather" : "does not wait for dry weather");
    if (const std::string got_n = count(got.unsure, got.dry, got.wet, got.this_month); want_n != got_n)
        bad(4, want_n, got_n);

    if (now || today >= 0) {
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
            label = hours[t.mo % 12] || m.any ? "" : "last month";
        const day::Mark g = day::Label(m, hours[t.mo % 12] != 0 || m.any, need, sky, t.h, now);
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
    const std::vector<int> fair(24, 1);
    // WHY: a list has every creature once and the soonest first, so creatures that differ have to meet on the same clock
    unsigned long long dice = 88172645463325252ull;
    const auto roll = [&](int n) {
        dice ^= dice << 13, dice ^= dice >> 7, dice ^= dice << 17;
        return static_cast<int>(dice % static_cast<unsigned>(n));
    };
    for (int round = 0; round < 60000; ++round) {
        ++asked;
        Date t{2027 + roll(2), 1 + roll(12), 1, roll(24)};
        t.d = roll(3) ? 1 + roll(Days(t.y, t.mo)) : Days(t.y, t.mo) - roll(2);
        std::vector<int> sky(24, roll(2) ? 1 : 4);
        for (int n = roll(6), from = roll(24); n > 0; --n)
            sky[static_cast<size_t>((from + n) % 24)] = 1 + roll(7);
        if (!roll(5))
            sky.clear();
        struct Own {
            uint32_t hours[12];
            int need;
        };
        std::vector<Own> list(static_cast<size_t>(1 + roll(7)));
        std::vector<int> todo, now;
        struct Line {
            int at, i;
            std::string row;
        };
        std::vector<Line> lines;
        for (size_t i = 0; i < list.size(); ++i) {
            Own& c = list[i];
            c.need = roll(2) ? Any : roll(2) ? Dry : Wet;
            const int from = roll(12), long_for = roll(13);
            const uint32_t mask = kinds[static_cast<size_t>(roll(static_cast<int>(kinds.size())))];
            for (int k = 0; k < 12; ++k)
                c.hours[(from + k) % 12] = k < long_for ? mask : 0;
            const int id = 100 - static_cast<int>(i);
            todo.push_back(id);
            Hour v[Walk];
            RealHours(c.hours, c.need, sky, t, v);
            const Want w = WantOf(v, c.hours, t);
            if (w.now)
                now.push_back(id);
            else if (!w.row.empty())
                lines.push_back({w.at, id, w.row});
        }
        std::stable_sort(lines.begin(), lines.end(), [](const Line& a, const Line& b) { return a.at < b.at; });
        const auto own = [&](int id) -> const Own& { return list[static_cast<size_t>(100 - id)]; };
        const auto hours = [&](int id, int mo) { return own(id).hours[mo - 1]; };
        const day::Lists got = day::Sort(todo, t.mo, t.h, sky, [&](int id) { return day::MonthsOn(t.mo, t.d, Days(t.y, t.mo), [&](int mo) { return hours(id, mo); }); }, [&](int id) { return own(id).need; }, hours);
        std::string want, said;
        for (const Line& l : lines)
            want += std::to_string(l.i) + " " + l.row + "; ";
        for (const day::Soon& c : got.soon)
            said += std::to_string(c.i) + " " + Row(c) + "; ";
        const int kind = got.now != now || got.soon.size() != lines.size() ? 7 : want != said ? 8 : -1;
        if (kind >= 0) {
            ++fails;
            if (++by_kind[kind] <= 3)
                std::printf("FAIL %s: %d-%d-%d %d:00, %zu creatures: want %zu now, %s\n  module %zu now, %s\n", Names[kind], t.y, t.mo, t.d, t.h, list.size(), now.size(), want.c_str(), got.now.size(), said.c_str());
        }
    }
    // WHY: the next month and the last one of a creature for every set of months there can be, so south is in it too, on every evening of a year, by walking the days
    std::vector<Date> year;
    for (Date t{2026, 1, 1, 0}; t.y < 2031; t.h = 23, OneHour(t))
        year.push_back(t);
    const uint32_t Noon = Span(8, 16);
    const auto next_month = [&](uint32_t set, size_t at) {
        ++asked;
        const Date t = year[at], morning = year[at + 1];
        const auto in = [&](int mo) { return (set >> (mo - 1) & 1) != 0; };
        std::string want = !set ? "now" : in(morning.mo) ? "sure" : "none";
        for (size_t n = at + 1; n <= at + 367 && want == "none"; ++n)
            if (in(year[n].mo))
                want = "month " + std::to_string(year[n].mo);
        const auto hours = [&](int, int mo) { return in(mo) ? Noon : 0; };
        const day::Lists c = day::Sort({0}, t.mo, 20, fair, [&](int) { return day::MonthsOn(t.mo, t.d, Days(t.y, t.mo), [&](int mo) { return hours(0, mo); }); }, [](int) { return 7; }, hours);
        const std::string got = !c.now.empty() && !set ? "now" : c.soon.empty() ? "none" : c.soon[0].when == day::When::Clock ? "sure" : "month " + std::to_string(c.soon[0].month);
        if (want != got) {
            ++fails;
            if (++by_kind[9] <= 3)
                std::printf("FAIL next month: %d-%d, 8 PM, month set %03x: want %s, module %s\n", t.mo, t.d, set, want.c_str(), got.c_str());
        }
        const int ago = day::LastOut(t.mo, t.d, [&](int mo) { return hours(0, mo); }, [&](int mo) { return Days(mo > t.mo ? t.y - 1 : t.y, mo); });
        for (const size_t here : {size_t{0}, size_t{1}, size_t{17}, size_t{31}, size_t{90}, size_t{200}, size_t{364}}) {
            bool been = false;
            for (size_t n = at - here; n <= at; ++n)
                been |= in(year[n].mo);
            if (day::HasBeen(ago, static_cast<int64_t>(here)) == (been ? day::Been::Yes : day::Been::No))
                continue;
            ++fails;
            if (++by_kind[10] <= 3)
                std::printf("FAIL been out: %d-%d-%d, month set %03x, on the island for %zu days: want %d, last out %d days ago\n", t.y, t.mo, t.d, set, here, been, ago);
        }
        if (day::HasBeen(ago, -1) != day::Been::Unknown)
            ++fails, ++by_kind[10];
    };
    for (uint32_t set = 0; set < 4096; ++set)
        for (size_t at = 730; at < 730 + 400; ++at)
            if (set % 16 == at % 16 || year[at + 1].d <= 2)
                next_month(set, at);
    for (size_t i = 0; i < std::size(Names); ++i)
        if (by_kind[i])
            std::printf("%s: %d wrong\n", Names[i], by_kind[i]);
    std::printf("%s asked=%d wrong=%d\n", fails ? "FAIL" : "acnh_crit_oracle_test ok", asked, fails);
    return fails ? 1 : 0;
}
