// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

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
#include "acnh_date_words.h"
#include "acnh_lang.h"
#include "acnh_lang_grammar.h"
#include "acnh_map.h"
#include "acnh_miles_pill.h"
#include "acnh_goods.h"
#include "acnh_msbt.h"
#include "acnh_nm_short.h"
#include "acnh_romfs.h"
#include "acnh_todo.h"
#include "acnh_visit_done.h"

namespace acnh {
using namespace pub;

int64_t Publisher::ChkAutoMs(const std::string& key, bool on) {
    const uint64_t now = live::NowMs();
    if (!whole_read) {
        const auto was = chk_auto.find(key);
        return was == chk_auto.end() ? chk_pop::None : was->second.Step(was->second.on, now);
    }
    auto [it, fresh] = chk_auto.try_emplace(key, chk_pop::Auto{on, false, 0, now});
    return fresh ? chk_pop::None : it->second.Step(on, now);
}

NmTitle NmFitTitle(Catalog& cat, TextWidth& widths, Lang l, const std::string& lab, uint32_t item, const std::string& reward,
                   const std::vector<uint16_t>* case_table) {
    // WHY: the title's {125} tag inserts ItemNameUniqueID's name through the game's article / case / capitalisation tags
    std::string title;
    if (item != 0xFFFE && item != 0xFFFF)
        title = ComposeItemMessage(cat, l, "System/NookMilage/NookMilagePlus_Title", lab, static_cast<uint16_t>(item), 1,
                                   case_table);
    if (title.empty())
        title = cat.Text(l, "System/NookMilage/NookMilagePlus_Title", lab);
    const double room1 = std::min(244.0, 316.0 - widths.Measure(reward) * 0.4 - 38.0);
    const double room20 = 316.0 - widths.Measure(reward) * 0.3 - 38.0;
    // WHY: the device draws text up to 6% wider than measured
    const auto w26 = [&](const std::string& t) { return widths.Measure(t) * 0.4 * 1.06; };
    const auto w20 = [&](const std::string& t) { return widths.Measure(t) * 0.3 * 1.06; };
    const auto fits20 = [&](const std::string& t) {
        return DrawnW(widths, t, 20) <= NameFits(NmSmallNameW) && w20(t) <= room20;
    };
    if (w26(title) > room1) {
        const std::string full = title;
        if (item != 0xFFFE && item != 0xFFFF) {
            const auto m = cat.Message(l, "System/NookMilage/NookMilagePlus_Title");
            const std::u16string* raw = m ? m->Raw(lab) : nullptr;
            if (raw) {
                const auto articles = cat.Message(l, "String/STR_Article");
                const ItemNameRaw name = FindItemNameRaw(cat, l, static_cast<uint16_t>(item));
                const auto compose = [&](const std::u16string& msg) {
                    return ComposeItemMessage(l, msg, name, 1, articles.get(), case_table);
                };
                const std::string bare = compose(NmShortItemMessage(*raw, false));
                const std::string only = compose(NmShortItemMessage(*raw, true));
                if (!bare.empty() && w26(bare) <= room1)
                    title = bare;
                else if (fits20(full))
                    title = full;
                else if (!bare.empty() && fits20(bare))
                    title = bare;
                else if (!only.empty() && w26(only) <= room1)
                    title = only;
                else if (!only.empty() && fits20(only))
                    title = only;
                else if (const std::string_view sn = NmShortTitle(Msbt::ToUtf8(name.singular)); !sn.empty())
                    title = std::string(sn);
            }
        } else if (const std::string_view sh = NmShortTitle(title); !sh.empty()) {
            title = std::string(sh);
        }
    }
    const bool small = w26(title) > room1;
    return {title, small, !small || fits20(title)};
}

namespace {
/// Who the "Drop by" card can tick: the player flag(s) the game sets on the day of the talk (for
/// Brewster the coffee, for Kapp'n the tour, for Katrina the fortune). A visitor of acnh_visit_done.h is not here: his
/// deed there ticks him on the to-do list too.
struct DropFlag {
    std::string_view label;
    const char* flag;
    const char* other = nullptr;
    const char* third = nullptr;
};
constexpr DropFlag DropFlags[] = {
    {"pge", "DrinkCoffeeToday", "PgeCoffeeTodayFlag"},
    {"kpp", "KppTakeTourTodayFlag"},
    {"bpt", "Bpt_FinishFortune_Today"},
    {"hgs", "HgsTalkTodayFlag"},
    {"slo", "SloTalkedToday"},
    {"ows", "OwsTalkedToday"},
    {"boc", "KaburibaTalkTodayFlag"},
    {"hgh", "KinuyoTalkTodayFlag"},
    {"chy", "ChyDaily_TalkFirstDay", "ChyEvent_TalkFirst"},
    {"bey", "BeyDaily_TalkFirstDay", "BeyEvent_TalkFirst"},
    {"spn", "SpnTalkAtHomelandToday"},
    {"rei", "ReiFinishQuest1", "ReiGetReward1"},
    {"pkn", "PknTalkTodayFlag"},
    {"pck", "PckTalkTodayFlag"},
    {"pyn", "PynTalkEasterDayFlag"},
    {"tuk", "TukTalkBeforeEvent", "HarvestTalkAboutNextDishProgress", "TukTalkAfterEvent"},
};
constexpr size_t DropPlaces = 4; ///< the first rows live here: ExtraSnapshot::Place order
}

uint32_t Publisher::DropMask(const live::LiveSnapshot& s) {
    uint32_t m = 0;
    for (size_t k = 0; k < std::size(DropFlags); ++k)
        if (PlayerFlag(s, DropFlags[k].flag) > 0 ||
            (DropFlags[k].other && PlayerFlag(s, DropFlags[k].other) > 0) ||
            (DropFlags[k].third && PlayerFlag(s, DropFlags[k].third) > 0))
            m |= 1u << k;
    return m;
}

std::vector<guest::Host> Publisher::HostsToday(const live::LiveSnapshot& s) {
    std::vector<guest::Host> out;
    const Bcsv* t = services.catalog && s.clock_ok && xs.kk_ok && !xs.online ? services.catalog->Table("CalendarEventParam") : nullptr;
    const int stop = FlagUid("EventFlagsLandTempParam", "CalendarEventStop");
    if (!t || stop < 0 || stop >= static_cast<int>(xs.kk_temp.size()) || xs.kk_temp[static_cast<size_t>(stop)] != 0)
        return out;
    const auto land = [&](int uid) {
        return uid >= 0 && uid < static_cast<int>(xs.kk_land.size()) ? int{xs.kk_land[static_cast<size_t>(uid)]} : -1;
    };
    // WHY: FlagLand1 s32 (0xa75689ff): the land flag without which the game holds no such event, -1 = it asks for none
    const auto held = [&](std::string_view event) {
        for (size_t r = 0; r < t->Rows(); ++r)
            if (t->Str(r, Bcsv::Key("LabelLong", "string64")) == event) {
                const int uid = t->S(r, 0xa75689ff);
                return uid < 0 || land(uid) > 0;
            }
        return false;
    };
    for (const guest::Host& h : guest::Hosts)
        if (EventOn(s, h.event, false) && held(h.event))
            out.push_back(h);
    if (land(FlagUid("EventFlagsLandParam", "PynVisitToday")) > 0 &&
        std::none_of(out.begin(), out.end(), [](const guest::Host& h) { return h.who == "pyn"; }))
        out.push_back({"", "pyn"});
    return out;
}

/// Everybody who can come by today with his hours and whether he was met; Home's tile and "Drop by" both read this one.
std::vector<guest::Guest> Publisher::GuestsToday(const live::LiveSnapshot& s, const std::vector<std::string>& vis) {
    const auto flag = [&](const char* f) { return PlayerFlag(s, f); };
    const bool pyn_before = flag("PynTalkPreVisitDayFlag") > 0;
    const uint32_t mask = DropMask(s);
    std::vector<guest::Guest> all;
    const auto add = [&](std::string_view who, guest::Stay stay, bool met) {
        const auto k = std::find_if(std::begin(DropFlags), std::end(DropFlags), [&](const DropFlag& f) { return who.starts_with(f.label); });
        if (k == std::end(DropFlags) && !visit::Has(who))
            return;
        met = met || (k == std::end(DropFlags) ? visit::Done(who, flag) : (mask >> (k - std::begin(DropFlags)) & 1) != 0);
        all.push_back({std::string{who}, stay, chk_day > 0 && met});
    };
    for (const guest::Host& h : HostsToday(s))
        if (std::find(vis.begin(), vis.end(), h.who) == vis.end())
            add(h.who, h.stay, h.event.empty() && pyn_before);
    for (const auto& v : vis)
        add(v, guest::VisitorStay(v), false);
    return all;
}

std::string Publisher::NpcName(const std::string& lab) {
    std::string nm = lab.empty() ? std::string{} : Msg("String/Npc/STR_SNpcName", lab);
    // WHY: the table keeps Wisp as gstB only, the save names him gstA
    if (nm.empty() && lab.size() == 4 && lab.back() == 'A')
        nm = Msg("String/Npc/STR_SNpcName", lab.substr(0, 3) + "B");
    return nm.empty() ? lab : nm;
}

void Publisher::HomeTile(const std::vector<guest::Guest>& all, int hour) {
    const int at = guest::Pick(all, hour);
    const guest::Guest* g = at < 0 ? nullptr : &all[static_cast<size_t>(at)];
    const std::string name = g ? NpcName(g->who) : word_react;
    const auto wide = [&](const std::string& t) {
        return static_cast<int>(std::ceil(DrawnW(widths, t, 20) * miles_pill::DeviceWide));
    };
    const int w = wide(name);
    o_today.T("chk.tile.t", name);
    o_today.T("chk.tile.pic", std::string{Key} + (g ? "icon/npc/" + g->who + "?disc=50&th=0" : std::string{"ui/day/react?s=40&disc=50"}));
    o_today.I("chk.tile.guest", g ? 1 : 0);
    o_today.I("chk.tile.on", g && g->done);
    o_today.I("chk.tile.sc", guest::TileScale(w));
    o_today.T("chk.tile.diy", guest::TileClear(w, wide(word_diy)) ? word_diy : "DIY");
}

void Publisher::UpdateDaily(const EdenDsmodHostApi& host, const live::LiveSnapshot& s) {
    const int64_t gd = s.clock_ok ? pub::GameDay(s) : 0;
    const auto by_hand = [&](const std::string& k) {
        return host.get_i64 && chk_pop::Ticked(host.get_i64(host.userdata, ("@flag:ck." + k).c_str(), 0), gd);
    };
    if (!whole_read && !chk_rows.empty()) {
        for (ChkRow& r : chk_rows)
            r.hand = r.counted && by_hand(r.key);
        return;
    }
    uint64_t save = s.save_ok ? s.main_dat : 0;
    if (save)
        save = MixBytes(save, s.island_name.data(), s.island_name.size() * sizeof(char16_t)) | 1;
    const bool fresh = xs.field_ok && xs.field_rev != chk_field_rev;
    if (fresh) {
        chk_field_rev = xs.field_rev;
        chk_field = {};
        field::Scan(xs.field.data(), xs.field.size(), true, chk_field);
    }
    const bool gyro = chk_gyro.Update(gd, save, fresh, chk_field.gyroids);
    chk_rows.clear();
    const auto add = [&](const std::string& k, bool on) { chk_rows.push_back({k, gd > 0 && on}); };
    const auto count = [&](const std::string& k, bool on) { chk_rows.push_back({k, gd > 0 && on, true, by_hand(k)}); };
    const auto run = [&](const char* k, int first, int n, bool ok, int done) {
        std::vector<bool> hand;
        for (int i = 0; i < n; ++i)
            hand.push_back(by_hand(k + std::to_string(i)));
        const std::vector<bool> on = chk_kept.Fill(gd, own_land, first, hand, ok, done);
        for (int i = 0; i < n; ++i)
            count(k + std::to_string(i), on[static_cast<size_t>(i)]);
    };
    using D = live::ExtraSnapshot;
    const auto w = OwnDay();
    run("fos", 0, 4, w.ok_fossils, w.fossils);
    add("gyro", gyro);
    add("tree", w.ok_spot && w.spot > 0);
    run("rock", 4, 5, w.ok_rocks, w.rocks - w.money);
    count("money", (w.ok_rocks && w.money) || xs.daily[D::Money] > 0);
    run("furn", 9, 2, w.ok_trees, w.trees);
    run("nest", 11, 5, w.ok_nests, w.nests);
    add("bottle", xs.daily[D::BottleGot] > 0);
    // WHY: the game's own flag EventFlagsNpcMemoryParam 60 GotRecipeorMaterial, cleared at the day roll; the recipe count also rises from bottles and balloons
    add("diy", xs.recipes > 0);
    add("balloon", xs.daily[D::Balloon] > 0);
    add("react", xs.daily[D::React] > 0);
    add("stop", xs.daily[D::Stop] > 0);
    add("kicks", xs.daily[D::KicksTalk] > 0 || xs.daily[D::KicksBuy] > 0);
    // WHY: rain waters every flower; the pattern belongs to the game day, snow does not count
    bool rained = false;
    if (gd > 0 && services.catalog && s.weather_today >= 0 && SeasonColumn(s, "Snow") < 1) {
        const auto hours = services.catalog->WeatherHours(s.weather_today);
        for (int k = 0; hours.size() == 24 && k <= (s.h + 19) % 24; ++k) {
            const int t = hours[static_cast<size_t>((5 + k) % 24)];
            rained = rained || t == 4 || t == 5;
        }
    }
    count("water", field::Watered(xs.field_ok, chk_field, rained));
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
    for (const auto& c : s.caught)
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
    for (const ChkRow& r : chk_rows)
        key = Mix(key, static_cast<uint64_t>(r.on) + 2 * static_cast<uint64_t>(r.hand) + 1);
    const uint32_t drop_mask = DropMask(s);
    key = Mix(key, drop_mask + 1ull);
    key = Mix(key, static_cast<uint64_t>(PlayerFlag(s, "PynTalkPreVisitDayFlag") > 0));
    key = Mix(key, (uint64_t(xs.online) << 8) | (uint64_t(xs.kk_ok) << 9) | (uint64_t(xs.home + 1) << 10) | uint64_t(place_kind & 255));
    key = MixBytes(key, xs.kk_land.data(), xs.kk_land.size() * sizeof(xs.kk_land[0]));
    key = MixBytes(key, xs.kk_temp.data(), xs.kk_temp.size() * sizeof(xs.kk_temp[0]));
    key = Mix(key, visit::Mask([&](const char* f) { return PlayerFlag(s, f); }) + 1ull);
    for (const int p : xs.place)
        key = Mix(key, static_cast<uint64_t>(p + 2));
    for (const int t : xs.talked)
        key = Mix(key, static_cast<uint64_t>(t + 2));
    key = Mix(key, (uint64_t(xs.field_ok) << 40) | (uint64_t(chk_field.flowers) << 20) |
                       uint64_t(chk_field.watered));
    {
        const uint64_t now = live::NowMs();
        bool popping = false;
        for (const auto& [k, c] : chk_auto)
            popping = popping || c.Live(now);
        key = Mix(key, chk_pop::Key(popping, now));
    }
    if (o_today.key == key)
        return;
    o_today.Clear();
    o_today.key = key;
    if (!cat || !s.personal_ok) {
        HomeTile({}, 0);
        return;
    }
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    char lab[16];
    // WHY: WeatherNow = the game's GetWeatherType; the game's only weather symbols are the TV forecast's 36 px sprites, too small for this disc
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
        o_today.T("pass.card", std::string{Key} + "ui/today/passport" + md + "&w=588&h=238");
        o_today.T("pass.sign", std::string{Key} + "ui/today/sign" + md + "&s=34");
        std::snprintf(lab, sizeof lab, "%03d", s.birth_m);
        std::string born = DateMsg("LayoutMsg/MenuProfile", "0201", 0, s.birth_m, s.birth_d);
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
    o_today.I("miles.st", s.miles < 0 ? 1 : 2);
    o_today.I("miles.txt.w", s.miles < 0 ? 0 : widths.Measure(Num(s.miles)));
    if (s.miles >= 0) {
        o_today.T("miles.txt", Num(s.miles));
        // WHY: the Nook Stop's Nook Miles Ticket costs 2,000 miles
        const bool de = l == Lang::EUde;
        const int64_t nmt = s.miles / 2000;
        o_today.I("nmp.nmt", nmt);
        o_today.T("nmp.nmt.t", nmt > 0 ? (de ? "Für " + Num(nmt) + (nmt == 1 ? " Ticket" : " Tickets")
                                             : "Buys " + Num(nmt) + (nmt == 1 ? " ticket" : " tickets"))
                                       : (de ? "Nächstes Ticket" : "Next ticket"));
        o_today.T("nmp.nmt.n", "");
        o_today.T("nmp.cap", de ? "Meilen zum Ausgeben" : "miles to spend");
        o_today.T("nmp.nmt.sub", nmt > 0 ? (de ? "je 2.000 Meilen" : "2,000 miles each")
                                         : Num(2000 - s.miles) + (de ? " Meilen fehlen noch" : " miles to go"));
    }
    {
        const int mb = s.miles >= 0 ? widths.Measure(Num(s.miles)) : 0;
        const std::array<std::string, 4> words = {Msg("LayoutMsg/MenuPointTopBar", "0001", "Nook Miles+"),
                                                  Msg("LayoutMsg/MenuDevice", "0012", "Nook Miles"),
                                                  Msg("String/STR_Common", "952", "Nook Miles"),
                                                  Msg("LayoutMsg/Sonkatsu", "0001", "Miles")};
        std::string hd;
        int k = 0;
        for (std::string t : words) {
            while (t.rfind(" ", 0) == 0 || t.rfind("\xC2\xA0", 0) == 0)
                t.erase(0, t[0] == ' ' ? 1 : 2);
            if (t.empty())
                continue;
            hd = t;
            k = miles_pill::Tier(widths.Measure(t));
            if (miles_pill::Room(k, mb))
                break;
        }
        o_today.T("nmp.hd.t", hd);
        o_today.I("nmp.hd.k", k);
    }
    const Bcsv* nmp = cat->Table("EventFlagsLifeSupportDailyParam");
    int n = 0, nmp_done = 0;
    std::vector<std::pair<uint32_t, int>> rows_drawn;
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
                // WHY: claimed (RewardDaily) or complete (FlagsDaily == MaxValue, 0x269b1b0); x5 = IsFivePoint 0x269f560: BonusDaily && (BonusVDaily || player flag DailyQuestFivePointQuest == uid), else x2 = BonusDaily (IsBonus 0x269f320); miles paid = Reward x5 / x2 / x1 (0x26a06cc)
                const bool done = s.nmp_reward[id] || prog >= goal;
                const bool five =
                    s.nmp_bonus[id] && xs.nmp_ok && (xs.bonus_v[id] || xs.five_quest == id);
                const bool bonus = s.nmp_bonus[id] && !five;
                const std::string p = "nmp." + std::to_string(n) + ".";
                std::snprintf(lab, sizeof lab, "%03u", ms);
                const uint32_t item = nmp->U(r, Bcsv::Key("ItemNameUniqueID", "u16"));
                const NmTitle fit = NmFitTitle(*cat, widths, l, lab, item, Num(reward), s.case_table.get());
                const std::string& title = fit.text;
                o_today.T(p + "title", title);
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
                const std::string prog_txt = std::to_string(prog) + "/" + std::to_string(goal);
                o_today.T(p + "prog.txt", prog_txt);
                o_today.I(p + "pct", goal ? int64_t(prog) * 1000 / goal : 0);
                o_today.I(p + "x2", (bonus || five) ? 1 : 0);
                const std::string o_today_cnt = goal >= 100 ? std::to_string(int64_t(prog) * 100 / goal) + " %"
                                                            : std::to_string(prog) + " / " + std::to_string(goal);
                o_today.T(p + "cnt", o_today_cnt);
                const bool one_small = fit.small;
                const int bar = ((bonus || five) ? 2 : 0) + (prog >= goal ? 1 : 0) + (one_small ? 24 : 0);
                o_today.I(p + "bar", bar);
                rows_drawn.emplace_back(reward, bar);
                o_today.I(p + "x2n", (bonus || five) ? 1 : 0);
                o_today.I(p + "cnth", 0);
                o_today.I(p + "cntx", (bonus || five) ? 50 : 0);
                const int pill_w = std::clamp(
                    static_cast<int>(std::lround(widths.Measure(prog_txt) * 0.4)) + 32, 110, 200);
                o_today.I(p + "miles", reward);
                o_today.T(p + "miles.txt", one_small ? std::string{} : Num(reward));
                o_today.T(p + "miles.s", one_small ? Num(reward) : std::string{});
                o_today.I(p + "miles.w", widths.Measure(Num(reward)) * (one_small ? 3 : 4) / 4);
                o_today.I(p + "x5", five);
                o_today.I(p + "done", done);
                o_today.I(p + "dms", ChkAutoMs("nmp" + std::to_string(id), done));
                o_today.T(p + "plus", "+" + Num(reward * (five ? 5 : bonus ? 2 : 1)));
                nmp_done += done ? 1 : 0;
                o_today.T(p + "pic", std::string{Key} + "ui/today/questpic/" + std::to_string(id) +
                                         "?d=62");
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
    if (std::any_of(rows_drawn.begin(), rows_drawn.end(), [](const auto& r) { return r.second >= 24; }))
        for (size_t i = 0; i < rows_drawn.size(); ++i) {
            const auto [reward, bar] = rows_drawn[i];
            if (bar >= 24)
                continue;
            const std::string p = "nmp." + std::to_string(i) + ".";
            o_today.I(p + "bar", bar + 24);
            o_today.T(p + "miles.txt", "");
            o_today.T(p + "miles.s", Num(reward));
            o_today.I(p + "miles.w", widths.Measure(Num(reward)) * 3 / 4);
        }
    o_today.I("nmp.n", n);
    // WHY: the x5 burst is LPointBtn_BonusType frame 1: PointBonusBase01^s x1.4 #ff2411, text #ffe647
    o_today.T("nmp.x5.img", std::string{Key} + "ui/today/five?w=220");
    // WHY: ShopKabuka[2..13] = Mon AM .. Sat PM; index 0 = Sunday AM (LEAD)
    o_today.I("kabu.sun", s.kabu_sun);
    // WHY: the game day runs from 5:00 AM
    const int gwd = s.h <= 4 ? (s.wday + 6) % 7 : s.wday;
    const int now = s.clock_ok && gwd >= 1 ? (gwd - 1) * 2 + (s.h >= 12 || s.h <= 4 ? 1 : 0) : -1;
    o_today.I("kabu.now", now);
    double vmax = s.kabu_sun;
    for (int i = 0; i < 12; ++i)
        if (i <= now)
            vmax = std::max(vmax, 1.0 * s.kabu[i + 2]);
    if (vmax <= 0)
        vmax = 1;
    constexpr double Chh = 126;
    o_today.I("kabu.vmax", std::lround(vmax));
    const auto high = [&](double v) { return std::max(14L, std::lround(v / vmax * Chh)); };
    const long line = high(s.kabu_sun);
    o_today.I("kabu.line.bh", line);
    for (int i = 0; i < 12; ++i) {
        const int64_t v = i <= now ? static_cast<int64_t>(s.kabu[i + 2]) : -1;
        o_today.I("kabu." + std::to_string(i), v);
        const long bar = v >= 0 ? high(static_cast<double>(v)) : 0;
        o_today.I("kabu." + std::to_string(i) + ".bh", bar);
        o_today.I("kabu." + std::to_string(i) + ".ly", s.kabu_sun > 0 && line > bar && line < bar + 30 ? line : bar);
    }
    // WHY: the game day turns at 5:00 AM; the package stores a manual tick as the game day number, so an old tick reads unticked without a write
    {
        const int64_t gd = s.clock_ok ? pub::GameDay(s) : 0;
        const int gw = s.clock_ok ? static_cast<int>(((gd % 7) + 11) % 7) : -1; // WHY: 1970-01-01 was a Thursday
        chk_day = gd;
        if (gd > 0 && gd != chk_auto_day) {
            chk_auto.clear();
            chk_auto_day = gd;
        }
        o_today.I("chk.day", gd);
        o_today.I("chk.gw", gw);
        o_today.I("chk.nmp.n", n);
        o_today.I("chk.nmp.done", nmp_done);
        // WHY: ShopKabuka slot of the game day; PM from noon, or 0-4 AM of the next calendar day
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
        o_today.I("chk.turn.am", gw >= 1 ? am : -1);
        o_today.I("chk.turn.pmq", gw >= 1 && !(pm_time && s.kabu[am + 3] > 0) ? am + 1 : -1);
        for (const ChkRow& r : chk_rows) {
            o_today.I("chk.auto." + r.key, r.on);
            o_today.I("chk.auto." + r.key + ".dms", ChkAutoMs("a." + r.key, r.on));
        }
        std::string water;
        if (xs.field_ok && chk_field.flowers > 0)
            water = std::to_string(chk_field.watered) + (lang == static_cast<int>(Lang::EUde) ? " von " : " of ") +
                    std::to_string(chk_field.flowers);
        o_today.T("chk.water.txt", water);
    }
    // WHY: birthdays are NmlNpcParam BirthMonth / BirthMDay; the game's date turns at 5 AM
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
    const bool own_bd = s.birth_m == gdt.m && s.birth_d >= 1;
    if (own_bd)
        bd.emplace_back(cal::BirthdayIn(gdt.y, s.birth_m, s.birth_d), "");
    std::sort(bd.begin(), bd.end());
    std::erase_if(bd, [&](const auto& b) { return b.first < gdt.d; });
    if (bd.size() > 3)
        bd.resize(3);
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
        if (bd[j].second.empty()) {
            o_today.T(p + "icon", std::string{Key} + "ui/today/sign?m=" + std::to_string(gdt.m) +
                                      "&d=" + std::to_string(bd[j].first) + "&s=52");
            o_today.T(p + "name", Utf16ToUtf8(s.player_name));
        } else {
            o_today.T(p + "icon", std::string{Key} + "icon/npc/" + bd[j].second + "?s=52");
            o_today.T(p + "name", cat->VillagerName(l, bd[j].second));
        }
        const std::string mon = month(gdt.m);
        const std::string day = std::to_string(bd[j].first);
        const std::string folder = std::string{LangFolder(l)};
        o_today.T(p + "date", folder == "USen" ? mon + " " + day
                              : folder == "EUde"
                                  ? day + Msg("LayoutMsg/MainScreen", "0310", ".") + " " + mon
                              : folder == "JPja" || folder == "KRko" || folder == "CNzh" || folder == "TWzh"
                                  ? mon + day + Msg("LayoutMsg/MainScreen", "0308")
                                  : day + " " + mon);
        o_today.I(p + "today", bd[j].first == gdt.d);
    }
    // WHY: TodayVisitor 0x27d6b0c; names String/Npc/STR_SNpcName, faces Layout_NpcIcon_<label>; special visitors VisitorSpNpcList 0x24aa590: Celeste, K.K. (not decoded), Daisy Mae, Harvey
    std::vector<std::string> vis;
    if (s.visitor_ok && s.visitor_today > 0 && !s.visitor_label.empty())
        vis.push_back(s.visitor_label);
    // WHY: Celeste and Harvey both call 0x27d4550 first and return 0 on a K.K. day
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
    o_today.I("visitor.ok", vis.empty() ? 0 : 1);
    o_today.I("visitor.n", static_cast<int64_t>(std::min<size_t>(vis.size(), 4)));
    for (size_t j = 0; j < 4; ++j) {
        const std::string p = "visitor." + std::to_string(j) + ".";
        const std::string lab = j < vis.size() ? vis[j] : "";
        const std::string nm = NpcName(lab);
        o_today.T(p + "name", nm);
        o_today.I(p + "name.w", nm.empty() ? 0 : widths.Measure(nm));
        o_today.T(p + "icon", lab.empty() ? "" : std::string{Key} + "icon/npc/" + lab + "?s=56");
    }
    o_today.I("chk.boc", std::find(vis.begin(), vis.end(), "boc") != vis.end());
    constexpr int DropMore = 24, DropRoom = 6;
    const bool en = l == Lang::USen || l == Lang::EUen;
    const auto clock = [&](int h) {
        return en ? std::to_string(h % 12 ? h % 12 : 12) + (h < 12 ? " AM" : " PM") : std::to_string(h) + ":00";
    };
    // WHY: patch_r1223fu31.drop_card: the card is DropMore wider and the residents' as much narrower
    const int drop_more = DropMore;
    {
        std::vector<guest::Guest> guests = GuestsToday(s, vis);
        // WHY: the visitors are the home island's; on a trip or on somebody else's island none of them is there
        const bool here = xs.home != 0 && !(place_kind >= 2 && place_kind <= 7);
        HomeTile(here ? guests : std::vector<guest::Guest>{}, s.h);
        for (size_t k = 0; k < DropPlaces; ++k)
            if (xs.place[k] > 0)
                guests.push_back({std::string{DropFlags[k].label}, {}, chk_day > 0 && (drop_mask >> k & 1)});
        const guest::Listed list = guest::List(std::move(guests), s.h, DropRoom);
        const std::vector<guest::Guest>& drop = list.show;
        const int nd = static_cast<int>(drop.size()), cols = nd <= 2 ? std::max(nd, 1) : (nd + 1) / 2;
        const double step = cols == 1 ? 0 : (cols == 2 ? (nd == 2 ? 118 : 104) : 76);
        // WHY: patch_r1223fu31.drop_card: with three names a row the card is DropMore wider and the residents' as much narrower, so the outer names keep 18 px to its edge
        constexpr int Face = 72, Air = 8, Room = 236;
        std::vector<int> wide(drop.size());
        for (int j = 0; cols == 3 && j < nd; ++j) {
            wide[static_cast<size_t>(j)] = std::max(Face, pub::LineW(widths, NpcName(drop[static_cast<size_t>(j)].who), 20));
        }
        const int mid = 158 + drop_more / 2;
        std::vector<long> at(drop.size());
        for (int j = 0; j < nd; ++j) {
            const int row = j / cols, in_row = row ? nd - cols : cols;
            at[static_cast<size_t>(j)] = std::lround(mid + (j % cols - (in_row - 1) / 2.0) * step);
        }
        // WHY: six faces stand 76 px apart; names wider than that would run into each other, so their row takes the card's width
        for (int first = 0; cols == 3 && first < nd; first += cols) {
            const int n = std::min(cols, nd - first);
            int sum = 0;
            bool meet = false;
            for (int j = first; j < first + n; ++j) {
                sum += wide[static_cast<size_t>(j)];
                meet = meet || (j > first && (wide[static_cast<size_t>(j - 1)] + wide[static_cast<size_t>(j)]) / 2 + Air > step);
            }
            if (!meet || n < 2)
                continue;
            const int air = std::clamp((Room + drop_more - sum) / (n - 1), 0, Air);
            int x = mid - (sum + air * (n - 1)) / 2;
            for (int j = first; j < first + n; ++j) {
                at[static_cast<size_t>(j)] = x + wide[static_cast<size_t>(j)] / 2;
                x += wide[static_cast<size_t>(j)] + air;
            }
        }
        for (size_t j = 0; j < drop.size(); ++j) {
            const std::string p = "chk.drop." + std::to_string(j);
            const auto& [who, stay, on] = drop[j];
            const bool rest = list.more > 0 && j + 1 == drop.size(), later = !on && stay.At(s.h) == guest::When::Later;
            o_today.T(p + ".icon", std::string{Key} + "icon/npc/" + who +
                                      (nd == 1 ? "?s=131" : (nd == 2 ? "?s=106" : (nd <= 4 ? "?s=86" : "?s=72"))));
            o_today.T(p + ".name", rest ? std::string{l == Lang::EUde ? "weitere" : "more"} : NpcName(who));
            o_today.T(p + ".chip", rest ? "+" + std::to_string(list.more) : later ? clock(stay.from) : std::string{});
            o_today.I(p + ".far", rest || later);
            const int row = static_cast<int>(j) / cols;
            o_today.I(p + ".x", at[j]);
            o_today.I(p + ".y", nd == 1 ? 226 : (nd == 2 ? 222 : 190 + row * 105));
            o_today.I(p + ".nm", nd >= 3);
            o_today.I(p + ".ny", nd >= 3 ? 190 + row * 105 + (nd <= 4 ? 99 : 94) : 0);
            o_today.I(p + ".cy", nd == 1 ? 322 : nd == 2 ? 306 : 190 + row * 105 + (nd <= 4 ? 57 : 52));
            o_today.I(p + ".done", on && !rest);
            o_today.I(p + ".dms", ChkAutoMs("drop." + who, on && !rest));
        }
        for (size_t j = drop.size(); j < DropRoom; ++j)
            o_today.I("chk.drop." + std::to_string(j) + ".nm", 0), o_today.I("chk.drop." + std::to_string(j) + ".far", 0);
        o_today.I("chk.drop.n", list.all);
        o_today.I("chk.drop.done", list.done);
        o_today.T("chk.drop.face", drop.empty() ? "" : std::string{Key} + "icon/npc/" + drop[0].who + "?s=46");
    }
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
            continue;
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
    constexpr int TalkW = 544, Side = 18, ResFace = 96;
    const double pitch = two ? std::min(160.0, (523.0 - drop_more) / cols) : std::min(100.0, (TalkW - drop_more - 2.0 * Side - ResFace) / 4);
        for (int j = 0; j < nres; ++j) {
        const int row = j / cols, in_row = row == 0 ? std::min(nres, cols) : nres - cols;
        const std::string p = "chk.res." + std::to_string(j);
        o_today.I(p + ".x", std::lround(586 + drop_more / 2 + (j % cols - (in_row - 1) / 2.0) * pitch));
        // WHY: critic 12-20 (D15): one row of faces left a band under the title; the row sits on the card's middle
        o_today.I(p + ".y", two ? 182 + row * 98 : 220);
        o_today.I(p + ".ny", two ? 214 + row * 98 : 284);
    }
    o_today.I("chk.res.n", nres);
    o_today.I("chk.drop.more", drop_more);
    o_today.T("visitor.note", "");
    TodoFacts(s, gdt.m, gdt.d, bd, vis);
}

void Publisher::TodoFacts(const live::LiveSnapshot& s, int gm, int gdd,
                          const std::vector<std::pair<int, std::string>>& bd, const std::vector<std::string>& vis) {
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const bool de = l == Lang::EUde;
    Catalog* cat = services.catalog;
    const auto count = [&](std::string_view pre) {
        int n = 0, done = 0;
        for (const ChkRow& r : chk_rows)
            if (r.key.starts_with(pre) && (r.key.size() == pre.size() || std::isdigit(static_cast<unsigned char>(r.key[pre.size()])))) {
                ++n;
                done += r.on || r.hand;
            }
        return std::pair{done, n};
    };
    const auto of = [&](int a, int b) {
        return std::to_string(a) + (de ? " von " : " of ") + std::to_string(b);
    };
    const auto did = [&](std::string_view who) {
        return chk_day > 0 && visit::Done(who, [&](const char* f) { return PlayerFlag(s, f); });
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
        auto [td, tn] = count("furn");
        const auto [nd, nn] = count("nest");
        td += nd;
        tn += nn;
        rows.push_back({de ? "Bäume schütteln" : "Shake trees", of(td, tn), "icon/menu/Pear", td >= tn});
        const auto [wd, wn] = count("water");
        std::string ws;
        if (xs.field_ok && chk_field.flowers > 0)
            ws = of(chk_field.watered, chk_field.flowers);
        rows.push_back({de ? "Blumen gießen" : "Water flowers", ws, "icon/menu/Watering", wd > 0});
    }
    const size_t room = rows.empty() ? 0 : rows.size() + 2;
    bool gift = false;
    for (const auto& [day, who] : bd)
        if (!who.empty() && gm >= 1 && gm <= 12 && day - gdd <= 7 && !gift && rows.size() < room) {
            const std::string nm = cat ? cat->VillagerName(l, who) : std::string{};
            if (nm.empty()) continue;
            const std::string when = dates::Day(l, [this](auto... a) { return Msg(a...); }, gm, day);
            std::string what = de ? "Geschenk für " + nm : nm + "'s birthday gift";
            if (DrawnW(widths, what, 26) + 16 + DrawnW(widths, when, 26) > 384)
                what[what.rfind(' ')] = '\n';
            rows.push_back({what, when,
                            "icon/menu/WPaperGreen", false});
            gift = true;
        }
    struct V {
        const char* who;
        const char* en;
        const char* de;
        bool named;
        bool buy = false;
    };
    constexpr V Vs[] = {{"fox", "Shop at Redd's", "Bei Reiner einkaufen", false, true},
                        {"cml", "Buy a rug from Saharah", "Bei Aziza einkaufen", false, true},
                        {"skk", "See Kicks", "Schuhe bei Schubert", false},
                        {"tkk", "K.K. plays tonight", "K.K. spielt heute Abend", false},
                        {"gst", "", "", true},
                        {"gul", "", "", true}};
    std::vector<Row> guests;
    std::vector<todo::Guest> names;
    for (const auto& v : Vs)
        if (here(v.who)) {
            const std::string lab = *std::find_if(vis.begin(), vis.end(), [&](const std::string& x) { return x.starts_with(v.who); });
            // WHY: in STR_SNpcName gst is Wisp, gul is Gulliver and gulB his pirate Gullivarrr
            const std::string nm = NpcName(lab);
            if (nm == lab)
                continue;
            guests.push_back({v.named ? (de ? nm + " helfen" : "Help " + nm) : std::string{de ? v.de : v.en}, "",
                              "icon/npc/" + lab, did(lab)});
            names.push_back({nm, v.buy});
        }
    const size_t left = room - rows.size();
    if (guests.size() > left && left > 0) {
        Row rest = guests[left - 1];
        rest.t = todo::Joined({names.begin() + static_cast<ptrdiff_t>(left - 1), names.end()}, de);
        for (size_t i = left; i < guests.size(); ++i)
            rest.done = rest.done && guests[i].done;
        guests.resize(left);
        guests.back() = rest;
    }
    if (left > 0)
        rows.insert(rows.end(), guests.begin(), guests.end());
    int done = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
        const std::string p = "td.v." + std::to_string(i) + ".";
        o_today.T(p + "t", rows[i].t);
        o_today.T(p + "s", rows[i].sub);
        o_today.T(p + "pic", std::string{Key} + rows[i].pic + "?s=48&trim=1");
        o_today.I(p + "done", rows[i].done);
        o_today.I(p + "sx", rows.size() % 2 && i + 1 == rows.size() ? 590 : 0);
        done += rows[i].done;
    }
    o_today.I("td.v.n", static_cast<int64_t>(rows.size()));
    o_today.I("td.v.pairs", static_cast<int64_t>(rows.size() / 2 * 2));
    o_today.I("td.v.lone", rows.size() % 2);
    o_today.I("td.v.lone.y", static_cast<int64_t>(rows.size() / 2 * 96));
    o_today.T("td.v.head", rows.empty() ? "" : of(done, static_cast<int>(rows.size())));
}

}
