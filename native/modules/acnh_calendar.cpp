// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_calendar.h"
#include "acnh_motion.h"
#include "acnh_visit.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <cmath>
#include <iterator>
#include <map>
#include <set>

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

Tongue TongueOf(Lang l) {
    return l == Lang::EUde                      ? Tongue::De
           : l == Lang::EUfr || l == Lang::USfr ? Tongue::Fr
           : l == Lang::JPja                    ? Tongue::Ja
                                                : Tongue::En;
}

std::string HourWord(int h, Tongue t) {
    h = (h % 24 + 24) % 24;
    const std::string k = std::to_string(h);
    switch (t) {
    case Tongue::De:
        return k + " Uhr";
    case Tongue::Fr:
        return k + " h";
    case Tongue::Ja:
        return k + "時";
    default:
        return std::to_string(h % 12 == 0 ? 12 : h % 12) + (h < 12 ? " AM" : " PM");
    }
}

std::string NowWord(Tongue t) {
    Names n;
    n.tongue = t;
    return n.Say("Now", "Jetzt", "Maint.", "今");
}

int WeekdayOf(int64_t day) {
    return static_cast<int>(((day % 7) + 11) % 7);
}

int MonthDays(int y, int m) {
    return static_cast<int>((m == 12 ? DayOf(y + 1, 1, 1) : DayOf(y, m + 1, 1)) - DayOf(y, m, 1));
}

int BirthdayIn(int y, int m, int d) {
    return m == 2 && d == 29 ? std::min(d, MonthDays(y, m)) : d;
}

namespace {

constexpr uint32_t KeyType = 0x70703269, KeyYear = 0x805ce6d3, KeyKkRule = 0x8c2aec6a;

int U8(const Bcsv& t, size_t row, const std::string& c) {
    const uint32_t k = Bcsv::Key(c, "u8");
    return t.Has(k) ? static_cast<int>(t.U(row, k)) : 0;
}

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
    const char *label, *en, *de, *fr, *ja;
    const char* pic;
    bool term;
};
// WHY: the game's event table names are development labels, so rows not listed here are not shown
constexpr EventInfo Events[] = {
    {"FishingConventionSpring", "Fishing Tourney", "Angelturnier", "Tournoi de pêche", "釣り大会", "icon/item/2377", false},
    {"FishingConventionSummer", "Fishing Tourney", "Angelturnier", "Tournoi de pêche", "釣り大会", "icon/item/2377", false},
    {"FishingConventionAutumn", "Fishing Tourney", "Angelturnier", "Tournoi de pêche", "釣り大会", "icon/item/2377", false},
    {"FishingConventionWinter", "Fishing Tourney", "Angelturnier", "Tournoi de pêche", "釣り大会", "icon/item/2377", false},
    {"InsectConvention1", "Bug-Off", "Insektenturnier", "Insectosafari", "ムシとり大会", "icon/item/2376", false},
    {"InsectConvention2", "Bug-Off", "Insektenturnier", "Insectosafari", "ムシとり大会", "icon/item/2376", false},
    {"InsectConvention3", "Bug-Off", "Insektenturnier", "Insectosafari", "ムシとり大会", "icon/item/2376", false},
    {"InsectConvention4", "Bug-Off", "Insektenturnier", "Insectosafari", "ムシとり大会", "icon/item/2376", false},
    {"Halloween", "Halloween", "Halloween", "Halloween", "ハロウィン", "icon/npc/pkn", false},
    {"XmasEve", "Toy Day", "Heiligabend", "Jour des cadeaux", "クリスマスイブ", "icon/npc/rei", false},
    {"HarvestFestival", "Turkey Day", "Erntedankfest", "Fête du partage", "サンクスギビング", "icon/npc/tuk", false},
    {"Countdown", "Countdown", "Silvester", "Compte à rebours", "カウントダウン", "icon/npc/rco", false},
    {"Fireworks1", "Fireworks Show", "Feuerwerk", "Feux d'artifice", "花火大会", "icon/npc/rco", false},
    {"Fireworks2", "Fireworks Show", "Feuerwerk", "Feux d'artifice", "花火大会", "icon/npc/rco", false},
    {"Fireworks3", "Fireworks Show", "Feuerwerk", "Feux d'artifice", "花火大会", "icon/npc/rco", false},
    {"Fireworks4", "Fireworks Show", "Feuerwerk", "Feux d'artifice", "花火大会", "icon/npc/rco", false},
    {"Fireworks5", "Fireworks Show", "Feuerwerk", "Feux d'artifice", "花火大会", "icon/npc/rco", false},
    {"Easter", "Bunny Day", "Häschentag", "Fête des œufs", "イースター", "icon/npc/pyn", false},
    {"NewYear", "New Year's Day", "Neujahr", "Jour de l'an", "正月", "ui/cal/party", false},
    {"Carnival", "Festivale", "Karneval", "Carnaval", "カーニバル", "icon/npc/pck", false},
    {"LunarNewYear", "Lunar New Year", "Mondneujahr", "Nouvel an lunaire", "春節", "ui/cal/party", false},
    {"MayDay", "May Day", "Maifeiertag", "1er mai", "メーデー", "icon/menu/PlaneTicket", true},
    {"EarthDay", "Nature Day", "Tag der Natur", "Jour de la nature", "アースデー", "icon/npc/slo", true},
    {"InternationalMuseum", "Museum Day", "Museumstag", "Fête des musées", "国際ミュージアムデー", "icon/npc/owl", true},
    {"JuneBride", "Wedding Season", "Hochzeitssaison", "Saison des mariages", "ジューンブライド", "icon/npc/alp", true},
};

enum Rule { InColumn, Fixed };
struct SeasonInfo {
    const char *en, *de, *fr, *ja;
    int item;
    Rule rule;
    const char* col;
    int lo, hi;
    const char* col2;
    int lo2, hi2;
    int n[4], s[4];
};
#define FIXED Fixed, nullptr, 0, 0, nullptr, 0, 0
#define COL(c, a, b) InColumn, c, a, b, nullptr, 0, 0, {}, {}
constexpr SeasonInfo Seasons[] = {
    {"Snowflakes", "Schneeflocken", "Flocons de neige", "ゆきのけっしょう", 3539, COL("Snow", 2, 2)},
    {"Mushrooms", "Pilze", "Champignons", "キノコ", 3278, FIXED, {11, 1, 11, 30}, {5, 1, 5, 31}},
    {"Maple leaves", "Ahornblätter", "Feuilles d'érable", "もみじのはっぱ", 7374, COL("Sakura", 4, 5)},
    {"Cherry petals", "Kirschblüten", "Pétales de cerisier", "さくらのはなびら", 5859, COL("Sakura", 1, 3)},
    {"Acorns & cones", "Eicheln, Zapfen", "Glands et cônes", "どんぐり、まつぼっくり", 5727, InColumn, "Season", 2, 2, "Snow", 1, 1, {}, {}},
    {"Ornaments", "Christbaumkugeln", "Boules de Noël", "オーナメント", 5730, FIXED, {12, 15, 1, 6}, {12, 15, 1, 6}},
    {"Spring bamboo", "Junger Bambus", "Jeunes bambous", "はるのわかたけ", 5729, COL("Season", 0, 0)},
    {"Summer shells", "Sommermuscheln", "Coquillages d'été", "なつのかいがら", 5982, COL("Season", 1, 1)},
    {"Holly bushes", "Stechpalme", "Houx", "ヒイラギ", 3027, COL("Bush", 5, 5)},
    {"Camellias", "Kamelien", "Camélias", "ツバキ", 12489, COL("Bush", 6, 6)},
    {"Azaleas", "Azaleen", "Azalées", "ツツジ", 3788, COL("Bush", 1, 1)},
    {"Hydrangeas", "Hortensien", "Hortensias", "アジサイ", 3800, COL("Bush", 2, 2)},
    {"Plumerias", "Frangipani", "Frangipaniers", "プルメリア", 13264, FIXED, {6, 1, 9, 20}, {12, 1, 3, 20}},
    {"Hibiscus", "Hibiskus", "Hibiscus", "ハイビスカス", 3022, COL("Bush", 3, 3)},
    {"Tea olives", "Duftblüten", "Osmanthes", "キンモクセイ", 12482, COL("Bush", 4, 4)},
    {"Capricorn", "Steinbock", "Capricorne", "やぎ座", 5985, FIXED, {12, 22, 1, 19}, {12, 22, 1, 19}},
    {"Aquarius", "Wassermann", "Verseau", "みずがめ座", 5986, FIXED, {1, 20, 2, 18}, {1, 20, 2, 18}},
    {"Pisces", "Fische", "Poissons", "うお座", 5987, FIXED, {2, 19, 3, 20}, {2, 19, 3, 20}},
    {"Aries", "Widder", "Bélier", "おひつじ座", 5988, FIXED, {3, 21, 4, 19}, {3, 21, 4, 19}},
    {"Taurus", "Stier", "Taureau", "おうし座", 5989, FIXED, {4, 20, 5, 20}, {4, 20, 5, 20}},
    {"Gemini", "Zwillinge", "Gémeaux", "ふたご座", 5990, FIXED, {5, 21, 6, 21}, {5, 21, 6, 21}},
    {"Cancer", "Krebs", "Cancer", "かに座", 5991, FIXED, {6, 22, 7, 22}, {6, 22, 7, 22}},
    {"Leo", "Löwe", "Lion", "しし座", 5992, FIXED, {7, 23, 8, 22}, {7, 23, 8, 22}},
    {"Virgo", "Jungfrau", "Vierge", "おとめ座", 5993, FIXED, {8, 23, 9, 22}, {8, 23, 9, 22}},
    {"Libra", "Waage", "Balance", "てんびん座", 5994, FIXED, {9, 23, 10, 23}, {9, 23, 10, 23}},
    {"Scorpius", "Skorpion", "Scorpion", "さそり座", 5995, FIXED, {10, 24, 11, 22}, {10, 24, 11, 22}},
    {"Sagittarius", "Schütze", "Sagittaire", "いて座", 5996, FIXED, {11, 23, 12, 21}, {11, 23, 12, 21}},
};
#undef FIXED
#undef COL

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
    const char *en, *de, *fr, *ja, *pic;
};
constexpr Todo TodoList[Todos + 1] = {
    {"", "", "", "", ""},
    {"Breed flowers", "Blumenzucht", "Fleurs hybrides", "花の交配", "icon/menu/Rose7"},
    {"Shake trees", "Bäume rütteln", "Secouer", "木をゆする", "icon/menu/Pear"},
    {"Buy a rug", "Teppich kaufen", "Un tapis", "ラグを買う", "icon/menu/Carpet"},
    {"Shooting stars", "Sterne gucken", "Étoiles filantes", "流れ星", "icon/menu/StarPiece"},
    {"Buy something", "Etwas kaufen", "Faire un achat", "お買いもの", "ui/tglyph?k=1&i=2"},
    {"Dig up fossils", "Fossiliensuche", "Fossiles", "化石ほり", "ui/cal/fossil"},
    {"Buy art", "Kunst kaufen", "Acheter de l'art", "美術品を買う", "icon/npc/fox"},
    {"K.K. Slider", "K.K. Slider", "Kéké", "とたけけ", "icon/npc/tkkA"},
    {"Island trip", "Inselausflug", "Excursion", "離島ツアー", "icon/menu/PlaneTicket"},
    {"Send a gift", "Verschenken", "Un cadeau", "プレゼントを送る", "icon/menu/WPaperGreen"},
    {"Craft a DIY", "DIY basteln", "Bricoler", "DIYをする", "icon/menu/BookRecipe"},
    {"Sell turnips", "Rübenverkauf", "Vendre", "カブを売る", "icon/menu/Kabu"},
    // WHY: appended only: reminder ids are saved in kept flags and must keep their meaning
    {"A visitor", "Ein Besuch", "Une visite", "お客さん", "icon/menu/cml"},
    {"Water flowers", "Blumen gießen", "Arroser", "花の水やり", "icon/menu/Watering"},
    {"Pay the loan", "Kredit abzahlen", "Payer le prêt", "ローンを返す", "icon/menu/MoneyBag010"},
};

std::string Pic(const std::string& path, int s) {
    return "module:acnh/" + path + (path.find('?') == std::string::npos ? "?s=" : "&d=") + std::to_string(s);
}

std::string SignPic(int item) {
    static constexpr const char* sign[] = {"Capricornus", "Aquarius", "Pisces", "Aries", "Taurus", "Gemini",
                                           "Cancer",      "Leo",      "Virgo",  "Libra", "Scorpio", "Sagittarius"};
    return item >= 5985 && item <= 5996 ? std::string{"icon/menu/Starpiece"} + sign[item - 5985] : "";
}

}

bool EventOn(const Bcsv& t, size_t row, int64_t day, int hemi) {
    if (t.U(row, KeyYear) == Crc32("StopVer1_9")) // WHY: the game marks rows it dropped in 1.9 with StopVer1_9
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
    if (rep == Yearly) {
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
    std::vector<int> info;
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
    std::vector<Entry> running;
    for (int d = 1; d <= o.days; ++d) {
        const int64_t day = first + d - 1;
        auto& v = o.day[static_cast<size_t>(d)];
        std::vector<Entry> terms;
        // WHY: the game's event table has up to three rows of one name (JuneBride, Fireworks1..5, InternationalMuseum)
        std::array<bool, std::size(Events)> named{};
        for (size_t r = 0; r < info.size(); ++r) {
            if (info[r] < 0 || named[static_cast<size_t>(info[r])] || !EventOn(*ev, r, day, in.hemi))
                continue;
            named[static_cast<size_t>(info[r])] = true;
            Entry e{Kind::Event, info[r]};
            if (!Events[info[r]].term) {
                const uint32_t kb = Bcsv::Key("EventBegin", "u8"), ke = Bcsv::Key("EventEnd", "u8");
                if (ev->Has(kb) && ev->Has(ke))
                    e.begin = static_cast<int>(ev->U(r, kb)) % 24, e.end = static_cast<int>(ev->U(r, ke)) % 24;
                v.push_back(e);
                continue;
            }
            e.kind = Kind::Term;
            // WHY: the game's table splits one season over rows of different years; the season is all of them
            const char* H = in.hemi == 1 ? "South" : "North";
            EventRun(*ev, r, day, H, e.from, e.to);
            for (size_t q = r + 1; q < info.size(); ++q)
                if (int64_t from = 0, to = 0; info[q] == info[r] && EventOn(*ev, q, day, in.hemi) && EventRun(*ev, q, day, H, from, to))
                    e.from = std::min(e.from, from), e.to = std::max(e.to, to);
            if (d == 1 || day == e.from)
                o.seasons.push_back(e);
            if (day == e.from)
                terms.push_back(e);
            else if (d == 1)
                running.push_back(e);
        }
        for (const auto& b : in.birthdays) {
            if (b.m == in.m && BirthdayIn(in.y, b.m, b.d) == d) {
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
        if (!running.empty() && std::all_of(v.begin(), v.end(), [](const Entry& e) { return e.kind == Kind::Kk || e.kind == Kind::Daisy; })) {
            if (day <= running.front().to)
                v.push_back(running.front());
            running.erase(running.begin());
        }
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

int View::FreeSlot(int64_t today) const {
    int old = -1, undo = -1;
    for (int i = 0; i < Slots; ++i) {
        const int64_t p = slot[static_cast<size_t>(i)];
        if (p <= 0 && tile[static_cast<size_t>(i)] == 0)
            return i;
        if (p <= 0) {
            undo = undo < 0 ? i : undo;
            continue;
        }
        if (p / 100 % 10 == Once && p / 1000 < today && (old < 0 || p < slot[static_cast<size_t>(old)]))
            old = i;
    }
    return old >= 0 ? old : undo;
}

void View::Turn(int64_t game_day, int64_t now) {
    if (game_day == today)
        return;
    const Date t = DateOf(game_day), was = DateOf(today);
    const int to = t.y * 12 + t.m - 1;
    const bool month = !today || was.y != t.y || was.m != t.m;
    if ((ym == 0 || month) && ym != to) {
        ym = to;
        sel = t.d;
    }
    if (today)
        turn_ms = now;
    today = game_day;
    date = std::max(date, game_day);
    list = false;
    Tiles(true);
    ++change;
}

void View::Tiles(bool fresh) {
    if (fresh) {
        tile.fill(0);
        touch = -1;
    }
    if (!list)
        return;
    const std::vector<int> on = On(Day());
    for (size_t i = 0; i < slot.size(); ++i)
        if (std::find(on.begin(), on.end(), static_cast<int>(i)) != on.end())
            tile[i] = slot[i];
        else if (slot[i] > 0)
            tile[i] = 0;
}

int View::Finger(bool down, double x, double y, int64_t now) {
    if (!down || !list || sheet) {
        touch = -1;
        touch_ms = 0;
        return 0;
    }
    if (!touch_ms) {
        touch_ms = now;
        touch_x = static_cast<int>(x);
        touch_y = static_cast<int>(y);
        for (int i = 0; i < Slots; ++i) {
            const auto& at = tile_at[static_cast<size_t>(i)];
            if (tile[static_cast<size_t>(i)] > 0 && x >= at[0] && x < at[0] + TileW && y >= at[1] && y < at[1] + TileH)
                touch = i;
        }
    }
    // WHY: the runtime drops a hold when a second finger lands and does not say so (Peanuts mod_input.cpp)
    if (std::hypot(x - touch_x, y - touch_y) > HoldSlop || now - touch_ms > HoldTileMs + RingFullMs)
        touch = -1;
    if (touch < 0 || slot[static_cast<size_t>(touch)] != tile[static_cast<size_t>(touch)])
        return 0;
    return static_cast<int>(std::clamp<int64_t>((now - touch_ms - RingFromMs) * 100 / (HoldTileMs - RingFromMs), 0, 100));
}

int64_t View::Day() const {
    return DayOf(ym / 12, ym % 12 + 1, sel);
}

std::vector<int> View::On(int64_t day) const {
    std::vector<int> v;
    for (int i = 0; i < Slots; ++i) {
        const int64_t p = slot[static_cast<size_t>(i)];
        if (p % 100 >= 1 && p % 100 <= Todos && ReminderOn(p, day))
            v.push_back(i);
    }
    return v;
}

std::string Lasts(Tongue t, facts::Held held, bool after) {
    static constexpr const char* w[][4] = {{"All day", "Den ganzen Tag", "Toute la journée", "一日中"},
                                           {"Rest of the day", "Den Rest des Tages", "Le reste de la journée", "このあとずっと"},
                                           {"All night", "Die ganze Nacht", "Toute la nuit", "夜のあいだ"},
                                           {"Rest of the night", "Den Rest der Nacht", "Le reste de la nuit", "このあとずっと"}};
    std::string out = w[static_cast<int>(held)][static_cast<int>(t)];
    if (!after || t == Tongue::Ja)
        return out;
    out[0] = static_cast<char>(out[0] - 'A' + 'a');
    return (held == facts::Held::Day || held == facts::Held::Night ? " " : ", ") + out;
}

DaySign SignOf(std::string_view label, Tongue t) {
    const auto say = [&](const auto& i) {
        const char* const w[] = {i.en, i.de, i.fr, i.ja};
        return std::string{w[static_cast<int>(t)]};
    };
    for (const EventInfo& i : Events)
        if (label == i.label)
            return {label == "XmasEve" ? "icon/menu/Present" : label == "Countdown" ? "icon/menu/Cracker" : i.pic, say(i)};
    for (const SeasonInfo& i : Seasons)
        if (label == i.en) {
            const std::string sign = SignPic(i.item);
            return {!sign.empty() ? sign : i.item == 5730 ? "icon/menu/ChristmasOrnamentA" : "icon/item/" + std::to_string(i.item), say(i)};
        }
    return {};
}

bool View::Do(std::string_view n, int64_t a, int64_t today, int64_t now) {
    if (n.substr(0, 4) != "cal_")
        return false;
    n.remove_prefix(4);
    ++change;
    const auto shown = [&](bool there) {
        return list && !sheet && a >= 0 && a < Slots && tile[static_cast<size_t>(a)] > 0 &&
               slot[static_cast<size_t>(a)] == (there ? tile[static_cast<size_t>(a)] : 0);
    };
    if (n.substr(0, 5) == "load_") {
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
    const auto form = [&] {
        sheet = true;
        pick = SheetTodos[0];
        rep = Once;
        date = std::max(today, Day());
        pick_ms = 0;
    };
    if (n == "open") {
        ym = 0;
        go(today);
        sel_ms = month_ms = press_ms = 0;
        open = true;
        closed = sheet = list = false;
    } else if (n == "close") {
        closed = open;
        open = sheet = list = false;
    } else if (!open) {
        return true;
    } else if (n == "month") {
        const int to = ym + (a > 0 ? 1 : -1);
        if (to < 2000 * 12 || to >= 2061 * 12) // WHY: the console's clock ends in 2060
            return true;
        const int y = to / 12, m = to % 12 + 1;
        const Date t = DateOf(today);
        go(DayOf(y, m, t.y == y && t.m == m ? t.d : std::min(sel, MonthDays(y, m))));
    } else if (n == "day" || n == "hold") {
        const int y = ym / 12, m = ym % 12 + 1;
        const int d = static_cast<int>(a) - WeekdayOf(DayOf(y, m, 1)) + 1;
        if (d < 1 || d > MonthDays(y, m) || (n == "hold" && turn_ms && now - turn_ms < HoldDayMs + TurnDrawMs))
            return true;
        sel = d;
        sel_ms = press_ms = now;
        if (n == "hold") {
            list = !On(Day()).empty();
            Tiles(true);
            if (!list)
                form();
        }
    } else if (n == "sheet") {
        if (a != 0)
            form();
        else
            sheet = false;
    } else if (n == "list") {
        list = false;
        Tiles(true);
    } else if (n == "drop") {
        if (shown(true))
            slot[static_cast<size_t>(a)] = 0;
    } else if (n == "undo") {
        if (shown(false))
            slot[static_cast<size_t>(a)] = tile[static_cast<size_t>(a)];
    } else if (n == "pick") {
        pick = static_cast<int>(std::clamp<int64_t>(a, 1, Todos));
        pick_ms = now;
    } else if (n == "date") {
        date = std::max(today, date + (a > 0 ? 1 : -1));
    } else if (n == "rep") {
        rep = static_cast<int>(std::clamp<int64_t>(a, Once, Yearly));
    } else if (n == "add") {
        const int64_t p = Pack(date, rep, pick);
        const auto same = std::find(tile.begin(), tile.end(), p);
        const bool again = same != tile.end() && slot[static_cast<size_t>(same - tile.begin())] == 0;
        const int at = again ? static_cast<int>(same - tile.begin()) : FreeSlot(today);
        const bool twice = std::find(slot.begin(), slot.end(), p) != slot.end();
        if (!sheet || !Loaded() || (at < 0 && !twice))
            return true;
        if (!twice)
            slot[static_cast<size_t>(at)] = p;
        sheet = false;
        const int64_t shown = Day();
        go(date);
        Tiles(Day() != shown);
    } else if (n == "remove") {
        const int i = a == 99 ? plate_slot : a >= 0 && a < 6 ? row_slot[static_cast<size_t>(a)] : -1;
        if (i >= 0)
            slot[static_cast<size_t>(i)] = 0;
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
    m.pop = v.month_ms ? motion::Curve(motion::MarkPopCurve, static_cast<double>(now - v.month_ms)) : 1000;
    m.pick = spring(v.pick_ms, 520, 0.8);
    const double p = v.press_ms ? static_cast<double>(now - v.press_ms) / 260 : 1;
    if (p >= 0 && p < 1)
        m.press = static_cast<int>(std::lround(1000 - 220 * std::sin(p * 3.14159265)));
    constexpr double SlideMs = motion::MonthSlideMs;
    const double x = v.month_ms ? static_cast<double>(now - v.month_ms) / SlideMs : 1;
    if (x >= 0 && x < 1)
        m.slide = static_cast<int>(std::lround(v.dir * 12 * (1 - x) * (1 - x)));
    else if (v.month_ms && x >= 1)
        m.slide = motion::Settle(-v.dir, static_cast<double>(now - v.month_ms) - SlideMs);
    return m;
}

namespace {

struct Say {
    std::string pic, name, sub;
    int look = 0;
};

std::string Until(const Names& n, int64_t at) {
    const Date g = DateOf(at);
    const std::string d = n.date(g.m, g.d);
    return n.tongue == Tongue::Ja ? d + "まで" : n.Say("until ", "bis ", "jusqu'au ", "") + d;
}

std::string From(const Names& n, int64_t at) {
    const Date g = DateOf(at);
    const std::string d = n.date(g.m, g.d);
    return n.tongue == Tongue::Ja ? d + "から" : n.Say("from ", "ab ", "dès le ", "") + d;
}

std::string Span(const Names& n, int64_t from, int64_t to) {
    const Date a = DateOf(from), b = DateOf(to);
    return n.date(a.m, a.d) + n.Say(" - ", " - ", " - ", "〜") + n.date(b.m, b.d);
}

std::string YourBirthday(const Names& n) {
    return n.Say("Your birthday", "Dein Geburtstag", "Ton anniversaire", "あなたのたんじょうび");
}

bool EndsIn(std::string_view name, std::initializer_list<std::string_view> ends) {
    return std::any_of(ends.begin(), ends.end(), [&](std::string_view e) { return name.ends_with(e); });
}

std::string GermanGenitive(const std::string& who) {
    if (EndsIn(who, {"'", "’", "."}))
        return who;
    return who + (EndsIn(who, {"s", "ß", "x", "z", "ce", "S", "X", "Z", "CE"}) ? "'" : "s");
}

std::string Sundays(const Names& n) {
    return n.Say("Sundays", "Sonntags", "Le dimanche", "日曜日");
}

std::string Saturdays(const Names& n) {
    return n.Say("Saturdays", "Samstags", "Le samedi", "土曜日");
}

std::string SomeBirthday(const Names& n) {
    return n.Say("A birthday", "Ein Geburtstag", "Un anniversaire", "たんじょうび");
}

std::string BirthdayOf(const Names& n, const std::string& who) {
    if (who.empty())
        return SomeBirthday(n);
    if (n.tongue == Tongue::Ja)
        return who + "のたんじょうび";
    if (n.tongue == Tongue::Fr) {
        static constexpr std::string_view vowels[] = {"A", "E", "I", "O", "U", "Y", "É", "È", "Ê", "À", "Â", "Î", "Ô"};
        const bool elide = std::any_of(std::begin(vowels), std::end(vowels),
                                       [&](std::string_view v) { return who.substr(0, v.size()) == v; });
        return (elide ? "Anniversaire d'" : "Anniversaire de ") + who;
    }
    if (n.tongue == Tongue::De)
        return GermanGenitive(who) + " Geburtstag";
    return who + "'s birthday";
}

std::string QuietDay(const Names& n) {
    return n.Say("A quiet day", "Ein ruhiger Tag", "Une journée calme", "おだやかな日");
}

std::string NothingPlanned(const Names& n) {
    return n.Say("Nothing planned", "Nichts geplant", "Rien de prévu", "予定なし");
}

std::string WeatherWord(const Names& n, int t, bool night) {
    static constexpr const char* w[][4] = {{"Clear", "Klar", "Dégagé", "はれ"},
                                           {"Sunny", "Sonnig", "Ensoleillé", "はれ"},
                                           {"Cloudy", "Wolkig", "Nuageux", "くもり"},
                                           {"Overcast", "Bedeckt", "Couvert", "どんより"},
                                           {"Rain", "Regen", "Pluie", "雨"},
                                           {"Heavy rain", "Starkregen", "Forte pluie", "大雨"},
                                           {"Snow", "Schnee", "Neige", "雪"},
                                           {"Heavy snow", "Starker Schnee", "Neige forte", "大雪"}};
    const auto& x = w[night && t == 1 ? 0 : std::clamp(t, 0, 7)];
    return n.Say(x[0], x[1], x[2], x[3]);
}

std::string WeatherAt(const Names& n, int t, int hour) {
    const std::string w = WeatherWord(n, t, facts::Dark(hour)), h = HourWord(hour, n.tongue);
    return n.tongue == Tongue::Ja ? h + "から" + w : w + n.Say(" at ", " um ", " à ", "") + h;
}

std::string AllDay(const Names& n) {
    return n.Say("All day", "Den ganzen Tag", "Toute la journée", "一日中");
}

std::string EventHours(const Names& n, int begin, int end) {
    if (begin < 0)
        return n.Say("Event", "Veranstaltung", "Événement", "イベント");
    // WHY: the game's day runs from 5 AM to 5 AM
    return begin == 5 && end == 5 ? AllDay(n) : HourWord(begin, n.tongue) + n.Say(" - ", " - ", " - ", "〜") + HourWord(end, n.tongue);
}

Say WeatherSay(const Names& n, const Weather& wx, int s) {
    return {"module:acnh/ui/today/wx/" + std::to_string(wx.night && wx.now == 1 ? 0 : wx.now) + "?s=" + std::to_string(s) + "&sky=1" + (wx.night ? "&n=1" : ""),
            WeatherWord(n, wx.now, wx.night),
            wx.next >= 0 ? WeatherAt(n, wx.next, wx.hour) : Lasts(n.tongue, wx.held)};
}

Say Tell(const Entry& e, int64_t day, const Names& n, int s, int clock = -1) {
    const auto window = [&] { return day < e.from ? From(n, e.from) : Until(n, e.to); };
    switch (e.kind) {
    case Kind::Event:
    case Kind::Term: {
        const EventInfo& i = Events[e.id];
        return {Pic(i.pic, s), n.Say(i.en, i.de, i.fr, i.ja), e.kind == Kind::Term ? window() : EventHours(n, e.begin, e.end), 2};
    }
    case Kind::Birthday:
        if (n.villager(e.who).empty())
            return {Pic("icon/npc/" + e.who, s), SomeBirthday(n), "", 1};
        return {Pic("icon/npc/" + e.who, s), n.villager(e.who), n.Say("Birthday", "Geburtstag", "Anniversaire", "たんじょうび"), 1};
    case Kind::MyBirthday:
        return {Pic("ui/cal/bday", s), n.me(), YourBirthday(n), 1};
    case Kind::Kk:
        return {Pic("icon/npc/tkkA", s), n.npc("tkkA"), n.Say("Concert", "Konzert", "Concert", "ライブ"), 3};
    case Kind::Daisy:
        return {Pic("icon/npc/boc", s), n.npc("boc"),
                clock >= 0 && visit::Gone("boc", clock) ? n.Say("Left at noon", "Ist seit 12 Uhr weg", "Partie à midi", "正午に帰りました")
                                                        : n.Say("Turnips until noon", "Rüben bis 12 Uhr", "Navets jusqu'à midi", "カブは正午まで"), 3};
    case Kind::Season: {
        const SeasonInfo& i = Seasons[e.id];
        const std::string sign = SignPic(i.item);
        return {Pic(sign.empty() ? "icon/item/" + std::to_string(i.item) : sign, s), n.Say(i.en, i.de, i.fr, i.ja),
                window(), 0};
    }
    case Kind::Reminder: {
        static constexpr const char* rep[][4] = {{"Once", "Einmal", "Une fois", "一度だけ"},
                                                 {"Every week", "Jede Woche", "Chaque semaine", "まいしゅう"},
                                                 {"Every month", "Jeden Monat", "Chaque mois", "まいつき"},
                                                 {"Every year", "Jedes Jahr", "Chaque année", "まいとし"}};
        const Todo& t = TodoList[e.id];
        const auto& r = rep[e.from];
        return {Pic(t.pic, s), n.Say(t.en, t.de, t.fr, t.ja), n.Say(r[0], r[1], r[2], r[3]), 4};
    }
    default:
        return {};
    }
}

bool Labelled(Kind k) {
    return k == Kind::Event || k == Kind::Term || k == Kind::Birthday || k == Kind::MyBirthday || k == Kind::Season;
}

struct Mark {
    std::string pic;
    std::string sub;
    std::string key;
    std::string legend;
    bool tip = false;
    bool after = false;
    int64_t from = 0, to = 0;
    std::string note;
    int64_t began = 0;
    bool told = false;
};

Mark MarkOf(const Entry& e, const Names& n) {
    switch (e.kind) {
    case Kind::Birthday:
    case Kind::MyBirthday:
        return {"icon/menu/BdayCupcake", e.kind == Kind::Birthday ? n.villager(e.who) : n.Say("You", "Du", "Toi", "あなた"), "bday",
                SomeBirthday(n)};
    case Kind::Event:
    case Kind::Term: {
        const EventInfo& i = Events[e.id];
        const DaySign d = SignOf(i.label, n.tongue);
        return {d.pic, d.name, std::string{"e:"} + i.en, d.name, false, false, e.from, e.to};
    }
    case Kind::Season: {
        const SeasonInfo& i = Seasons[e.id];
        const DaySign d = SignOf(i.en, n.tongue);
        return {d.pic, d.name, std::string{"s:"} + i.en, d.name, false, false, e.from, e.to};
    }
    default:
        return {};
    }
}

bool FitsNote(const Names& n, const std::string& t) {
    return n.width(t) * 3 / 4 <= LegendW * 94 / 100;
}

std::string DaysOf(const Names& n, int m, const std::vector<int>& days) {
    std::string whole, brief;
    for (const int d : days)
        whole += (whole.empty() ? "" : List(n)) + n.date(m, d);
    if (days.size() < 2 || FitsNote(n, whole))
        return whole;
    if (n.tongue == Tongue::Ja) {
        for (size_t i = 0; i < days.size(); ++i)
            brief += (i ? List(n) : std::to_string(m) + "月") + std::to_string(days[i]);
        return brief + "日";
    }
    const bool month_last = n.tongue == Tongue::De || n.tongue == Tongue::Fr;
    for (size_t i = 0; i < days.size(); ++i) {
        const std::string date = n.date(m, days[i]);
        const bool with_month = i == (month_last ? days.size() - 1 : 0);
        brief += (i ? List(n) : "") + (with_month  ? date
                                       : month_last ? date.substr(0, date.find(' '))
                                                    : std::to_string(days[i]));
    }
    return brief;
}

using Births = std::vector<std::pair<Entry, int>>;

std::string NamesAndDays(const Names& n, const Births& born, int m, bool brief) {
    std::string t;
    for (const auto& [e, d] : born) {
        const std::string who = MarkOf(e, n).sub;
        t += (t.empty() ? "" : List(n)) + who + (who.empty() ? "" : " ") + (brief ? std::to_string(d) + n.Say("", ".", "", "日") : n.date(m, d));
    }
    return t;
}

void TellBirthdays(Mark& mk, const Births& born, int m, const Names& n) {
    if (born.size() == 1) {
        const auto& [e, d] = born[0];
        const std::string whole = e.kind == Kind::MyBirthday ? YourBirthday(n) : BirthdayOf(n, n.villager(e.who));
        const bool fits = n.width(whole) <= LegendW * 94 / 100;
        mk.legend = fits ? whole : SomeBirthday(n);
        const std::string who = MarkOf(e, n).sub;
        mk.note = (fits || who.empty() ? "" : who + List(n)) + n.date(m, d);
        return;
    }
    mk.legend = n.Say("Birthdays", "Geburtstage", "Anniversaires", "たんじょうび");
    mk.note = NamesAndDays(n, born, m, false);
    if (!FitsNote(n, mk.note))
        mk.note = NamesAndDays(n, born, m, true);
    if (!FitsNote(n, mk.note)) {
        std::vector<int> days;
        for (const auto& [e, d] : born)
            if (days.empty() || days.back() != d)
                days.push_back(d);
        mk.note = DaysOf(n, m, days);
        if (!FitsNote(n, mk.note)) {
            const std::string many = std::to_string(days.size());
            mk.note = n.Say("On ", "An ", "", "上に") + many + n.Say(" days, marked above", " Tagen, siehe oben", " jours, voir plus haut", "日");
        }
    }
}

std::vector<Births> LinesOf(const Births& born, int m, const Names& n) {
    std::vector<Births> lines;
    for (const auto& b : born) {
        if (!lines.empty()) {
            Births more = lines.back();
            more.push_back(b);
            if (FitsNote(n, NamesAndDays(n, more, m, true))) {
                lines.back() = std::move(more);
                continue;
            }
        }
        lines.push_back({b});
    }
    return lines;
}

const char* FaceOf(Kind k) {
    return k == Kind::Daisy ? "icon/npc/boc" : "icon/npc/tkkA";
}

bool Began(const Entry& e, int64_t day) {
    return e.kind == Kind::Term && e.from < day;
}

const Entry* FirstLabelled(const std::vector<Entry>& list) {
    for (const Entry& e : list)
        if (Labelled(e.kind))
            return &e;
    return nullptr;
}

}

void BuildFacts(View& v, const Month& mo, int64_t today, const Weather& wx, const Names& n, Facts& o) {
    const bool de = n.tongue == Tongue::De, ja = n.tongue == Tongue::Ja;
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
    const int64_t day = first + v.sel - 1;
    o.T("cal.p.title", ja ? std::to_string(v.sel) + "日(" + n.weekday(WeekdayOf(day)) + ")"
                          : n.weekday(WeekdayOf(day)) + (de ? ", " : " ") + std::to_string(v.sel) + (de ? "." : ""));
    const auto& list = mo.day[static_cast<size_t>(v.sel)];
    const int clock = day == today ? wx.clock : -1;
    Say top;
    v.plate_slot = -1;
    v.row_slot.fill(-1);
    size_t next = 0;
    if (!list.empty() && list[0].kind != Kind::Season) {
        top = Tell(list[0], day, n, 124, clock);
        v.plate_slot = list[0].slot;
        next = 1;
    } else if (day == today && wx.now >= 0) {
        top.pic = "module:acnh/ui/today/wx/" + std::to_string(wx.night && wx.now == 1 ? 0 : wx.now) + "?s=124&sky=1" + (wx.night ? "&n=1" : "");
        top.name = WeatherWord(n, wx.now, wx.night);
        if (wx.next >= 0)
            top.sub = WeatherAt(n, wx.next, wx.hour);
    } else if (!list.empty()) {
        top = Tell(list[0], day, n, 124);
        next = 1;
    } else {
        top = {"module:acnh/ui/cal/calm?s=124", QuietDay(n), NothingPlanned(n), 0};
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
    for (const Entry& e : mo.seasons)
        if (day >= e.from && day <= e.to && !has(e))
            rows.push_back(e);
    std::vector<Entry> later;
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
        const Say t = i < count ? Tell(rows[i], day, n, count > 4 ? 50 : 72, clock) : Say{};
        v.row_slot[i] = i < count ? rows[i].slot : -1;
        o.T(p + "pic", t.pic);
        o.T(p + "name", t.name);
        o.T(p + "sub", t.sub);
        o.I(p + "rm", v.row_slot[i] >= 0);
    }

    for (int i = 1; i <= Todos; ++i) {
        const Todo& t = TodoList[i];
        o.T("cal.td." + std::to_string(i), n.Say(t.en, t.de, t.fr, t.ja));
        o.T("cal.td." + std::to_string(i) + ".pic", Pic(t.pic, 72));
    }
    const int64_t at = std::max(v.date, today);
    const Date g = DateOf(at);
    o.I("cal.sh", v.sheet);
    o.I("cal.sh.px", (v.pick - 1) % 6 * 197);
    o.I("cal.sh.py", (v.pick - 1) / 6 * 190);
    o.I("cal.sh.rep", v.rep);
    std::string wd = n.weekday(WeekdayOf(at));
    size_t cut = 0;
    for (int k = 0; k < (de ? 2 : 3) && cut < wd.size(); ++k)
        for (++cut; cut < wd.size() && (static_cast<unsigned char>(wd[cut]) & 0xC0) == 0x80;)
            ++cut;
    if (cut < wd.size())
        wd = wd.substr(0, cut) + ".";
    const std::string gy = g.y != n.year ? std::to_string(g.y) : "";
    o.T("cal.sh.date", ja ? (gy.empty() ? "" : gy + "年") + n.date(g.m, g.d) + "(" + wd + ")"
                          : wd + " " + n.date(g.m, g.d) + (gy.empty() ? "" : " " + gy));
    o.I("cal.sh.back", at > today);
    const Entry* ev = g.y == mo.y && g.m == mo.m && g.d >= 1 && g.d <= mo.days
                          ? FirstLabelled(mo.day[static_cast<size_t>(g.d)])
                          : nullptr;
    std::string ev_t, ev_p;
    if (ev) {
        const Mark mk = MarkOf(*ev, n);
        ev_p = mk.pic.empty() ? "" : Pic(mk.pic, 44) + "&trim=1";
        if (ev->kind == Kind::Birthday)
            ev_t = BirthdayOf(n, n.villager(ev->who));
        else if (ev->kind == Kind::MyBirthday)
            ev_t = YourBirthday(n);
        else
            ev_t = mk.legend;
    }
    if (!ev && g.y == mo.y && g.m == mo.m)
        for (int d = static_cast<int>(g.d) + 1; d <= mo.days && ev_t.empty(); ++d)
            if (const Entry* e = FirstLabelled(mo.day[static_cast<size_t>(d)])) {
                const Mark mk = MarkOf(*e, n);
                ev_p = mk.pic.empty() ? "" : Pic(mk.pic, 44) + "&trim=1";
                const std::string who = e->kind == Kind::Birthday ? n.villager(e->who) : "";
                ev_t = NextLead(n) + (who.empty() ? mk.legend : who) + List(n) + n.date(mo.m, d);
                if (const std::string free = !v.On(at).empty() ? "" : n.Say(" · this day is free", " · dieser Tag ist frei", " · ce jour est libre", " · この日は予定なし");
                    n.width(ev_t + free) <= SheetEvW * 94 / 100)
                    ev_t += free;
            }
    o.I("cal.sh.ev.on", ev != nullptr || !ev_t.empty());
    o.T("cal.sh.ev", ev_t);
    o.T("cal.sh.ev.pic", ev_p);
    const bool room = v.Loaded() && v.FreeSlot(today) >= 0;
    o.I("cal.sh.ok", room);
    o.I("cal.sh.full", v.Loaded() && !room);

    constexpr size_t CardRows = 3, LegendLoose = 6, LegendSlots = 8;
    const bool here = today >= first && today < first + mo.days;
    struct Dated {
        Entry e;
        std::vector<int64_t> on;
    };
    std::vector<Dated> all;
    const auto find = [&](const Entry& e) {
        return std::find_if(all.begin(), all.end(), [&](const Dated& x) {
            return x.e.kind == e.kind && x.e.who == e.who &&
                   (x.e.id == e.id || (e.kind == Kind::Event && std::string_view{Events[x.e.id].en} == Events[e.id].en));
        });
    };
    if (!here)
        for (const bool season : {false, true})
            for (int d = 1; d <= mo.days; ++d)
                for (const Entry& e : mo.day[static_cast<size_t>(d)])
                    if (Labelled(e.kind) && (e.kind == Kind::Season) == season) {
                        const auto at = find(e);
                        (at == all.end() ? all.emplace_back(Dated{e, {}}) : *at).on.push_back(first + d - 1);
                    }
    if (!here) {
        for (const Entry& e : mo.seasons)
            if (e.from < first && find(e) == all.end())
                all.push_back({e, {first}});
        std::set<std::string> marks;
        for (const Dated& x : all)
            marks.insert(MarkOf(x.e, n).key);
        if (marks.size() > LegendLoose)
            std::stable_partition(all.begin(), all.end(), [&](const Dated& x) { return MarkOf(x.e, n).key != "bday"; });
    }
    const auto weekly = [&](const std::vector<int64_t>& on, int wday = 0) {
        int all_of_them = 0;
        for (int d = 1; d <= mo.days; ++d)
            all_of_them += WeekdayOf(first + d - 1) == wday;
        return std::ssize(on) == all_of_them && std::all_of(on.begin(), on.end(), [&](int64_t at) { return WeekdayOf(at) == wday; });
    };
    const auto days_of = [&](const std::vector<int64_t>& on) {
        std::vector<int> days;
        for (const int64_t at : on)
            days.push_back(static_cast<int>(at - first) + 1);
        return DaysOf(n, mo.m, days);
    };
    const auto when = [&](const Dated& x) {
        const bool spans = x.e.kind == Kind::Season || x.e.kind == Kind::Term;
        if (spans && (x.e.from < first || (x.e.kind == Kind::Season && x.e.from == first)))
            return Tell(x.e, first, n, 44).sub;
        if (weekly(x.on))
            return Sundays(n);
        return days_of(x.on);
    };
    std::vector<Entry> carded;
    {
        const int k = static_cast<int>(std::count_if(v.tile.begin(), v.tile.end(), [](int64_t r) { return r > 0; }));
        const int rows = std::clamp((k + TileCols - 1) / TileCols, 1, TileRows);
        const bool two = std::any_of(v.tile.begin(), v.tile.end(), [](int64_t r) { return r > 0 && r / 100 % 10 != Once; });
        const int cut = TileDy * (TileRows - rows) + (two ? 0 : HintDy);
        int at = 0, live = 0;
        bool again = false;
        for (int i = 0; i < Slots; ++i) {
            const std::string p = "cal.d." + std::to_string(i) + ".";
            const int64_t r = v.tile[static_cast<size_t>(i)];
            const bool here = r > 0 && v.slot[static_cast<size_t>(i)] == r;
            Say t;
            int x = 0, y = 0;
            if (r > 0) {
                Entry e{Kind::Reminder, static_cast<int>(r % 100), i};
                e.from = r / 100 % 10;
                t = Tell(e, day, n, 60);
                const int row = at / TileCols, in = std::min(k - row * TileCols, TileCols);
                x = TileX + at % TileCols * TileDx + (TileCols - in) * TileDx / 2;
                y = TileY + cut / 2 + row * TileDy;
                ++at;
                live += here;
                again = again || (here && e.from != Once);
            }
            v.tile_at[static_cast<size_t>(i)] = {x, y};
            o.I(p + "x", x);
            o.I(p + "y", y);
            o.I(p + "on", here);
            o.I(p + "gone", r > 0 && !here);
            o.T(p + "pic", t.pic.empty() ? "" : t.pic + "&trim=1");
            o.T(p + "name", t.name);
            o.T(p + "sub", t.sub);
        }
        o.I("cal.d", v.list && !v.sheet && k > 0);
        o.I("cal.d.n", live);
        o.I("cal.d.size", (rows - 1) * 2 + (two ? 1 : 0));
        o.I("cal.d.cut", cut);
        o.I("cal.d.top", cut / 2);
        o.I("cal.d.end", -cut / 2);
        o.I("cal.d.one", -cut / 2 - (two ? HintDy / 2 : 0));
        o.I("cal.d.rep", again ? 1 : 0);
        o.T("cal.d.date", ja ? n.date(mo.m, v.sel) + "(" + n.weekday(WeekdayOf(day)) + ")"
                             : n.weekday(WeekdayOf(day)) + ", " + n.date(mo.m, v.sel));
        const int tail = mo.rows * 7 - mo.lead - mo.days, run = std::min(tail > 1 ? tail : mo.lead, 7);
        const int col = tail > 1 ? 7 - run : 0, row = tail > 1 ? mo.rows - 1 : 0;
        o.I("cal.hint.x", 44 + col * 166 + (run * 166 - 10) / 2);
        o.I("cal.hint.y", 254 + row * (six ? 72 : 88) + (six ? 32 : 40));
    }

    {
        const int64_t tday = here ? today : first;
        std::vector<Entry> tl;
        if (here)
            tl = mo.day[static_cast<size_t>(tday - first + 1)];
        else
            for (const Dated& x : all)
                tl.push_back(x.e);
        const auto tell = [&](const Entry& e, int px) {
            Say r = Tell(e, tday, n, px, here ? wx.clock : -1);
            if (const auto at = find(e); at != all.end())
                r.sub = when(*at);
            return r;
        };
        Say t;
        size_t k = 0;
        bool calm = false;
        if (!tl.empty() && tl[0].kind != Kind::Season) {
            t = tell(tl[0], 96);
            t.pic += "&trim=1";
            carded.push_back(tl[0]);
            k = 1;
        } else if (tday == today && wx.now >= 0) {
            t = WeatherSay(n, wx, 96);
        } else if (!tl.empty()) {
            t = tell(tl[0], 96);
            t.pic += "&trim=1";
            carded.push_back(tl[0]);
            k = 1;
        } else {
            t = {"module:acnh/ui/cal/calm?s=96", QuietDay(n), NothingPlanned(n), 0};
            calm = true;
        }
        std::vector<Entry> more(tl.begin() + static_cast<ptrdiff_t>(std::min(k, tl.size())), tl.end());
        const size_t own = static_cast<size_t>(std::count_if(more.begin(), more.end(), [](const Entry& e) { return e.kind != Kind::Season && e.kind != Kind::Term; }));
        for (const Entry& e : mo.seasons)
            if (here && tday >= e.from && tday <= e.to &&
                std::none_of(more.begin(), more.end(), [&](const Entry& x) { return x.kind == e.kind && x.id == e.id; }) &&
                !(k == 1 && tl[0].kind == e.kind && tl[0].id == e.id))
                more.push_back(e);
        if (calm && !more.empty()) {
            t = tell(more[0], 96);
            t.pic += "&trim=1";
            carded.push_back(more[0]);
            more.erase(more.begin());
        }
        o.T("cal.t.head", here ? n.Say("Today", "Heute", "Aujourd'hui", "今日") : n.month(mo.m));
        o.T("cal.t.pic", t.pic);
        o.T("cal.t.name", t.name);
        o.T("cal.t.sub", t.sub);
        std::vector<Say> lines;
        for (const Entry& e : more)
            lines.push_back(tell(e, 44));
        const bool sky = k == 1 && tl[0].kind != Kind::Season && tday == today && wx.now >= 0;
        if (sky)
            lines.insert(lines.begin() + static_cast<ptrdiff_t>(own), WeatherSay(n, wx, 44));
        const size_t rn = std::min<size_t>(lines.size(), CardRows - 1);
        const size_t off = lines.size() - rn - (sky && own >= rn ? 1 : 0);
        const bool one = off == 1;
        o.T("cal.t.more", !here || off == 0 ? std::string{}
                                            : n.Say("and ", "", "et ", "ほか") + std::to_string(off) +
                                                  n.Say(" more", one ? " weiteres" : " weitere", one ? " autre" : " autres", "件"));
        o.I("cal.t.rn", static_cast<int64_t>(rn));
        carded.insert(carded.end(), more.begin(), more.begin() + static_cast<ptrdiff_t>(rn - (sky && own < rn ? 1 : 0)));
        for (size_t j = 0; j < 2; ++j) {
            const Say r = j < rn ? lines[j] : Say{};
            const std::string p = "cal.t." + std::to_string(j) + ".";
            o.T(p + "pic", r.pic.empty() ? "" : r.pic + "&trim=1");
            o.T(p + "name", r.name);
            o.T(p + "sub", r.sub);
        }
    }

    std::vector<std::pair<Mark, int>> legend;
    bool turnips = false, concert = false;
    Births born;
    std::map<std::string, std::vector<int64_t>> marked;
    std::vector<int64_t> lives;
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
        std::string face, rem;
        int rems = 0;
        if (in) {
            const auto& list = mo.day[static_cast<size_t>(d)];
            if (const Entry* e = FirstLabelled(list))
                mk = MarkOf(*e, n);
            for (const Entry& e : list) {
                if (!Labelled(e.kind))
                    continue;
                Mark own = MarkOf(e, n);
                if (Began(e, first + d - 1))
                    own.began = e.from;
                if (e.kind == Kind::Event)
                    marked[own.key].push_back(first + d - 1);
                const auto known = std::find_if(legend.begin(), legend.end(), [&](const auto& x) { return x.first.key == own.key; });
                if (known == legend.end())
                    legend.emplace_back(own, d);
                else if (std::max(known->first.to, first + known->second - 1) < today)
                    *known = {own, d};
            }
            for (const Entry& e : list) {
                if (rem.empty() && e.kind == Kind::Reminder)
                    rem = Tell(e, 0, n, 34).pic;
                rems += e.kind == Kind::Reminder;
                if (e.kind == Kind::Birthday || e.kind == Kind::MyBirthday)
                    born.emplace_back(e, d);
                if (e.kind == Kind::Kk)
                    lives.push_back(first + d - 1);
                if (face.empty() && (e.kind == Kind::Daisy || e.kind == Kind::Kk) && mk.key.empty()) {
                    face = Pic(FaceOf(e.kind), 44);
                    (e.kind == Kind::Daisy ? turnips : concert) = true;
                }
            }
        }
        o.T(p + "sub", mk.sub);
        o.T(p + "pic", mk.pic.empty() ? "" : Pic(mk.pic, 44) + "&trim=1");
        o.I(p + "tip", mk.tip);
        o.T(p + "face", face);
        const bool alone = mk.pic.empty() && face.empty();
        o.T(p + "ra", alone ? rem : "");
        o.T(p + "rb", alone ? "" : rem);
        o.I(p + "ra1", alone && !rem.empty());
        o.I(p + "rb1", !alone && !rem.empty());
        o.T(p + "rc", rems > 1 ? std::to_string(rems) : "");
        o.I(p + "ra2", alone && rems > 1);
        o.I(p + "rb2", !alone && rems > 1);
    }
    for (const Dated& x : all) {
        const Mark mk = MarkOf(x.e, n);
        if (std::none_of(legend.begin(), legend.end(), [&](const auto& l) { return l.first.key == mk.key; }))
            legend.emplace_back(mk, DateOf(x.on.front()).d);
    }
    std::stable_sort(legend.begin(), legend.end(),
                     [](const auto& a, const auto& b) { return (a.first.key == "bday") > (b.first.key == "bday"); });
    const auto KeyPic = [](const std::string& k) { return Pic(k, 40) + "&trim=1"; };
    o.T("cal.wk.pic", turnips ? KeyPic(FaceOf(Kind::Daisy)) : "");
    o.T("cal.wk.t", turnips ? Tell(Entry{Kind::Daisy}, day, n, 40).name : "");
    o.T("cal.wk.s", turnips ? Sundays(n) : "");
    const auto on_card = [&](const Mark& mk) {
        return std::any_of(carded.begin(), carded.end(), [&](const Entry& e) { return MarkOf(e, n).key == mk.key; });
    };
    const auto birthday_told = [&](const std::pair<Entry, int>& b) {
        return std::any_of(carded.begin(), carded.end(), [&](const Entry& e) { return e.kind == b.first.kind && e.who == b.first.who; });
    };
    for (auto& [mk, d] : legend) {
        if (mk.key == "bday") {
            mk.told = std::all_of(born.begin(), born.end(), birthday_told);
            if (!mk.told)
                born.erase(std::remove_if(born.begin(), born.end(), birthday_told), born.end());
            TellBirthdays(mk, born, mo.m, n);
            continue;
        }
        mk.told = on_card(mk);
        if (here) {
            if (weekly(marked[mk.key]))
                mk.note = Sundays(n);
            continue;
        }
        const auto at = std::find_if(all.begin(), all.end(), [&](const Dated& x) { return MarkOf(x.e, n).key == mk.key; });
        if (at != all.end())
            mk.note = when(*at);
    }
    if (legend.size() > LegendLoose)
        legend.erase(std::remove_if(legend.begin(), legend.end(), [](const auto& l) { return l.first.told; }), legend.end());
    if (const auto cake = std::find_if(legend.begin(), legend.end(), [](const auto& l) { return l.first.key == "bday"; }); cake != legend.end()) {
        const std::vector<Births> lines = LinesOf(born, mo.m, n);
        if (lines.size() > 1 && legend.size() + lines.size() - 1 + concert <= LegendLoose) {
            std::vector<std::pair<Mark, int>> cakes;
            for (const Births& line : lines) {
                cakes.emplace_back(cake->first, line.back().second);
                TellBirthdays(cakes.back().first, line, mo.m, n);
            }
            legend.insert(legend.erase(cake), cakes.begin(), cakes.end());
        }
    }
    if (concert && legend.size() < LegendLoose) {
        const Say t = Tell(Entry{Kind::Kk}, day, n, 40);
        Mark mk;
        mk.pic = FaceOf(Kind::Kk);
        mk.key = mk.pic;
        mk.legend = t.name;
        mk.note = weekly(lives, 6) ? Saturdays(n) : days_of(lives);
        legend.emplace_back(mk, 0);
    }
    const auto past = [&](const auto& l) { return here && std::max(l.first.to, first + l.second - 1) < today; };
    for (auto l = legend.begin(); legend.size() > LegendSlots && l != legend.end();)
        l = past(*l) ? legend.erase(l) : l + 1;
    const auto running = [&](const auto& l) { return here && first + l.second - 1 <= today ? l.first.to : 0; };
    while (legend.size() > LegendSlots) {
        const auto longest = std::max_element(legend.begin(), legend.end(), [&](const auto& x, const auto& y) { return running(x) < running(y); });
        legend.erase(running(*longest) > 0 ? longest : legend.end() - 1);
    }
    std::vector<std::array<std::string, 3>> krows;
    std::vector<bool> tips, after;
    for (const auto& [mk, d] : legend) {
        const int64_t from = mk.began ? mk.began : first + d - 1;
        const Date day_of = DateOf(from);
        const std::string sub = !mk.note.empty()               ? mk.note
                              : mk.to > 0 && from <= today ? mk.to < today ? Span(n, mk.from, mk.to) : Until(n, mk.to)
                                                           : n.date(day_of.m, day_of.d);
        krows.push_back({mk.pic.empty() ? "" : KeyPic(mk.pic), mk.legend, sub});
        tips.push_back(mk.tip);
        after.push_back(mk.after);
    }
    const size_t kn = std::min(krows.size(), LegendSlots);
    // WHY: the manifest's legend (patch_v5pagesA, patch_rdpages1) has rows of two marks 74 px apart, the name 15 px above the icon's centre line
    constexpr int64_t LegendRowPx = 74, LegendLinePx = 15;
    const int64_t gone = kn > LegendLoose ? 0 : 3 - static_cast<int64_t>(std::max<size_t>((kn + 1) / 2, 1));
    o.I("cal.k.n", static_cast<int64_t>(kn));
    o.I("cal.k.gone", gone);
    o.I("cal.k.dy", -LegendRowPx * gone);
    for (size_t j = 0; j < LegendSlots; ++j) {
        const std::string p = "cal.k." + std::to_string(j) + ".";
        o.I(p + "ty", j < kn && krows[j][2].empty() ? LegendLinePx : 0);
        o.T(p + "pic", j < kn ? krows[j][0] : "");
        o.T(p + "t", j < kn ? krows[j][1] : "");
        o.T(p + "s", j < kn ? krows[j][2] : "");
        o.I(p + "tip", j < kn && tips[j]);
        o.I(p + "qa", j < kn && after[j]);
    }
}

int64_t NextMarkDay(const Month& a, const Month& b, int64_t today) {
    for (const Month* mo : {&a, &b}) {
        const int64_t first = DayOf(mo->y, mo->m, 1);
        for (int d = 1; d <= mo->days; ++d)
            if (const Entry* e = first + d - 1 > today ? FirstLabelled(mo->day[static_cast<size_t>(d)]) : nullptr; e && !Began(*e, first + d - 1))
                return first + d - 1;
    }
    return -1;
}

std::string List(const Names& n) {
    return n.Say(", ", ", ", ", ", "、");
}

std::string InDays(const Names& n, int64_t gap) {
    const std::string k = std::to_string(gap);
    return gap == 0   ? n.Say("today", "heute", "aujourd'hui", "今日")
           : gap == 1 ? n.Say("tomorrow", "morgen", "demain", "明日")
           : n.tongue == Tongue::Ja ? "あと" + k + "日"
                                    : n.Say("in ", "in ", "dans ", "") + k + n.Say(" days", " Tagen", " jours", "");
}

std::string NextLead(const Names& n) {
    return n.Say("Next: ", "Bald: ", "Puis : ", "次: ");
}

std::string NextMark(const Month& a, const Month& b, int64_t today, const Names& n) {
    for (const Month* mo : {&a, &b}) {
        const int64_t first = DayOf(mo->y, mo->m, 1);
        for (int d = 1; d <= mo->days; ++d) {
            if (first + d - 1 <= today)
                continue;
            const Entry* e = FirstLabelled(mo->day[static_cast<size_t>(d)]);
            if (!e || Began(*e, first + d - 1))
                continue;
            std::string what;
            if (e->kind == Kind::Birthday)
                what = BirthdayOf(n, n.villager(e->who));
            else if (e->kind == Kind::MyBirthday)
                what = YourBirthday(n);
            else
                what = MarkOf(*e, n).legend;
            return NextLead(n) + what;
        }
    }
    return "";
}

}
