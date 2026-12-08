// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing, v5 talk3 (context/mocks/p3/talk-event.png, talk-newday.png; p3_talk.py event(),
// newday()): the event page (ev3.*) while the festive season is near, and the 5 AM new-day card (nd.*) once the
// game day turns. Every fact is read from the game; what has no reader stays empty.

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_lang_grammar.h"
#include "acnh_lang.h"

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {
using namespace pub;

namespace {

/// debug.acnh.talk3: '1' forces the event page, '2' the new-day card (diagnostic builds only).
char ForceTalk3() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char v[PROP_VALUE_MAX] = {};
    return __system_property_get("debug.acnh.talk3", v) > 0 ? v[0] : 0;
#else
    return 0;
#endif
}

constexpr const char* MonAp[] = {"Jan.", "Feb.", "March", "April", "May",  "June",
                                 "July", "Aug.", "Sept.", "Oct.",  "Nov.", "Dec."};
constexpr const char* MonFull[] = {"January", "February", "March",     "April",   "May",      "June",
                                   "July",    "August",   "September", "October", "November", "December"};
constexpr const char* WdAp[] = {"Sun.", "Mon.", "Tue.", "Wed.", "Thu.", "Fri.", "Sat."};
constexpr const char* WdFull[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};

int Weekday(int64_t day) { // 0 = Sunday; 1970-01-01 was a Thursday
    return static_cast<int>(((day % 7) + 11) % 7);
}

std::string DLong(int64_t day) { // "Sun., Dec. 6"
    const Ymd g = CivilFromDays(day);
    return std::string{WdAp[Weekday(day)]} + ", " + MonAp[g.m - 1] + " " + std::to_string(g.d);
}

std::string InDays(int64_t n, bool cap) {
    std::string s = n <= 0 ? "today" : n == 1 ? "tomorrow" : "in " + std::to_string(n) + " days";
    if (cap)
        s[0] = static_cast<char>(s[0] - 'a' + 'A');
    return s;
}

std::string Hour12(int h) {
    return std::to_string(h % 12 == 0 ? 12 : h % 12) + (h < 12 ? " AM" : " PM");
}

constexpr uint16_t Ornaments[] = {5730, 5731, 5732}; // ChristmasOrnamentA/B/C

bool IsOrnament(uint16_t id) {
    return std::find(std::begin(Ornaments), std::end(Ornaments), id) != std::end(Ornaments);
}

} // namespace

// The festive run from the game's CalendarEventParam (RowOn): xe = the next XmasEve on or after the game day,
// r2s..r2e = the XmasReady2 run before it (festive recipes); false when the table has no such rows.
bool Publisher::FestiveDays(const live::LiveSnapshot& s, int64_t& xe, int64_t& r2s, int64_t& r2e) {
    Catalog* cat = services.catalog;
    if (!cat || !s.clock_ok || s.hemi < 0)
        return false;
    const Bcsv* t = cat->Table("CalendarEventParam");
    if (!t)
        return false;
    const uint32_t klab = Bcsv::Key("LabelLong", "string64");
    size_t eve = t->Rows(), rdy = t->Rows();
    for (size_t r = 0; r < t->Rows(); ++r) {
        const std::string lab = t->Str(r, klab);
        if (lab == "XmasEve" && eve == t->Rows())
            eve = r;
        if (lab == "XmasReady2" && rdy == t->Rows())
            rdy = r;
    }
    if (eve == t->Rows() || rdy == t->Rows())
        return false;
    const int64_t today = GameDay(s);
    xe = -1;
    for (int64_t d = today; d <= today + 400 && xe < 0; ++d)
        if (RowOn(*t, eve, d, s.hemi))
            xe = d;
    if (xe < 0)
        return false;
    r2s = r2e = -1;
    for (int64_t d = xe - 40; d <= xe; ++d) {
        const bool on = RowOn(*t, rdy, d, s.hemi);
        if (on && r2s < 0)
            r2s = d;
        if (on)
            r2e = d + 1;
    }
    return r2s >= 0;
}

// event (p3_talk.py event()): on the event day itself (Toy Day, the game's XmasEve row for the hemisphere) and on
// no other day: the day sheet, the 6 festive DIYs needing the fewest ornaments, and what of their materials the
// pockets and storage hold. (talk3 opened it from 14 days before the festive recipes, so on a normal December
// day it took over Home as soon as the island loaded; Thor, Dec 7.) The days before Toy Day are the new-day
// card's festive row.
void Publisher::BuildEvent3(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    const char force = ForceTalk3();
    int64_t xe = -1, r2s = -1, r2e = -1;
    const bool days = cat && lang >= 0 && FestiveDays(s, xe, r2s, r2e);
    const int64_t today = s.clock_ok ? GameDay(s) : 0;
    const bool on = days && (force == '1' || today == xe);
    uint64_t key = Mix(0x7a13, static_cast<uint64_t>(lang + 2));
    key = Mix(key, (uint64_t(on) << 40) | uint64_t(today & 0xFFFFFFFF));
    if (on) {
        key = MixItems(key, s.pockets);
        key = MixItems(key, s.chest);
        key = MixBytes(key, s.recipe_collect.data(), s.recipe_collect.size() * sizeof(s.recipe_collect[0]));
    }
    if (o_ev3.key == key)
        return;
    o_ev3.Clear();
    o_ev3.key = key;
    Out& o = o_ev3;
    o.I("ev3.on", on ? 1 : 0);
    ev3_live = on;
    o.I("ev3.visit", today);
    if (!on)
        return;
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    o.T("txt.ev3.sub", DLong(xe) + "  \xC2\xB7  " + InDays(xe - today, true));
    o.T("txt.ev3.l1", today < r2s ? "Festive recipes from " + DLong(r2s) + ", " + InDays(r2s - today, false)
                                  : "Festive recipes now, until " + DLong(r2e - 1));
    // the game's own words (rei/SP_rei.msbt 024: "you can shake a decorated cedar tree to find those [ornaments]")
    o.T("txt.ev3.l2", today < r2s ? "From then on, decorated cedars drop ornaments" : "Decorated cedars drop ornaments until then");
    // the festive set: RecipeCraftParam rows whose CraftUnlock (raw column 0x34a742ad) is
    // SeasonChristmasOrnament, matched to the catalog's recipes by UniqueID
    const Bcsv* rt = cat->Table("RecipeCraftParam");
    std::vector<const Catalog::Recipe*> set;
    if (rt && rt->Has(0x34a742ad)) {
        const uint32_t want = Crc32("SeasonChristmasOrnament"), kuid = Bcsv::Key("UniqueID", "u16");
        std::unordered_map<uint16_t, const Catalog::Recipe*> by_uid;
        for (const auto& r : cat->Recipes())
            by_uid[r.uid] = &r;
        for (size_t r = 0; r < rt->Rows(); ++r)
            if (rt->U(r, 0x34a742ad) == want)
                if (auto it = by_uid.find(static_cast<uint16_t>(rt->U(r, kuid))); it != by_uid.end())
                    set.push_back(it->second);
    }
    const auto orn = [](const Catalog::Recipe* r) {
        int n = 0;
        for (const auto& [m, a] : r->materials)
            n += IsOrnament(m) ? a : 0;
        return n;
    };
    int learned = 0;
    for (const auto* r : set)
        learned += r->uid < 2048 && (s.recipe_collect[r->uid >> 3] >> (r->uid & 7)) & 1;
    std::stable_sort(set.begin(), set.end(), [&](const Catalog::Recipe* a, const Catalog::Recipe* b) {
        return orn(a) != orn(b) ? orn(a) < orn(b) : a->serial < b->serial;
    });
    // the note counts what the six tiles are (the shown share of the set), then the learned ones of the whole set
    o.T("txt.ev3.note", std::to_string(std::min<size_t>(set.size(), 6)) + " of " + std::to_string(set.size()) +
                            ", fewest ornaments first  \xC2\xB7  " + std::to_string(learned) + " learned");
    std::unordered_map<uint16_t, int> have_p, have_s;
    for (int i = 0; i < s.pocket_slots && i < 40; ++i)
        if (!s.pockets[i].Empty())
            have_p[s.pockets[i].id] += StackCount(*cat, s.pockets[i]);
    for (const auto& it : s.chest)
        if (!it.Empty())
            have_s[it.id] += StackCount(*cat, it);
    const bool storage = PlayerFlag(s, "HasLookMyHouseExplain") > 0;
    const size_t n = std::min<size_t>(set.size(), 6);
    o.I("ev3.n", static_cast<int64_t>(n));
    std::vector<uint16_t> mats;
    int craft = 0, lshown = 0;
    // tile geometry (p3_talk.py): L 24, P 18, G 24, LW 1192, cw = (LW - 2P - G) / 2, name at x + 92
    const int cw = (1192 - 36 - 24) / 2;
    for (size_t k = 0; k < 6; ++k) {
        const std::string p = "ev3.r" + std::to_string(k) + ".";
        o.I(p + "on", k < n ? 1 : 0);
        if (k >= n)
            continue;
        const auto* r = set[k];
        // each row its own item picture and whether the recipe is learned (r5: six identical recipe cards, no row
        // said learned); only a learned recipe counts as craftable
        const bool lrn = r->uid < 2048 && (s.recipe_collect[r->uid >> 3] >> (r->uid & 7)) & 1;
        lshown += lrn ? 1 : 0;
        craft += lrn && CanCraft(*r, have_p, have_s, storage) ? 1 : 0;
        o.T(p + "icon", std::string{Key} + "icon/item/" + std::to_string(r->item) + "?s=64&trim=1");
        o.I(p + "lrn", lrn ? 1 : 0);
        o.T("txt." + p + "lr", lrn ? "Learned" : "Not learned");
        o.T("txt." + p + "name", ItemTitle(s, r->item));
        int mx = 24 + 18 + static_cast<int>(k % 2) * (cw + 24) + 92;
        for (size_t j = 0; j < 3; ++j) {
            const std::string q = p + "m" + std::to_string(j) + ".";
            const bool mon = j < r->materials.size();
            o.I(q + "on", mon ? 1 : 0);
            if (!mon)
                continue;
            const auto [m, a] = r->materials[j];
            if (std::find(mats.begin(), mats.end(), m) == mats.end())
                mats.push_back(m);
            const std::string c = std::to_string(a);
            o.T(q + "icon", std::string{Key} + "icon/item/" + std::to_string(m) + "?s=36&trim=1");
            o.T("txt." + q + "n", c);
            o.I(q + "x", mx);
            mx += 40 + widths.Measure(c) * 4 / 10 + 18;
        }
    }
    int held_orn = 0;
    for (const uint16_t m : Ornaments)
        held_orn += (have_p.contains(m) ? have_p[m] : 0) + (have_s.contains(m) ? have_s[m] : 0);
    o.I("ev3.alert", craft > 0 ? 2 : 1);
    o.T("txt.ev3.alert", craft > 0 ? std::to_string(craft) + " of these can" +
                                         " be crafted now"
                         : lshown == 0 ? "Nothing to craft yet: none of these is learned"
                         : held_orn == 0 ? "Nothing to craft yet: every one of these needs ornaments"
                                         : "Nothing to craft yet: more ornaments needed");
    std::stable_sort(mats.begin(), mats.end(), [](uint16_t a, uint16_t b) {
        return IsOrnament(a) != IsOrnament(b) ? IsOrnament(a) : a < b;
    });
    // every material of the shown recipes, the ones held at 0 too (p3_talk.py event(): 8 tiles at most fit)
    if (mats.size() > 8)
        mats.resize(8);
    o.I("ev3.hn", static_cast<int64_t>(mats.size()));
    for (size_t j = 0; j < 8; ++j) {
        const std::string p = "ev3.h" + std::to_string(j) + ".";
        if (j >= mats.size()) {
            o.I(p + "ink", -1);
            continue;
        }
        const uint16_t m = mats[j];
        const int h = (have_p.contains(m) ? have_p[m] : 0) + (have_s.contains(m) ? have_s[m] : 0);
        o.T(p + "icon", std::string{Key} + "icon/item/" + std::to_string(m) + "?s=56&trim=1");
        o.T("txt." + p + "n", std::to_string(h));
        o.I(p + "ink", h > 0 ? 1 : 0);
    }
}

// newday (p3_talk.py newday()): Isabelle's morning card once the game day turns (5 AM) while the companion
// runs; each row only where the module has its source: Daisy Mae's price (Sunday morning), K.K.'s next show
// (KkDay over the coming week), today's visitor, the nearest resident birthday, the festive recipes, the rain.
void Publisher::BuildNewDay(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    const char force = ForceTalk3();
    const bool clk = cat && lang >= 0 && s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12;
    const int64_t today = clk ? GameDay(s) : -1;
    if (clk) {
        if (nd_day >= 0 && today != nd_day) {
            ++nd_visit;
            nd_on = true;
        }
        nd_day = today;
    }
    const bool on = clk && (nd_on || force == '2');
    nd_show = on;
    if (force == '2' && nd_visit == 0)
        nd_visit = 1;
    uint64_t key = Mix(0x5ad7, static_cast<uint64_t>(lang + 2));
    key = Mix(key, (uint64_t(on) << 40) | uint64_t(nd_visit) << 8 | uint64_t(s.h >= 12));
    key = Mix(key, uint64_t(today & 0xFFFFFFFF));
    if (on) {
        key = Mix(key, (uint64_t(s.kabu_sun) << 20) ^ uint64_t(s.weather_today + 1) ^ (uint64_t(s.visitor_today) << 12));
        key = MixStr(key, s.visitor_label);
        key = Mix(key, xs.kk_ok ? MixBytes(1, xs.kk_land.data(), xs.kk_land.size() * sizeof(xs.kk_land[0])) : 0);
        for (const auto& r : s.residents)
            key = Mix(key, (uint64_t(r.present) << 16) | (uint64_t(r.species) << 8) | r.variant);
        const auto& w = fw.Counts();
        key = Mix(key, (uint64_t(s.kabu_ok) << 50) | (uint64_t(s.kabu[2 + std::clamp(Weekday(today) - 1, 0, 5) * 2]) << 16) |
                           (uint64_t(xs.field_ok) << 12) | (uint64_t(w.ok_fossils) << 11) | (uint64_t(w.ok_rocks) << 10) |
                           (uint64_t(w.ok_spot) << 9) | (uint64_t(w.money) << 8) | (uint64_t(w.spot) << 4) | uint64_t(w.fossils));
        // visits14: the Nook Miles+ and savings rows
        key = Mix(key, uint64_t(s.bank));
        key = MixBytes(key, s.nmp_order.data(), s.nmp_order.size() * sizeof(s.nmp_order[0]));
        for (const uint16_t id : s.nmp_order)
            if (id < 512)
                key = Mix(key, (uint64_t(id) << 24) | (uint64_t(s.nmp_reward[id]) << 16) | s.nmp_flags[id]);
    }
    if (o_nd.key == key)
        return;
    o_nd.Clear();
    o_nd.key = key;
    Out& o = o_nd;
    o.I("nd.on", on ? 1 : 0);
    o.I("nd.visit", nd_visit);
    if (!on)
        return;
    const bool de = lang == static_cast<int>(Lang::EUde);
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const Ymd g = CivilFromDays(today);
    // the date is said once, under the greeting; the header keeps the hour the day turned
    o.T("txt.nd.sub", "5:00 AM");
    o.T("txt.nd.hi", "Good morning!");
    o.T("txt.nd.hi2", std::string{"It's "} + WdFull[Weekday(today)] + ", " + MonFull[g.m - 1] + " " + std::to_string(g.d));
    // the greeting is two lines (44 then 34): the rows and the card sit one line lower (nd.g2 = 1; patch_v5moments.py)
    o.I("nd.g2", 1);
    struct Row {
        std::string icon, l1, l2;
    };
    std::vector<Row> rows;
    const std::string npc = std::string{Key} + "icon/npc/";
    // Daisy Mae: the Sunday price (kabu_sun) until noon
    if (Weekday(today) == 0 && s.h < 12 && s.kabu_sun > 0)
        rows.push_back({std::string{Key} + "icon/item/7734?s=80&trim=1", Msg("String/Npc/STR_SNpcName", "boc", "Daisy Mae") + ": " +
                                              std::to_string(s.kabu_sun) + " till noon",
                        "Turnips for the week, on the plaza"});
    // home12: the morning's turnip price, Monday to Saturday (the save holds the week's prices from Sunday)
    if (const int wd = Weekday(today); wd >= 1 && wd <= 6 && s.kabu_ok && s.kabu[2 + (wd - 1) * 2] > 0)
        rows.push_back({std::string{Key} + "icon/item/7734?s=80&trim=1",
                        "Turnips sell for " + Num(s.kabu[2 + (wd - 1) * 2]) + " this morning",
                        "At Nook's Cranny, 8 AM to noon"});
    // K.K.: the game's own rule (KkDay) on each of the next 7 game days
    {
        live::LiveSnapshot c = s;
        for (int k = 0; k < 7; ++k) {
            const Ymd d = CivilFromDays(today + k);
            c.y = d.y, c.mo = d.m, c.d = d.d, c.h = 12;
            const int kk = KkDay(c, xs);
            if (kk < 0)
                break;
            if (kk > 0) {
                rows.push_back({npc + "tkkA?s=80",
                                Msg("String/Npc/STR_SNpcName", "tkkA", "K.K. Slider") + ": " + DLong(today + k),
                                InDays(k, true) + ", on the plaza in the evening"});
                break;
            }
        }
    }
    // today's visitor (TodayVisitor)
    if (s.visitor_ok && s.visitor_today > 0 && !s.visitor_label.empty() && s.visitor_label != "boc")
        rows.push_back({npc + s.visitor_label + "?s=80",
                        Msg("String/Npc/STR_SNpcName", s.visitor_label, s.visitor_label) + " is on the plaza today",
                        VisitWhat(s.visitor_label, de)});
    // the nearest resident birthday: this week among the news; a later one only fills the card's last rows (visits14,
    // r5 "six rows each with its own content")
    Row later;
    if (const Bcsv* race = cat->Table("NmlNpcRaceParam")) {
        int64_t best = 367;
        std::string who;
        for (const auto& r : s.residents) {
            if (!r.present || r.species >= race->Rows())
                continue;
            char label[24];
            std::snprintf(label, sizeof label, "%s%02d",
                          race->Str(r.species, Bcsv::Key("Label", "string8")).c_str(), r.variant);
            const auto* v = cat->FindVillager(label);
            if (!v || v->birth_month < 1 || v->birth_month > 12 || v->birth_day < 1)
                continue;
            for (const int y : {g.y, g.y + 1}) {
                const int64_t d = DaysFromCivil(y, v->birth_month, v->birth_day) - today;
                if (d >= 0) {
                    if (d < best)
                        best = d, who = label;
                    break;
                }
            }
        }
        if (!who.empty())
            (best < 8 ? rows.emplace_back() : later) = {npc + who + "?s=80", cat->VillagerName(l, who) + "'s birthday: " +
                                                       DLong(today + best), InDays(best, true)};
    }
    // the festive recipes (the event page's run)
    {
        int64_t xe = -1, r2s = -1, r2e = -1;
        if (FestiveDays(s, xe, r2s, r2e) && today >= r2s - 14 && today < r2s)
            rows.push_back({std::string{Key} + "icon/menu/ChristmasOrnamentA?s=56",
                            "Festive recipes from " + DLong(r2s),
                            InDays(r2s - today, true) + "  \xC2\xB7  Toy Day is " + DLong(xe)});
    }
    // home12: the day's fresh dailies on the island, from the field read (field_watch: 4 fossils a day, the money
    // rock, the glowing spot), only those the read can tell
    {
        const auto& w = fw.Counts();
        if (xs.field_ok && w.ok_fossils && w.fossils < 4) {
            std::string also;
            if (w.ok_rocks && !w.money)
                also = "the money rock";
            if (w.ok_spot && !w.spot)
                also += (also.empty() ? "" : " and ") + std::string{"the glowing spot"};
            const int left = 4 - w.fossils;
            rows.push_back({std::string{Key} + "icon/menu/Fossil?s=56",
                            std::to_string(left) + (left == 1 ? " fossil" : " fossils") + " to dig up",
                            also.empty() ? std::string{"Buried overnight"} : "Also new today: " + also});
        }
    }
    // the weather: the first wet hour still ahead today (WeatherHours; snow on a snow day)
    if (s.weather_today >= 0) {
        const auto hours = cat->WeatherHours(s.weather_today);
        if (hours.size() == 24) {
            const bool snow = SeasonColumn(s, "Snow") >= 1;
            const char* words[] = {"Clear", "Sunny", "Cloudy", "Overcast", "Rain", "Heavy rain", "Snow", "Heavy snow"};
            int at = -1, t = 0;
            for (int h = std::max(s.h, 5); h < 24 && at < 0; ++h)
                if (hours[h] >= 4)
                    at = h, t = hours[h] + (snow && hours[h] <= 5 ? 2 : 0);
            if (at >= 0 && t <= 7)
                rows.push_back({std::string{Key} + "ui/today/wx/" + std::to_string(t) + "?s=48&sky=1",
                                std::string{words[t]} + (at <= std::max(s.h, 5) ? " this morning" : " from " + Hour12(at)),
                                "Today's forecast"});
            // home12: a dry day says so (the same hours: nothing wet from now to midnight)
            else if (at < 0 && hours[std::max(s.h, 5)] >= 0 && hours[std::max(s.h, 5)] <= 3) {
                const int t0 = hours[std::max(s.h, 5)];
                rows.push_back({std::string{Key} + "ui/today/wx/" + std::to_string(t0) + "?s=48&sky=1",
                                std::string{t0 == 0 ? "Clear" : t0 == 1 ? "Sunny" : t0 == 2 ? "Cloudy" : "Overcast"} + " all day",
                                snow ? "No snow today" : "No rain today"});
            }
        }
    }
    // visits14: the day's standing news fills the card to six rows, each its own fact read from the save: today's
    // Nook Miles+ tasks (EventFlagsLifeSupportDailyParam, as Today), the savings' interest on the 1st (abd.int:
    // a 0.05 % rate, Bank / 2000), then the next birthday beyond the week
    if (const Bcsv* nmp = cat->Table("EventFlagsLifeSupportDailyParam"); nmp && rows.size() < 6 && !s.nmp_order.empty()) {
        int open = 0, all = 0;
        std::string first;
        for (const uint16_t id : s.nmp_order) {
            if (all >= 5 || id >= 512)
                break;
            for (size_t r = 0; r < nmp->Rows(); ++r) {
                if (nmp->U(r, Bcsv::Key("UniqueID", "u16")) != id)
                    continue;
                ++all;
                const uint32_t goal = nmp->U(r, Bcsv::Key("MaxValue", "u16"));
                if (s.nmp_reward[id] || s.nmp_flags[id] >= goal)
                    break;
                ++open;
                if (first.empty()) {
                    char lab[8];
                    std::snprintf(lab, sizeof lab, "%03u", static_cast<unsigned>(nmp->U(r, Bcsv::Key("MsID", "u16"))));
                    const uint32_t item = nmp->U(r, Bcsv::Key("ItemNameUniqueID", "u16"));
                    if (item != 0xFFFE && item != 0xFFFF)
                        first = ComposeItemMessage(*cat, l, "System/NookMilage/NookMilagePlus_Title", lab,
                                                   static_cast<uint16_t>(item), 1, s.case_table.get());
                    if (first.empty())
                        first = Msg("System/NookMilage/NookMilagePlus_Title", lab);
                }
                break;
            }
        }
        if (all > 0)
            rows.push_back({std::string{Key} + "ui/icon/milepict?s=56",
                            open == 0 ? "Nook Miles+: all " + std::to_string(all) + " done today"
                                      : "Nook Miles+: " + std::to_string(open) + " of " + std::to_string(all) + " to do today",
                            open == 0 ? std::string{"New tasks come with each one done"} : "First: " + first});
    }
    if (s.bank >= 2000 && rows.size() < 6) {
        const int64_t first = DaysFromCivil(g.m == 12 ? g.y + 1 : g.y, g.m % 12 + 1, 1);
        rows.push_back({std::string{Key} + "icon/menu/MoneyBag010?s=56",
                        "Interest on " + std::string{MonAp[g.m % 12]} + " 1: about " + Num(s.bank / 2000) + " Bells",
                        "On your savings of " + Num(s.bank) + ", " + InDays(first - today, false)});
    }
    if (!later.icon.empty() && rows.size() < 6)
        rows.push_back(later);
    if (rows.size() > 6)
        rows.resize(6);
    o.I("nd.n", static_cast<int64_t>(rows.size()));
    nd_rows = static_cast<int>(rows.size());
    for (size_t k = 0; k < 6; ++k) {
        const std::string p = "nd.r" + std::to_string(k) + ".";
        o.I(p + "on", k < rows.size() ? 1 : 0);
        if (k >= rows.size())
            continue;
        o.T(p + "icon", rows[k].icon);
        o.T("txt." + p + "l1", rows[k].l1);
        o.T("txt." + p + "l2", rows[k].l2);
    }
}

// The new-day card's scale-in: MOTION-SPEC.md:143 MsgWinNotice_In, 18 frames of 1/30 s (600 ms): the scale from 0.714
// to 1 over f0-f8 (p3_talk.py's gif: smoothstep), 1.01 over f9-f13, then 1. The images scale about the sheet's centre
// (scale_bind nd.s, x 1000), the labels move by nd.ds = nd.s - 1000 times their distance from it (x_bind / y_bind).
// The page's own fade (add_page) brings the alpha. A card of 4 to 6 rows is over 60 % of the screen at 1.01 (4 rows:
// 60.1 %), so it does not scale (MOTION-LIMITS.md: a partial redraw needs a dirty box of 60 % or less); its rows
// still fade in one by one.
void Publisher::NewDayMotion() {
    static constexpr int16_t Scale[18] = {714, 726, 759, 804, 857, 910, 955, 988, 1000,
                                          1010, 1010, 1010, 1010, 1010, 1000, 1000, 1000, 1000};
    const uint64_t now = live::NowMs();
    if (nd_show && (!nd_was || nd_visit != nd_mvisit))
        nd_t0 = now, nd_mvisit = nd_visit;
    nd_was = nd_show;
    const uint64_t f = nd_show ? (now - nd_t0) * 30 / 1000 : 18;
    const int sc = f < 18 && nd_rows <= 3 ? Scale[f] : 1000;
    o_ndm.Clear();
    o_ndm.I("nd.s", sc);
    o_ndm.I("nd.ds", sc - 1000);
}

} // namespace acnh
