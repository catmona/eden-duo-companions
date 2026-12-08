// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing: the Today page (acnh_publish.h): passport, Nook Miles+, turnips,
// weather, special visitors.

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_lang.h"
#include "acnh_lang_grammar.h"
#include "acnh_map.h"
#include "acnh_msbt.h"
#include "acnh_nm_short.h"
#include "acnh_romfs.h"

namespace acnh {
using namespace pub;

// ---- today page ------------------------------------------------------------------------------
// checklist slice 4: the chk.ms time an auto item turned done (0 -> 1 while published); an item
// first seen done, or not done, gets NoPopMs so the page's age is huge and nothing pops
constexpr int64_t NoPopMs = -1000000000;
int64_t Publisher::ChkAutoMs(const std::string& key, bool on) {
    auto [it, fresh] = chk_auto.try_emplace(key, ChkAuto{on, NoPopMs});
    if (!fresh && on && !it->second.on)
        it->second.ms = static_cast<int64_t>(live::NowMs() % 100000000ULL);
    else if (!on)
        it->second.ms = NoPopMs;
    it->second.on = on;
    return it->second.ms;
}

namespace {
/// Who the "Drop by" card can tick: the player flag(s) the game sets on the day of the talk (for
/// Brewster the coffee, for Kapp'n the tour, for Katrina the fortune). The longer label first.
struct DropFlag {
    std::string_view label;
    const char* flag;
    const char* other = nullptr;
};
constexpr DropFlag DropFlags[] = {
    {"pge", "DrinkCoffeeToday", "PgeCoffeeTodayFlag"},
    {"kpp", "KppTakeTourTodayFlag"},
    {"bpt", "Bpt_FinishFortune_Today"},
    {"hgs", "HgsTalkTodayFlag"},
    {"fox", "FoxTalkTodayFlag"},
    {"cml", "RollanTalkTodayFlag"},
    {"slo", "SloTalkedToday"},
    {"skk", "SkkTalkTodayFlag", "SkkPurchaseToday"},
    {"ows", "OwsTalkedToday"},
    {"boc", "KaburibaTalkTodayFlag"},
    {"hgh", "KinuyoTalkTodayFlag"},
    {"chy", "ChyDaily_TalkFirstDay"},
    {"bey", "BeyDaily_TalkFirstDay"},
    {"tkk", "TkkTalkToday"},
    {"spn", "SpnTalkAtHomelandToday"},
    {"gst", "GstQuestStartFlag", "GstQuestClearFlag"},
    {"gulB", "GulBQuestStartFlag", "GulBQuestFinishFlag"},
    {"gul", "JohnnyQuestStartFlag", "JohnnyQuestFinishFlag"},
};
constexpr size_t DropPlaces = 4; ///< the first rows live here: ExtraSnapshot::Place order
} // namespace

uint32_t Publisher::DropMask(const live::LiveSnapshot& s) {
    uint32_t m = 0;
    for (size_t k = 0; k < std::size(DropFlags); ++k)
        if (PlayerFlag(s, DropFlags[k].flag) > 0 ||
            (DropFlags[k].other && PlayerFlag(s, DropFlags[k].other) > 0))
            m |= 1u << k;
    return m;
}

void Publisher::UpdateDaily(const live::LiveSnapshot& s) {
    const int64_t gd = s.clock_ok ? pub::GameDay(s) : 0;
    uint64_t save = s.save_ok ? s.main_dat : 0;
    if (save) // another island never ticks a row of this one
        save = MixBytes(save, s.island_name.data(), s.island_name.size() * sizeof(char16_t)) | 1;
    const bool fresh = xs.field_ok && xs.field_rev != chk_field_rev;
    if (fresh) {
        chk_field_rev = xs.field_rev;
        chk_field = {};
        field::Scan(xs.field.data(), xs.field.size(), true, chk_field);
    }
    const bool gyro = chk_gyro.Update(gd, save, fresh, chk_field.gyroids);
    chk_rows.clear();
    const auto add = [&](const std::string& k, bool on) { chk_rows.emplace_back(k, gd > 0 && on); };
    const auto run = [&](const char* k, int n, bool ok, int done) {
        for (int i = 0; i < n; ++i)
            add(k + std::to_string(i), ok && done > i);
    };
    using D = live::ExtraSnapshot;
    const auto& w = fw.Counts();
    run("fos", 4, w.ok_fossils, w.fossils);
    add("gyro", gyro);
    add("tree", w.ok_spot && w.spot > 0);
    run("rock", 5, w.ok_rocks, w.rocks - w.money); // the money rock has its own badge
    add("money", (w.ok_rocks && w.money) || xs.daily[D::Money] > 0);
    run("furn", 2, w.ok_trees, w.trees);
    run("nest", 5, w.ok_nests, w.nests);
    add("bottle", xs.daily[D::BottleGot] > 0);
    // a crafting resident gave this player its recipe (or material) today: the game's own flag in
    // that resident's memory (EventFlagsNpcMemoryParam 60 GotRecipeorMaterial, cleared at the day
    // roll), never inferred from the recipe count, which bottles and balloons raise too
    add("diy", xs.recipes > 0);
    add("balloon", xs.daily[D::Balloon] > 0);
    add("gul", PlayerFlag(s, "JohnnyQuestFinishFlag") > 0); // v5 Home's Around the island: Gulliver helped
    add("react", xs.daily[D::React] > 0);
    add("stop", xs.daily[D::Stop] > 0);
    add("kicks", xs.daily[D::KicksTalk] > 0 || xs.daily[D::KicksBuy] > 0);
    // rain waters every flower; the pattern belongs to the game day, snow does not count
    bool rained = false;
    if (gd > 0 && services.catalog && s.weather_today >= 0 && SeasonColumn(s, "Snow") < 1) {
        const auto hours = services.catalog->WeatherHours(s.weather_today);
        for (int k = 0; hours.size() == 24 && k <= (s.h + 19) % 24; ++k) {
            const int t = hours[static_cast<size_t>((5 + k) % 24)];
            rained = rained || t == 4 || t == 5;
        }
    }
    add("water", field::Watered(xs.field_ok, chk_field, rained));
    add("star", PlayerFlag(s, "PrayStarToday") > 0);
    add("trip", PlayerFlag(s, "KppTakeTourTodayFlag") > 0 || PlayerFlag(s, "DodSingleFlightToday") > 0);
}

void Publisher::BuildToday(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    uint64_t key = Mix(0x70d, static_cast<uint64_t>(lang + 1));
    key = MixBytes(key, s.nmp_flags.data(), sizeof(s.nmp_flags));
    key = MixBytes(key, s.nmp_order.data(), s.nmp_order.size() * 2);
    key = MixBytes(key, s.nmp_reward.data(), s.nmp_reward.size());
    key = MixBytes(key, s.kabu.data(), sizeof(s.kabu));
    key = Mix(key, (uint64_t(s.kabu_sun) << 32) | static_cast<uint32_t>(s.weather_today + 1));
    key = Mix(key, (uint64_t(s.y) << 32) | (uint64_t(s.mo) << 24) | (uint64_t(s.d) << 16) |
                       uint64_t(s.h));
    key = Mix(key, (uint64_t(s.birth_m) << 24) | (uint64_t(s.birth_d) << 16) | s.fruit);
    for (const auto& c : s.caught) // month card: uncaught critters first
        key = MixBytes(key, c.data(), c.size() * sizeof(c[0]));
    key = MixBytes(key, s.player_name.data(), s.player_name.size() * sizeof(char16_t));
    key = Mix(key, (uint64_t(s.reg_y) << 16) | (uint64_t(s.reg_m) << 8) | s.reg_d);
    for (const auto& r : s.residents)
        key = Mix(key, (uint64_t(r.present) << 24) | (uint64_t(r.species) << 8) | r.variant);
    key = Mix(key, static_cast<uint64_t>(s.miles + 2));
    key = Mix(key, (uint64_t(s.visitor_ok) << 40) | (uint64_t(s.visitor_today + 1) << 8) |
                       uint64_t(s.visitor_wday + 1));
    key = MixStr(key, s.visitor_label);
    key = MixBytes(key, xs.bonus_v.data(), xs.bonus_v.size());
    key = Mix(key, (uint64_t(xs.nmp_ok) << 40) | static_cast<uint32_t>(xs.five_quest + 1));
    for (const auto& v : xs.visitors)
        key = MixStr(key, v);
    key = Mix(key, static_cast<uint64_t>(xs.kk_ok));
    key = MixBytes(key, xs.kk_land.data(), xs.kk_land.size() * 2);
    key = MixBytes(key, xs.kk_temp.data(), xs.kk_temp.size() * 2);
    for (const auto& p : xs.kk_players)
        key = Mix(key, (uint64_t(p.count + 1) << 40) | (uint64_t(p.y) << 16) |
                           (uint64_t(p.m) << 8) | uint64_t(p.d));
    key = Mix(key, (uint64_t(xs.visitors_ok) << 8) | static_cast<uint64_t>(s.h));
    key = Mix(key, static_cast<uint64_t>(s.hemi + 2));
    for (const auto& r : chk_rows)
        key = Mix(key, static_cast<uint64_t>(r.second) + 1);
    const uint32_t drop_mask = DropMask(s);
    key = Mix(key, drop_mask + 1ull);
    for (const int p : xs.place)
        key = Mix(key, static_cast<uint64_t>(p + 2));
    for (const int t : xs.talked)
        key = Mix(key, static_cast<uint64_t>(t + 2));
    key = Mix(key, (uint64_t(xs.field_ok) << 40) | (uint64_t(chk_field.flowers) << 20) |
                       uint64_t(chk_field.watered));
    if (o_today.key == key)
        return;
    o_today.Clear();
    o_today.key = key;
    if (!cat || !s.personal_ok)
        return;
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    char lab[16];
    // weather now (WeatherNow = the game's GetWeatherType). The game shows no weather icon on its
    // HUD or phone; its weather symbols are the TV forecast programme's (sun, cloud, umbrella,
    // snowman), 36 px sprites, too small for this disc: the symbol
    // is drawn (acnh_ui_day.cpp), keyed by the type and day or night (6 AM to 7 PM). Without a type the
    // pattern's HHP time-editor icon stays the fallback.
    {
        const int wt = WeatherNow(s);
        if (wt >= 0)
            o_today.T("wx.icon", std::string{Key} + "ui/today/wx/" + std::to_string(wt) + "?s=136&sky=1" +
                                     (s.h < 6 || s.h >= 19 ? "&n=1" : ""));
        else if (s.weather_today >= 0)
            o_today.T("wx.icon", std::string{Key} + "ui/today/weather/" +
                                     std::to_string(s.weather_today) + "?s=136");
    }
    if (s.birth_m >= 1 && s.birth_m <= 12 && s.birth_d >= 1) {
        const std::string md =
            "?m=" + std::to_string(s.birth_m) + "&d=" + std::to_string(s.birth_d);
        o_today.T("pass.card", std::string{Key} + "ui/today/passport" + md + "&w=588&h=238"); // T9d grid card
        o_today.T("pass.sign", std::string{Key} + "ui/today/sign" + md + "&s=34");
        std::snprintf(lab, sizeof lab, "%03d", s.birth_m);
        std::string born = DateMsg("LayoutMsg/MenuProfile", "0201", 0, s.birth_m, s.birth_d);
        // the line holds 314 px at text_scale 4: a longer one ("Geburtstag: 20. Dezember") keeps the
        // date alone, the birthday sign stands in front of it
        if (const size_t c = born.find(": "); c != std::string::npos && widths.Measure(born) * 2 / 5 > 296)
            born.erase(0, c + 2);
        o_today.T("pass.born.txt", born);
        o_today.I("pass.born.txt.w", widths.Measure(born));
    }
    if (s.fruit != 0xFFFE)
        o_today.T("pass.fruit",
                  std::string{Key} + "ui/today/fruit/" + std::to_string(s.fruit) + "?s=34");
    if (s.reg_m >= 1 && s.reg_m <= 12) {
        std::string reg = DateMsg("LayoutMsg/MenuProfile", "0401", s.reg_y, s.reg_m, s.reg_d);
        // the line holds 314 px at text_scale 4: German drops its words ("Reg. 24. November 2026"), and a
        // line still too wide takes the short month ("Reg. Nov. 24th, 2026")
        if (reg.rfind("Ausgestellt", 0) == 0 || reg.rfind("Reg. am ", 0) == 0)
            if (const size_t c = reg.find_first_of("0123456789"); c != std::string::npos)
                reg = "Reg. " + reg.substr(c);
        if (widths.Measure(reg) * 2 / 5 > 296) {
            std::snprintf(lab, sizeof lab, "%04d", 200 + s.reg_m);
            const std::string sh = Msg("LayoutMsg/MenuBookDetail", lab, std::string{MonthShort[s.reg_m - 1]} + ".");
            const size_t at = reg.find(sh.substr(0, sh.find('.')));
            if (const size_t end = reg.find_first_of(" ,", at); at != std::string::npos && end != std::string::npos)
                reg.replace(at, end - at, sh);
        }
        o_today.T("pass.reg.txt", reg);
    }
    if (s.miles >= 0) { // T9d: .w = the icon sits 8 px left of the number (x_bind)
        o_today.T("miles.txt", Num(s.miles));
        o_today.I("miles.txt.w", widths.Measure(Num(s.miles)));
    }
    // Nook Miles+ (EventFlagsLifeSupportDailyParam row of each entry)
    const Bcsv* nmp = cat->Table("EventFlagsLifeSupportDailyParam");
    int n = 0, nmp_done = 0;
    if (nmp) {
        for (const uint16_t id : s.nmp_order) {
            if (n >= 5)
                break;
            for (size_t r = 0; r < nmp->Rows(); ++r) {
                if (nmp->U(r, Bcsv::Key("UniqueID", "u16")) != id)
                    continue;
                const uint32_t goal = nmp->U(r, Bcsv::Key("MaxValue", "u16"));
                const uint32_t ms = nmp->U(r, Bcsv::Key("MsID", "u16"));
                const uint32_t reward = nmp->U(r, Bcsv::Key("Reward", "u16"));
                const uint32_t prog = std::min<uint32_t>(s.nmp_flags[id], goal);
                // claimed (RewardDaily: miles paid) or complete (FlagsDaily == MaxValue,
                // 0x269b1b0); x5 = IsFivePoint 0x269f560: BonusDaily && (BonusVDaily || player flag
                // DailyQuestFivePointQuest == uid), else x2 = BonusDaily (IsBonus 0x269f320); the
                // miles paid are Reward x5 / x2 / x1 (0x26a06cc) -- LIVE: the app's red x5 burst on
                // slot 0 with flag 743 == its uid, orange x2 on the others
                const bool done = s.nmp_reward[id] || prog >= goal;
                const bool five =
                    s.nmp_bonus[id] && xs.nmp_ok && (xs.bonus_v[id] || xs.five_quest == id);
                const bool bonus = s.nmp_bonus[id] && !five;
                const std::string p = "nmp." + std::to_string(n) + ".";
                std::snprintf(lab, sizeof lab, "%03u", ms);
                // "Catch an Olive Flounder": the title's {125} tag inserts ItemNameUniqueID's name
                // through the game's article / case / capitalisation tags (acnh_lang_grammar.h)
                const uint32_t item = nmp->U(r, Bcsv::Key("ItemNameUniqueID", "u16"));
                std::string title;
                if (item != 0xFFFE && item != 0xFFFF)
                    title =
                        ComposeItemMessage(*cat, l, "System/NookMilage/NookMilagePlus_Title", lab,
                                           static_cast<uint16_t>(item), 1, s.case_table.get());
                if (title.empty())
                    title = Msg("System/NookMilage/NookMilagePlus_Title", lab);
                // FIX-home 2 (titles in full, never shrunk): the title's room up to the miles (26 px = 0.4 x the
                // scale-10 width; the ticket and gaps 38, the label's 244 cap)
                const double room1 = std::min(244.0, 316.0 - widths.Measure(Num(reward)) * 0.4 - 38.0);
                // nmshort (owner, Dec 7 10:40 PM: "shortened to 1 line not ever two"): widths with the runtime's 6 %
                // on top; a title wider than one line at 26 px takes its short title (acnh_nm_short.h, in the game's
                // own words); a title with an item name ("Catch an Olive Flounder") first drops the article / gender
                // words, the closing "." / "!" and the CJK "campaign" word, then (bare name) the verb
                const auto w26 = [&](const std::string& t) { return widths.Measure(t) * 0.4 * 1.06; };
                const auto w20 = [&](const std::string& t) { return widths.Measure(t) * 0.3 * 1.06; };
                if (w26(title) > room1) {
                    const std::string full = title;
                    if (item != 0xFFFE && item != 0xFFFF) {
                        const auto m = cat->Message(l, "System/NookMilage/NookMilagePlus_Title");
                        const std::u16string* raw = m ? m->Raw(lab) : nullptr;
                        if (raw) {
                            const auto articles = cat->Message(l, "String/STR_Article");
                            const ItemNameRaw name = FindItemNameRaw(*cat, l, static_cast<uint16_t>(item));
                            const auto compose = [&](const std::u16string& msg) {
                                return ComposeItemMessage(l, msg, name, 1, articles.get(), s.case_table.get());
                            };
                            const std::string bare = compose(NmShortItemMessage(*raw, false));
                            const std::string only = compose(NmShortItemMessage(*raw, true));
                            if (!bare.empty() && w26(bare) <= room1)
                                title = bare;
                            else if (w20(full) <= room1 + 12.0)
                                title = full;
                            else if (!bare.empty() && w20(bare) <= room1 + 12.0)
                                title = bare;
                            else if (!only.empty() && w26(only) <= room1)
                                title = only;
                            else if (!only.empty() && w20(only) <= room1 + 12.0)
                                title = only;
                        }
                    } else if (const std::string_view sh = NmShortTitle(title); !sh.empty()) {
                        title = std::string(sh);
                    }
                }
                o_today.T(p + "title", title);
                // two lines of 228 px at text_scale 4, else this title takes the smaller step
                std::string line;
                int lines = 1;
                for (size_t a = 0; a < title.size();) {
                    const size_t b = std::min(title.find(' ', a), title.size());
                    const std::string word = title.substr(a, b - a);
                    const std::string next = line.empty() ? word : line + " " + word;
                    const bool over = !line.empty() && widths.Measure(next) * 0.4 > 228;
                    lines += over;
                    line = over ? word : next;
                    a = b + 1;
                }
                o_today.I(p + "small", lines > 2);
                const std::string prog_txt = std::to_string(prog) + "/" + std::to_string(goal); // no commas: "4840/5000" fits its cell
                o_today.T(p + "prog.txt", prog_txt);
                // v5 Home's Nook Miles+ rows: the progress bar (0..1000) and the game's x2 bonus tab
                o_today.I(p + "pct", goal ? int64_t(prog) * 1000 / goal : 0);
                o_today.I(p + "x2", (bonus || five) ? 1 : 0);
                // v5 Home (pilot3 home.py miles5): the count under the miles, "37 %" for goals of 100 and more,
                // else "3 / 5"; bar = which of the 4 bar widgets draws (x2 tab: shorter; done: 9a8a5a)
                const std::string o_today_cnt = goal >= 100 ? std::to_string(int64_t(prog) * 100 / goal) + " %"
                                                            : std::to_string(prog) + " / " + std::to_string(goal);
                o_today.T(p + "cnt", o_today_cnt);
                // a title still wider than one line at 26 px takes the 20 px line (home8, below); only a title too
                // wide for that too (a few long bug / fish names) runs on to a second line in place of the bar
                // (bar + 4); words split greedily, line 1 up to the miles
                const bool two_lines = w26(title) > room1;
                // ans1 (owner 16): line 2 sits in the bar's place, up to the count (190 px with the x2 tab, else 240).
                // A title whose second line is wider than that at 26 px (scale 4, factor 0.4) drops ONE text step to
                // 20 px (scale 3, factor 0.3) and still takes two lines: bar + 8 draws l1 / l2 at the small size
                const double room2 = (bonus || five) ? 190.0 : 240.0;
                // pieces of the title (ans3r2): words split at spaces, every CJK character its own piece (no spaces in
                // Japanese, Chinese, Korean titles), with hyphens = true also after a '-' ("Group-" / "Stretching");
                // glue = no space before the piece, so it joins the line without one
                struct Piece {
                    std::string text;
                    bool glue;
                };
                auto pieces = [&](bool hyphens) {
                    std::vector<Piece> v;
                    std::string cur;
                    bool cur_glue = false;
                    auto flush = [&] {
                        if (!cur.empty())
                            v.push_back({cur, cur_glue});
                        cur.clear();
                    };
                    for (size_t i = 0; i < title.size();) {
                        const unsigned char c = static_cast<unsigned char>(title[i]);
                        const size_t n = std::min<size_t>(c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4, title.size() - i);
                        const std::string ch = title.substr(i, n);
                        const bool glued = i > 0 && title[i - 1] != ' ';
                        const uint32_t cp = n == 3 ? ((c & 0x0Fu) << 12) | ((static_cast<unsigned char>(title[i + 1]) & 0x3Fu) << 6) |
                                                         (static_cast<unsigned char>(title[i + 2]) & 0x3Fu)
                                                   : n == 4 ? 0x10000u : 0u;
                        if (ch == " ") {
                            flush();
                        } else if (n >= 3 && cp >= 0x2E80 && !(cp >= 0xE000 && cp <= 0xF8FF)) {
                            flush();
                            v.push_back({ch, glued});
                        } else {
                            if (cur.empty())
                                cur_glue = glued;
                            cur += ch;
                            if (hyphens && ch == "-" && i + 1 < title.size() && title[i + 1] != ' ')
                                flush();
                        }
                        i += n;
                    }
                    flush();
                    return v;
                };
                auto split = [&](double f, bool hyphens, std::string& l1, std::string& rest, double slack = 0.0) {
                    l1.clear();
                    rest.clear();
                    for (const Piece& pc : pieces(hyphens)) {
                        const std::string& cur = rest.empty() ? l1 : rest;
                        const std::string sep = (cur.empty() || pc.glue) ? "" : " ";
                        const std::string next = l1 + sep + pc.text;
                        if (rest.empty() && (l1.empty() || widths.Measure(next) * f <= room1 + slack))
                            l1 = next;
                        else
                            rest += sep + pc.text;
                    }
                };
                bool small_step = false, wide = false, cnt_hidden = false;
                // home8 (owner, Dec 7 10:45 PM: "1 line not ever two"): a title too wide at 26 px first tries ONE line at
                // 20 px (scale 3, factor 0.3, the runtime's 6 % on top) from x RX + 78 (12 px further left) up to 6 px
                // before the miles' ticket (room1 + 12): bar 24 + k, the title itself (patch_v5home8.py). Only a title
                // still wider than that keeps the two-line tiers below
                const bool one_small = two_lines && w20(title) <= room1 + 12.0;
                if (two_lines && !one_small) {
                    std::string l1, rest;
                    split(0.4, false, l1, rest);
                    // a first word wider than line 1 (Russian "Индивидуализируй") also takes the step down
                    if (widths.Measure(rest) * 0.4 > room2 || widths.Measure(l1) * 0.4 > room1 + 0.5) {
                        small_step = true;
                        split(0.3, false, l1, rest);
                        if (widths.Measure(rest) * 0.3 > room2) {
                            std::string h1, h2;
                            split(0.3, true, h1, h2); // a hyphen break may balance the two lines
                            if (widths.Measure(h2) * 0.3 < widths.Measure(rest) * 0.3) {
                                l1 = h1;
                                rest = h2;
                            }
                        }
                    }
                    // ans3 / ans3r2 (owner 17, Dec 7): a second line that is still too wide at the small step takes the
                    // wide tier (bar 16 + k, patch_v5ans3r2.py): both lines start 12 px further left (x RX + 78, 4 px from
                    // the disc) and line 1 may run 10 px past its room as before (+ the 12). Line 2 first runs on up to the
                    // count (room: 316 + 12 less the count's width, at least 48, and 4 of air, less the x2 tab's 38 moved 12
                    // right to hang near the card edge); if it is still too wide the count gives its room up (cnt_hidden,
                    // bar + 4; the tab, when shown, still takes 30)
                    if (small_step && widths.Measure(rest) * 0.3 > room2) {
                        constexpr double kShift = 12.0;
                        // ans3r3: on a wide row the x2 tab hangs kTabShift px right of its plain place (28: it overhangs
                        // the card's edge by 10 px, like the game's corner tab), so it keeps only 14 px of line 2's room
                        // (42 - kTabShift) and the count sits 50 - kTabShift left of the edge
                        constexpr double kTabShift = 28.0;
                        const bool tab = bonus || five;
                        const double cw = widths.Measure(o_today_cnt) * 0.3;
                        const double room2s = 316.0 + kShift - (cw > 48.0 ? cw : 48.0) - 4.0 - (tab ? 50.0 - kTabShift : 0.0);
                        const double room2h = 316.0 + kShift - (tab ? 42.0 - kTabShift : 4.0);
                        std::string w1, w2;
                        bool fits = false, hid = false;
                        for (const bool h : {false, true}) {
                            for (const double extra : {kShift, kShift + 10.0}) {
                                split(0.3, false, w1, w2, extra);
                                if (widths.Measure(w2) * 0.3 <= (h ? room2h : room2s)) {
                                    fits = true;
                                    hid = h;
                                    break;
                                }
                            }
                            if (fits)
                                break;
                        }
                        if (fits || widths.Measure(w2) < widths.Measure(rest)) {
                            l1 = w1;
                            rest = w2;
                            wide = true;
                            cnt_hidden = fits ? hid : true;
                        }
                    }
                    o_today.T(p + "l1", l1);
                    o_today.T(p + "l2", rest);
                }
                o_today.I(p + "bar", ((bonus || five) ? 2 : 0) + (prog >= goal ? 1 : 0) +
                                         (one_small ? 24 : wide ? 16 + (cnt_hidden ? 4 : 0) : (two_lines ? 4 : 0) + (small_step ? 8 : 0)));
                // ans3r2: the x2 tab sits 12 px nearer the card edge on a wide-tier row (x2w), the count drops out when
                // line 2 takes its room (cnth), and the plain tab (x2n) hides then
                o_today.I(p + "x2n", ((bonus || five) && !wide) ? 1 : 0);
                o_today.I(p + "x2w", ((bonus || five) && wide) ? 1 : 0);
                o_today.I(p + "cnth", cnt_hidden ? 1 : 0);
                o_today.I(p + "cntx", (bonus || five) ? (wide ? 22 : 50) : 0); // the count sits this far left of the card edge (wide: tab hung 28 right, 50 - 28)
                // checklist judge fix 3: the count pill sizes from its text (text_scale 4 = 0.4 x
                // the scale-10 width) with 16 px each side, never under the T9d 110 nor past the
                // 220 card's 10 px rims ("5000/5000")
                const int pill_w = std::clamp(
                    static_cast<int>(std::lround(widths.Measure(prog_txt) * 0.4)) + 32, 110, 200);
                o_today.I(p + "miles", reward);
                o_today.T(p + "miles.txt", Num(reward)); // v5 Home: the row's reward at its right
                o_today.I(p + "miles.w", widths.Measure(Num(reward))); // its scale-10 width: the ticket sits left of it
                o_today.I(p + "x5", five);
                o_today.I(p + "done", done); // checklist auto tick (piece 2)
                // slice 4: the auto-tick pop and the "+150" that rises over the badge
                o_today.I(p + "dms", ChkAutoMs("nmp" + std::to_string(id), done));
                o_today.T(p + "plus", "+" + Num(reward * (five ? 5 : bonus ? 2 : 1)));
                nmp_done += done ? 1 : 0;
                o_today.T(p + "pic", std::string{Key} + "ui/today/questpic/" + std::to_string(id) +
                                         "?d=62"); // checklist badge picture
                o_today.T(p + "card", std::string{Key} + "ui/today/quest/" + std::to_string(id) +
                                          "?w=220" + (done ? "&done=1" : "") +
                                          (bonus ? "&bonus=1" : "") + (five ? "&five=1" : "") +
                                          "&pw=" + std::to_string(pill_w) +
                                          (done             ? "&p=20"
                                           : !prog || !goal
                                               ? ""
                                               : "&p=" + std::to_string(prog * 20 / goal)));
                ++n;
                break;
            }
        }
    }
    o_today.I("nmp.n", n);
    // the x5 burst itself (LPointBtn_BonusType frame 1: PointBonusBase01^s x1.4 #ff2411, the text
    // #ffe647 baked in): acnh_ui_pages.cpp FiveBadge, drawn by the page over the card's corner
    o_today.T("nmp.x5.img", std::string{Key} + "ui/today/five?w=220");
    // turnips: Sunday buy price + this week's half-days up to now (ShopKabuka[2..13] = Mon AM ..
    // Sat PM; index 0 = Sunday AM: LEAD); later half-days unknown (-1), no spoilers
    o_today.I("kabu.sun", s.kabu_sun);
    // the game day runs from 5:00 AM: before that the half-day is still the evening before
    const int gwd = s.h <= 4 ? (s.wday + 6) % 7 : s.wday;
    const int now = s.clock_ok && gwd >= 1 ? (gwd - 1) * 2 + (s.h >= 12 || s.h <= 4 ? 1 : 0) : -1;
    o_today.I("kabu.now", now);
    double vmax = s.kabu_sun;
    for (int i = 0; i < 12; ++i)
        if (i <= now)
            vmax = std::max(vmax, 1.0 * s.kabu[i + 2]);
    if (vmax <= 0)
        vmax = 1;
    constexpr double Chh = 126; // chart height (the manifest's bars are 126 tall), 14 at least
    o_today.I("kabu.vmax", std::lround(vmax));
    const auto high = [&](double v) { return std::max(14L, std::lround(v / vmax * Chh)); };
    const long line = high(s.kabu_sun);
    o_today.I("kabu.line.bh", line);
    for (int i = 0; i < 12; ++i) {
        const int64_t v = i <= now ? static_cast<int64_t>(s.kabu[i + 2]) : -1;
        o_today.I("kabu." + std::to_string(i), v);
        const long bar = v >= 0 ? high(static_cast<double>(v)) : 0;
        o_today.I("kabu." + std::to_string(i) + ".bh", bar);
        // where the price stands: on its bar, or on Sunday's line when that would cross the figures
        o_today.I("kabu." + std::to_string(i) + ".ly", s.kabu_sun > 0 && line > bar && line < bar + 30 ? line : bar);
    }
    // ---- daily checklist (piece 2): auto ticks from what is read above; read-only ----------------
    // chk.day = the game day (hours 0-4 belong to the day before: the 5:00 AM rollover) -- the
    // package stores a manual tick as this number in a companion flag, so a tick from an earlier
    // game day reads as unticked without any write at 5:00 AM. chk.gw = the game day's weekday.
    {
        const int64_t gd = s.clock_ok ? pub::GameDay(s) : 0;
        const int gw = s.clock_ok ? static_cast<int>(((gd % 7) + 11) % 7) : -1; // 1970-01-01 Thu
        chk_day = gd;
        if (gd != chk_auto_day) { // a new game day: yesterday's flips never pop again
            chk_auto.clear();
            chk_auto_day = gd;
        }
        o_today.I("chk.day", gd);
        o_today.I("chk.gw", gw);
        o_today.I("chk.nmp.n", n);
        o_today.I("chk.nmp.done", nmp_done);
        // turnips: Sunday = Daisy Mae's buy price is out; Mon-Sat = the AM / PM sell price is out
        // (ShopKabuka slot of the game day; PM from noon, or 0-4 AM of the next calendar day)
        const bool sun = gw == 0;
        const int am = gw >= 1 ? (gw - 1) * 2 : 0;
        const bool pm_time = s.h >= 12 || s.h <= 4;
        const int tam = sun ? (s.kabu_sun > 0) : (gw >= 1 && s.kabu[am + 2] > 0);
        const int tpm = !sun && gw >= 1 && pm_time && s.kabu[am + 3] > 0;
        o_today.I("chk.sun", sun);
        o_today.I("chk.turn.n", gw < 0 ? 0 : sun ? 1 : 2);
        o_today.I("chk.turn.0", tam);
        o_today.I("chk.turn.1", tpm);
        o_today.I("chk.turn.done", tam + tpm);
        o_today.I("chk.turn.0.dms", ChkAutoMs("turn0", tam != 0));
        o_today.I("chk.turn.1.dms", ChkAutoMs("turn1", tpm != 0));
        o_today.I("chk.turn.am", gw >= 1 ? am : -1); // today's chart slots (judge fix 2)
        o_today.I("chk.turn.pmq", gw >= 1 && !(pm_time && s.kabu[am + 3] > 0) ? am + 1 : -1);
        for (const auto& [k, on] : chk_rows) {
            o_today.I("chk.auto." + k, on);
            o_today.I("chk.auto." + k + ".dms", ChkAutoMs("a." + k, on));
        }
        std::string water;
        if (xs.field_ok && chk_field.flowers > 0)
            water = std::to_string(chk_field.watered) + (lang == static_cast<int>(Lang::EUde) ? " von " : " of ") +
                    std::to_string(chk_field.flowers);
        o_today.T("chk.water.txt", water);
    }
    // birthdays this month (NmlNpcParam BirthMonth / BirthMDay of the residents)
    // the game's date (turns at 5 AM), as on the calendar and the clock chip
    const pub::Ymd gdt = s.clock_ok ? pub::GameDate(s) : pub::Ymd{s.y, s.mo, s.d};
    const Bcsv* race = cat->Table("NmlNpcRaceParam");
    std::vector<std::pair<int, std::string>> bd;
    for (const auto& r : s.residents) {
        if (!r.present || !race || r.species >= race->Rows())
            continue;
        char label[24];
        std::snprintf(label, sizeof label, "%s%02d",
                      race->Str(r.species, Bcsv::Key("Label", "string8")).c_str(), r.variant);
        const auto* v = cat->FindVillager(label);
        if (v && v->birth_month == gdt.m)
            bd.emplace_back(v->birth_day, label);
    }
    // the player's own birthday joins the residents' (today.month, owner 2026-11-26); "" marks it
    const bool own_bd = s.birth_m == gdt.m && s.birth_d >= 1;
    if (own_bd)
        bd.emplace_back(s.birth_d, "");
    std::sort(bd.begin(), bd.end());
    // today's and the coming ones; those of this month that are over are no news any more
    std::erase_if(bd, [&](const auto& b) { return b.first < gdt.d; });
    if (bd.size() > 3)
        bd.resize(3);
    // critters arriving this month (not in last month) and leaving after it (not in next month),
    // island hemisphere; uncaught first, at most 5 each: mon.{in,out}.n / .{j}.icon / .{j}.got
    if (s.clock_ok && s.hemi >= 0 && gdt.m >= 1 && gdt.m <= 12) {
        const int prev = gdt.m == 1 ? 12 : gdt.m - 1, next = gdt.m == 12 ? 1 : gdt.m + 1;
        struct Hit {
            bool got;
            int kind;
            uint16_t uid;
        };
        std::vector<Hit> in, out;
        for (int k = 0; k < 3; ++k) {
            const auto& got = s.caught[k];
            for (const auto& c : cat->Critters(k)) {
                if (!CritterHours(*cat, k, c.item, gdt.m, s.hemi))
                    continue;
                const bool g = std::find(got.begin(), got.end(), c.item) != got.end();
                if (!CritterHours(*cat, k, c.item, prev, s.hemi))
                    in.push_back({g, k, c.uid});
                if (!CritterHours(*cat, k, c.item, next, s.hemi))
                    out.push_back({g, k, c.uid});
            }
        }
        const auto emit = [&](std::vector<Hit>& v, const char* tag) {
            std::stable_sort(v.begin(), v.end(),
                             [](const Hit& a, const Hit& b) { return !a.got && b.got; });
            const size_t n = std::min<size_t>(v.size(), 5);
            for (size_t j = 0; j < n; ++j) {
                const std::string p = std::string{"mon."} + tag + "." + std::to_string(j) + ".";
                o_today.T(p + "icon", std::string{Key} + "icon/crit/" + std::to_string(v[j].kind) +
                                          "/" + std::to_string(v[j].uid) + "?s=70");
                o_today.I(p + "got", v[j].got);
            }
            o_today.I(std::string{"mon."} + tag + ".n", static_cast<int64_t>(n));
        };
        emit(in, "in");
        emit(out, "out");
    }
    o_today.I("bday.n", static_cast<int64_t>(bd.size()));
    const auto month = [&](int mo) {
        std::snprintf(lab, sizeof lab, "%04d", 200 + mo);
        return Msg("LayoutMsg/MenuBookDetail", lab, std::string{MonthShort[mo - 1]} + ".");
    };
    if (s.clock_ok && gdt.m >= 1 && gdt.m <= 12)
        o_today.T("mon.name", month(gdt.m));
    for (size_t j = 0; j < bd.size(); ++j) {
        const std::string p = "bday." + std::to_string(j) + ".";
        if (bd[j].second.empty()) { // the player: their birthday sign and island name
            o_today.T(p + "icon", std::string{Key} + "ui/today/sign?m=" + std::to_string(gdt.m) +
                                      "&d=" + std::to_string(bd[j].first) + "&s=52");
            o_today.T(p + "name", Utf16ToUtf8(s.player_name));
        } else {
            o_today.T(p + "icon", std::string{Key} + "icon/npc/" + bd[j].second + "?s=52");
            o_today.T(p + "name", cat->VillagerName(l, bd[j].second));
        }
        const std::string mon = month(gdt.m);
        const std::string day = std::to_string(bd[j].first);
        // day and month in the order of date.short (acnh_publish.cpp)
        const std::string folder = std::string{LangFolder(l)};
        o_today.T(p + "date", folder == "USen" ? mon + " " + day
                              : folder == "EUde"
                                  ? day + Msg("LayoutMsg/MainScreen", "0310", ".") + " " + mon
                              : folder == "JPja" || folder == "KRko" || folder == "CNzh" || folder == "TWzh"
                                  ? mon + day + Msg("LayoutMsg/MainScreen", "0308")
                                  : day + " " + mon);
        o_today.I(p + "today", bd[j].first == gdt.d);
    }
    // today's visitor as the game decides it (live ReadVisitor = TodayVisitor 0x27d6b0c): label
    // from the game's table, name String/Npc/STR_SNpcName, face Layout_NpcIcon_<label> then the
    // special visitors the game lists after it (VisitorSpNpcList 0x24aa590: Celeste, K.K. (not
    // decoded), Daisy Mae, Harvey; acnh_live_extra.h): visitor.{j}.*, visitor.n
    std::vector<std::string> vis;
    if (s.visitor_ok && s.visitor_today > 0 && !s.visitor_label.empty())
        vis.push_back(s.visitor_label);
    // K.K. (KkDay, the list's third entry after Celeste) suppresses Celeste and Harvey (both call
    // 0x27d4550 first and return 0 on a K.K. day); unknown (-1) keeps them as read
    const int kk = KkDay(s, xs);
    if (xs.visitors_ok)
        for (const auto& v : xs.visitors) {
            if (kk > 0 && (v == "ows" || v == "spn"))
                continue;
            if (kk > 0 && v == "boc")
                vis.push_back("tkkA");
            vis.push_back(v);
        }
    if (kk > 0 && std::find(vis.begin(), vis.end(), "tkkA") == vis.end())
        vis.push_back("tkkA");
    if (vis.size() > 4)
        vis.resize(4);
    o_today.I("visitor.ok", vis.empty() ? 0 : 1);
    o_today.I("visitor.n", static_cast<int64_t>(vis.size()));
    for (size_t j = 0; j < 4; ++j) {
        const std::string p = "visitor." + std::to_string(j) + ".";
        const std::string lab = j < vis.size() ? vis[j] : "";
        const std::string nm = lab.empty() ? "" : Msg("String/Npc/STR_SNpcName", lab, lab);
        o_today.T(p + "name", nm);
        // width at text_scale 10: the corner card centres icon + name as one group (x_bind)
        o_today.I(p + "name.w", nm.empty() ? 0 : widths.Measure(nm));
        o_today.T(p + "icon", lab.empty() ? "" : std::string{Key} + "icon/npc/" + lab + "?s=56");
    }
    // checklist: Daisy Mae on the island today (the visitor list above; Sunday only)
    o_today.I("chk.boc", std::find(vis.begin(), vis.end(), "boc") != vis.end());
    // checklist "Drop by": today's visitors, then who lives here and is worth a visit every day
    {
        std::vector<std::pair<std::string, bool>> drop;
        for (const auto& v : vis)
            for (size_t k = 0; k < std::size(DropFlags); ++k)
                if (v.starts_with(DropFlags[k].label)) {
                    drop.emplace_back(v, chk_day > 0 && (drop_mask >> k & 1));
                    break;
                }
        for (size_t k = 0; k < DropPlaces; ++k)
            if (xs.place[k] > 0 && drop.size() < 6)
                drop.emplace_back(std::string{DropFlags[k].label}, chk_day > 0 && (drop_mask >> k & 1));
        // one big face, two beside each other, then two rows
        const int nd = static_cast<int>(drop.size()), cols = nd <= 2 ? std::max(nd, 1) : (nd + 1) / 2;
        const double step = cols == 1 ? 0 : (cols == 2 ? (nd == 2 ? 118 : 104) : 76);
        int done = 0;
        for (size_t j = 0; j < drop.size(); ++j) {
            const std::string p = "chk.drop." + std::to_string(j);
            const auto& [who, on] = drop[j];
            o_today.T(p + ".icon", std::string{Key} + "icon/npc/" + who +
                                      (nd == 1 ? "?s=131" : (nd == 2 ? "?s=106" : (nd <= 4 ? "?s=86" : "?s=72"))));
            o_today.T(p + ".name", Msg("String/Npc/STR_SNpcName", who, who));
            const int col = static_cast<int>(j) % cols, row = static_cast<int>(j) / cols;
            o_today.I(p + ".x", std::lround(147 + (col - ((row ? nd - cols : cols) - 1) / 2.0) * step));
            o_today.I(p + ".y", nd == 1 ? 226 : (nd == 2 ? 222 : 198 + row * 94));
            o_today.I(p + ".done", on);
            o_today.I(p + ".dms", ChkAutoMs("drop." + who, on));
            done += on;
        }
        o_today.I("chk.drop.n", static_cast<int64_t>(drop.size()));
        o_today.I("chk.drop.done", done);
        o_today.T("chk.drop.face", drop.empty() ? "" : std::string{Key} + "icon/npc/" + drop[0].first + "?s=46");
    }
    // checklist "talk to residents": the present residents' faces and names, and where each stands in
    // the card: x = the column's middle, y = the disc's middle, ny = the name's top. Up to 5 in one row,
    // more in two rows of smaller discs.
    int nres = 0;
    for (size_t slot = 0; slot < s.residents.size(); ++slot) {
        const auto& r = s.residents[slot];
        if (nres >= 10)
            break;
        if (!r.present || !race || r.species >= race->Rows())
            continue;
        char label[24];
        std::snprintf(label, sizeof label, "%s%02d",
                      race->Str(r.species, Bcsv::Key("Label", "string8")).c_str(), r.variant);
        if (!cat->FindVillager(label))
            continue; // an empty slot (every slot reads present: the catalog join decides, as Map)
        const std::string p = "chk.res." + std::to_string(nres) + ".";
        o_today.T(p + "icon", std::string{Key} + "icon/npc/" + label + "?s=96");
        o_today.T(p + "icon2", std::string{Key} + "icon/npc/" + label + "?s=66");
        const std::string name = cat->VillagerName(l, label);
        o_today.T(p + "name", name);
        const bool met = chk_day > 0 && slot < xs.talked.size() && xs.talked[slot] == 1;
        o_today.I("chk.auto.talk" + std::to_string(nres), met);
        o_today.I("chk.auto.talk" + std::to_string(nres) + ".dms",
                  ChkAutoMs(std::string{"talk."} + label, met));
        ++nres;
    }
    const bool two = nres > 5;
    const int cols = std::max(two ? (nres + 1) / 2 : nres, 1);
    const double pitch = two ? std::min(160.0, 545.0 / cols) : 109;
        for (int j = 0; j < nres; ++j) {
        const int row = j / cols, in_row = row == 0 ? std::min(nres, cols) : nres - cols;
        const std::string p = "chk.res." + std::to_string(j);
        o_today.I(p + ".x", std::lround(575 + (j % cols - (in_row - 1) / 2.0) * pitch));
        o_today.I(p + ".y", two ? 182 + row * 98 : 234);
        o_today.I(p + ".ny", two ? 214 + row * 98 : 298);
    }
    o_today.I("chk.res.n", nres);
    o_today.T("visitor.note", "");
    TodoFacts(s, gdt.m, gdt.d, bd, vis, drop_mask);
}

// v5 To-dos page (context/mocks/p3/todo.png): "Today" = five daily rows counted from what the checklist
// reads above (rocks, fossils, trees, flowers, turnips); "Your to-dos" = what today brings (a resident's
// birthday within a week, a visitor worth a word). td.v.{i}.t / s / pic / done, td.v.head;
// td.o.n, td.o.{j}.t / s / pic / done.
void Publisher::TodoFacts(const live::LiveSnapshot& s, int gm, int gdd,
                          const std::vector<std::pair<int, std::string>>& bd, const std::vector<std::string>& vis,
                          uint32_t drop_mask) {
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const bool de = l == Lang::EUde;
    Catalog* cat = services.catalog;
    const auto count = [&](std::string_view pre) {
        int n = 0, done = 0;
        for (const auto& [k, on] : chk_rows)
            if (k.starts_with(pre) && (k.size() == pre.size() || std::isdigit(static_cast<unsigned char>(k[pre.size()])))) {
                ++n;
                done += on;
            }
        return std::pair{done, n};
    };
    const auto of = [&](int a, int b) {
        return std::to_string(a) + (de ? " von " : " of ") + std::to_string(b);
    };
    const auto talked = [&](std::string_view who) {
        for (size_t k = 0; k < std::size(DropFlags); ++k)
            if (who.starts_with(DropFlags[k].label))
                return chk_day > 0 && (drop_mask >> k & 1) != 0;
        return false;
    };
    const auto here = [&](std::string_view who) {
        return std::any_of(vis.begin(), vis.end(), [&](const std::string& v) { return v.starts_with(who); });
    };
    struct Row {
        std::string t, sub, pic;
        bool done;
    };
    std::vector<Row> rows;
    if (chk_day > 0) {
        auto [rd, rn] = count("rock");
        const auto [md, mn] = count("money");
        rd += md;
        rn += mn;
        rows.push_back({de ? "Steine schlagen" : "Hit rocks", of(rd, rn), "icon/menu/OreStone", rd >= rn});
        const auto [fd, fn] = count("fos");
        rows.push_back({de ? "Fossilien ausgraben" : "Dig up fossils", of(fd, fn), "icon/menu/Fossil", fd >= fn});
        const auto [td, tn] = count("furn");
        rows.push_back({de ? "Bäume schütteln" : "Shake trees", of(td, tn), "icon/menu/Pear", td >= tn});
        const auto [wd, wn] = count("water");
        std::string ws;
        if (xs.field_ok && chk_field.flowers > 0)
            ws = of(chk_field.watered, chk_field.flowers);
        rows.push_back({de ? "Blumen gießen" : "Water flowers", ws, "icon/menu/Rose7", wd > 0});
        const int64_t gd = chk_day;
        const int gw = static_cast<int>(((gd % 7) + 11) % 7);
        if (gw == 0) {
            const bool daisy = here("boc");
            rows.push_back({de ? "Rüben kaufen" : "Buy turnips",
                            daisy ? Msg("String/Npc/STR_SNpcName", "boc", "boc") + (de ? " ist bis Mittag da" : " is here till noon") : "",
                            "icon/item/7734", talked("boc")}); // the turnip bundle, as on the price row (not Daisy Mae's face)
        } else {
            const int am = (gw - 1) * 2;
            const bool pm_time = s.h >= 12 || s.h <= 4;
            const int asked = (s.kabu[am + 2] > 0) + (pm_time && s.kabu[am + 3] > 0);
            rows.push_back({de ? "Rübenpreis fragen" : "Ask the turnip price", of(asked, pm_time ? 2 : 1),
                            "icon/item/7734", asked >= (pm_time ? 2 : 1)});
        }
    }
    int done = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
        const std::string p = "td.v." + std::to_string(i) + ".";
        o_today.T(p + "t", rows[i].t);
        o_today.T(p + "s", rows[i].sub);
        o_today.T(p + "pic", std::string{Key} + rows[i].pic + "?s=48&trim=1"); // the icon fills its 48 px (FIX-todo 1)
        o_today.I(p + "done", rows[i].done);
        done += rows[i].done;
    }
    o_today.I("td.v.n", static_cast<int64_t>(rows.size()));
    o_today.T("td.v.head", rows.empty() ? "" : of(done, static_cast<int>(rows.size())) + (de ? " heute erledigt" : " done today"));
    // your to-dos: a birthday within a week (not the player's), then the visitors worth a word
    std::vector<Row> own;
    for (const auto& [day, who] : bd)
        if (!who.empty() && gm >= 1 && gm <= 12 && day - gdd <= 7 && own.empty()) {
            char ml[16];
            std::snprintf(ml, sizeof ml, "%04d", 200 + gm);
            const std::string mon = Msg("LayoutMsg/MenuBookDetail", ml, std::string{MonthShort[gm - 1]} + ".");
            const std::string nm = cat ? cat->VillagerName(l, who) : std::string{};
            if (nm.empty()) continue;
            own.push_back({de ? "Geschenk schicken" : "Send a gift",
                           nm + (de ? " hat Geburtstag, " : "'s birthday, ") + (de ? std::to_string(day) + ". " + mon
                                                                                  : mon + " " + std::to_string(day)),
                           "icon/menu/Present", false});
        }
    struct V {
        const char* who;
        const char* en;
        const char* de;
    };
    constexpr V Vs[] = {{"fox", "Buy art from Redd", "Kunst bei Reiner kaufen"},
                        {"cml", "Buy a rug from Saharah", "Teppich bei Saharah kaufen"},
                        {"skk", "See Kicks", "Schuhe bei Schubert"},
                        {"tkk", "K.K. plays tonight", "K.K. spielt heute Abend"},
                        {"gst", "Help Gulliver", "Gulliver helfen"},
                        {"gul", "Help Gullivarrr", "Gulliverrr helfen"}};
    for (const auto& v : Vs)
        if (own.size() < 3 && here(v.who)) {
            const std::string lab = *std::find_if(vis.begin(), vis.end(), [&](const std::string& x) { return x.starts_with(v.who); });
            own.push_back({de ? v.de : v.en, Msg("String/Npc/STR_SNpcName", lab, lab), "icon/npc/" + lab,
                           talked(lab)});
        }
    for (size_t j = 0; j < own.size(); ++j) {
        const std::string p = "td.o." + std::to_string(j) + ".";
        o_today.T(p + "t", own[j].t);
        o_today.T(p + "s", own[j].sub);
        o_today.T(p + "pic", std::string{Key} + own[j].pic + "?s=48&trim=1");
        o_today.I(p + "done", own[j].done);
    }
    o_today.I("td.o.n", static_cast<int64_t>(own.size()));
    o_today.I("td.o.none", own.empty());
}

} // namespace acnh
