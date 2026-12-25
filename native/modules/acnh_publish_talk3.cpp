// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

#include "acnh_bcsv.h"
#include "acnh_calendar.h"
#include "acnh_catalog.h"
#include "acnh_lang_grammar.h"
#include "acnh_lang.h"
#include "acnh_visit.h"

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {
using namespace pub;

namespace {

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

int Weekday(int64_t day) {
    return static_cast<int>(((day % 7) + 11) % 7);
}

std::string DLong(int64_t day) {
    const Ymd g = CivilFromDays(day);
    return std::string{WdAp[Weekday(day)]} + ", " + MonAp[g.m - 1] + " " + std::to_string(g.d);
}

std::string InDays(int64_t n, bool cap, bool de = false) {
    std::string s = n <= 0   ? (de ? "heute" : "today")
                    : n == 1 ? (de ? "morgen" : "tomorrow")
                             : "in " + std::to_string(n) + (de ? " Tagen" : " days");
    if (cap)
        s[0] = static_cast<char>(s[0] - 'a' + 'A');
    return s;
}

std::string Hour12(int h) {
    return std::to_string(h % 12 == 0 ? 12 : h % 12) + (h < 12 ? " AM" : " PM");
}

constexpr uint16_t Ornaments[] = {5730, 5731, 5732};

// WHY: the newday page's layout (acnh-v3/h/patch_v5rdhome1.py newday4): the date strip moves up by the today row's height when there is no today row
constexpr int NdTodayH = -392, NdRowH = -196;
constexpr int NdRowRoom = 1112, NdRowText = 156;

int NdColX(int k, int n) {
    return n <= 0 ? 0 : 1112 * (2 * k + 1) / (2 * n) - 1112 / 2;
}

bool IsOrnament(uint16_t id) {
    return std::find(std::begin(Ornaments), std::end(Ornaments), id) != std::end(Ornaments);
}

}

/// The festive run from the game's CalendarEventParam (RowOn): xe = the next XmasEve on or after the game day,
/// r2s..r2e = the XmasReady2 run before it (festive recipes); false when the table has no such rows.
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

void Publisher::BuildEvent3(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    const char force = ForceTalk3();
    int64_t xe = -1, r2s = -1, r2e = -1;
    const bool days = cat && lang >= 0 && FestiveDays(s, xe, r2s, r2e);
    const int64_t today = s.clock_ok ? GameDay(s) : 0;
    const bool on = days && (force == '1' || today == xe);
    uint64_t key = Mix(0x7a13, static_cast<uint64_t>(lang + 2));
    key = Mix(key, (uint64_t(on) << 40) | uint64_t(today & 0xFFFFFFFF));
    key = Mix(key, (uint64_t(s.hemi + 1) << 1) | (s.case_table ? 1 : 0));
    if (on) {
        key = Mix(key, static_cast<uint64_t>(PlayerFlag(s, "HasLookMyHouseExplain") + 2));
        key = MixItems(key, s.pockets);
        key = Mix(MixItems(key, s.chest), StorageServes(s) ? 1 : 0);
        key = MixBytes(key, s.recipe_collect.data(), s.recipe_collect.size() * sizeof(s.recipe_collect[0]));
        key = Mix(key, s.recipes_ok);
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
    const int64_t dday = today < r2s ? r2s : r2e - 1;
    const Ymd dg = CivilFromDays(dday), xg = CivilFromDays(xe);
    o.T("txt.ev3.dmo", MonAp[dg.m - 1]);
    o.T("txt.ev3.dday", std::to_string(dg.d));
    o.T("txt.ev3.xmo", MonAp[xg.m - 1]);
    o.T("txt.ev3.xday", std::to_string(xg.d));
    o.T("txt.ev3.ta", (today < r2s ? "Festive recipes start, " : "Festive recipes end, ") + InDays(dday - today, false));
    o.T("txt.ev3.tas", today < r2s ? "From then on, decorated cedars drop ornaments" : "Decorated cedars drop ornaments until then");
    o.T("txt.ev3.tb", std::string{WdAp[Weekday(xe)]} + ", " + InDays(xe - today, false));
    o.T("txt.ev3.tbs", "");
    o.T("txt.ev3.l1", today < r2s ? "Festive recipes start " + std::string{WdFull[Weekday(r2s)]} + ", " + InDays(r2s - today, false)
                                  : "Festive recipes until " + std::string{WdFull[Weekday(r2e - 1)]} + ", " + InDays(r2e - 1 - today, false));
    // WHY: the game's own words: rei/SP_rei.msbt 024
    o.T("txt.ev3.l2", today < r2s ? "From then on, decorated cedars drop ornaments" : "Decorated cedars drop ornaments until then");
    // WHY: the festive set: RecipeCraftParam rows whose CraftUnlock (raw column 0x34a742ad) is SeasonChristmasOrnament, matched by UniqueID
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
    o.T("txt.ev3.note", !s.recipes_ok ? std::string{} : std::to_string(learned) + " of " + std::to_string(set.size()) + " learned");
    std::unordered_map<uint16_t, int> have_p, have_s;
    for (int i = 0; i < s.pocket_slots && i < 40; ++i)
        if (!s.pockets[i].Empty())
            have_p[s.pockets[i].id] += StackCount(*cat, s.pockets[i]);
    for (const auto& it : s.chest)
        if (!it.Empty())
            have_s[it.id] += StackCount(*cat, it);
    const bool storage = StorageServes(s);
    constexpr size_t EvRows = 5;
    const size_t n = std::min<size_t>(set.size(), EvRows);
    o.I("ev3.n", static_cast<int64_t>(n));
    std::vector<uint16_t> mats;
    int craft = 0, lshown = 0;
    const int cw = (1192 - 36 - 24) / 2;
    for (size_t k = 0; k < EvRows; ++k) {
        const std::string p = "ev3.r" + std::to_string(k) + ".";
        o.I(p + "on", k < n ? 1 : 0);
        if (k >= n)
            continue;
        const auto* r = set[k];
        const bool lrn = r->uid < 2048 && (s.recipe_collect[r->uid >> 3] >> (r->uid & 7)) & 1;
        lshown += lrn ? 1 : 0;
        craft += lrn && CanCraft(*r, have_p, have_s, storage) ? 1 : 0;
        o.T(p + "icon", std::string{Key} + "icon/item/" + std::to_string(r->item) + "?s=64&trim=1");
        o.I(p + "lrn", lrn ? 1 : 0);
        o.I(p + "nl", lrn ? 0 : 1);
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
    ev3_learned = learned, ev3_total = static_cast<int>(set.size()), ev3_craft = craft;
    o.I("ev3.alert", craft > 0 ? 2 : 1);
    o.T("txt.ev3.alert", craft > 0 ? std::to_string(craft) + " of these can" +
                                         " be crafted now"
                         : lshown == 0 ? "Nothing to craft yet: none of these is learned"
                         : held_orn == 0 ? "Nothing to craft yet: every one of these needs ornaments"
                                         : "Nothing to craft yet: more ornaments needed");
    std::stable_sort(mats.begin(), mats.end(), [](uint16_t a, uint16_t b) {
        return IsOrnament(a) != IsOrnament(b) ? IsOrnament(a) : a < b;
    });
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

void Publisher::BuildNewDay(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    const char force = ForceTalk3();
    const bool clk = cat && lang >= 0 && s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12;
    const int64_t today = clk ? GameDay(s) : -1;
    if (clk)
        morning.Step(today, s.h);
    const bool on = clk && (morning.on || force == '2');
    nd_show = on;
    if (force == '2' && morning.visit == 0)
        morning.visit = 1;
    uint64_t key = Mix(0x5ad7, static_cast<uint64_t>(lang + 2));
    key = Mix(key, (uint64_t(on) << 40) | uint64_t(morning.visit) << 8 | uint64_t(s.h));
    key = Mix(key, uint64_t(today & 0xFFFFFFFF));
    key = Mix(key, uint64_t(s.hemi + 1));
    if (on) {
        key = Mix(key, (uint64_t(s.kabu_sun) << 20) ^ uint64_t(s.weather_today + 1) ^ (uint64_t(s.visitor_today) << 12));
        key = Mix(MixStr(key, s.visitor_label), WeatherKey());
        key = Mix(key, xs.kk_ok ? MixBytes(1, xs.kk_land.data(), xs.kk_land.size() * sizeof(xs.kk_land[0])) : 0);
        key = MixBytes(key, xs.kk_temp.data(), xs.kk_temp.size() * sizeof(xs.kk_temp[0]));
        for (const auto& p : xs.kk_players)
            key = Mix(key, (uint64_t(p.count + 1) << 40) | (uint64_t(p.y) << 16) | (uint64_t(p.m) << 8) | uint64_t(p.d));
        key = Mix(key, (uint64_t(xs.online) << 1) | (s.case_table ? 1 : 0));
        for (const auto& r : s.residents)
            key = Mix(key, (uint64_t(r.present) << 16) | (uint64_t(r.species) << 8) | r.variant);
        const auto w = OwnDay();
        key = Mix(key, (uint64_t(s.kabu_ok) << 50) | (uint64_t(TurnipPrice(s)) << 16) |
                           (uint64_t(xs.field_ok) << 12) | (uint64_t(w.ok_fossils) << 11) | (uint64_t(w.ok_rocks) << 10) |
                           (uint64_t(w.ok_spot) << 9) | (uint64_t(w.money) << 8) | (uint64_t(w.spot) << 4) | uint64_t(w.fossils));
        key = Mix(key, (uint64_t(chk_field.flowers) << 20) | uint64_t(chk_field.watered));
        key = Mix(key, uint64_t(s.bank));
        key = MixBytes(key, s.nmp_order.data(), s.nmp_order.size() * sizeof(s.nmp_order[0]));
        for (const uint16_t id : s.nmp_order)
            if (id < 512)
                key = Mix(key, (uint64_t(id) << 24) | (uint64_t(s.nmp_reward[id]) << 16) | s.nmp_flags[id]);
    }
    if (o_nd.key == key)
        return;
    const Out was = o_nd;
    o_nd.Clear();
    o_nd.key = key;
    Out& o = o_nd;
    o.I("nd.on", on ? 1 : 0);
    o.I("nd.in", on ? 1 : 0);
    o.I("nd.visit", morning.visit);
    if (!on)
        return;
    const bool de = lang == static_cast<int>(Lang::EUde);
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const Ymd g = CivilFromDays(today);
    o.T("txt.nd.sub", "5:00 AM");
    o.T("txt.nd.hi", "Good morning!");
    o.T("txt.nd.hi2", std::string{"It's "} + WdFull[Weekday(today)] + ", " + MonFull[g.m - 1] + " " + std::to_string(g.d));
    o.I("nd.g2", 1);
    struct Row {
        std::string icon, l1, l2;
    };
    std::vector<Row> rows;
    struct Soon {
        int64_t day;
        std::string icon, l1, l2;
    };
    std::vector<Row> now;
    std::vector<Soon> soon;
    const std::string npc = std::string{Key} + "icon/npc/";
    const std::string turnip = std::string{Key} + "icon/item/7734?s=96&trim=1";
    if (visit::Here("boc", Weekday(today), s.h) && s.kabu_sun > 0)
        rows.push_back({std::string{Key} + "icon/item/7734?s=80&trim=1", Msg("String/Npc/STR_SNpcName", "boc", "Daisy Mae") + ": " +
                                              std::to_string(s.kabu_sun) + " till noon",
                        "Turnips for the week, around the island"});
    if (visit::Here("boc", Weekday(today), s.h) && s.kabu_sun > 0)
        now.push_back({npc + "boc?s=96", Num(s.kabu_sun) + (de ? " Sternis" : " Bells"),
                       de ? "Rüben von " + Msg("String/Npc/STR_SNpcName", "boc", "Daisy Mae")
                          : Msg("String/Npc/STR_SNpcName", "boc", "Daisy Mae") + "'s turnips"});
    // WHY: the save holds the week's turnip prices from Sunday
    if (const int64_t v = TurnipPrice(s); v > 0) {
        const bool early = facts::TurnipHalf(Weekday(today), s.h) % 2 == 0;
        rows.push_back({std::string{Key} + "icon/item/7734?s=80&trim=1",
                        "Turnips sell for " + Num(v) + (early ? " this morning" : " this afternoon"),
                        early ? "At Nook's Cranny, until noon" : "At Nook's Cranny"});
        now.push_back({turnip, Num(v) + (de ? " Sternis" : " Bells"),
                       early ? (de ? "Rübenpreis vormittags" : "Turnips this morning")
                             : (de ? "Rübenpreis nachmittags" : "Turnips this afternoon")});
    }
    if (const int k = NextKk(s); k >= 0 && k < 7) {
        rows.push_back({npc + "tkkA?s=80",
                        Msg("String/Npc/STR_SNpcName", "tkkA", "K.K. Slider") + ": " + DLong(today + k),
                        InDays(k, true) + ", on the plaza in the evening"});
        if (k == 0)
            now.push_back({npc + "tkkA?s=96", Msg("String/Npc/STR_SNpcName", "tkkA", "K.K. Slider"),
                           de ? "Heute Abend am Platz" : "On the plaza tonight"});
        else
            soon.push_back({today + k, npc + "tkkA?s=64",
                            Msg("String/Npc/STR_SNpcName", "tkkA", "K.K. Slider")});
    }
    if (s.visitor_ok && s.visitor_today > 0 && !s.visitor_label.empty() && s.visitor_label != "boc" && visit::Here(s.visitor_label, Weekday(today), s.h))
        rows.push_back({npc + s.visitor_label + "?s=80",
                        NpcName(s.visitor_label) + ": " + visit::Today(visit::Of(s.visitor_label).where).en,
                        VisitWhat(s.visitor_label, de)});
    if (s.visitor_ok && s.visitor_today > 0 && !s.visitor_label.empty() && s.visitor_label != "boc" && visit::Here(s.visitor_label, Weekday(today), s.h))
        now.push_back({npc + s.visitor_label + "?s=96",
                       NpcName(s.visitor_label),
                       de ? visit::Today(visit::Of(s.visitor_label).where).de
                          : visit::Today(visit::Of(s.visitor_label).where).en});
    Row later;
    if (const Bcsv* race = cat->Table("NmlNpcRaceParam")) {
        int64_t best = 367;
        std::vector<std::string> who;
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
                        best = d, who.clear();
                    if (d == best)
                        who.push_back(label);
                    break;
                }
            }
        }
        std::vector<std::string> names;
        for (const std::string& label : who)
            names.push_back(cat->VillagerName(l, label));
        const std::string all = NameList(names, de);
        if (!who.empty())
            (best < 8 ? rows.emplace_back() : later) = {npc + who[0] + "?s=80", all + "'s birthday: " + DLong(today + best), InDays(best, true)};
        // WHY: patch_v5rdhome1.py draws a name under a picture of today at 34 px in 360 px and under a date at 26 px in 262 px
        // WHY: today's row holds three pictures: a visitor, the turnips and K.K. keep theirs, so then the pair takes one
        const bool one = DrawnW(widths, all, best ? 26 : 34) <= NameFits(best ? 262 : 360) || (best == 0 && now.size() + who.size() > 3);
        const std::string said = one && names.size() > 1 && DrawnW(widths, all, best ? 26 : 34) > NameFits(best ? 262 : 360) ? names[0] + " +" + std::to_string(names.size() - 1) : all;
        const std::string with = one && who.size() > 1 ? who[1] : std::string{};
        const std::string when = best == 0           ? (de ? "Geburtstag heute" : "Birthday today")
                                 : best == 1         ? (de ? "Geburtstag morgen" : "Birthday tomorrow")
                                 : de || best >= 100 ? (de ? "Geburtstag" : "Birthday")
                                                     : "Birthday " + InDays(best, false);
        for (size_t i = 0; i < (one ? std::min<size_t>(who.size(), 1) : who.size()); ++i)
            if (best == 0)
                now.insert(now.begin() + static_cast<ptrdiff_t>(i), {FacePic(who[i], 96, with), one ? said : names[i], when});
            else
                soon.push_back({today + best, FacePic(who[i], 64, with), one ? said : names[i], when});
    }
    {
        int64_t xe = -1, r2s = -1, r2e = -1;
        const bool festive = FestiveDays(s, xe, r2s, r2e);
        const cal::Tongue t = de ? cal::Tongue::De : cal::Tongue::En;
        const cal::DaySign tree = cal::SignOf("Ornaments", t), eve = cal::SignOf("XmasEve", t);
        if (festive && today >= r2s - 14 && today < r2s) {
            rows.push_back({std::string{Key} + tree.pic + "?s=56", tree.name + " from " + DLong(r2s),
                            InDays(r2s - today, true) + "  \xC2\xB7  " + eve.name + " is " + DLong(xe)});
            soon.push_back({r2s, std::string{Key} + tree.pic + "?s=56", tree.name});
        }
        if (festive && xe >= today && xe - today <= 30)
            soon.push_back({xe, std::string{Key} + eve.pic + "?s=56", eve.name});
    }
    {
        const auto w = OwnDay();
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
    if (const facts::Sky sky = facts::Read(WeatherDay(), s.h); sky.now >= 0) {
        static const char* const WordEn[] = {"Clear", "Sunny", "Cloudy", "Overcast", "Rain", "Heavy rain", "Snow", "Heavy snow"};
        static const char* const WordDe[] = {"Klar", "Sonnig", "Wolkig", "Bedeckt", "Regen", "Starkregen", "Schnee", "Starker Schnee"};
        const bool wet = facts::Wet(sky.now), comes = !wet && sky.next >= 0;
        const bool dark = facts::Dark(s.h), snowy = SeasonColumn(s, "Snow") >= 1;
        const facts::Held held = facts::HeldFor(WeatherDay(), s.h);
        const int t = std::clamp(comes ? sky.next_type : facts::SkyWord(sky.now, s.h), 0, 7);
        const auto clock = [de](int h) { return de ? std::to_string(h) + " Uhr" : std::string{Hour12(h)}; };
        const std::string word = (de ? WordDe : WordEn)[t], at = sky.next < 0 ? "" : clock(sky.next);
        const std::string line = comes      ? (de ? "Ab " : "From ") + at
                                 : wet && sky.turn >= 0 && facts::Heavier(sky.turn_type, t) ? (de ? "Stark ab " : "Heavy from ") + clock(sky.turn)
                                 : wet && sky.turn >= 0 ? (de ? "Bis " : "Until ") + clock(sky.turn) + (de ? ", dann leichter" : ", then lighter")
                                 : wet && !at.empty() ? (de ? "Bis " : "Until ") + at
                                 : !wet && sky.fell ? (snowy ? (de ? "Heute kein Schnee mehr" : "No more snow today")
                                                             : (de ? "Heute kein Regen mehr" : "No more rain today"))
                                 : wet || (snowy && held == facts::Held::Day) ? cal::Lasts(de ? cal::Tongue::De : cal::Tongue::En, held)
                                 : snowy       ? (de ? "Heute kein Schnee" : "No snow today")
                                 : !xs.field_ok || chk_field.flowers == 0 ? (de ? "Heute kein Regen" : "No rain today")
                                 : field::Watered(true, chk_field, false) ? (de ? "Blumen sind gegossen" : "Flowers are watered")
                                                                          : (de ? "Blumen gießen" : "Water your flowers");
        const std::string pic = std::string{Key} + "ui/today/wx/" + std::to_string(t), moon = dark ? "&n=1" : "";
        rows.push_back({pic + "?s=48&sky=1" + moon, word, line});
        now.push_back({pic + "?s=96&sky=1" + moon, word, line});
    }
    // WHY: Nook Miles+ tasks are EventFlagsLifeSupportDailyParam; savings interest on the 1st is acnh_facts.h's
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
                        "Interest on " + std::string{MonAp[g.m % 12]} + " 1: " + (facts::Interest(s.bank) < facts::MostInterest ? "about " : "") + Num(facts::Interest(s.bank)) + " Bells",
                        "On your savings of " + Num(s.bank) + ", " + InDays(first - today, false)});
    }
    if (s.bank >= 2000) {
        const int64_t first = DaysFromCivil(g.m == 12 ? g.y + 1 : g.y, g.m % 12 + 1, 1);
        const std::string pays = (de ? "Zinsen " : "Interest ") + Num(facts::Interest(s.bank)), unit = de ? " Sternis" : " Bells";
        constexpr int CellW = 250;
        soon.push_back({first, std::string{Key} + "ui/tex/LBellCounterRT/IconBell^w?w=80&h=80",
                        widths.Measure(pays + unit) * 4 / 10 < CellW ? pays + unit : pays});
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
    // WHY: one form per kind of fact (DESIGN.md, owner 12-15): today's things as big pictures side by side, dated things as a list by date
    if (now.size() > 3)
        now.resize(3);
    std::stable_sort(soon.begin(), soon.end(), [](const Soon& a, const Soon& b) { return a.day < b.day; });
    if (soon.size() > 4)
        soon.resize(4);
    const int tn = static_cast<int>(now.size()), cn = static_cast<int>(soon.size());
    o.I("nd.tn", tn);
    o.I("nd.cn", cn);
    // WHY: patch_r1223fu30.py _one_row draws a single fact as a row, on a card NdRowH lower (nd.hk 10: with dates, 11: without)
    const bool one = tn == 1;
    o.I("nd.hk", one ? (cn > 0 ? 10 : 11) : (tn > 0 ? 5 : 0) + cn);
    o.I("nd.cy", one ? NdRowH : tn > 0 ? 0 : NdTodayH);
    o.I("nd.one.on", one ? 1 : 0);
    if (one) {
        const int text = std::max(widths.Measure(now[0].l1) * 7 / 10, widths.Measure(now[0].l2) * 4 / 10);
        o.I("nd.one.x", (NdRowRoom - NdRowText - std::min(text, NdRowRoom - NdRowText)) / 2);
        o.T("nd.one.icon", now[0].icon);
        o.T("txt.nd.one.l1", now[0].l1);
        o.T("txt.nd.one.l2", now[0].l2);
    } else {
        o.KeepRow(was, "nd.one.");
        o.KeepRow(was, "txt.nd.one.");
    }
    const auto tiles = [&](const std::string& pre, int max, const std::vector<std::string>& things) {
        const auto at = [](const auto& list, const std::string& n) {
            const auto e = std::find_if(list.begin(), list.end(), [&](const auto& x) { return x.first == n; });
            return e == list.end() ? decltype(e->second){} : e->second;
        };
        std::vector<int> thing(static_cast<size_t>(max), -1);
        std::vector<bool> up(static_cast<size_t>(max)), placed(things.size());
        const auto place = [&](const auto& fits) {
            for (size_t i = 0; i < things.size(); ++i)
                for (int k = 0; k < max && !placed[i]; ++k)
                    if (thing[k] < 0 && fits(k, things[i]))
                        thing[k] = static_cast<int>(i), placed[i] = true;
        };
        for (int k = 0; k < max; ++k)
            up[k] = at(was.ints, pre + std::to_string(k) + ".on") == 1;
        place([&](int k, const std::string& t) {
            const std::string p = pre + std::to_string(k) + ".";
            return up[k] && at(was.texts, p + "icon") + at(was.texts, "txt." + p + "day") == t;
        });
        place([&](int k, const std::string&) { return !up[k]; });
        place([](int, const std::string&) { return true; });
        return thing;
    };
    std::vector<std::string> facts, dates;
    for (int k = 0; k < tn && !one; ++k)
        facts.push_back(now[k].icon);
    for (const Soon& x : soon)
        dates.push_back(x.icon + std::to_string(CivilFromDays(x.day).d));
    const std::vector<int> fact = tiles("nd.t", 3, facts), date = tiles("nd.c", 4, dates);
    for (int t = 0; t < 3; ++t) {
        const std::string p = "nd.t" + std::to_string(t) + ".";
        const int k = fact[t];
        o.I(p + "on", k >= 0 ? 1 : 0);
        if (k < 0) {
            o.KeepRow(was, p);
            o.KeepRow(was, "txt." + p);
            continue;
        }
        o.I(p + "x", NdColX(k, tn));
        o.T(p + "icon", now[k].icon);
        o.T("txt." + p + "l1", now[k].l1);
        o.T("txt." + p + "l2", now[k].l2);
    }
    for (int t = 0; t < 4; ++t) {
        const std::string p = "nd.c" + std::to_string(t) + ".";
        const int k = date[t];
        o.I(p + "on", k >= 0 ? 1 : 0);
        if (k < 0) {
            o.KeepRow(was, p);
            o.KeepRow(was, "txt." + p);
            continue;
        }
        const Ymd d = CivilFromDays(soon[k].day);
        o.I(p + "x", NdColX(k, cn));
        o.T(p + "icon", soon[k].icon);
        o.T("txt." + p + "mon", MonAp[d.m - 1]);
        o.T("txt." + p + "day", std::to_string(d.d));
        o.T("txt." + p + "l1", soon[k].l1);
        o.T("txt." + p + "l2", soon[k].l2.empty() ? InDays(soon[k].day - today, true, de) : soon[k].l2);
    }
}

// WHY: MsgWinNotice_In: 18 frames of 1/30 s, scale 0.714 to 1 over f0-f8, 1.01 over f9-f13; a card over 60% of the screen does not scale because a partial redraw needs a dirty box of 60% or less (MOTION-LIMITS.md)
void Publisher::NewDayMotion() {
    static constexpr int16_t Scale[18] = {714, 726, 759, 804, 857, 910, 955, 988, 1000,
                                          1010, 1010, 1010, 1010, 1010, 1000, 1000, 1000, 1000};
    const uint64_t now = live::NowMs();
    if (nd_show && (!nd_was || morning.visit != nd_mvisit))
        nd_t0 = now, nd_mvisit = morning.visit;
    nd_was = nd_show;
    const uint64_t f = nd_show ? (now - nd_t0) * 30 / 1000 : 18;
    const int sc = f < 18 && nd_rows <= 3 ? Scale[f] : 1000;
    o_ndm.Clear();
    o_ndm.I("nd.s", sc);
    o_ndm.I("nd.ds", sc - 1000);
}

}
