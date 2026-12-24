// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: read from the save (Land.Shop, acnh_live.h M::Stock*): Nook Shopping's daily selection, Redd's boat, Leif's stall, the Able Sisters' racks; not read: the catalog cursor, Kicks' and Saharah's stock, today's orders, Daisy Mae's last price, Label's theme and what the player wears
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_collection_data.h"
#include "acnh_critters.h"
#include "acnh_field.h"
#include "acnh_lang.h"
#include "acnh_lang_grammar.h"
#include "acnh_shops.h"

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {

using namespace pub;

namespace {

constexpr const char* kDot = "  \xC2\xB7  ";

std::string Clock(int h) {
    if (h == 12)
        return "noon";
    const int c = h % 12 ? h % 12 : 12;
    return std::to_string(c) + (h < 12 || h == 24 ? " AM" : " PM");
}

int ForcedId() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.shops2", b) > 0)
        return std::clamp(std::atoi(b), 0, 12);
#endif
    return 0;
}

int IdOf(std::string_view who) {
    if (who == "boc")
        return 2;
    if (who == "bey")
        return 3;
    if (who == "chy")
        return 4;
    if (who == "fox")
        return 5;
    if (who == "slo")
        return 6;
    if (who == "skk")
        return 7;
    if (who == "cml")
        return 8;
    if (who == "hgc")
        return 9;
    if (who == "hgh")
        return 10;
    return 0;
}

const char* const kTitles[] = {"", "Nook Shopping", "Daisy Mae", "C.J.", "Flick", "Jolly Redd",
                               "Leif", "Kicks", "Saharah", "Label", "Mabel", "Nook Stop", "Able Sisters"};
const char* const kSec1[] = {"If you order today", "If you buy now", "Next Sunday", "If you sell your fish to C.J.",
                             "If you sell your bugs to Flick", "If you buy it", "Her theme today", "To open the Able Sisters",
                             "Nook Miles+ today"};
const char* const kSec2[] = {"Orders today", "Selling them", "Sells best to C.J.", "Sells best to Flick",
                             "On the boat today", "Leif sells today", "Kicks sells today", "Saharah sells today",
                             "What you wear today", "To upgrade Nook's Cranny", "Today's selection",
                             "Nearest to done", "Done today"};
constexpr int kNS1 = sizeof(kSec1) / sizeof(kSec1[0]);
constexpr int kNS2 = sizeof(kSec2) / sizeof(kSec2[0]);
constexpr int kGridN = 10;

const char* const kWday[] = {"Sun.", "Mon.", "Tue.", "Wed.", "Thu.", "Fri.", "Sat."};
std::string DayWord(int64_t day) {
    const Ymd d = CivilFromDays(day);
    const int wd = static_cast<int>(((day % 7) + 11) % 7); // WHY: 1970-01-01 was a Thursday
    std::string m = MonthShort[d.m - 1];
    return std::string{kWday[wd]} + " " + m + (m == "May" ? " " : ". ") + std::to_string(d.d);
}
int Wday(int64_t day) {
    return static_cast<int>(((day % 7) + 11) % 7);
}

struct Tile {
    std::string lab, val, sub;
    int ic = 1;
    std::string pic;
};
struct Seg {
    int kind = 0;
    std::string t;
    bool sub = false;
};

}

// WHY: the Nook Stop is stage IdrOffice01 with the player in cDemoTalk and the camera in cDemo; the counter talks are told apart by the camera
bool Publisher::NookStopAt(const live::LiveSnapshot& s) const {
    return s.stage_name == "IdrOffice01" && s.player_ok && s.camera_ok && s.player.name == "cDemoTalk" &&
           s.camera.name == "cDemo" && s.talk_label.empty();
}

void Publisher::BuildShops2(const live::LiveSnapshot& s) {
    const int forced = ForcedId();
    const bool talking = talk.phase == TalkSession::Phase::Talk;
    nookstop_in = !forced && NookStopAt(s);
    const int talk_id = talking ? IdOf(talk.who) : 0;
    // WHY: inside the Able Sisters (structure 24) the shop screen shows what is sold; a talk there keeps it unless the talker has a screen
    const bool tailor_here = live::SceneStructure(s.stage_name) == 24;
    const int id = forced ? forced : nookstop_in ? 1 : talk_id == 10 && tailor_here ? 12 : talk_id ? talk_id : tailor_here ? 12 : 0;
    const auto bit = [](int i) { return i ? uint32_t{1} << i : 0u; };
    s2_closed.Step(bit(id) | bit(talk_id) | bit(!forced && tailor_here ? 12 : 0), s.SceneKnown() && !s.stage_name.empty());
    s2_in = id != 0;
    s2_id = id;
    Catalog* cat = services.catalog;
    o_s2.Clear();
    const bool on = id != 0 && !s2_closed.Is(id) && cat && lang >= 0;
    o_s2.I("s2.on", on ? 1 : 0);
    o_s2.I("s2.id", on ? id : 0);
    for (int i = 1; i <= 10; ++i)
        o_s2.I("s2.is." + std::to_string(i), on && id == i && !(i == 1 && nookstop_in) ? 1 : 0);
    o_s2.I("s2.is.11", on && id == 1 && nookstop_in ? 1 : 0);
    o_s2.I("s2.is.12", on && id == 12 ? 1 : 0);
    if (!on)
        return;
    const Lang l = static_cast<Lang>(lang);
    const bool wallet_ok = s.wallet >= 0;
    const int64_t wallet = s.wallet;
    const int slots = std::clamp(s.pocket_slots, 0, static_cast<int>(s.pockets.size()));
    const auto icon = [](uint16_t it, int px) {
        return std::string{Key} + "icon/item/" + std::to_string(it) + "?s=" + std::to_string(px) + "&trim=1";
    };
    const auto name_of = [&](uint16_t it, uint32_t free) {
        return ItemTitle(s, it, free, false);
    };
    const auto find_label = [&](std::string_view lab) -> uint16_t {
        for (const auto& it : cat->Items())
            if (it.label == lab)
                return it.id;
        return 0;
    };
    const auto count_in = [&](uint16_t it, bool chest) {
        int n = 0;
        if (!it)
            return 0;
        if (!chest) {
            for (int i = 0; i < slots; ++i)
                if (!s.pockets[i].Empty() && s.pockets[i].id == it)
                    n += StackCount(*cat, s.pockets[i]);
        } else {
            for (const auto& c : s.chest)
                if (!c.Empty() && c.id == it)
                    n += StackCount(*cat, c);
        }
        return n;
    };
    const int64_t today = s.clock_ok ? GameDay(s) : 0;
    const auto hours = [&](int shop) -> std::string {
        if (!s.clock_ok)
            return "";
        const auto at = shops::At(shops::HoursOf(shop, shops::kOrdinance), s.h, s.mi);
        return at.open ? "until " + Clock(at.hour) : "closed, opens " + Clock(at.hour);
    };

    std::string fact, kind, name, look_icon, look_bg, band_txt, band_icon, band_face;
    std::string kicon;
    std::string nr;
    std::string nrt = "Not read yet";
    int band = -1;
    std::vector<Seg> segs;
    int s1 = 0, s2 = 0;
    std::vector<Tile> t1;
    std::string note, msg;
    std::vector<Tile> u;
    struct Slot {
        uint16_t id;
        uint32_t free;
        int count;
        int64_t each;
        std::string tag = {};
    };
    std::vector<Slot> grid;
    bool grid_on = false, label_page = false;
    const auto stock_grid = [&](const live::Item* it, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            if (it[i].Empty())
                continue;
            if (name_of(it[i].id, it[i].free).empty())
                continue;
            const auto* ci = cat->FindItem(it[i].id);
            grid.push_back({it[i].id, it[i].free, 1, ci && ci->price > 0 ? ci->price : 0});
        }
        grid_on = !grid.empty();
    };
    // WHY: PlayerOther.ItemCollectBit is the catalog: a bit clear = the player never owned the item
    const auto not_owned = [&](std::vector<Slot>& g) {
        if (!xs.collect_ok)
            return;
        size_t n = 0;
        for (const auto& x : g)
            n += x.tag.empty() && !xs.Collected(x.id) ? 1 : 0;
        // WHY: the smaller group carries the tag, so a new player's page is not one tag repeated on every item
        const bool few = n * 2 <= g.size();
        for (auto& x : g)
            if (x.tag.empty() && xs.Collected(x.id) != few)
                x.tag = few ? "· new to you" : "· owned";
    };

    const auto wallet_segs = [&] {
        if (wallet_ok) {
            segs.push_back({0, "In your wallet", true});
            segs.push_back({1, "", false});
            segs.push_back({0, Num(wallet), false});
        }
    };
    const Tile wallet_tile{"Wallet after", "", wallet_ok ? "from " + Num(wallet) : "", 1, ""};

    switch (id) {
    case 1: {
        if (nookstop_in) {
            fact = "At the Resident Services terminal";
            kind = "Nook Miles";
            look_icon = std::string{Key} + "ui/icon/milec?s=190";
            if (s.miles >= 0)
                name = Num(s.miles) + " Miles";
            const int got = xs.daily[live::ExtraSnapshot::Stop];
            if (got >= 0) {
                band = got > 0 ? 0 : 1;
                band_txt = got > 0 ? "Today's login Miles: collected" : "Today's login Miles: not collected yet";
                // WHY: the game's login day count is EventFlagsPlayerParam RcoMachineDailyLoginDays
                const int days = xs.daily[live::ExtraSnapshot::LoginDays];
                if (days > 0)
                    band_txt += std::string{kDot} + "login day " + std::to_string(days);
            }
            // WHY: a Bell voucher is 500 Miles and sells for a quarter of its catalog price
            if (abd_voucher < 0) {
                abd_voucher = 0;
                for (const auto& it : cat->Items())
                    if (it.price > 0 && cat->ItemName(Lang::USen, it.id) == "Bell voucher") {
                        abd_voucher = it.price / 4;
                        break;
                    }
            }
            if (s.miles >= 500 && abd_voucher > 0) {
                segs.push_back({0, "Could buy " + std::to_string(s.miles / 500) + " Bell vouchers", true});
                segs.push_back({1, "", false});
                segs.push_back({0, Num((s.miles / 500) * abd_voucher), false});
            }
            // WHY: today's Nook Miles+ tasks are EventFlagsLifeSupportDailyParam
            struct Task {
                std::string title;
                uint32_t prog, goal;
                int64_t miles;
                bool done;
            };
            std::vector<Task> tasks;
            const Bcsv* nmp = cat->Table("EventFlagsLifeSupportDailyParam");
            for (const uint16_t tid : s.nmp_order) {
                if (!nmp || tasks.size() >= 5 || tid >= s.nmp_flags.size())
                    continue;
                for (size_t r = 0; r < nmp->Rows(); ++r) {
                    if (nmp->U(r, Bcsv::Key("UniqueID", "u16")) != tid)
                        continue;
                    const uint32_t goal = nmp->U(r, Bcsv::Key("MaxValue", "u16"));
                    const uint32_t ms = nmp->U(r, Bcsv::Key("MsID", "u16"));
                    const uint32_t reward = nmp->U(r, Bcsv::Key("Reward", "u16"));
                    const uint32_t prog = std::min<uint32_t>(s.nmp_flags[tid], goal);
                    const bool five = s.nmp_bonus[tid] && xs.nmp_ok && (xs.bonus_v[tid] || xs.five_quest == tid);
                    const int mult = five ? 5 : s.nmp_bonus[tid] ? 2 : 1;
                    char lab[16];
                    std::snprintf(lab, sizeof lab, "%03u", ms);
                    const uint32_t item = nmp->U(r, Bcsv::Key("ItemNameUniqueID", "u16"));
                    std::string title;
                    if (item != 0xFFFE && item != 0xFFFF)
                        title = ComposeItemMessage(*cat, l, "System/NookMilage/NookMilagePlus_Title", lab,
                                                   static_cast<uint16_t>(item), 1, s.case_table.get());
                    if (title.empty())
                        title = Msg("System/NookMilage/NookMilagePlus_Title", lab);
                    tasks.push_back({title, prog, goal, int64_t(reward) * mult, s.nmp_reward[tid] || prog >= goal});
                    break;
                }
            }
            const std::string mpic = std::string{Key} + "ui/icon/milec?s=44";
            int ndone = 0;
            int64_t open_m = 0, got_m = 0;
            for (const auto& k : tasks) {
                ndone += k.done;
                (k.done ? got_m : open_m) += k.miles;
            }
            if (!tasks.empty()) {
                s1 = 8;
                t1.push_back({"Done today", std::to_string(ndone) + " of " + std::to_string(tasks.size()),
                              "Nook Miles+ tasks", 0, ""});
                if (open_m > 0)
                    t1.push_back({"Miles still to earn", Num(open_m), "from the tasks left", 2, mpic});
                else
                    t1.push_back({"Miles earned", Num(got_m), "from today's tasks", 2, mpic});
            }
            if (s.clock_ok) {
                const int left = 24 * 60 - shops::DayMinute(s.h, s.mi);
                t1.push_back({"New tasks", "5 AM", "in " + (left >= 60 ? std::to_string(left / 60) + " h " : std::string{}) +
                                                       std::to_string(left % 60) + " min", 0, ""});
            }
            std::vector<const Task*> order;
            for (const auto& k : tasks)
                order.push_back(&k);
            std::stable_sort(order.begin(), order.end(), [](const Task* a, const Task* b) {
                if (a->done != b->done)
                    return !a->done;
                return int64_t(a->prog) * 1000 / std::max<uint32_t>(a->goal, 1) >
                       int64_t(b->prog) * 1000 / std::max<uint32_t>(b->goal, 1);
            });
            for (const Task* k : order) {
                if (u.size() >= 2)
                    break;
                const std::string val = k->done ? "Done"
                                                 : (k->goal >= 1000 ? Num(k->prog) + " of " + Num(k->goal)
                                                                    : std::to_string(k->prog) + " of " +
                                                                          std::to_string(k->goal));
                u.push_back({k->title, val, (k->done ? "earned " : "pays ") + Num(k->miles) + " Miles", 0, ""});
            }
            if (!u.empty())
                s2 = ndone == static_cast<int>(tasks.size()) ? 12 : 11;
            if (u.size() == 1)
                u.clear();
            if (u.empty() && s.stock_ok) {
                stock_grid(s.stock_catalog.data(), s.stock_catalog.size());
                if (grid_on) {
                    s2 = 10;
                    if (s.clock_ok) {
                        const int left = 24 * 60 - shops::DayMinute(s.h, s.mi);
                        note = "new selection at 5 AM, in " +
                               (left >= 60 ? std::to_string(left / 60) + " h " : std::string{}) +
                               std::to_string(left % 60) + " min";
                    }
                }
            }
            if (t1.size() == 1 && s.wallet >= 0)
                t1.insert(t1.begin(), {"In your wallet", Num(wallet), "to spend at the counter", 1, ""});
            break;
        }
        // WHY: the orders sent and the catalog's cursor are not in the save; the daily selection is Land.Shop 0x4907B4, all ten
        s1 = -1;
        if (wallet_ok)
            fact = Num(wallet) + " Bells in your wallet";
        s2 = -1;
        if (s.stock_ok)
            stock_grid(s.stock_catalog.data(), s.stock_catalog.size());
        if (grid_on) {
            s2 = 10;
            not_owned(grid);
        }
        if (s.clock_ok) {
            const int left = 24 * 60 - shops::DayMinute(s.h, s.mi);
            note = "new at 5 AM, in " + (left >= 60 ? std::to_string(left / 60) + " h " : std::string{}) +
                   std::to_string(left % 60) + " min";
        }
        break;
    }
    case 2: {
        const int64_t price = s.kabu_sun > 0 && s.kabu_sun < 10000 ? s.kabu_sun : 0;
        // WHY: the screen opens only while talking to her, and she visits on Sunday mornings
        const bool here = true;
        const uint16_t kabu = 2632; // WHY: item 2632 is a bunch of 10 turnips
        look_icon = icon(kabu, 190);
        name = ItemTitle(s, kabu);
        {
            size_t i = 0;
            while (i < name.size() && std::isdigit(static_cast<unsigned char>(name[i])))
                ++i;
            if (i > 0 && i < name.size() && name[i] == ' ')
                name = name.substr(i + 1);
            if (!name.empty())
                name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
        }
        if (name.empty())
            name = "Turnips";
        band_face.clear();
        int held = 0;
        for (int i = 0; i < slots; ++i)
            held += field::Turnips(s.pockets[i].id);
        const int64_t n = price > 0 && wallet_ok ? wallet / (price * 10) * 10 : 0;
        if (here) {
            fact = held > 0 ? Num(held) + " turnips in your pockets" : "No turnips in your pockets";
            if (price > 0) {
                segs.push_back({0, "Her price today", true});
                segs.push_back({1, "", false});
                segs.push_back({0, Num(price), false});
                segs.push_back({0, "a turnip", true});
            }
            s1 = 1;
            if (price > 0)
                t1.push_back({"Most you can buy", Num(n), "costs " + Num(n * price), 2, icon(kabu, 44)});
            t1.push_back({"Wallet after", price > 0 && wallet_ok ? Num(wallet - n * price) : "",
                          price > 0 && wallet_ok ? "if you buy them all" : "", 1, ""});
        } else {
            fact = "Sundays, 5 AM till noon";
            band = 2;
            band_txt = held > 0 ? Num(held) + " turnips in your pockets" : "None in your pockets";
            if (price > 0) {
                segs.push_back({0, "Her price this week", true});
                segs.push_back({1, "", false});
                segs.push_back({0, Num(price), false});
                segs.push_back({0, "a turnip", true});
            }
            s1 = 2;
            if (s.clock_ok) {
                const int64_t nxt = today + (7 - Wday(today)) % 7 + (Wday(today) == 0 ? 7 : 0);
                const int64_t d = nxt - today;
                t1.push_back({"She comes back", DayWord(nxt), "in " + std::to_string(d) + (d == 1 ? " day" : " days"),
                              0, ""});
            }
            if (price > 0)
                t1.push_back({"You could buy", Num(n), "at this week's price", 2, icon(kabu, 44)});
        }
        s2 = -1;
        break;
    }
    case 3:
    case 4: { // WHY: C.J. and Flick pay 1.5 times Nook's price
        const int ck = id == 3 ? 1 : 0;
        const char* who = id == 3 ? "C.J." : "Flick";
        const char* what = id == 3 ? "fish" : "bugs";
        const auto is_kind = [&](uint16_t it) {
            for (const auto& c : cat->Critters(ck))
                if (c.item == it)
                    return true;
            return false;
        };
        const auto donated = [&](uint16_t it) {
            return std::find(s.donated.begin(), s.donated.end(), it) != s.donated.end();
        };
        std::vector<Slot> held;
        for (int i = 0; i < slots; ++i) {
            const live::Item& it = s.pockets[i];
            if (it.Empty() || !is_kind(it.id))
                continue;
            const auto* ci = cat->FindItem(it.id);
            const int64_t each = ci && ci->price > 0 ? ci->price / 4 : 0;
            const int n = StackCount(*cat, it);
            auto g = std::find_if(held.begin(), held.end(), [&](const Slot& x) { return x.id == it.id; });
            if (g == held.end())
                held.push_back({it.id, it.free, n, each});
            else
                g->count += n;
        }
        int64_t tot = 0, nk = 0;
        int nf = 0;
        for (auto& g : held) {
            const int keep = s.donated_ok && !donated(g.id) ? 1 : 0;
            const int k = std::max(0, g.count - keep);
            tot += k * g.each * 3 / 2;
            nk += k * g.each;
            nf += k;
            if (k > 0)
                grid.push_back({g.id, g.free, k, g.each * 3 / 2, keep ? "+1 kept" : ""});
        }
        const Slot* lk = nullptr;
        if (s.bag_cursor >= 0 && s.bag_cursor < slots && !s.pockets[s.bag_cursor].Empty())
            for (const auto& g : held)
                if (g.id == s.pockets[s.bag_cursor].id)
                    lk = &g;
        if (!lk && !held.empty())
            lk = &*std::max_element(held.begin(), held.end(), [](const Slot& a, const Slot& b) {
                return a.each * a.count < b.each * b.count;
            });
        if (lk) {
            look_icon = icon(lk->id, 190);
            const CritterInfo ci = FindCritterInfo(*cat, ck, lk->id);
            if (id == 3) { // WHY: the game has no habitat texture, so the catch card's water stands in
                const std::string pl = ci.place[0];
                const int wt = pl.find("Pond") != std::string::npos                                        ? 1
                               : pl.find("Sea") != std::string::npos || pl.find("Pier") != std::string::npos ? 2
                                                                                                        : 0;
                look_bg = std::string{Key} + "ui/crit/wpic/1/0?w=260&h=260&bare=1&water=" + std::to_string(wt);
            }
            const bool de = l == Lang::EUde;
            std::string place = ci.place[de ? 1 : 0];
            if (!de && !place.empty() && place[0] >= 'A' && place[0] <= 'Z')
                place[0] = static_cast<char>(place[0] - 'A' + 'a');
            kind = std::string{id == 3 ? (de ? "Fisch" : "Fish") : (de ? "Insekt" : "Bug")} + (place.empty() ? "" : kDot + place);
            kicon = std::string{Key} + (id == 3 ? "ui/tex/LBookCatBtnS_00/IconCatFish^s?w=34&h=34&fill=fit&c=ffffffff" : "ui/tex/LBookCatBtnS_00/IconCatInsect^s?w=34&h=34&fill=fit&c=ffffffff");
            name = name_of(lk->id, lk->free);
            if (s.donated_ok) {
                band = donated(lk->id) ? 0 : 1;
                band_txt = band ? "Keep one for the museum - not donated yet" : "Donated to the museum";
                band_face = std::string{Key} + "icon/npc/owl?s=36&trim=1";
            }
            segs.push_back({0, std::string{who} + " pays", true});
            segs.push_back({1, "", false});
            segs.push_back({0, Num(lk->each * 3 / 2), false});
        } else {
            kind = std::string{"In your pockets"};
            nrt = std::string{"No "} + what + " in your pockets";
            nr = std::string{"Hold "} + (id == 3 ? "a fish" : "a bug") + " to see what " + who + " pays";
            segs.push_back({0, std::string{who} + " pays", true});
            segs.push_back({2, "", false});
            segs.push_back({0, "Nook's Cranny", true});
        }
        s1 = id == 3 ? 3 : 4;
        int nkeep = 0;
        for (const auto& g : held)
            nkeep += s.donated_ok && !donated(g.id) ? 1 : 0;
        t1.push_back({std::string{who} + " pays in all", slots ? Num(tot) : "",
                      "for " + std::to_string(nf) + (id == 3 ? " fish" : nf == 1 ? " bug" : " bugs") +
                          (nkeep > 0 ? ", " + std::to_string(nkeep) + " kept" : ""),
                      1, ""});
        t1.push_back({"Nook's would pay", slots ? Num(nk) : "", slots ? Num(tot - nk) + " less" : "", 1, ""});
        s2 = id == 3 ? 2 : 3;
        note = "best first";
        std::stable_sort(grid.begin(), grid.end(),
                         [](const Slot& a, const Slot& b) { return a.each * a.count > b.each * b.count; });
        if (lk && grid.size() > 1) {
            const uint16_t hid = lk->id;
            grid.erase(std::remove_if(grid.begin(), grid.end(), [&](const Slot& g) { return g.id == hid; }),
                       grid.end());
            note = std::string{"the rest of your "} + what + ", best first";
        }
        grid_on = !grid.empty();
        if (!grid_on)
            msg = std::string{"No "} + what + " to sell in your pockets";
        break;
    }
    case 5: {
        // WHY: TalkSNpc fox/SP_fox 020: one art piece per customer per day
        // WHY: the price is ItemParam.Price of each real work; a forgery sells at its real twin's price
        name = "Paintings and statues";
        // WHY: a forgery is the item labelled "<real label>Fake"; a work of art is an item of an ItemKind that has forgeries
        std::unordered_map<std::string, const Catalog::Item*> by_label;
        std::vector<uint32_t> art_kinds;
        if (s.stock_ok) {
            stock_grid(s.stock_redd.data(), s.stock_redd.size());
            for (const auto& ci : cat->Items())
                if (!ci.label.empty())
                    by_label.emplace(ci.label, &ci);
            for (const auto& [l, ci] : by_label) {
                if (l.size() <= 4 || l.compare(l.size() - 4, 4, "Fake") != 0)
                    continue;
                const auto f = by_label.find(l.substr(0, l.size() - 4));
                if (f != by_label.end() && std::find(art_kinds.begin(), art_kinds.end(), f->second->kind) == art_kinds.end())
                    art_kinds.push_back(f->second->kind);
            }
        }
        int real = 0, fake = 0;
        int64_t lo = 0, hi = 0;
        for (auto& g : grid) {
            const auto* ci = cat->FindItem(g.id);
            if (!ci || ci->label.empty())
                continue;
            const std::string& l = ci->label;
            const Catalog::Item* twin = nullptr;
            if (l.size() > 4 && l.compare(l.size() - 4, 4, "Fake") == 0) {
                const auto f = by_label.find(l.substr(0, l.size() - 4));
                if (f == by_label.end())
                    continue;
                twin = f->second;
                g.tag = "fake", ++fake;
            } else if (std::find(art_kinds.begin(), art_kinds.end(), ci->kind) != art_kinds.end()) {
                twin = ci;
                g.tag = "real", ++real;
            } else {
                continue;
            }
            g.each = twin->price > 0 ? twin->price : 0;
            if (g.each > 0) {
                lo = lo == 0 ? g.each : std::min(lo, g.each);
                hi = std::max(hi, g.each);
            }
        }
        const auto in_museum = [&](uint16_t it) {
            return std::find(s.donated.begin(), s.donated.end(), it) != s.donated.end();
        };
        if (s.donated_ok)
            for (auto& g : grid)
                if (g.tag == "real" && in_museum(g.id))
                    g.tag = "real, donated";
        const auto rank = [](const Slot& g) {
            return g.tag == "real" ? 0 : g.tag == "real, donated" ? 1 : g.tag.empty() ? 2 : 3;
        };
        std::stable_sort(grid.begin(), grid.end(), [&](const Slot& a, const Slot& b) { return rank(a) < rank(b); });
        const Slot* pick = nullptr;
        for (const auto& g : grid)
            if (rank(g) <= 1) {
                pick = &g;
                break;
            }
        look_icon = pick ? ItemArt(*cat, pick->id, 190) : std::string{Key} + "ui/npcphoto?who=fox&s=190";
        if (pick) {
            name = name_of(pick->id, pick->free);
            const bool need = s.donated_ok && pick->tag == "real";
            kind = std::string{"Real"} + (s.donated_ok ? std::string{kDot} + (need ? "not in the museum yet" : "in the museum") : "");
            kicon = std::string{Key} + "ui/tex/LBookDetail/IconMuseum^s?w=34&h=34&fill=fit";
            segs.push_back({0, "Redd's price", true});
            segs.push_back({1, "", false});
            segs.push_back({0, Num(pick->each), false});
        } else if (fake > 0) {
            name = "No real art today";
            wallet_segs();
        } else {
            wallet_segs();
        }
        s1 = -1;
        if (wallet_ok)
            fact = Num(wallet) + " Bells in your wallet";
        if (wallet_ok && pick && pick->each > 0 && s1 >= 0)
            t1.push_back({wallet >= pick->each ? "Wallet after" : "Short by",
                          Num(wallet >= pick->each ? wallet - pick->each : pick->each - wallet), "if you buy it", 1, ""});
        else if (wallet_ok)
            t1.push_back(wallet_tile);
        int in_mus = -1;
        if (s.donated_ok) {
            in_mus = 0;
            for (const auto& w : coll::Artworks)
                in_mus += in_museum(w.id);
        }
        s2 = 4;
        note = "";
        if (s.stock_ok && real + fake > 0)
            note = std::to_string(real) + " real, " + std::to_string(fake) + " fake";
        if (in_mus >= 0)
            note += (note.empty() ? "" : kDot) + std::string{"museum "} + std::to_string(in_mus) + " of " +
                    std::to_string(coll::Artworks.size());
        break;
    }
    case 12: {
        if (wallet_ok)
            fact = Num(wallet) + " Bells in your wallet";
        s1 = -1;
        if (s.stock_ok)
            stock_grid(s.stock_tailor.data(), s.stock_tailor.size());
        s2 = grid_on ? 5 : -1;
        if (grid_on) {
            int64_t all = 0;
            for (const auto& g : grid)
                all += g.each;
            note = all > 0 ? "all " + std::to_string(grid.size()) + " for " + Num(all) + " Bells" : "";
            not_owned(grid);
            // WHY: the tailor's cursor is not read, so the card holds the first piece on the racks the player never owned
            for (const auto& g : grid)
                if (xs.collect_ok && !xs.Collected(g.id)) {
                    look_icon = ItemArt(*cat, g.id, 190);
                    name = name_of(g.id, g.free);
                    kind = "You never owned it";
                    kicon = std::string{Key} + "ui/tex/LCatalogMenuShopBtn/DeviceIconShopCartL^t?w=34&h=34&fill=fit";
                    if (g.each > 0) {
                        segs.push_back({0, "Mabel's price", true});
                        segs.push_back({1, "", false});
                        segs.push_back({0, Num(g.each), false});
                    }
                    break;
                }
        }
        break;
    }
    case 6:
    case 7:
    case 8: { // WHY: the visitors' stall stock is not read
        const int shop = id == 6 ? 5 : id == 7 ? 2 : 3;
        fact = std::string{"On the plaza today"} + kDot + hours(shop);
        look_icon = std::string{Key} + "ui/npcphoto?who=" + (id == 6 ? "slo" : id == 7 ? "skk" : "cml") + "&s=190";
        name = id == 6 ? "Shrubs and seeds" : id == 7 ? "Shoes and bags" : kTitles[id];
        s1 = 5;
        if (id == 6 && s.stock_ok) // WHY: Leif's stall is Land.Shop 0x490B38; Kicks' and Saharah's stock is not found
            stock_grid(s.stock_leif.data(), s.stock_leif.size());
        if (id == 8) {
            if (wallet_ok)
                t1.push_back({"In your wallet", Num(wallet), "to spend at her carpet", 1, ""});
        } else {
            wallet_segs();
            int64_t all = 0, lo = 0, hi = 0;
            bool lo_set = false;
            for (const auto& g : grid) {
                all += g.each;
                if (g.each <= 0)
                    continue;
                lo = lo_set ? std::min(lo, g.each) : g.each;
                lo_set = true;
                hi = std::max(hi, g.each);
            }
            if (grid_on && all > 0) {
                const int n = static_cast<int>(grid.size());
                note = "all " + std::to_string(n) + " for " + Num(all) + " Bells";
                fact = hours(shop);
                not_owned(grid);
                const Slot* fresh = nullptr;
                for (const auto& g : grid)
                    if (!fresh && xs.collect_ok && !xs.Collected(g.id))
                        fresh = &g;
                if (fresh) {
                    look_icon = icon(fresh->id, 190);
                    name = name_of(fresh->id, fresh->free);
                    kind = "You never owned it";
                    kicon = std::string{Key} + "ui/tex/LCatalogMenuShopBtn/DeviceIconShopCartL^t?w=34&h=34&fill=fit";
                    segs.clear();
                    segs.push_back({0, "His price", true});
                    segs.push_back({1, "", false});
                    segs.push_back({0, Num(fresh->each), false});
                }
            }
        }
        if (id == 8) {
            const uint16_t tk = find_label("RollanTicket");
            band = 2;
            band_txt = "Pay in Bells or with a Saharah Ticket";
            if (tk)
                band_icon = icon(tk, 34);
            band_face = std::string{Key} + "icon/npc/cml";
            if (tk) {
                const int p = count_in(tk, false), c = count_in(tk, true);
                t1.push_back({"Saharah Tickets", std::to_string(p + c),
                              std::to_string(p) + " in your pockets, " + std::to_string(c) + " in storage", 2,
                              icon(tk, 44)});
            }
        }
        s2 = grid_on ? id - 1 : -1;
        break;
    }
    case 9: {
        // WHY: TalkSNpc hgc/SP_hgc 041 gives the ticket's rule and price; her theme of the day is not read
        const uint16_t tk = find_label("TailorTicket");
        const int p = count_in(tk, false), c = count_in(tk, true);
        std::string cap; // WHY: the first number in her ticket line, as the game writes it in this language
        if (const auto m = cat->Message(l, "TalkSNpc/hgc/SP_hgc")) {
            const std::string t = m->Text("041");
            for (size_t i = t.find_first_of("0123456789"); i != std::string::npos && i < t.size(); ++i) {
                const char ch = t[i];
                if (std::isdigit(static_cast<unsigned char>(ch)) ||
                    ((ch == ',' || ch == '.' || ch == '\'') && i + 1 < t.size() &&
                     std::isdigit(static_cast<unsigned char>(t[i + 1]))))
                    cap += ch;
                else
                    break;
            }
        }
        if (tk) {
            const bool de = l == Lang::EUde;
            label_page = true;
            o_s2.T("s2.lb.h", de ? "Mode-Aufgaben" : "Fashion challenges");
            o_s2.T("s2.lb.a", de ? "Zieh dich nach ihrem Thema an" : "Dress to her theme");
            o_s2.T("s2.lb.b", de ? "Daf\xC3\xBCr gibt es ein Geschenk" : "She gives you a gift for it");
            o_s2.T("s2.lb.t.i", icon(tk, 112));
            o_s2.T("s2.lb.t.n", name_of(tk, 0));
            const std::string ps = std::to_string(p), cs = std::to_string(c);
            o_s2.T("s2.lb.t.v", p + c == 0 ? std::string{de ? "Keins in Taschen oder Lager" : "None in pockets or storage"}
                                : c == 0   ? ps + (de ? " in den Taschen" : " in your pockets")
                                : p == 0   ? cs + (de ? " im Lager" : " in storage")
                                : de       ? ps + " in den Taschen, " + cs + " im Lager"
                                           : ps + " in pockets, " + cs + " in storage");
            o_s2.T("s2.lb.t.r", cap.empty() ? std::string{}
                                : de        ? "Zahlt ein Teil bis " + cap + " Bells"
                                            : "Worth up to " + cap + " Bells");
            const auto* sp = cat->FindSpecialNpc("hgc");
            const int keep[2] = {sp ? sp->photo : -1, sp ? sp->poster : -1};
            for (int k = 0; k < 2; ++k) {
                const bool have = xs.collect_ok && keep[k] >= 0 && xs.Collected(static_cast<uint16_t>(keep[k])),
                           lack = xs.collect_ok && keep[k] >= 0 && !have;
                const std::string at = "s2.lb.k" + std::to_string(k);
                o_s2.T(at, std::string{Key} + "ui/tkeep?k=1&w=272&h=308&t=" + std::to_string(k) + "&s=" + (have ? "2" : "1") + "&who=hgc");
                o_s2.T(at + ".l", k == 0 ? lack ? de ? "Noch kein Foto" : "No photo yet" : de ? "Foto" : "Photo"
                                  : lack ? de ? "Noch kein Poster" : "No poster yet"
                                         : "Poster");
            }
        } else {
            nr = "Label's ticket is not read from the game";
        }
        s1 = -1;
        s2 = -1;
        break;
    }
    case 10: {
        // WHY: the game's EventFlagsLandParam EnableTailorBuild says whether the Able Sisters can be built
        fact = xs.tailor_ready > 0 ? "Able Sisters: ready to be built" : "Able Sisters not built yet";
        look_icon = std::string{Key} + "ui/npcphoto?who=hgh&s=190";
        name = "Visiting today";
        band = 2;
        band_txt = "Find her in the plaza";
        wallet_segs();
        s1 = -1;
        s2 = -1;
        break;
    }
    default:
        break;
    }
    if (!fact.empty())
        fact[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(fact[0])));

    o_s2.T("s2.fact", fact);
    o_s2.I("s2.lb", label_page ? 1 : 0);
    const bool cat_page = (id == 1 && !nookstop_in) || (id == 6 && grid_on && look_icon.find("npcphoto") != std::string::npos) ||
                          (id == 12 && look_icon.empty()) || label_page,
               big = (id == 1 || id == 6 || id == 5 || id == 12) && grid_on,
               sec1 = !t1.empty() && s1 >= 0 && !(id == 1 && nookstop_in && big);
    // WHY: the sections sit at fixed places (look card 134, section 1 452, section 2 756); a missing one lifts the rest
    const bool compact = !cat_page && (band < 0 || band_txt.empty());
    const bool tiny = compact && segs.empty() && kind.empty();
    // WHY: the merchant stands framed in the looking-at card, as the villager card frames its poster (photo, pins, name plate)
    const bool mf = id >= 2 && id != 11 && !cat_page && !look_icon.empty();
    const bool mf_disc = mf && look_icon.find("npcphoto") == std::string::npos;
    static const char* const kWho[] = {"", "", "boc", "bey", "chy", "fox", "slo", "skk", "cml", "hgc", "hgh", "", "hgh"};
    // WHY: with a merchant the card is 20 short of full height (230 inside), so the item and the poster read as its main pictures
    const int cut = mf ? 20 : tiny ? 140 : compact ? 80 : 0;
    const int lift_px = (!cat_page ? (sec1 ? 0 : -320) : (sec1 ? -320 : -622)) - cut;
    const bool lift = lift_px != 0;
    if (!sec1) {
        t1.clear();
        s1 = -1;
    }
    if (mf && band >= 0 && !band_txt.empty()) {
        kind = band_txt;
        kicon = !band_icon.empty()                               ? band_icon
                : band_face.find("npc/owl") != std::string::npos ? std::string{Key} + "ui/tex/LBookDetail/IconMuseum^s?w=34&h=34&fill=fit"
                                                                 : std::string{};
        band = -1;
        band_txt.clear();
    }
    const bool mf_k = mf && !kind.empty(), mf_p = mf && !segs.empty();
    o_s2.I("s2.mf.k", mf_k ? 1 : 0);
    o_s2.I("s2.mf.d", mf_disc ? 1 : 0);
    o_s2.I("s2.mf.fx", mf && !mf_disc ? -69 : 0);
    o_s2.I("s2.mf.p", mf_p ? 1 : 0);
    o_s2.I("s2.mf.ty", !mf_k && !mf_p ? 80 : !mf_k ? 20 : !mf_p ? 10 : 0);
    o_s2.I("s2.mf.ky", mf_p ? 0 : 30);
    o_s2.I("s2.mf.py", mf_k ? 0 : -36);
    o_s2.I("s2.look.card", cat_page ? 0 : 1);
    o_s2.I("s2.mf", mf ? 1 : 0);
    o_s2.T("s2.mf.photo", mf ? std::string{Key} + "ui/npcphoto?who=" + kWho[id] + "&s=190" : std::string{});
    o_s2.T("s2.mf.name", mf ? kTitles[id] : "");
    o_s2.I("s2.sec2", s2 >= 0 || grid_on || !u.empty() ? 1 : 0);
    o_s2.I("s2.y1", lift_px);
    o_s2.I("s2.big", big ? 1 : 0);
    o_s2.I("s2.sec1", sec1 ? 1 : 0);
    o_s2.I("s2.look.on", look_icon.empty() ? 0 : 1);
    o_s2.I("s2.look.wt", look_bg.empty() ? 0 : 1);
    o_s2.T("s2.look.bg", look_bg);
    o_s2.T("s2.look.icon", look_icon);
    const bool no_band = band < 0 || band_txt.empty();
    o_s2.I("s2.hty", tiny ? -6 : no_band ? (kind.empty() ? 6 : -4) : 0);
    o_s2.I("s2.fly", no_band ? -96 : 0);
    o_s2.I("s2.hmn", 10 - cut / 20);
    o_s2.I("s2.hfy", -cut);
    o_s2.I("s2.htx", tiny ? -140 : 0);
    o_s2.I("s2.hsc", tiny ? 423 : compact ? 654 : 962);
    o_s2.T("s2.look.kind", kind);
    o_s2.I("s2.look.kic", kicon.empty() ? 0 : 1);
    o_s2.T("s2.look.kicon", kicon);
    o_s2.T("s2.look.name", nr.empty() ? name : "");
    o_s2.I("s2.look.nr", nr.empty() ? 0 : 1);
    o_s2.T("s2.look.nrt", nr.empty() ? "" : nrt);
    o_s2.T("s2.look.nrs", nr);
    o_s2.I("s2.look.nr2", !nr.empty() && band < 0 ? 1 : 0);
    o_s2.I("s2.look.nr1", !nr.empty() && band >= 0 ? 1 : 0);
    o_s2.T("s2.nrt", "Not read yet");
    for (int k = 0; k < 3; ++k)
        o_s2.I("s2.band.k" + std::to_string(k), band == k ? 1 : 0);
    o_s2.T("s2.band.txt", band >= 0 ? band_txt : "");
    o_s2.I("s2.band.ic", band >= 0 && !band_icon.empty() ? 1 : 0);
    o_s2.T("s2.band.icon", band_icon);
    const int tx0 = band_icon.empty() ? 18 : 18 + 56;
    o_s2.I("s2.band.tx", tx0 - 18);
    o_s2.I("s2.band.fon", band >= 0 && !band_face.empty() ? 1 : 0);
    o_s2.T("s2.band.face", band_face);
    o_s2.I("s2.band.fx", tx0 + static_cast<int64_t>(widths.Measure(band_txt)) * 4 / 10 + 19);
    int64_t x = 0, x_end = 0;
    int nt = 0, nb = 0;
    int64_t tx_at[6] = {}, bx_at[3] = {};
    for (const auto& g : segs) {
        if (g.kind == 2) {
            x += 36;
        } else if (g.kind == 1) {
            if (nb < 3) {
                bx_at[nb] = x;
                const std::string p = "s2.fb." + std::to_string(nb++) + ".";
                o_s2.I(p + "on", 1);
                o_s2.I(p + "x", x);
            }
            x_end = x + 30;
            x += 30 + 8;
        } else if (nt < 6) {
            tx_at[nt] = x;
            const std::string p = "s2.f." + std::to_string(nt++) + ".";
            o_s2.I(p + "ink", g.sub ? 0 : 1);
            o_s2.I(p + "sub", g.sub ? 1 : 0);
            o_s2.T(p + "txt", g.t);
            o_s2.I(p + "x", x);
            x_end = x + DrawnW(widths, g.t, 34);
            x += DrawnW(widths, g.t, 34) + 10;
        }
    }
    for (int k = 0; k < 6; ++k)
        o_s2.I("s2.fc." + std::to_string(k) + ".x", tx_at[k] - x_end / 2);
    for (int k = 0; k < 3; ++k)
        o_s2.I("s2.fbc." + std::to_string(k) + ".x", bx_at[k] - x_end / 2);
    o_s2.I("s2.look.kcx", -((kicon.empty() ? 0 : 48 + 14) + DrawnW(widths, kind, 34)) / 2);
    for (; nt < 6; ++nt) {
        const std::string p = "s2.f." + std::to_string(nt) + ".";
        o_s2.I(p + "ink", 0);
        o_s2.I(p + "sub", 0);
        o_s2.T(p + "txt", "");
        o_s2.I(p + "x", 0);
    }
    for (; nb < 3; ++nb) {
        const std::string p = "s2.fb." + std::to_string(nb) + ".";
        o_s2.I(p + "on", 0);
        o_s2.I(p + "x", 0);
    }

    for (int k = 0; k < kNS1; ++k)
        o_s2.I("s2.s1." + std::to_string(k), k == s1 ? 1 : 0);
    for (int k = 0; k < kNS2; ++k)
        o_s2.I("s2.s2." + std::to_string(k), k == s2 ? 1 : 0);
    const auto tiles = [&](const std::string& pre, const std::vector<Tile>& ts, int n) {
        for (int i = 0; i < n; ++i) {
            const std::string p = pre + std::to_string(i) + ".";
            const Tile t = i < static_cast<int>(ts.size()) ? ts[static_cast<size_t>(i)] : Tile{"", "", "", 0, ""};
            o_s2.T(p + "lab", t.lab);
            o_s2.T(p + "val", t.val);
            o_s2.T(p + "sub", t.sub);
            const int ic = t.val.empty() ? 0 : t.ic;
            o_s2.I(p + "bell", ic == 1 ? 1 : 0);
            o_s2.I(p + "pic", ic == 2 ? 1 : 0);
            o_s2.T(p + "src", ic == 2 ? t.pic : "");
            o_s2.I(p + "vx", ic ? 56 : 0);
            o_s2.I(p + "nr", !t.lab.empty() && t.val.empty() ? 1 : 0);
        }
    };
    o_s2.I("s2.t.n2", sec1 && t1.size() <= 2 ? 1 : 0);
    o_s2.I("s2.t.n3", sec1 && t1.size() == 3 ? 1 : 0);
    tiles("s2.t2.", t1.size() <= 2 ? t1 : std::vector<Tile>{}, 2);
    tiles("s2.t3.", t1.size() == 3 ? t1 : std::vector<Tile>{}, 3);
    o_s2.T("s2.note", note);
    o_s2.I("s2.u.on", u.empty() ? 0 : 1);
    tiles("s2.u.", u, 2);
    o_s2.I("s2.g.on", grid_on ? 1 : 0);
    const int ng = grid_on ? std::min<int>(big ? kGridN : 6, static_cast<int>(grid.size())) : 0;
    std::vector<int> row_two(kGridN / 3 + 1, 0), row_low(kGridN / 3 + 1, 0);
    for (int i = 0; i < ng; ++i) {
        const Slot& g = grid[static_cast<size_t>(i)];
        const std::string nm = name_of(g.id, g.free), ct = !g.tag.empty() ? g.tag : "x" + std::to_string(g.count);
        const int nmw = DrawnW(widths, nm, 26), cw = DrawnW(widths, ct, 26);
        const bool cnt = (g.count > 1 || !g.tag.empty()) && nmw > 0, two = nmw > NameFits(GridNameW);
        if (two) row_two[static_cast<size_t>(i / 3)] = 1;
        if (cnt && (two || nmw + 10 + cw > NameFits(GridNameW))) row_low[static_cast<size_t>(i / 3)] = 1;
    }
    const int rows_n = (ng + 2) / 3;
    bool two_any = false;
    for (int r = 0; r < rows_n; ++r) two_any = two_any || (!big && row_two[static_cast<size_t>(r)] != 0);
    // WHY: Nook Shopping stands as Nook Stop's medallions (manifest rows 97 apart, Nook Stop's 99); a caption row takes 20 more
    const bool tight = id == 1 && !nookstop_in && big;
    std::vector<int> row_cap(kGridN / 3 + 1, 0), row_at(kGridN / 3 + 2, 0);
    for (int i = 0; tight && i < ng; ++i) {
        const Slot& g = grid[static_cast<size_t>(i)];
        if ((g.count > 1 || !g.tag.empty()) && DrawnW(widths, name_of(g.id, g.free), 26) > 0)
            row_cap[static_cast<size_t>(i / 3)] = 1;
    }
    for (int r = 0; r < rows_n; ++r)
        row_at[static_cast<size_t>(r + 1)] = row_at[static_cast<size_t>(r)] + 99 + (row_cap[static_cast<size_t>(r)] ? 20 : 0) +
                                             (row_two[static_cast<size_t>(r)] ? 10 : 0);
    const int last = std::max(rows_n, 1) - 1;
    const int last_bottom = row_cap[static_cast<size_t>(last)] ? 100 : row_two[static_cast<size_t>(last)] ? 78 : 68;
    // WHY: Redd's boat and the Able Sisters' racks stand as a shelf of tiles (5 or 3 to a row, 248 px tall), the card closing under one or two rows
    const bool shelf = (id == 5 || id == 12) && grid_on;
    const int shelf_cols = ng <= 6 ? 3 : 5, shelf_rows = (ng + shelf_cols - 1) / shelf_cols;
    const int bgn = shelf   ? (shelf_rows <= 1 ? 14 : 27)
                    : tight ? std::min(27, (48 + row_at[static_cast<size_t>(last)] + last_bottom + 19) / 20)
                            : std::min(27, 6 * std::max(rows_n, 1) + (big ? 2 : 3)),
              sgn = rows_n == 1 ? 6 : 11;
    o_s2.I("s2.shelf3", shelf && shelf_cols == 3 ? 1 : 0);
    o_s2.I("s2.shelf5", shelf && shelf_cols == 5 ? 1 : 0);
    o_s2.I("s2.noshelf", shelf ? 0 : 1);
    o_s2.I("s2.bgn", bgn);
    o_s2.I("s2.bgt", big ? lift_px + 320 : 0);
    o_s2.I("s2.bgy", (bgn - 27) * 20 + (big ? lift_px + 320 : 0));
    o_s2.I("s2.sgn", sgn);
    o_s2.I("s2.sgt", big ? 0 : lift_px);
    o_s2.I("s2.sgy", (sgn - 11) * 20 + (big ? 0 : lift_px));
    // WHY: the cart marks the pieces never owned only when they are the fewer, so a new player's racks are not one mark repeated
    int n_new = 0;
    for (int i = 0; i < ng; ++i)
        n_new += xs.collect_ok && !xs.Collected(grid[static_cast<size_t>(i)].id) ? 1 : 0;
    const bool few_new = xs.collect_ok && n_new * 2 <= ng;
    for (int i = 0; i < kGridN; ++i) {
        const std::string p = "s2.g." + std::to_string(i) + ".";
        if (i >= ng) {
            o_s2.I(p + "on", 0);
            o_s2.T(p + "icon", "");
            o_s2.T(p + "name", "");
            o_s2.T(p + "count", "");
            o_s2.T(p + "txt", "");
            o_s2.I(p + "cx", 0);
            o_s2.I(p + "cx2", 0);
            o_s2.I(p + "l2", 0);
            o_s2.I(p + "y", 0);
            o_s2.I(p + "yn", 0);
            o_s2.I(p + "yp", 0);
            o_s2.T(p + "pt", "");
            o_s2.I(p + "ptx", 0);
            o_s2.I(p + "ny", 0);
            o_s2.I(p + "new", 0);
            o_s2.T(p + "kicon", "");
            o_s2.I(p + "fake", 0);
            continue;
        }
        const Slot& g = grid[static_cast<size_t>(i)];
        const std::string nm = name_of(g.id, g.free);
        o_s2.I(p + "on", 1);
        o_s2.T(p + "icon", ItemArt(*cat, g.id, 96));
        // WHY: a name measured as two lines (l2) gets its break where the lines are most even, so the device never draws it as one
        std::string shown = nm;
        if (DrawnW(widths, nm, 26) > (shelf ? (shelf_cols == 5 ? 186 : 330) : NameFits(GridNameW))) {
            size_t best = std::string::npos;
            int worst = 1 << 30;
            for (size_t sp = nm.find(' '); sp != std::string::npos; sp = nm.find(' ', sp + 1)) {
                const int a = DrawnW(widths, nm.substr(0, sp), 26), b = DrawnW(widths, nm.substr(sp + 1), 26);
                if (std::max(a, b) < worst)
                    worst = std::max(a, b), best = sp;
            }
            // WHY: a word too wide for a shelf tile's line (Magic-academy) breaks after its hyphen, as the game's names do; a name that splits at a space within the label's wrap width (tile - 8) never does
            size_t hy = std::string::npos;
            const bool space_fits = best != std::string::npos && worst <= (shelf_cols == 5 ? 210 : 364);
            for (size_t h = nm.find('-'); shelf && !space_fits && h != std::string::npos; h = nm.find('-', h + 1)) {
                const int a = DrawnW(widths, nm.substr(0, h + 1), 26), b = DrawnW(widths, nm.substr(h + 1), 26);
                if (std::max(a, b) < worst)
                    worst = std::max(a, b), hy = h;
            }
            if (hy != std::string::npos)
                shown.insert(hy + 1, "\n");
            else if (best != std::string::npos)
                shown[best] = '\n';
        }
        o_s2.T(p + "name", shown);
        const std::string tx = Num(g.each * g.count), ct = !g.tag.empty() ? g.tag : "x" + std::to_string(g.count);
        const int nmw = DrawnW(widths, nm, 26), cw = DrawnW(widths, ct, 26), tw = DrawnW(widths, tx, 34);
        const bool cnt = (g.count > 1 || !g.tag.empty()) && nmw > 0, two = nmw > NameFits(GridNameW),
                   low = cnt && (tight || row_low[static_cast<size_t>(i / 3)] || two || nmw + 10 + cw > NameFits(GridNameW));
        o_s2.I(p + "cx", cnt && !low ? nmw + 10 : 0);
        o_s2.I(p + "cx2", low && tw > 0 ? tw + 10 : 0);
        o_s2.I(p + "l2", two ? 1 : 0);
        const bool rtwo = row_two[static_cast<size_t>(i / 3)] != 0;
        const int y = lift_px + (tight ? row_at[static_cast<size_t>(i / 3)] - (i / 3) * 97 : big ? (i / 3) * 23 : two_any ? -8 : 0);
        o_s2.I(p + "y", y);
        
        const bool leif = id == 6 && big && std::find(row_two.begin(), row_two.end(), 1) != row_two.end();
                o_s2.I(p + "yn", leif ? y + (two ? -16 : 10) : y - (rtwo ? (two ? 16 : -16) : 0));
        o_s2.I(p + "yp", y + (rtwo || leif ? 10 : 0));
        const std::string bullet = "\xC2\xB7 ";
        o_s2.T(p + "count", !cnt ? std::string{} : low && ct.starts_with(bullet) ? ct.substr(bullet.size()) : ct);
        o_s2.T(p + "txt", tx);
        const std::string pt = tx;
        o_s2.T(p + "pt", pt);
        o_s2.I(p + "ptx", -(31 + DrawnW(widths, pt, shelf ? 26 : 34)) / 2);
        o_s2.I(p + "ny", shelf && shelf_cols == 5 && shown.find('\n') == std::string::npos ? 15 : 0);
        const bool fresh = id == 12 && few_new && !xs.Collected(g.id), real = id == 5 && g.tag.starts_with("real");
        o_s2.I(p + "new", fresh || real ? 1 : 0);
        o_s2.I(p + "fake", id == 5 && g.tag == "fake" ? 1 : 0);
        o_s2.T(p + "kicon", real    ? std::string{Key} + "ui/check?d=44"
                            : fresh ? std::string{Key} + "ui/tex/LCatalogMenuShopBtn/DeviceIconShopCartL^t?w=34&h=34&fill=fit"
                                    : std::string{});
    }
    const bool m_on = !grid_on && u.empty() && !msg.empty();
    o_s2.I("s2.m.on", m_on ? 1 : 0);
    o_s2.T("s2.m.txt", m_on ? msg : "");
    o_s2.T("s2.m.sub", m_on && msg.find("not read") != std::string::npos ? "It shows here once the module reads it" : "");
}

}
