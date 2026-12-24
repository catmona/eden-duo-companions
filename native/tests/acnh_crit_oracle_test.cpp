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
    int clock, game_month, midnights, turns;
    bool own;
    Is is;
};
constexpr int Walk = 54;
void RealHours(const uint32_t* hours, int need, const std::vector<int>& sky, Date t, Hour* v) {
    int game_month = t.h >= 5 || t.d > 1 ? t.mo : t.mo == 1 ? 12 : t.mo - 1;
    int midnights = 0, turns = 0;
    for (int n = 0; n < Walk; ++n) {
        if (n && t.h == 5)
            game_month = t.mo, ++turns;
        const bool own = hours[game_month - 1] >> t.h & 1;
        Is is = own ? Is::Out : Is::Away;
        if (own && need != Any) {
            if (sky.empty())
                is = need == Wet ? Is::Unsure : Is::Out;
            else if (turns)
                is = Is::Unsure;
            else {
                const int w = sky[static_cast<size_t>(t.h)];
                const bool snow = w == 6 || w == 7, rain = w == 4 || w == 5;
                is = snow ? Is::Unsure : rain == (need == Wet) ? Is::Out : Is::Away;
            }
        }
        v[n] = {t.h, game_month, midnights, turns, own, is};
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
const char* const Names[] = {"out now", "until", "names the clock's hour as an end", "first hour", "list", "tomorrow", "label", "museum", "over"};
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
    const int game_day = first([](const Hour& h, int n) { return n && !h.turns && h.is == Is::Out; });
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

    const day::Stay mus = day::Next(m, need, sky, t.h, t.h, day::GameDayEnd(t.h));
    if ((mus ? mus.from - t.h : -1) != (now ? 0 : game_day))
        bad(7, std::to_string(now ? 0 : game_day), std::to_string(mus ? mus.from - t.h : -1));

    const int hour_open = first([](const Hour& h, int n) { return n && !h.midnights && h.is == Is::Unsure; });
    std::string want = now                      ? "now"
                       : today >= 0             ? "later"
                       : v[0].is == Is::Unsure  ? "unsure"
                       : v[0].own               ? (need == Wet ? "wet" : "dry")
                       : hour_open >= 0         ? "open"
                       : next >= 0              ? "tomorrow"
                                                : "none";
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
    if (want == "tomorrow") {
        const day::Morrow o = day::NextDay(m, need, sky, t.h);
        const End e = EndOf(v, next, need);
        const bool night = !e.all_day && !e.by_sky && v[next].clock < 5 && e.clock > v[next].clock && e.clock <= 5;
        const uint32_t shown = hours[v[next].game_month - 1];
        const auto say = [](int h, bool n, uint32_t mask) { return std::to_string(h) + (n ? " night " : " ") + std::to_string(mask); };
        if (say(v[next].clock, night, shown) != say(o.stay.from % 24, o.night, o.hours))
            bad(5, say(v[next].clock, night, shown), say(o.stay.from % 24, o.night, o.hours));
    }

    const bool more = first([](const Hour& h, int) { return !h.midnights && h.own; }) >= 0;
    if (day::Over(m, t.h) != (!more && !hours[t.mo - 1]))
        bad(8, more ? "comes" : "over", day::Over(m, t.h) ? "over" : "comes");

    if (want == "now" || want == "later") {
        const bool turning = t.d == 1 && t.h < 5;
        const uint32_t new_hours = hours[t.mo - 1], old_hours = hours[(t.mo + 10) % 12];
        std::string label;
        if (turning && !new_hours) {
            int last = 0;
            for (int n = 0; !v[n].turns; ++n)
                if (v[n].own)
                    last = v[n].clock + 1;
            label = "gone " + std::to_string(last);
        }
        if (label.empty() && !now) {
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
        if (label.empty() && !now && turning && !old_hours)
            label = "new " + std::to_string(v[today].clock);
        if (label.empty())
            label = hours[t.mo % 12] ? "" : "last month";
        const day::Sign g = day::Label(m, hours[t.mo % 12] != 0, need, sky, t.h, now);
        const std::string said = g.mark == day::Mark::Gone        ? "gone " + std::to_string(g.hour)
                                 : g.mark == day::Mark::New       ? "new " + std::to_string(g.hour)
                                 : g.mark == day::Mark::Rain      ? "rain"
                                 : g.mark == day::Mark::Snow      ? "snow"
                                 : g.mark == day::Mark::RainEnds  ? "rain ends"
                                 : g.mark == day::Mark::LastMonth ? "last month"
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
            std::vector<Date> days{{2027, 6, 30, 0}, {2027, 7, 1, 0}};
            if (++turn % 5 == 0)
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
    for (size_t i = 0; i < std::size(Names); ++i)
        if (by_kind[i])
            std::printf("%s: %d wrong\n", Names[i], by_kind[i]);
    std::printf("%s asked=%d wrong=%d\n", fails ? "FAIL" : "acnh_crit_oracle_test ok", asked, fails);
    return fails ? 1 : 0;
}
