// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_calendar.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <cmath>
#include <iterator>

namespace acnh::cal {

int64_t DayOf(int y, int m, int d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

Date DateOf(int64_t z) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int64_t doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    const int m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    return {static_cast<int>(yoe + era * 400 + (m <= 2)), m,
            static_cast<int>(doy - (153 * mp + 2) / 5 + 1)};
}

int WeekdayOf(int64_t day) {
    return static_cast<int>(((day % 7) + 11) % 7);
}

int MonthDays(int y, int m) {
    return static_cast<int>((m == 12 ? DayOf(y + 1, 1, 1) : DayOf(y, m + 1, 1)) - DayOf(y, m, 1));
}

// ---- events -------------------------------------------------------------------------------------

namespace {

constexpr uint32_t KeyType = 0x70703269, KeyYear = 0x805ce6d3, KeyKkRule = 0x8c2aec6a;

int U8(const Bcsv& t, size_t row, const std::string& c) {
    const uint32_t k = Bcsv::Key(c, "u8");
    return t.Has(k) ? static_cast<int>(t.U(row, k)) : 0;
}

// first day of the row in year y, -1 = none
int64_t StartOf(const Bcsv& t, size_t row, int y, const char* H) {
    int m = U8(t, row, "Month" + std::to_string(y)), d = U8(t, row, "Day" + std::to_string(y));
    if (m >= 1 && m <= 12 && d >= 1)
        return DayOf(y, m, d);
    m = U8(t, row, std::string{"Month"} + H);
    const int wk = U8(t, row, std::string{"Week"} + H), wd = U8(t, row, std::string{"Wday"} + H);
    if (m >= 1 && m <= 12 && wk >= 1) {
        const int64_t first = DayOf(y, m, 1);
        const int64_t at = first + (wd - WeekdayOf(first) + 7) % 7 + (wk - 1) * 7;
        return DateOf(at).m == m ? at : -1;
    }
    d = U8(t, row, std::string{"Day"} + H);
    return m >= 1 && m <= 12 && d >= 1 ? DayOf(y, m, d) : -1;
}

// the run of days the row is on that contains `day`
bool EventRun(const Bcsv& t, size_t row, int64_t day, const char* H, int64_t& from, int64_t& to) {
    const bool term = t.U(row, KeyType) == Crc32("Term");
    const int len = term ? std::max(U8(t, row, "MainDays"), 1) : 1;
    const int y = DateOf(day).y;
    for (const int yy : {y - 1, y}) {
        const int64_t st = StartOf(t, row, yy, H);
        if (st >= 0 && day >= st && day < st + len) {
            from = st;
            to = st + len - 1;
            return true;
        }
    }
    return false;
}

struct EventInfo {
    const char *label, *en, *de;
    const char* pic; // the part behind module:acnh/
    bool term;
};
// The table's own names are development labels. Rows that are not in here are not shown (shop and
// region campaigns).
constexpr EventInfo Events[] = {
    {"FishingConventionSpring", "Fishing Tourney", "Angelturnier", "icon/item/2377", false},
    {"FishingConventionSummer", "Fishing Tourney", "Angelturnier", "icon/item/2377", false},
    {"FishingConventionAutumn", "Fishing Tourney", "Angelturnier", "icon/item/2377", false},
    {"FishingConventionWinter", "Fishing Tourney", "Angelturnier", "icon/item/2377", false},
    {"InsectConvention1", "Bug-Off", "Insektenturnier", "icon/item/2376", false},
    {"InsectConvention2", "Bug-Off", "Insektenturnier", "icon/item/2376", false},
    {"InsectConvention3", "Bug-Off", "Insektenturnier", "icon/item/2376", false},
    {"InsectConvention4", "Bug-Off", "Insektenturnier", "icon/item/2376", false},
    {"Halloween", "Halloween", "Halloween", "icon/npc/pkn", false},
    {"XmasEve", "Toy Day", "Heiligabend", "icon/npc/rei", false},
    {"HarvestFestival", "Turkey Day", "Erntedankfest", "icon/npc/tuk", false},
    {"Countdown", "Countdown", "Silvester", "icon/npc/rco", false},
    {"Fireworks1", "Fireworks Show", "Feuerwerk", "icon/npc/rco", false},
    {"Fireworks2", "Fireworks Show", "Feuerwerk", "icon/npc/rco", false},
    {"Fireworks3", "Fireworks Show", "Feuerwerk", "icon/npc/rco", false},
    {"Fireworks4", "Fireworks Show", "Feuerwerk", "icon/npc/rco", false},
    {"Fireworks5", "Fireworks Show", "Feuerwerk", "icon/npc/rco", false},
    {"Easter", "Bunny Day", "Häschentag", "icon/npc/pyn", false},
    {"NewYear", "New Year's Day", "Neujahr", "ui/cal/party", false},
    {"LunarNewYear", "Lunar New Year", "Mondneujahr", "ui/cal/party", false},
    {"MayDay", "May Day", "Maifeiertag", "icon/menu/PlaneTicket", true},
    {"EarthDay", "Nature Day", "Tag der Natur", "icon/npc/slo", true},
    {"InternationalMuseum", "Museum Day", "Museumstag", "icon/npc/owl", true},
    {"JuneBride", "Wedding Season", "Hochzeitssaison", "icon/npc/alp", true},
};

// ---- seasons ------------------------------------------------------------------------------------

enum Rule { InColumn, Fixed };
struct SeasonInfo {
    const char *en, *de;
    int item; // its picture
    Rule rule;
    const char* col; // SeasonCalendar column, values lo..hi; a second column for the nuts
    int lo, hi;
    const char* col2;
    int lo2, hi2;
    int n[4], s[4]; // Fixed: month, day, month, day
};
#define FIXED Fixed, nullptr, 0, 0, nullptr, 0, 0
#define COL(c, a, b) InColumn, c, a, b, nullptr, 0, 0, {}, {}
constexpr SeasonInfo Seasons[] = {
    {"Snowflakes", "Schneeflocken", 3539, COL("Snow", 2, 2)},
    {"Mushrooms", "Pilze", 3278, FIXED, {11, 1, 11, 30}, {5, 1, 5, 31}},
    {"Maple leaves", "Ahornblätter", 7374, COL("Sakura", 4, 5)},
    {"Cherry petals", "Kirschblüten", 5859, COL("Sakura", 1, 3)},
    {"Acorns & cones", "Eicheln, Zapfen", 5727, InColumn, "Season", 2, 2, "Snow", 1, 1, {}, {}},
    {"Ornaments", "Christbaumkugeln", 5730, FIXED, {12, 15, 1, 6}, {12, 15, 1, 6}},
    {"Spring bamboo", "Junger Bambus", 5729, COL("Season", 0, 0)},
    {"Summer shells", "Sommermuscheln", 5982, COL("Season", 1, 1)},
    {"Holly bushes", "Stechpalme", 3027, COL("Bush", 5, 5)},
    {"Camellias", "Kamelien", 12489, COL("Bush", 6, 6)},
    {"Azaleas", "Azaleen", 3788, COL("Bush", 1, 1)},
    {"Hydrangeas", "Hortensien", 3800, COL("Bush", 2, 2)},
    {"Plumerias", "Frangipani", 13264, FIXED, {6, 1, 9, 20}, {12, 1, 3, 20}},
    {"Hibiscus", "Hibiskus", 3022, COL("Bush", 3, 3)},
    {"Tea olives", "Duftblüten", 12482, COL("Bush", 4, 4)},
    {"Capricorn", "Steinbock", 5985, FIXED, {12, 22, 1, 19}, {12, 22, 1, 19}},
    {"Aquarius", "Wassermann", 5986, FIXED, {1, 20, 2, 18}, {1, 20, 2, 18}},
    {"Pisces", "Fische", 5987, FIXED, {2, 19, 3, 20}, {2, 19, 3, 20}},
    {"Aries", "Widder", 5988, FIXED, {3, 21, 4, 19}, {3, 21, 4, 19}},
    {"Taurus", "Stier", 5989, FIXED, {4, 20, 5, 20}, {4, 20, 5, 20}},
    {"Gemini", "Zwillinge", 5990, FIXED, {5, 21, 6, 21}, {5, 21, 6, 21}},
    {"Cancer", "Krebs", 5991, FIXED, {6, 22, 7, 22}, {6, 22, 7, 22}},
    {"Leo", "Löwe", 5992, FIXED, {7, 23, 8, 22}, {7, 23, 8, 22}},
    {"Virgo", "Jungfrau", 5993, FIXED, {8, 23, 9, 22}, {8, 23, 9, 22}},
    {"Libra", "Waage", 5994, FIXED, {9, 23, 10, 23}, {9, 23, 10, 23}},
    {"Scorpius", "Skorpion", 5995, FIXED, {10, 24, 11, 22}, {10, 24, 11, 22}},
    {"Sagittarius", "Schütze", 5996, FIXED, {11, 23, 12, 21}, {11, 23, 12, 21}},
};
#undef FIXED
#undef COL

// a SeasonCalendar column spread over the days of a year: each row's value runs up to its date
struct Column {
    bool ok = false;
    int v[13][32]{};
};
Column ReadColumn(const Bcsv* t, const char* name, int hemi) {
    Column c;
    if (!t || hemi < 0)
        return c;
    const uint32_t kv = Bcsv::Key(std::string{name} + (hemi == 1 ? "_S" : "_N"), "u8");
    const uint32_t km = Bcsv::Key("Month", "u8"), kd = Bcsv::Key("Day", "u8");
    if (!t->Has(kv) || !t->Has(km) || !t->Has(kd))
        return c;
    for (int m = 1; m <= 12; ++m) {
        for (int d = 1; d <= 31; ++d) {
            c.v[m][d] = -1;
            for (size_t r = 0; r < t->Rows(); ++r) {
                const int rm = static_cast<int>(t->U(r, km)), rd = static_cast<int>(t->U(r, kd));
                if (rm > m || (rm == m && rd >= d)) {
                    c.v[m][d] = static_cast<int>(t->U(r, kv));
                    break;
                }
            }
        }
    }
    c.ok = true;
    return c;
}

bool InFixed(const int (&w)[4], const Date& g) {
    const int at = g.m * 100 + g.d, a = w[0] * 100 + w[1], b = w[2] * 100 + w[3];
    return a <= b ? at >= a && at <= b : at >= a || at <= b;
}

struct Todo {
    const char *en, *de, *pic;
};
constexpr Todo TodoList[Todos + 1] = {
    {"", "", ""},
    {"Breed flowers", "Blumen züchten", "icon/menu/Rose7"},
    {"Shake trees", "Bäume schütteln", "icon/menu/Pear"},
    {"Buy a rug", "Teppich kaufen", "icon/menu/cml"},
    {"Shooting stars", "Sterne beobachten", "icon/menu/StarPiece"},
    {"Buy something", "Etwas kaufen", "ui/cal/bells"},
    {"Dig up fossils", "Fossilien graben", "ui/cal/fossil"},
    {"Buy art", "Kunst kaufen", "icon/npc/fox"},
    {"K.K. Slider", "K.K. Slider", "icon/npc/tkkA"}, // nightc6: the design's cal-add tile words
    {"Island trip", "Inselausflug", "icon/menu/PlaneTicket"},
    {"Send a gift", "Geschenk senden", "icon/menu/Present"},
    {"Craft a DIY", "Anleitung basteln", "icon/menu/BookRecipe"},
    {"Sell turnips", "Rüben verkaufen", "icon/menu/Kabu"},
    // nightc6 (p3 cal-add KINDS): appended, so the ids saved in older reminders keep their meaning
    {"A visitor", "Ein Besuch", "icon/menu/cml"},
    {"Water flowers", "Blumen gießen", "icon/menu/Watering"},
    {"Pay the loan", "Kredit abbezahlen", "icon/menu/MoneyBag010"},
};

std::string Pic(const std::string& path, int s) {
    return "module:acnh/" + path + "?s=" + std::to_string(s);
}

// v5 pagesb: a star sign's own star fragment (the game's Layout_MenuIcon_Starpiece<sign>), "" for any other item
std::string SignPic(int item) {
    static constexpr const char* sign[] = {"Capricornus", "Aquarius", "Pisces", "Aries", "Taurus", "Gemini",
                                           "Cancer",      "Leo",      "Virgo",  "Libra", "Scorpio", "Sagittarius"};
    return item >= 5985 && item <= 5996 ? std::string{"icon/menu/Starpiece"} + sign[item - 5985] : "";
}

} // namespace

bool EventOn(const Bcsv& t, size_t row, int64_t day, int hemi) {
    if (t.U(row, KeyYear) == Crc32("StopVer1_9")) // dropped with 1.9
        return false;
    int64_t a, b;
    if (hemi >= 0)
        return EventRun(t, row, day, hemi == 1 ? "South" : "North", a, b);
    return EventRun(t, row, day, "North", a, b) && EventRun(t, row, day, "South", a, b);
}

bool ReminderOn(int64_t packed, int64_t day) {
    const int64_t at = packed / 1000;
    const int rep = static_cast<int>(packed / 100 % 10);
    if (packed <= 0 || day < at)
        return false;
    if (rep == Weekly)
        return (day - at) % 7 == 0;
    if (rep == Monthly) {
        const Date a = DateOf(at), g = DateOf(day);
        return g.d == std::min(a.d, MonthDays(g.y, g.m));
    }
    if (rep == Yearly) { // 29 February falls on the 28th in other years
        const Date a = DateOf(at), g = DateOf(day);
        return g.m == a.m && g.d == std::min(a.d, MonthDays(g.y, g.m));
    }
    return day == at;
}

Month Compute(const Input& in) {
    Month o;
    o.y = in.y;
    o.m = in.m;
    const int64_t first = DayOf(in.y, in.m, 1);
    o.days = MonthDays(in.y, in.m);
    o.lead = WeekdayOf(first);
    o.rows = o.lead + o.days > 35 ? 6 : 5;
    const Bcsv* ev = in.events;
    std::vector<int> info; // row -> Events index
    const uint32_t kl = Bcsv::Key("LabelLong", "string64");
    if (ev && ev->Has(kl)) {
        info.assign(ev->Rows(), -1);
        for (size_t r = 0; r < ev->Rows(); ++r) {
            const std::string l = ev->Str(r, kl);
            for (size_t i = 0; i < std::size(Events); ++i)
                if (l == Events[i].label)
                    info[r] = static_cast<int>(i);
        }
    }
    std::array<bool, 32> kk{};
    if (in.kk && ev) {
        // every Saturday; on an event's day that row says what becomes of the concert
        for (int64_t sat = first - 13; sat < first + o.days; ++sat) {
            if (WeekdayOf(sat) != 6)
                continue;
            int64_t d = sat;
            for (int i = 0; i < 7 && d >= 0; ++i) {
                bool any = false;
                int found = -1;
                for (size_t r = 0; r < ev->Rows(); ++r) {
                    if (ev->U(r, KeyType) != Crc32("Global") || !EventOn(*ev, r, d, in.hemi))
                        continue;
                    if (found < 0)
                        found = static_cast<int>(r);
                    any = any || !in.gate || in.gate(r);
                }
                if (!any)
                    break;
                const uint32_t rule = ev->U(static_cast<size_t>(found), KeyKkRule);
                if (rule == Crc32("Skip"))
                    d = -1;
                else if (rule == Crc32("Same"))
                    break;
                else
                    ++d;
            }
            if (d >= first && d < first + o.days)
                kk[static_cast<size_t>(d - first + 1)] = true;
        }
    }
    // the seasons that touch the month, each with its whole window
    const Column cols[] = {ReadColumn(in.season, "Season", in.hemi), ReadColumn(in.season, "Sakura", in.hemi),
                           ReadColumn(in.season, "Snow", in.hemi), ReadColumn(in.season, "Bush", in.hemi)};
    const auto col = [&](const std::string& n) -> const Column& {
        return cols[n == "Season" ? 0 : n == "Sakura" ? 1 : n == "Snow" ? 2 : 3];
    };
    for (size_t i = 0; i < std::size(Seasons); ++i) {
        const SeasonInfo& si = Seasons[i];
        if (si.rule == InColumn && (!col(si.col).ok || (si.col2 && !col(si.col2).ok)))
            continue;
        if (si.rule == Fixed && in.hemi < 0 && !std::equal(si.n, si.n + 4, si.s))
            continue;
        const auto on = [&](int64_t day) {
            const Date g = DateOf(day);
            if (si.rule == Fixed)
                return InFixed(in.hemi == 1 ? si.s : si.n, g);
            const int v = col(si.col).v[g.m][g.d];
            if (v >= si.lo && v <= si.hi)
                return true;
            const int w = si.col2 ? col(si.col2).v[g.m][g.d] : -1;
            return si.col2 && w >= si.lo2 && w <= si.hi2;
        };
        for (int64_t d = first; d < first + o.days; ++d) {
            if (!on(d))
                continue;
            Entry e{Kind::Season, static_cast<int>(i)};
            e.from = e.to = d;
            for (int k = 0; k < 366 && on(e.from - 1); ++k)
                --e.from;
            for (int k = 0; k < 366 && on(e.to + 1); ++k)
                ++e.to;
            o.seasons.push_back(e);
            d = e.to;
        }
    }
    for (int d = 1; d <= o.days; ++d) {
        const int64_t day = first + d - 1;
        auto& v = o.day[static_cast<size_t>(d)];
        std::vector<Entry> terms;
        for (size_t r = 0; r < info.size(); ++r) {
            if (info[r] < 0 || !EventOn(*ev, r, day, in.hemi))
                continue;
            Entry e{Kind::Event, info[r]};
            if (!Events[info[r]].term) {
                v.push_back(e);
                continue;
            }
            e.kind = Kind::Term;
            EventRun(*ev, r, day, in.hemi == 1 ? "South" : "North", e.from, e.to);
            if (d == 1 || day == e.from)
                o.seasons.push_back(e);
            if (day == e.from)
                terms.push_back(e);
        }
        for (const auto& b : in.birthdays) {
            if (b.m == in.m && b.d == d) {
                Entry e{b.who.empty() ? Kind::MyBirthday : Kind::Birthday, b.m * 100 + b.d};
                e.who = b.who;
                v.push_back(e);
            }
        }
        if (kk[static_cast<size_t>(d)])
            v.push_back(Entry{Kind::Kk});
        if (WeekdayOf(day) == 0)
            v.push_back(Entry{Kind::Daisy});
        for (const auto& e : o.seasons)
            if (e.kind == Kind::Season && e.from == day)
                v.push_back(e);
        v.insert(v.end(), terms.begin(), terms.end());
        for (int s = 0; s < Slots; ++s) {
            const int64_t p = in.reminders[static_cast<size_t>(s)];
            const int todo = static_cast<int>(p % 100);
            if (todo >= 1 && todo <= Todos && ReminderOn(p, day)) {
                Entry e{Kind::Reminder, todo, s};
                e.from = p / 100 % 10;
                v.push_back(e);
            }
        }
    }
    std::stable_sort(o.seasons.begin(), o.seasons.end(),
                     [](const Entry& a, const Entry& b) { return a.to < b.to; });
    return o;
}

// ---- what the player does -----------------------------------------------------------------------

int View::FreeSlot(int64_t today) const {
    int old = -1;
    for (int i = 0; i < Slots; ++i) {
        const int64_t p = slot[static_cast<size_t>(i)];
        if (p <= 0)
            return i;
        // all taken: a one-time reminder of a past day makes room, the oldest first
        if (p / 100 % 10 == Once && p / 1000 < today && (old < 0 || p < slot[static_cast<size_t>(old)]))
            old = i;
    }
    return old;
}

bool View::Do(std::string_view n, int64_t a, int64_t today, int64_t now) {
    if (n.substr(0, 4) != "cal_")
        return false;
    n.remove_prefix(4);
    ++change;
    if (n.substr(0, 5) == "load_") { // a kept flag, once after each start of the module
        int i = 0;
        for (const char c : n.substr(5))
            i = c >= '0' && c <= '9' && i < Slots ? i * 10 + c - '0' : Slots;
        if (n.size() < 6 || i >= Slots)
            return false;
        if (!(loaded >> i & 1u)) {
            const int64_t t = a % 100, r = a / 100 % 10;
            slot[static_cast<size_t>(i)] = a > 0 && t >= 1 && t <= Todos && r <= Yearly ? a : 0;
            loaded |= 1u << i;
        }
        return true;
    }
    const auto go = [&](int64_t day) {
        const Date g = DateOf(day);
        const int to = g.y * 12 + g.m - 1;
        if (to != ym && ym) {
            month_ms = now;
            dir = to > ym ? 1 : -1;
        }
        ym = to;
        sel = g.d;
        sel_ms = now;
    };
    if (n == "open") {
        ym = 0;
        go(today);
        sel_ms = month_ms = press_ms = 0;
        open = true;
        closed = sheet = false;
    } else if (n == "close") {
        closed = open;
        open = sheet = false;
    } else if (!open) {
        return true; // a tap that arrives after the page is gone
    } else if (n == "month") {
        const int to = ym + (a > 0 ? 1 : -1);
        if (to < 2000 * 12 || to >= 2061 * 12) // the console's clock ends in 2060
            return true;
        const int y = to / 12, m = to % 12 + 1;
        const Date t = DateOf(today);
        go(DayOf(y, m, t.y == y && t.m == m ? t.d : std::min(sel, MonthDays(y, m))));
    } else if (n == "day") { // cell of the grid
        const int y = ym / 12, m = ym % 12 + 1;
        const int d = static_cast<int>(a) - WeekdayOf(DayOf(y, m, 1)) + 1;
        if (d < 1 || d > MonthDays(y, m))
            return true;
        sel = d;
        sel_ms = press_ms = now;
    } else if (n == "sheet") {
        sheet = a != 0;
        pick = SheetTodos[0]; // nightc6: the sheet's first tile (Send a gift)
        rep = Once;
        date = std::max(today, DayOf(ym / 12, ym % 12 + 1, sel));
        pick_ms = 0;
    } else if (n == "pick") {
        pick = static_cast<int>(std::clamp<int64_t>(a, 1, Todos));
        pick_ms = now;
    } else if (n == "date") {
        date = std::max(today, date + (a > 0 ? 1 : -1));
    } else if (n == "rep") {
        rep = static_cast<int>(std::clamp<int64_t>(a, Once, Yearly));
    } else if (n == "add") {
        const int at = FreeSlot(today);
        const int64_t p = Pack(date, rep, pick);
        const bool twice = std::find(slot.begin(), slot.end(), p) != slot.end();
        if (!sheet || !Loaded() || (at < 0 && !twice))
            return true;
        if (!twice)
            slot[static_cast<size_t>(at)] = p;
        sheet = false;
        go(date);
    } else if (n == "remove") { // row of the list, 99 = the plate
        const int i = a == 99 ? plate_slot : a >= 0 && a < 6 ? row_slot[static_cast<size_t>(a)] : -1;
        if (i >= 0)
            slot[static_cast<size_t>(i)] = 0; // a repeating one goes with all its days
        plate_slot = -1;
        row_slot.fill(-1);
    } else {
        return false;
    }
    return true;
}

Motion MotionOf(const View& v, int64_t now) {
    Motion m;
    const auto spring = [&](int64_t at, int ms, double from) {
        const double x = at ? static_cast<double>(now - at) / ms : 1.0;
        if (x < 0 || x >= 1)
            return 1000;
        const double k = 1 - std::exp(-6 * x) * std::cos(9 * x);
        return static_cast<int>(std::lround(1000 * (from + (1 - from) * k)));
    };
    m.plate = spring(v.sel_ms, 700, 0.6);
    m.pop = spring(v.month_ms, 520, 0.6);
    m.pick = spring(v.pick_ms, 520, 0.8);
    const double p = v.press_ms ? static_cast<double>(now - v.press_ms) / 260 : 1;
    if (p >= 0 && p < 1)
        m.press = static_cast<int>(std::lround(1000 - 220 * std::sin(p * 3.14159265)));
    const double x = v.month_ms ? static_cast<double>(now - v.month_ms) / 220 : 1;
    if (x >= 0 && x < 1)
        m.slide = static_cast<int>(std::lround(v.dir * 36 * (1 - x) * (1 - x)));
    return m;
}

// ---- facts --------------------------------------------------------------------------------------

namespace {

struct Say {
    std::string pic, name, sub;
    int look = 0; // plate: 0 sky, 1 birthday with garland, 2 event, 3 visitor, 4 reminder
};

Say Tell(const Entry& e, int64_t day, const Names& n, int s) {
    const auto L = [&n](const char* a, const char* b) { return std::string{n.de ? b : a}; };
    const auto window = [&] {
        const Date f = DateOf(e.from), t = DateOf(e.to);
        return day < e.from ? L("from ", "ab ") + n.date(f.m, f.d) : L("until ", "bis ") + n.date(t.m, t.d);
    };
    switch (e.kind) {
    case Kind::Event:
    case Kind::Term: {
        const EventInfo& i = Events[e.id];
        return {Pic(i.pic, s), L(i.en, i.de), e.kind == Kind::Term ? window() : L("Event", "Veranstaltung"), 2};
    }
    case Kind::Birthday:
        return {Pic("icon/npc/" + e.who, s), n.villager(e.who), L("Birthday", "Geburtstag"), 1};
    case Kind::MyBirthday:
        return {Pic("ui/cal/bday", s), n.me(), L("Your birthday", "Dein Geburtstag"), 1};
    case Kind::Kk:
        return {Pic("icon/npc/tkkA", s), n.npc("tkkA"), L("Concert", "Konzert"), 3};
    case Kind::Daisy:
        return {Pic("icon/npc/boc", s), n.npc("boc"), L("Turnips until noon", "Rüben bis 12 Uhr"), 3};
    case Kind::Season: {
        const SeasonInfo& i = Seasons[e.id];
        const std::string sign = SignPic(i.item);
        if (!sign.empty()) // v5 pagesb: what the sign brings, star fragments, and for how long; collect10: the
            // fragments go in the name ("Sagittarius star fragments"), the line keeps the dates whole at 20 px
            return {Pic(sign, s), n.de ? std::string{"Sternsplitter ("} + i.de + ")" : std::string{i.en} + " star fragments",
                    window(), 0};
        return {Pic("icon/item/" + std::to_string(i.item), s), L(i.en, i.de), window(), 0};
    }
    case Kind::Reminder: {
        static constexpr const char* en[] = {"Once", "Every week", "Every month", "Every year"};
        static constexpr const char* dt[] = {"Einmal", "Jede Woche", "Jeden Monat", "Jedes Jahr"};
        const Todo& t = TodoList[e.id];
        return {Pic(t.pic, s), L(t.en, t.de), L(en[e.from], dt[e.from]), 4};
    }
    default:
        return {};
    }
}

// ---- v5 marks (pilot 3 cal.png) -----------------------------------------------------------------------
// A labelled mark is a birthday, an event, a term or a season that starts; Daisy Mae and K.K. are faces
// in their cells when nothing else is labelled, the companion's reminders stay on the To-dos page.
bool Labelled(Kind k) {
    return k == Kind::Event || k == Kind::Term || k == Kind::Birthday || k == Kind::MyBirthday || k == Kind::Season;
}

struct Mark {
    std::string pic;    // the part behind module:acnh/, empty = no game icon (a tip in its place)
    std::string sub;    // the cell's short name
    std::string key;    // one legend row per key
    std::string legend; // the legend's words
    bool tip = false;
    bool dated = false; // the legend says the day
    bool after = false; // a "?" tip after the legend's words (p3/cal.png: a season that runs for weeks)
    int64_t to = 0;     // a season's last day (collect12: the legend says when it ends, the cell says when it starts)
};

Mark MarkOf(const Entry& e, const Names& n) {
    const auto L = [&n](const char* a, const char* b) { return std::string{n.de ? b : a}; };
    switch (e.kind) {
    case Kind::Birthday:
    case Kind::MyBirthday: // the game's menu cupcake (MenuIcon BdayCupcake)
        return {"icon/menu/BdayCupcake", e.kind == Kind::Birthday ? n.villager(e.who) : L("You", "Du"), "bday",
                L("A birthday", "Ein Geburtstag"), false, false};
    case Kind::Event:
    case Kind::Term: {
        const EventInfo& i = Events[e.id];
        const std::string_view lab = i.label;
        const char* pic = lab == "XmasEve" ? "icon/menu/Present" : lab == "Countdown" ? "icon/menu/Cracker" : i.pic;
        return {pic, L(i.en, i.de), std::string{"e:"} + i.en, L(i.en, i.de), false, true};
    }
    case Kind::Season: {
        const SeasonInfo& i = Seasons[e.id];
        // v5 pagesb: a star sign shows its own star fragment (no "?" disc in its place), and every season's legend
        // row says the day it starts, as the cell does (it was a "?" disc after the words that nothing opened);
        // the ornaments season keeps one name, the cell's "Ornaments" (collect10, b05 cal 3: the legend said
        // "Festive recipes, Dec. 15" for the same mark and wrapped, its "15" alone on the next line)
        const std::string sign = SignPic(i.item);
        std::string pic = !sign.empty() ? sign : i.item == 5730 ? "icon/menu/ChristmasOrnamentA" : "icon/item/" + std::to_string(i.item);
        return {pic, L(i.en, i.de), std::string{"s:"} + i.en, L(i.en, i.de), false, true, false};
    }
    default:
        return {};
    }
}

const Entry* FirstLabelled(const std::vector<Entry>& list) {
    for (const Entry& e : list)
        if (Labelled(e.kind))
            return &e;
    return nullptr;
}

} // namespace

void BuildFacts(View& v, const Month& mo, int64_t today, const Weather& wx, const Names& n, Facts& o) {
    const bool de = n.de;
    const auto L = [de](const char* a, const char* b) { return std::string{de ? b : a}; };
    const int64_t first = DayOf(mo.y, mo.m, 1);
    const bool six = mo.rows == 6;
    const int pitch = six ? Pitch6 : Pitch5, size = six ? 68 : 76;
    o.T("cal.month", n.month(mo.m));
    o.T("cal.year", mo.y != n.year ? std::to_string(mo.y) : "");
    o.I("cal.n5", six ? 0 : 35);
    o.I("cal.n6", six ? 42 : 0);
    for (int i = 0; i < 42; ++i) {
        const std::string p = "cal.c." + std::to_string(i) + ".";
        const int d = i - mo.lead + 1, w = i % 7;
        const bool in = d >= 1 && d <= mo.days;
        const bool now = in && first + d - 1 == today;
        const std::string num = in ? std::to_string(d) : "";
        o.T(p + "bg", in ? "module:acnh/ui/cal/cell?k=" + std::to_string(w == 0 ? 1 : w == 6 ? 2 : 0) +
                               "&w=102&h=" + std::to_string(pitch - 8)
                         : "");
        o.T(p + "n", !now && w > 0 && w < 6 ? num : "");
        o.T(p + "ns", !now && w == 0 ? num : "");
        o.T(p + "nt", !now && w == 6 ? num : "");
        o.T(p + "nd", now ? num : "");
        o.I(p + "now", now);
        std::string pic, badge, extra;
        bool cake = false;
        if (in) {
            for (const Entry& e : mo.day[static_cast<size_t>(d)]) {
                const bool rem = e.kind == Kind::Reminder;
                cake = cake || e.kind == Kind::Birthday || e.kind == Kind::MyBirthday;
                if (pic.empty() && badge.empty())
                    (rem ? badge : pic) = Tell(e, 0, n, rem ? 56 : size).pic;
                else if (rem && extra.empty() && badge.empty())
                    extra = Tell(e, 0, n, 30).pic;
            }
        }
        o.T(p + "pic", pic);
        o.T(p + "rpic", badge);
        o.I(p + "rem", !badge.empty());
        o.T(p + "rs", extra);
        o.I(p + "rsn", !extra.empty());
        o.I(p + "cake", cake);
    }
    // the panel: the day's first entry on the plate, then what else is on, then the seasons
    const int64_t day = first + v.sel - 1;
    o.T("cal.p.title", n.weekday(WeekdayOf(day)) + (de ? ", " : " ") + std::to_string(v.sel) + (de ? "." : ""));
    const auto& list = mo.day[static_cast<size_t>(v.sel)];
    Say top;
    v.plate_slot = -1;
    v.row_slot.fill(-1);
    size_t next = 0;
    if (!list.empty() && list[0].kind != Kind::Season) {
        top = Tell(list[0], day, n, 124);
        v.plate_slot = list[0].slot;
        next = 1;
    } else if (day == today && wx.now >= 0) {
        static constexpr const char* en[] = {"Clear", "Sunny",      "Cloudy", "Overcast",
                                             "Rain",  "Heavy rain", "Snow",   "Heavy snow"};
        static constexpr const char* dt[] = {"Klar",  "Sonnig",     "Wolkig", "Bedeckt",
                                             "Regen", "Starkregen", "Schnee", "Starker Schnee"};
        const auto word = [&](int t) { // collect10: no "Sunny" after dark
            t = wx.night && t == 1 ? 0 : std::clamp(t, 0, 7);
            return L(en[t], dt[t]);
        };
        top.pic = "module:acnh/ui/today/wx/" + std::to_string(wx.night && wx.now == 1 ? 0 : wx.now) + "?s=124&sky=1" + (wx.night ? "&n=1" : "");
        top.name = word(wx.now);
        if (wx.next >= 0) {
            const int h = wx.hour % 24;
            top.sub = word(wx.next) + L(" at ", " um ") +
                      (de ? std::to_string(h) + " Uhr"
                          : std::to_string(h % 12 == 0 ? 12 : h % 12) + (h < 12 ? " AM" : " PM"));
        }
    } else if (!list.empty()) { // a season starts
        top = Tell(list[0], day, n, 124);
        next = 1;
    } else {
        top = {"module:acnh/ui/cal/calm?s=124", L("A quiet day", "Ein ruhiger Tag"),
               L("Nothing planned", "Nichts geplant"), 0};
    }
    o.T("cal.p.bg", "module:acnh/ui/cal/plate?w=322&h=144&k=" + std::to_string(top.look));
    o.T("cal.p.pic", top.pic);
    o.T("cal.p.name", top.name);
    o.T("cal.p.sub", top.sub);
    o.I("cal.p.rem", v.plate_slot >= 0);
    std::vector<Entry> rows(list.begin() + static_cast<ptrdiff_t>(std::min(next, list.size())), list.end());
    const auto has = [&](const Entry& e) {
        return std::any_of(list.begin(), list.end(),
                           [&](const Entry& x) { return x.kind == e.kind && x.id == e.id; });
    };
    for (const Entry& e : mo.seasons) // running: the one that ends first on top
        if (day >= e.from && day <= e.to && !has(e))
            rows.push_back(e);
    std::vector<Entry> later; // then what starts later in the month
    for (const Entry& e : mo.seasons)
        if (e.from > day)
            later.push_back(e);
    std::stable_sort(later.begin(), later.end(), [](const Entry& a, const Entry& b) { return a.from < b.from; });
    for (const Entry& e : later)
        if (rows.size() < 4)
            rows.push_back(e);
    const size_t count = std::min<size_t>(rows.size(), 6);
    o.I("cal.l.big", count <= 4 ? static_cast<int64_t>(count) : 0);
    o.I("cal.l.small", count > 4 ? static_cast<int64_t>(count) : 0);
    for (size_t i = 0; i < 6; ++i) {
        const std::string p = "cal.l." + std::to_string(i) + ".";
        const Say t = i < count ? Tell(rows[i], day, n, count > 4 ? 50 : 72) : Say{};
        v.row_slot[i] = i < count ? rows[i].slot : -1;
        o.T(p + "pic", t.pic);
        o.T(p + "name", t.name);
        o.T(p + "sub", t.sub);
        o.I(p + "rm", v.row_slot[i] >= 0);
    }

    // the sheet
    for (int i = 1; i <= Todos; ++i) {
        o.T("cal.td." + std::to_string(i), L(TodoList[i].en, TodoList[i].de));
        o.T("cal.td." + std::to_string(i) + ".pic", Pic(TodoList[i].pic, 72));
    }
    const int64_t at = std::max(v.date, today);
    const Date g = DateOf(at);
    o.I("cal.sh", v.sheet);
    o.I("cal.sh.px", (v.pick - 1) % 6 * 197);
    o.I("cal.sh.py", (v.pick - 1) / 6 * 190);
    o.I("cal.sh.rep", v.rep);
    // pilot 3 cal-add: "Mon. Dec. 7" (the weekday's first three letters, two in German)
    std::string wd = n.weekday(WeekdayOf(at));
    size_t cut = 0;
    for (int k = 0; k < (de ? 2 : 3) && cut < wd.size(); ++k) // whole UTF-8 characters
        for (++cut; cut < wd.size() && (static_cast<unsigned char>(wd[cut]) & 0xC0) == 0x80;)
            ++cut;
    if (cut < wd.size())
        wd = wd.substr(0, cut) + ".";
    o.T("cal.sh.date", wd + " " + n.date(g.m, g.d) +
                           (g.y != n.year ? " " + std::to_string(g.y) : ""));
    o.I("cal.sh.back", at > today);
    // nightc6 (p3 cal-add): the row under the date pill, the day's first labelled mark (cupcake + "Sterling's birthday")
    const Entry* ev = g.y == mo.y && g.m == mo.m && g.d >= 1 && g.d <= mo.days
                          ? FirstLabelled(mo.day[static_cast<size_t>(g.d)])
                          : nullptr;
    std::string ev_t, ev_p;
    if (ev) {
        const Mark mk = MarkOf(*ev, n);
        ev_p = mk.pic.empty() ? "" : Pic(mk.pic, 44) + "&trim=1";
        if (ev->kind == Kind::Birthday)
            ev_t = n.de ? "Geburtstag von " + n.villager(ev->who) : n.villager(ev->who) + "'s birthday";
        else if (ev->kind == Kind::MyBirthday)
            ev_t = n.de ? "Dein Geburtstag" : "Your birthday";
        else
            ev_t = mk.legend;
    }
    // b13 cal-add 1: a day with no mark left an 85 px bare band under the date; it now says so and names the next
    // mark of the month (a true fact for picking the day), with that mark's picture
    if (!ev && g.y == mo.y && g.m == mo.m)
        for (int d = static_cast<int>(g.d) + 1; d <= mo.days && ev_t.empty(); ++d)
            if (const Entry* e = FirstLabelled(mo.day[static_cast<size_t>(d)])) {
                const Mark mk = MarkOf(*e, n);
                ev_p = mk.pic.empty() ? "" : Pic(mk.pic, 44) + "&trim=1";
                // pages13 (r4 cal-add): the picture is the next mark's, so the line starts with it, not with "nothing"
                ev_t = L("Next: ", "Als Nächstes: ") + (e->kind == Kind::Birthday ? n.villager(e->who) : mk.legend) +
                       ", " + n.date(mo.m, d) + L(" · this day is free", " · dieser Tag ist frei");
            }
    o.I("cal.sh.ev.on", ev != nullptr || !ev_t.empty());
    o.T("cal.sh.ev", ev_t);
    o.T("cal.sh.ev.pic", ev_p);
    const bool room = v.Loaded() && v.FreeSlot(today) >= 0;
    o.I("cal.sh.ok", room);
    o.I("cal.sh.full", v.Loaded() && !room);

    // ---- v5 pagesb: the Today card beside the legend (it was "Last seen", a placeholder for visits the module
    // cannot read): today's first entry or its weather, then up to two more things on or running today.
    // When the month on show is not today's (after a reminder for a later month), the card tells the chosen day.
    {
        const bool here = today >= first && today < first + mo.days;
        const int64_t tday = here ? today : day;
        const auto& tl = mo.day[static_cast<size_t>(tday - first + 1)];
        Say t;
        size_t k = 0;
        if (!tl.empty() && tl[0].kind != Kind::Season) {
            t = Tell(tl[0], tday, n, 96);
            k = 1;
        } else if (tday == today && wx.now >= 0) {
            static constexpr const char* en[] = {"Clear", "Sunny",      "Cloudy", "Overcast",
                                                 "Rain",  "Heavy rain", "Snow",   "Heavy snow"};
            static constexpr const char* dt[] = {"Klar",  "Sonnig",     "Wolkig", "Bedeckt",
                                                 "Regen", "Starkregen", "Schnee", "Starker Schnee"};
            const auto word = [&](int w) { // collect10: no "Sunny" after dark
                w = wx.night && w == 1 ? 0 : std::clamp(w, 0, 7);
                return L(en[w], dt[w]);
            };
            t.pic = "module:acnh/ui/today/wx/" + std::to_string(wx.night && wx.now == 1 ? 0 : wx.now) + "?s=96&sky=1" + (wx.night ? "&n=1" : ""); // the moon at 9:30 PM (b05 cal 4); a night "Clear" without the sunny cloud (b05 cal 3)
            t.name = word(wx.now);
            if (wx.next >= 0) {
                const int h = wx.hour % 24;
                t.sub = word(wx.next) + L(" at ", " um ") +
                        (de ? std::to_string(h) + " Uhr"
                            : std::to_string(h % 12 == 0 ? 12 : h % 12) + (h < 12 ? " AM" : " PM"));
            } else {
                t.sub = wx.night ? L("All night", "Die ganze Nacht") : L("All day", "Den ganzen Tag"); // not "All day" at 9:30 PM (b05 cal 3)
            }
        } else if (!tl.empty()) {
            t = Tell(tl[0], tday, n, 96);
            k = 1;
        } else {
            t = {"module:acnh/ui/cal/calm?s=96", L("A quiet day", "Ein ruhiger Tag"), L("Nothing planned", "Nichts geplant"), 0};
        }
        std::vector<Entry> more(tl.begin() + static_cast<ptrdiff_t>(std::min(k, tl.size())), tl.end());
        for (const Entry& e : mo.seasons) // running today, the one that ends first on top (mo.seasons is by end date)
            if (tday >= e.from && tday <= e.to &&
                std::none_of(more.begin(), more.end(), [&](const Entry& x) { return x.kind == e.kind && x.id == e.id; }) &&
                !(k == 1 && tl[0].kind == e.kind && tl[0].id == e.id))
                more.push_back(e);
        const Date tg = DateOf(tday);
        o.T("cal.t.head", here ? L("Today", "Heute") : n.date(tg.m, tg.d));
        o.T("cal.t.pic", t.pic);
        o.T("cal.t.name", t.name);
        o.T("cal.t.sub", t.sub);
        const size_t rn = std::min<size_t>(more.size(), 2);
        o.I("cal.t.rn", static_cast<int64_t>(rn));
        for (size_t j = 0; j < 2; ++j) {
            const Say r = j < rn ? Tell(more[j], tday, n, 44) : Say{};
            const std::string p = "cal.t." + std::to_string(j) + ".";
            o.T(p + "pic", r.pic.empty() ? "" : r.pic + "&trim=1");
            o.T(p + "name", r.name);
            o.T(p + "sub", r.sub);
        }
    }

    // ---- v5 (pilot 3 cal.png): 158 x 80 cells, a number, one labelled mark or a face, the legend
    bool daisy = false, kk = false;
    std::vector<std::pair<Mark, int>> legend; // with its first day
    for (int i = 0; i < 42; ++i) {
        const std::string p = "cal.v." + std::to_string(i) + ".";
        const int d = i - mo.lead + 1, w = i % 7;
        const bool in = d >= 1 && d <= mo.days;
        const bool now = in && first + d - 1 == today;
        o.I(p + "wk", in && w != 0);
        o.I(p + "su", in && w == 0);
        o.T(p + "n", in && !now ? std::to_string(d) : "");
        o.I(p + "now", now);
        Mark mk;
        std::string face;
        if (in) {
            const auto& list = mo.day[static_cast<size_t>(d)];
            if (const Entry* e = FirstLabelled(list)) {
                mk = MarkOf(*e, n);
                if (e->kind == Kind::Season)
                    mk.to = e->to;
                if (std::none_of(legend.begin(), legend.end(), [&](const auto& x) { return x.first.key == mk.key; }))
                    legend.emplace_back(mk, d);
            }
            for (const Entry& e : list) {
                daisy = daisy || e.kind == Kind::Daisy;
                kk = kk || e.kind == Kind::Kk;
                if (face.empty() && (e.kind == Kind::Daisy || e.kind == Kind::Kk) && mk.key.empty())
                    face = Pic(e.kind == Kind::Daisy ? "icon/npc/boc" : "icon/npc/tkkA", 44);
            }
        }
        o.T(p + "sub", mk.sub);
        o.T(p + "pic", mk.pic.empty() ? "" : Pic(mk.pic, 44) + "&trim=1"); // 44 px, its empty margin dropped (FIX-cal 1)
        o.I(p + "tip", mk.tip);
        o.T(p + "face", face);
    }
    // the legend: the faces first, then the birthday, then the rest by day; eight rows at most (every mark in the
    // grid gets its row, FIX-pages1-r3 cal 1); cal.k.N.qa = a "?" tip after the words
    std::stable_sort(legend.begin(), legend.end(),
                     [](const auto& a, const auto& b) { return (a.first.key == "bday") > (b.first.key == "bday"); });
    // every legend picture in one 40 px box, its empty margin dropped (FIX-pages1-r4 1: one size a row, not per icon;
    // b05 cal 2: near the cells' 44 px so a mark reads as the same mark)
    const auto KeyPic = [](const std::string& k) { return Pic(k, 40) + "&trim=1"; };
    std::vector<std::array<std::string, 2>> krows;
    std::vector<bool> tips, after;
    if (daisy) {
        krows.push_back({KeyPic("icon/npc/boc"), n.npc("boc") + L(", Sun. AM", ", So. vormittags")});
        tips.push_back(false);
        after.push_back(false);
    }
    if (kk) {
        krows.push_back({KeyPic("icon/npc/tkkA"), n.npc("tkkA") + L(", Sat. night", ", Sa. abends")});
        tips.push_back(false);
        after.push_back(false); // v5 pagesb: no "?" after the words, the row already says when
    }
    // collect12b (lead, Dec 8): the header's "Next: Dec. 24, in 17 days" is the first labelled day after today; a
    // one-day mark on that day says only its name in the legend, the countdown is said once
    int64_t next_day = -1;
    for (int d = 1; d <= mo.days && next_day < 0; ++d)
        if (first + d - 1 > today && FirstLabelled(mo.day[static_cast<size_t>(d)]))
            next_day = first + d - 1;
    for (const auto& [mk, d] : legend) {
        // b05 cal 1: the legend repeated the cells word for word; the row now tells what the cell cannot, how far
        // the day is from today
        const int64_t gap = first + d - 1 - today;
        const std::string when = gap == 0 ? L("today", "heute") : gap == 1 ? L("tomorrow", "morgen")
            : gap == -1 ? L("yesterday", "gestern")
            : gap > 1 ? L("in ", "in ") + std::to_string(gap) + L(" days", " Tagen")
                      : std::to_string(-gap) + L(" days ago", " Tage her"); // "Countdown in 24 days" fits the 298 px row
        // collect12 (Fable r3): a season's row said "Snowflakes in 4 days", the cell's start and the header's
        // "Next: ..., in 4 days" a third time; it now says what neither shows, the season's last day
        const Date end = DateOf(mk.to);
        // pages14 (r5 cal, known since r4: "Snowflakes until Feb. / 24", the day alone on line 2 of the 298 px row):
        // the row is said in the words that fit one line, "until", then "to", then the date first, so the date
        // never breaks; the runtime font is about 6% wider than the table
        const auto fits = [&](const std::string& t) { return !n.width || n.width(t) * 106 / 100 <= 298; };
        std::string until = L(" until ", " bis ") + n.date(end.m, end.d);
        if (!fits(mk.legend + until))
            until = L(" to ", " bis ") + n.date(end.m, end.d);
        const bool first_date = !fits(mk.legend + until);
        krows.push_back({mk.pic.empty() ? "" : KeyPic(mk.pic),
                         mk.to > 0 && first_date                  ? L("Until ", "Bis ") + n.date(end.m, end.d) + ": " + mk.legend
                         : mk.to > 0                              ? mk.legend + until
                         : mk.dated && first + d - 1 != next_day ? mk.legend + " " + when
                                                                  : mk.legend});
        tips.push_back(mk.tip);
        after.push_back(mk.after);
    }
    const size_t kn = std::min<size_t>(krows.size(), 8);
    o.I("cal.k.n", static_cast<int64_t>(kn));
    for (size_t j = 0; j < 8; ++j) {
        const std::string p = "cal.k." + std::to_string(j) + ".";
        o.T(p + "pic", j < kn ? krows[j][0] : "");
        o.T(p + "t", j < kn ? krows[j][1] : "");
        o.I(p + "tip", j < kn && tips[j]);
        o.I(p + "qa", j < kn && after[j]);
    }
}

int64_t NextMarkDay(const Month& a, const Month& b, int64_t today) {
    for (const Month* mo : {&a, &b}) {
        const int64_t first = DayOf(mo->y, mo->m, 1);
        for (int d = 1; d <= mo->days; ++d)
            if (first + d - 1 > today && FirstLabelled(mo->day[static_cast<size_t>(d)]))
                return first + d - 1;
    }
    return -1;
}

std::string NextMark(const Month& a, const Month& b, int64_t today, const Names& n) {
    for (const Month* mo : {&a, &b}) {
        const int64_t first = DayOf(mo->y, mo->m, 1);
        for (int d = 1; d <= mo->days; ++d) {
            if (first + d - 1 <= today)
                continue;
            const Entry* e = FirstLabelled(mo->day[static_cast<size_t>(d)]);
            if (!e)
                continue;
            std::string what;
            if (e->kind == Kind::Birthday)
                what = n.de ? "Geburtstag von " + n.villager(e->who) : n.villager(e->who) + "'s birthday";
            else if (e->kind == Kind::MyBirthday)
                what = n.de ? "Dein Geburtstag" : "Your birthday";
            else
                what = MarkOf(*e, n).legend;
            return (n.de ? "Als N\u00e4chstes: " : "Next: ") + what + ", " + n.date(mo->m, d);
        }
    }
    return "";
}

} // namespace acnh::cal
