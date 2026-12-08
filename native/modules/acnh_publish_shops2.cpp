// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The v5 shops 2 moments (mocks/p3 nookshopping, daisy, cjflick, redd, visitor-shop, label): one page ("shops2", ui.pg 40)
// whose words and numbers come from here. It opens while the player talks to the one who sells (the talk session's
// partner): Daisy Mae (boc), C.J. (chy), Flick (bey), Jolly Redd (fox), Leif (slo), Kicks (skk), Saharah (cml) and
// Label (hgc); its Island button (s2.close) sends it away until that talk ends. Nothing tells that the Nook Shopping
// catalog is open, so that screen only shows through the diagnostics property.
//   s2.on, s2.id               up, and which screen (1 Nook Shopping, 2 Daisy, 3 C.J., 4 Flick, 5 Redd, 6 Leif,
//                              7 Kicks, 8 Saharah, 9 Label); s2.is.<id> 1 for the one shown (the title plates)
//   s2.fact                    the line beside the title
//   s2.look.*                  the looking-at card: on, icon, kind, name; the band (k0 done, k1 alert, k2 total; txt,
//                              ic/icon its picture, tx the text's offset, fon/face/fx the face); the fact line as text
//                              runs s2.f.<i>.{ink,sub,txt,x} and bells s2.fb.<j>.{on,x}
//   s2.s1.<k>, s2.t.*          the first section's title (SEC1 order) and its 2 or 3 tiles: lab, val, sub, ic (0 none,
//                              1 bell, 2 picture), pic, vx (the value's offset)
//   s2.s2.<k>, s2.note         the second section's title (SEC2 order) and its note; then one of: s2.g.on with the six
//                              list slots s2.g.<i>.* (as shop.b.*), s2.u.on with two tiles s2.u.<i>.*, or s2.m.on with
//                              one line s2.m.txt (what the module cannot read, said); s2.g.<i>.cx2 (a count after the
//                              price) and .l2 (a name on two lines, the price under it)
//   s2.g.<i>.y/yn/yp           the slot's, name line's and price line's y offsets (s2.y1 and rows; -16/+10 two lines)
//   s2.look.card, s2.y1, s2.big  Nook Shopping (shop9): no looking-at card, the sections 320 px up, and the daily
//                              selection's ten slots (s2.g.0-9, four rows) in a card down to the screen's foot
// Read from the save (Land.Shop, acnh_live.h M::Stock*): Nook Shopping's daily selection, Redd's boat (real or fake by
// item id), Leif's stall. What the game holds that is not read yet (each one shown absent, never made up): the catalog
// item the cursor is on, Kicks' and Saharah's stock, Nook Shopping's orders today, Daisy Mae's price last week, Label's
// theme and what the player wears.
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

constexpr const char* kDot = "  \xC2\xB7  "; // FIX-p3-shared 8: the design's wider gaps

std::string Clock(int h) {
    if (h == 12)
        return "noon";
    const int c = h % 12 ? h % 12 : 12;
    return std::to_string(c) + (h < 12 || h == 24 ? " AM" : " PM");
}

// Diagnostics only: `adb shell setprop debug.acnh.shops2 <id>` shows that screen (shots without the visitor), "" ends it.
int ForcedId() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.shops2", b) > 0)
        return std::clamp(std::atoi(b), 0, 10);
#endif
    return 0;
}

int IdOf(std::string_view who) {
    if (who == "boc")
        return 2;
    if (who == "chy")
        return 3;
    if (who == "bey")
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
                               "Leif", "Kicks", "Saharah", "Label", "Mabel"};
// the section titles, in the order of patch_v5shops2.py SEC1 / SEC2
const char* const kSec1[] = {"If you order today", "If you buy now", "Next Sunday", "If you sell your fish to C.J.",
                             "If you sell your bugs to Flick", "If you buy it", "Her theme today", "To open the Able Sisters",
                             "Nook Miles+ today"};
const char* const kSec2[] = {"Orders today", "Selling them", "Sells best to C.J.", "Sells best to Flick",
                             "On the boat today", "Leif sells today", "Kicks sells today", "Saharah sells today",
                             "What you wear today", "To upgrade Nook's Cranny", "Today's selection",
                             "Nearest to done", "Done today"};
constexpr int kNS1 = sizeof(kSec1) / sizeof(kSec1[0]);
constexpr int kNS2 = sizeof(kSec2) / sizeof(kSec2[0]);
constexpr int kGridN = 10; // grid slots: six, all ten of Nook Shopping's daily selection (patch_v5shop9 s2.g.6-9)

const char* const kWday[] = {"Sun.", "Mon.", "Tue.", "Wed.", "Thu.", "Fri.", "Sat."};
std::string DayWord(int64_t day) { // "Sun. Dec. 13"
    const Ymd d = CivilFromDays(day);
    const int wd = static_cast<int>(((day % 7) + 11) % 7); // 1970-01-01 was a Thursday
    std::string m = MonthShort[d.m - 1];
    return std::string{kWday[wd]} + " " + m + (m == "May" ? " " : ". ") + std::to_string(d.d);
}
int Wday(int64_t day) {
    return static_cast<int>(((day % 7) + 11) % 7);
}

struct Tile {
    std::string lab, val, sub;
    int ic = 1; ///< 0 none, 1 bell, 2 picture
    std::string pic;
};
struct Seg {
    int kind = 0; ///< 0 text, 1 bell, 2 gap
    std::string t;
    bool sub = false;
};

} // namespace

// The Nook Stop (the Resident Services terminal, Nook Shopping): stage IdrOffice01 with the player in cDemoTalk and the
// camera in cDemo (probe3 2026-12-07). The counter talks (Tom Nook, Isabelle) are told apart by the camera: see the
// shops7 report for what the diagnostics hold showed.
bool Publisher::NookStopAt(const live::LiveSnapshot& s) const {
    return s.stage_name == "IdrOffice01" && s.player_ok && s.camera_ok && s.player.name == "cDemoTalk" &&
           s.camera.name == "cDemo" && s.talk_label.empty();
}

void Publisher::BuildShops2(const live::LiveSnapshot& s) {
    const int forced = ForcedId();
    const bool talking = talk.phase == TalkSession::Phase::Talk;
    nookstop_in = !forced && NookStopAt(s);
    const int id = forced ? forced : nookstop_in ? 1 : talking ? IdOf(talk.who) : 0;
    if (id == 0)
        s2_dismissed = false; // the talk is over: the next one opens it again
    s2_in = id != 0;
    Catalog* cat = services.catalog;
    o_s2.Clear();
    const bool on = id != 0 && !s2_dismissed && cat && lang >= 0;
    o_s2.I("s2.on", on ? 1 : 0);
    o_s2.I("s2.id", on ? id : 0);
    // the Nook Stop keeps id 1 (its page and routing) but draws its own title (s2.is.11, patch_v5progress)
    for (int i = 1; i <= 10; ++i)
        o_s2.I("s2.is." + std::to_string(i), on && id == i && !(i == 1 && nookstop_in) ? 1 : 0);
    o_s2.I("s2.is.11", on && id == 1 && nookstop_in ? 1 : 0);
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
    std::string kicon; // the kind line's glyph (the game's menu icon), drawn before its words
    std::string nr; // not read: the looking-at card shows the page-states pair (title + this line), never an error title
    std::string nrt = "Not read yet"; // the pair's title (34)
    int band = -1; // 0 done, 1 alert, 2 total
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
        std::string tag = {}; ///< drawn after the name in the count's place (Redd's "real" / "fake")
    };
    std::vector<Slot> grid;
    bool grid_on = false;
    // a stock list from the save (live::LiveSnapshot stock_*): every item in the game's order, at its catalog price
    const auto stock_grid = [&](const live::Item* it, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            if (it[i].Empty())
                continue;
            // shops11 (judge b07: a leaf with no name over "888"): an item with no name in the player's language is not
            // one the shop shows, so it takes no slot
            if (name_of(it[i].id, it[i].free).empty())
                continue;
            const auto* ci = cat->FindItem(it[i].id);
            grid.push_back({it[i].id, it[i].free, 1, ci && ci->price > 0 ? ci->price : 0});
        }
        grid_on = !grid.empty();
    };

    const auto wallet_segs = [&] {
        if (wallet_ok) {
            segs.push_back({0, "In your wallet", true});
            segs.push_back({1, "", false});
            segs.push_back({0, Num(wallet), false});
        }
    };
    // the design's "Wallet after": the price is not read, so the value stays absent and the line under it is the wallet
    const Tile wallet_tile{"Wallet after", "", wallet_ok ? "from " + Num(wallet) : "", 1, ""};

    switch (id) {
    case 1: { // Nook Shopping
        if (nookstop_in) { // the Nook Stop terminal: the player's Miles, today's login Miles and Nook Miles+
            fact = "At the Resident Services terminal";
            kind = "Nook Miles";
            look_icon = std::string{Key} + "ui/icon/milec?s=190";
            if (s.miles >= 0)
                name = Num(s.miles) + " Miles";
            const int got = xs.daily[live::ExtraSnapshot::Stop];
            if (got >= 0) {
                band = got > 0 ? 0 : 1;
                band_txt = got > 0 ? "Today's login Miles: collected" : "Today's login Miles: not collected yet";
                // shops14a (r5 nookstop: no streak; lab14 product gap): the game's own count of login days at the
                // terminal, EventFlagsPlayerParam RcoMachineDailyLoginDays, said on the band when read
                const int days = xs.daily[live::ExtraSnapshot::LoginDays];
                if (days > 0)
                    band_txt += std::string{kDot} + "login day " + std::to_string(days);
            }
            // a Bell voucher is 500 Miles here and sells for a quarter of its catalog price (acnh_publish_abd.cpp)
            if (abd_voucher < 0) {
                abd_voucher = 0;
                for (const auto& it : cat->Items())
                    if (it.price > 0 && cat->ItemName(Lang::USen, it.id) == "Bell voucher") {
                        abd_voucher = it.price / 4;
                        break;
                    }
            }
            if (s.miles >= 500 && abd_voucher > 0) {
                // shops14a (r5 nookstop: "25 Bell vouchers 75,000" read as owned): what the Miles could buy
                segs.push_back({0, "Could buy " + std::to_string(s.miles / 500) + " Bell vouchers", true});
                segs.push_back({1, "", false});
                segs.push_back({0, Num((s.miles / 500) * abd_voucher), false});
            }
            // today's five Nook Miles+ tasks (EventFlagsLifeSupportDailyParam, as acnh_publish_today.cpp reads them)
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
            // the two tasks nearest to done (then the done ones, so the row is always whole)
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
                u.clear(); // one task alone would leave half the row empty: the section shows its line instead
            if (u.empty() && s.stock_ok) { // no tasks read: the day's Nook Shopping selection, ordered here
                stock_grid(s.stock_catalog.data(), s.stock_catalog.size());
                if (grid_on) {
                    s2 = 10;
                    if (s.clock_ok) {
                        const int left = 24 * 60 - shops::DayMinute(s.h, s.mi);
                        // shops14a (r5 nookstop: "tasks at 5 AM" named tasks not shown): the list is the selection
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
        // shop9 (owner 12-07, "it says not read yet"): the orders sent and the catalog's cursor are not in the save, so
        // the screen is built from what is: the daily selection (Land.Shop 0x4907B4, all ten) fills the lower card with
        // each item's price, and the upper card holds the wallet and the delivery day. No looking-at card: nothing
        // tells which catalog item the player looks at (patch_v5shop9 hides it with s2.look.card 0 and moves the tiles
        // up with s2.y1).
        kind = "In the Nook Shopping catalog";
        kicon = std::string{Key} + "ui/tex/LCatalogMenuShopBtn/DeviceIconShopCartL^t?w=34&h=34&fill=fit";
        s1 = 0;
        if (wallet_ok)
            t1.push_back({"In your wallet", Num(wallet), "to spend on orders", 1, ""});
        if (s.clock_ok)
            t1.push_back({"Orders arrive", DayWord(today + 1), "in your mailbox", 0, ""});
        s2 = 0;
        if (s.stock_ok)
            stock_grid(s.stock_catalog.data(), s.stock_catalog.size());
        if (grid_on)
            s2 = 10;
        if (s.clock_ok) {
            const int left = 24 * 60 - shops::DayMinute(s.h, s.mi);
            note = "new selection at 5 AM, in " + (left >= 60 ? std::to_string(left / 60) + " h " : std::string{}) +
                   std::to_string(left % 60) + " min";
        }
        // without the selection the lower card says what ordering does, never "not read"
        msg = "Orders from the catalog arrive the next day";
        break;
    }
    case 2: { // Daisy Mae
        const int64_t price = s.kabu_sun > 0 && s.kabu_sun < 10000 ? s.kabu_sun : 0;
        // the screen opens only while talking to her, and she visits on Sunday mornings: always the design's "here"
        const bool here = true;
        const uint16_t kabu = 2632; // field::Turnips: a bunch of 10
        look_icon = icon(kabu, 190);
        kind = std::string{"Stalk market"} + kDot + "bunches of 10";
        name = ItemTitle(s, kabu);
        // the game names the bunch ("10 turnips"); the design's title is the kind: drop the count, capitalise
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
        band_face.clear(); // chrome13b (c02): no face squeezed into the status pill
        int held = 0;
        for (int i = 0; i < slots; ++i)
            held += field::Turnips(s.pockets[i].id);
        const int64_t n = price > 0 && wallet_ok ? wallet / (price * 10) * 10 : 0;
        if (here) {
            fact = "On the island till noon";
            band = 0; // the design's green band
            // shops13 (judge: "97" at sub-line size): the price is the hero's fact line, the wallet the band
            band_txt = wallet_ok ? Num(wallet) + " Bells in your wallet" : "Sells them by the bunch of 10";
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
        s2 = 1;
        // shops14a (r5 daisy: "a new price at noon" told half): TalkSNpc rcm/SP_rcm_10_Renual 011, "The price is set in
        // the morning and afternoon": one price till noon, another after
        u.push_back({"Nook's Cranny buys them", "Mon. to Sat.", "one price till noon, one after", 0, ""});
        if (s.clock_ok) {
            const int64_t sun = today - Wday(today) + 7; // the coming Sunday: this week's turnips spoil then
            u.push_back({"They spoil", DayWord(here ? sun : sun + 7),
                         here ? "at 5 AM, the unsold ones rot" : "5 AM, a week after you buy", 0, ""});
        }
        break;
    }
    case 3:
    case 4: { // C.J. (fish) and Flick (bugs): 1.5 times Nook's price, one kept for the museum while not donated
        const int ck = id == 3 ? 1 : 0;
        const char* who = id == 3 ? "C.J." : "Flick";
        const char* what = id == 3 ? "fish" : "bugs";
        fact = std::string{"Here today"} + kDot + "pays 1.5x for " + what;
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
            // shops11b (judge b04): every kind held is listed, the best first; the one kept for the museum says so
            // (a kind held once and not donated: its price, "to donate", never added to the sum)
            // shops14a (r5 M19: the kept Snail listed as a sale, "375 to donate" read as a fee): a kind held once and
            // not donated is not for sale, so the list leaves it out; the hero's band and the tile's "kept" say it
            if (k > 0)
                grid.push_back({g.id, g.free, k, g.each * 3 / 2, keep ? "+1 kept" : ""});
        }
        // looking at: the cursor's catch, else the best one in the pockets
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
            if (id == 3) { // the design's water behind the fish (the game has no habitat texture: the catch card's water)
                const std::string pl = ci.place[0];
                const int wt = pl.find("Pond") != std::string::npos                                        ? 1
                               : pl.find("Sea") != std::string::npos || pl.find("Pier") != std::string::npos ? 2
                                                                                                        : 0;
                look_bg = std::string{Key} + "ui/crit/wpic/1/0?w=260&h=260&bare=1&water=" + std::to_string(wt);
            }
            // the kicker "<kind> · <place>" (FIX-shops-r6 3, the design's "Fish · river"): the place from the
            // critter's status table (acnh_critters.cpp places), mid-line so English starts lower case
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
                band_face = std::string{Key} + "icon/npc/owl?s=36&trim=1"; // Blathers takes the donation
            }
            segs.push_back({0, std::string{who} + " pays", true});
            segs.push_back({1, "", false});
            segs.push_back({0, Num(lk->each * 3 / 2), false});
            segs.push_back({2, "", false});
            segs.push_back({0, "Nook's Cranny", true});
            segs.push_back({1, "", false});
            segs.push_back({0, Num(lk->each), false});
        } else {
            kind = std::string{"In your pockets"};
            nrt = std::string{"No "} + what + " in your pockets";
            nr = std::string{"Hold "} + (id == 3 ? "a fish" : "a bug") + " to see what " + who + " pays";
            // the design's two labels, their values absent until a catch is held
            segs.push_back({0, std::string{who} + " pays", true});
            segs.push_back({2, "", false});
            segs.push_back({0, "Nook's Cranny", true});
        }
        s1 = id == 3 ? 3 : 4;
        int nkeep = 0;
        for (const auto& g : held)
            nkeep += s.donated_ok && !donated(g.id) ? 1 : 0;
        // shops13 (judge: "All your bugs" untrue when one is kept for the museum): what he pays for those sold
        t1.push_back({std::string{who} + " pays in all", slots ? Num(tot) : "",
                      "for " + std::to_string(nf) + (id == 3 ? " fish" : nf == 1 ? " bug" : " bugs") +
                          (nkeep > 0 ? ", " + std::to_string(nkeep) + " kept" : ""),
                      1, ""});
        t1.push_back({"Nook's would pay", slots ? Num(nk) : "", slots ? Num(tot - nk) + " less" : "", 1, ""});
        s2 = id == 3 ? 2 : 3;
        note = "best first";
        std::stable_sort(grid.begin(), grid.end(),
                         [](const Slot& a, const Slot& b) { return a.each * a.count > b.each * b.count; });
        // shops13 (judge: the hero's catch listed again under it): with others held, the list is the rest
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
    case 5: { // Jolly Redd
        // shops14a (r5 redd: "1 a day" cryptic): TalkSNpc fox/SP_fox 020, "a limit of one art piece per customer per day"
        // shops14e: the line took two (it ran under the title); "Here today" as Flick's and C.J.'s, the game's own words
        fact = std::string{"Here today"} + kDot + "one art piece a day";
        // shops11 (judge b07: "Jolly Redd", his boat's name, "on Redd's boat" and "On the boat today" said one thing four
        // times): his name stays in the title, the boat in the grid's title; the hero names what he sells
        kind = std::string{"Art"} + kDot + "real or fake";
        // v5 visitors: no not-read hero; his face leads. save11c (C13): the price is the game's own, ItemParam.Price of
        // each real work on the boat (a forgery is sold at its real twin's price), never a constant (the owner's tables
        // may be modded); without the boat's stock there is no price
        look_icon = std::string{Key} + "icon/npc/fox?s=190&trim=1";
        name = "Paintings and statues";
        // real or fake from the game's item table: a forgery is the item labelled "<real label>Fake"; a work of art is
        // an item of a kind (ItemParam.ItemKind) that has forgeries, so the works that are always real count too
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
            // shops11 (judge b07: a fake at "0"): he asks a forgery's real twin's price
            g.each = twin->price > 0 ? twin->price : 0;
            if (g.each > 0) {
                lo = lo == 0 ? g.each : std::min(lo, g.each);
                hi = std::max(hi, g.each);
            }
        }
        // the hero's yellow band (judge b07: an empty band under the title): the one rule that matters before buying
        band = 2;
        band_txt = "Blathers takes only the real ones";
        // shops13 (judge: 4,980 said six times): each work's price is in the boat's list; the hero's line is the
        // wallet, and the price range only when the list is not read
        if (hi > 0 && grid.empty()) {
            segs.push_back({0, "A work of art", true});
            segs.push_back({1, "", false});
            segs.push_back({0, lo == hi ? Num(hi) : Num(lo) + " to " + Num(hi), false});
        } else
            wallet_segs();
        s1 = 5;
        if (wallet_ok && hi > 0 && lo == hi)
            t1.push_back({wallet >= hi ? "Wallet after" : "Short by", Num(wallet >= hi ? wallet - hi : hi - wallet),
                          "if you buy one work of art", 1, ""});
        else if (wallet_ok)
            t1.push_back(wallet_tile);
        if (s.donated_ok) {
            int done = 0;
            for (const auto& w : coll::Artworks)
                done += std::find(s.donated.begin(), s.donated.end(), w.id) != s.donated.end();
            t1.push_back({"Donated to the museum",
                          std::to_string(done) + " of " + std::to_string(coll::Artworks.size()), "works of art", 0,
                          ""});
        }
        s2 = 4;
        note = "";
        // the boat's stock not read: the true rules of the visit in the bottom card, never a not-read line
        // shops14a (data gate: the device read Land.Shop 0x490C38 as 5 works and a chair, so "4 works and 2 pieces of
        // furniture" was no rule): his own words, fox/SP_fox 001 "fine art and rare furniture", with no counts
        u.push_back({"On his boat", "Fine art", "and rare furniture", 0, ""});
        u.push_back({"If it is fake", "Blathers refuses it", "a real one goes to the museum", 0, ""});
        if (s.stock_ok) { // Land.Shop 0x490C38: four works, then two pieces of furniture; a forgery has its own id
            if (real + fake > 0)
                note = std::to_string(real) + " real, " + std::to_string(fake) + " fake";
            if (!grid.empty())
                u.clear();
        }
        break;
    }
    case 6:
    case 7:
    case 8: { // the visitors' stalls: their stock is not read
        const int shop = id == 6 ? 5 : id == 7 ? 2 : 3;
        fact = std::string{"On the plaza today"} + kDot + hours(shop);
        kind = id == 6 ? "Plants" : id == 7 ? "Shoes and bags" : "Rug";
        kind += std::string{kDot} + (id == 8 ? "her carpet" : "his stall"); // shops10: his name once, in the grid title
        // v5 visitors: the visitor's face and stall lead the hero (no not-read look); the wallet is a tile, said once
        look_icon = std::string{Key} + "icon/npc/" + (id == 6 ? "slo" : id == 7 ? "skk" : "cml") + "?s=190&trim=1";
        // shops10 (judge b04: "Leif" four times, "Shrubs and seeds" twice): the stall's goods are the hero's name
        name = id == 6 ? "Shrubs and seeds" : id == 7 ? "Shoes and bags" : kTitles[id];
        s1 = 5;
        if (id == 6 && s.stock_ok) // Leif's stall: Land.Shop 0x490B38 (Kicks' and Saharah's stock is not found)
            stock_grid(s.stock_leif.data(), s.stock_leif.size());
        const char* back = "one visit a week at most";
        if (id == 8) { // her band fills the hero: the wallet is a tile beside her tickets
            if (wallet_ok)
                t1.push_back({"In your wallet", Num(wallet), "to spend at her carpet", 1, ""});
        } else { // Leif and Kicks: the wallet leads the hero's fact line; what he sells and his return are the tiles
            wallet_segs();
            int64_t all = 0, lo = 0, hi = 0;
            bool lo_set = false;
            for (const auto& g : grid) {
                all += g.each;
                if (g.each <= 0)
                    continue; // an unpriced item is no low and no high
                lo = lo_set ? std::min(lo, g.each) : g.each;
                lo_set = true;
                hi = std::max(hi, g.each);
            }
            if (grid_on && all > 0) {
                // shops11 (judge b08: "10 plants" over a list of 6, the wallet twice, "stall" three times): Leif's
                // whole stock shows in the tall card (as Nook Shopping's), so "If you buy it" goes and the band says
                // the sum once
                const int n = static_cast<int>(grid.size());
                band = 2;
                band_txt = "All " + std::to_string(n) + " for " + Num(all) + " Bells, " + Num(lo) + " to " + Num(hi) + " each";
            } else
                t1.push_back({"He comes back", "Next week or later", back, 0, ""});
        }
        if (id == 8) {
            const uint16_t tk = find_label("RollanTicket");
            // the design's yellow band: Saharah takes Bells or her ticket (the game's ticket icon, her face)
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
        s2 = id - 1; // 5 Leif, 6 Kicks, 7 Saharah
        if (id == 6) {
            u.push_back({"He buys weeds", "at twice", "Nook's Cranny's price", 0, ""});
            u.push_back({"Each visit", "New stock", "other shrubs and seeds", 0, ""});
        } else if (id == 7) {
            // shops14f (r5 visitor-shop M8: "If you buy it" held one tile beside an empty one): Bells only joins
            // "He comes back"; his wares (TalkSNpc SP_skk 001, SP_skk_02_Commune 003 "I sell shoes, socks, and bags")
            // take its place here
            if (t1.size() == 1)
                t1.push_back({"He takes", "Bells only", "no tickets, no Nook Miles", 0, ""});
            else
                u.push_back({"He takes", "Bells only", "no tickets, no Nook Miles", 0, ""});
            u.push_back({"He sells", "Shoes and socks", "and bags, nothing else", 0, ""});
            if (u.size() < 2)
                u.push_back({"Each visit", "New stock", "other shoes, bags and socks", 0, ""});
        } else {
            u.push_back({"Mystery set", "Wall and floor", "she picks the design", 0, ""});
            u.push_back({"She comes back", "Next week or later", back, 0, ""});
        }
        if (grid_on)
            u.clear();
        break;
    }
    case 9: { // Label
        // shops11b (judge b08: the Able Sisters' hours in her header, "her theme", "Able Sisters" and zero tickets each
        // said three times, "1 Label item" and "1 of 8 styles" not the game's): she visits, so the header says only
        // that; the ticket's rule is her own words (TalkSNpc hgc/SP_hgc 041: "exchange it for an item that costs
        // 3,000 Bells or less. Now, you can't use it at Timmy and Tommy's shop. ... I'll send my gift to you in the
        // mail"), its price read from that line; her theme of the day is not read, so no card names it
        fact = "Visiting today";
        const uint16_t tk = find_label("TailorTicket");
        const int p = count_in(tk, false), c = count_in(tk, true);
        std::string cap; // "3,000": the first number in her ticket line, as the game writes it in this language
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
        kind = std::string{"Her gift"} + kDot + "sent by mail";
        if (tk) {
            look_icon = icon(tk, 190);
            name = name_of(tk, 0);
        } else {
            nr = "Label's ticket is not read from the game";
        }
        band = 2;
        band_txt = "Use it at the Able Sisters";
        if (!cap.empty()) { // the hero's fact line: what one ticket buys
            segs.push_back({0, "One item up to", true});
            segs.push_back({1, "", false});
            segs.push_back({0, cap, false});
        }
        s1 = 6;
        if (tk)
            t1.push_back({"Your tickets", std::to_string(p + c),
                          p + c == 0 ? "none in pockets or storage"
                                     : std::to_string(p) + " in your pockets, " + std::to_string(c) + " in storage",
                          2, icon(tk, 44)});
        // SP_hgc 003 and 023-025: she names a fashion theme; the outfit needs at least a top and a bottom
        // shops13b (FIX13-LEFT: her theme is not read): the tile names her theme in the not-read look, and its sub
        // keeps the rule (a top and a bottom), so the page does not read as if it knew today's theme
        // shops14a (r5 M14: the empty tile is a placeholder): the tile says what is true without the theme, her own
        // rule (SP_hgc 002 "I'll call out a specific fashion theme", 023 "wear at least a top and bottom")
        t1.push_back({"Her theme", "Called out today", "wear at least a top and bottom", 0, ""});
        s2 = 8;
        // SP_hgc 041 (not at Timmy and Tommy's) and 73 (what she brings is on show at the tailor shop the next day)
        u.push_back({"Not taken at", "Nook's Cranny", "Timmy and Tommy refuse it", 0, ""});
        u.push_back({"Her own designs", "Next day", "on Mabel's racks", 0, ""});
        break;
    }
    case 10: { // Mabel: the game's rules for her shop and for the Cranny's upgrade, with what the save counts
        // shops11b: the Land EventFlag table names its own counters (EventFlagsLandParam notes): CountMarket1AfterBuild
        // "the small shop, which day since it opened", CountTailorBuild "the tailor shop's build-condition counter"
        // (max 99), EnableTailorBuild "build conditions met", HghPeddlerPurchaceToday "on this visit, did someone on
        // the island buy her goods". The 30 days and 200,000 Bells stay the known rules (Nookipedia: Nook's Cranny).
        const bool ready = xs.tailor_ready > 0;
        fact = ready ? "Able Sisters: ready to be built" : "Able Sisters not built yet";
        kind = std::string{"Clothes"} + kDot + "Mabel's stall";
        look_icon = std::string{Key} + "icon/npc/hgh?s=190&trim=1";
        name = "Visiting today";
        band = 2; // the design's yellow band: where to find her until the shop opens
        band_txt = "Find her in the plaza";
        wallet_segs();
        s1 = 7;
        if (xs.hgh_bought < 0 || xs.tailor_count < 0 || xs.tailor_ready < 0) { // flags not read: the known rules
            // shops13b (FIX13-LEFT: goals shown when her flags are not read): the same three tiles as a read, each in
            // the not-read look (a labelled tile with no value), since a failed read shows nothing of its own
            // shops14a (r5 M14: three empty tiles are placeholders): her own words instead, TalkSNpc hgh/SP_hgh_00_Peddler
            // 008 ("selling first thing in the morning until about 10 at night"), 010 ("different stuff each time I
            // visit") and 003 ("open my own shop right here on the island ... build up a customer base first")
            // shops14f (r5 M14; PC lab: the three values cut to "Till about...", "New eac...", "Her own..."): two wide
            // tiles in the card's two-tile layout, each value whole: her stall today (008, 010) and the shop she means
            // to open (003 "build up a customer base first"), the card's own subject
            t1.push_back({"Her stall today", "Till about 10 PM", "new clothes on each visit", 0, ""});
            t1.push_back({"Her own shop", "Needs customers", "buying from her stall counts", 0, ""});
        } else {
            t1.push_back({"On this visit", xs.hgh_bought ? "Bought" : "Nothing yet",
                          xs.hgh_bought ? "from her stall" : "buy from her stall", 0, ""});
            t1.push_back({"Toward her shop", Num(xs.tailor_count), "the game's own count", 0, ""});
            t1.push_back({"Her shop", ready ? "Ready" : "Not yet", ready ? "conditions met" : "she decides when", 0,
                          ""});
        }
        s2 = 9;
        note = "and one visit from Mabel";
        // shops14a (r5 mabel: "30 days / since it was built" and "200,000 / in sales" read as the player's figures):
        // each tile says it is a condition still to meet; the save's day count when read
        u.push_back({"Cranny open at least", xs.market_days < 0 ? "30 days" : "Day " + Num(xs.market_days),
                     xs.market_days < 0 ? "one condition for her shop" : "of the 30 it needs", 0, ""});
        u.push_back({"Sold at the Cranny", "200,000", "Bells in all, another condition", 1, ""});
        break;
    }
    default:
        break;
    }
    if (!fact.empty())
        fact[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(fact[0])));

    o_s2.T("s2.fact", fact);
    // shop9: Nook Shopping has no looking-at card (no cursor is read); its tiles move up into the card's place (s2.y1)
    // and the daily selection fills the rest, all ten in four rows (patch_v5shop9: s2.look.card, s2.y1, s2.big)
    // shops11: Leif's stall (up to ten plants) takes the same tall card under his looking-at card; the first section
    // goes (s2.sec1 0: its card, title and tiles), the band says the sum. The Nook Stop (judge b03: its Miles were
    // nowhere, "If you order it" headed the wallet) keeps its Miles card and, with no tasks read, does the same
    const bool cat_page = id == 1 && !nookstop_in, big = (id == 1 || id == 6) && grid_on,
               sec1 = !((id == 6 || (id == 1 && nookstop_in)) && big), lift = cat_page || !sec1;
    if (!sec1) {
        t1.clear();
        s1 = -1;
    }
    o_s2.I("s2.look.card", cat_page ? 0 : 1);
    o_s2.I("s2.y1", lift ? -320 : 0);
    o_s2.I("s2.big", big ? 1 : 0);
    o_s2.I("s2.sec1", sec1 ? 1 : 0);
    // looking at
    o_s2.I("s2.look.on", look_icon.empty() ? 0 : 1);
    o_s2.I("s2.look.wt", look_bg.empty() ? 0 : 1);
    o_s2.T("s2.look.bg", look_bg);
    o_s2.T("s2.look.icon", look_icon);
    o_s2.T("s2.look.kind", kind);
    o_s2.I("s2.look.kic", kicon.empty() ? 0 : 1);
    o_s2.T("s2.look.kicon", kicon);
    o_s2.T("s2.look.name", nr.empty() ? name : "");
    o_s2.I("s2.look.nr", nr.empty() ? 0 : 1);
    o_s2.T("s2.look.nrt", nr.empty() ? "" : nrt);
    o_s2.T("s2.look.nrs", nr);
    // the not-read pair: two lines (title slot, note row) where no band shows; with a band the band keeps its
    // fixed row (header() BAND) and the note alone takes the title slot in one line (FIX-shops-r6 4, Saharah)
    o_s2.I("s2.look.nr2", !nr.empty() && band < 0 ? 1 : 0);
    o_s2.I("s2.look.nr1", !nr.empty() && band >= 0 ? 1 : 0);
    o_s2.T("s2.nrt", "Not read yet"); // the not-read look's words in a tile's absent value
    for (int k = 0; k < 3; ++k)
        o_s2.I("s2.band.k" + std::to_string(k), band == k ? 1 : 0);
    o_s2.T("s2.band.txt", band >= 0 ? band_txt : "");
    o_s2.I("s2.band.ic", band >= 0 && !band_icon.empty() ? 1 : 0);
    o_s2.T("s2.band.icon", band_icon);
    const int tx0 = band_icon.empty() ? 18 : 18 + 56; // the text's x in the band (mock band(): x + P, or x + P + 56)
    o_s2.I("s2.band.tx", tx0 - 18);
    o_s2.I("s2.band.fon", band >= 0 && !band_face.empty() ? 1 : 0);
    o_s2.T("s2.band.face", band_face);
    // the face (46) 16 px after the text: centre e + 42, so its rect starts e + 19
    o_s2.I("s2.band.fx", tx0 + static_cast<int64_t>(widths.Measure(band_txt)) * 4 / 10 + 19);
    // the fact line: text runs at 34 (text_scale 6) and 34 px bells, the mock's fline() advances
    int64_t x = 0;
    int nt = 0, nb = 0;
    for (const auto& g : segs) {
        if (g.kind == 2) {
            x += 36;
        } else if (g.kind == 1) {
            if (nb < 3) {
                const std::string p = "s2.fb." + std::to_string(nb++) + ".";
                o_s2.I(p + "on", 1);
                o_s2.I(p + "x", x);
            }
            x += 30 + 8;
        } else if (nt < 6) {
            const std::string p = "s2.f." + std::to_string(nt++) + ".";
            o_s2.I(p + "ink", g.sub ? 0 : 1);
            o_s2.I(p + "sub", g.sub ? 1 : 0);
            o_s2.T(p + "txt", g.t);
            o_s2.I(p + "x", x);
            x += DrawnW(widths, g.t, 34) + 10; // the facts words are 34 px (the type table scale)
        }
    }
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

    // the sections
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
            // a value not read leaves no bell or picture behind: the tile closes up to its label and line
            const int ic = t.val.empty() ? 0 : t.ic;
            o_s2.I(p + "bell", ic == 1 ? 1 : 0);
            o_s2.I(p + "pic", ic == 2 ? 1 : 0);
            o_s2.T(p + "src", ic == 2 ? t.pic : "");
            o_s2.I(p + "vx", ic ? 56 : 0);
            // a labelled tile whose value the game does not give draws the not-read look in the value's place
            o_s2.I(p + "nr", !t.lab.empty() && t.val.empty() ? 1 : 0);
        }
    };
    o_s2.I("s2.t.n2", sec1 && t1.size() <= 2 ? 1 : 0);
    o_s2.I("s2.t.n3", sec1 && t1.size() == 3 ? 1 : 0);
    // per layout (s2.t2.* / s2.t3.*): a tile's bell or picture needs one point, so the other layout's stay 0
    tiles("s2.t2.", t1.size() <= 2 ? t1 : std::vector<Tile>{}, 2);
    tiles("s2.t3.", t1.size() == 3 ? t1 : std::vector<Tile>{}, 3);
    o_s2.T("s2.note", note);
    o_s2.I("s2.u.on", u.empty() ? 0 : 1);
    tiles("s2.u.", u, 2);
    o_s2.I("s2.g.on", grid_on ? 1 : 0);
    const int ng = grid_on ? std::min<int>(big ? kGridN : 6, static_cast<int>(grid.size())) : 0;
    // shops13b (r4: Redd's boat row 2 had three layouts): a row whose name takes two lines puts every name in it
    // on the two-line top and every price on the two-line price line, and a count that goes after one price there
    // goes after every price in the row, so the three cells of a row line up
    std::vector<int> row_two(kGridN / 3 + 1, 0), row_low(kGridN / 3 + 1, 0);
    for (int i = 0; i < ng; ++i) {
        const Slot& g = grid[static_cast<size_t>(i)];
        const std::string nm = name_of(g.id, g.free), ct = !g.tag.empty() ? g.tag : "x" + std::to_string(g.count);
        const int nmw = DrawnW(widths, nm, 26), cw = DrawnW(widths, ct, 26);
        const bool cnt = (g.count > 1 || !g.tag.empty()) && nmw > 0, two = nmw > NameFits(GridNameW);
        if (two) row_two[static_cast<size_t>(i / 3)] = 1;
        if (cnt && (!g.tag.empty() || two || nmw + 10 + cw > NameFits(GridNameW))) row_low[static_cast<size_t>(i / 3)] = 1;
    }
    // shops14e: the cards' middle strips (20 px each) end under the last row: the tall card 6 a row and 3 (27 for four
    // rows, as before), the short card 11 for two rows and 6 for one; the foot piece moves up with them
    const int rows_n = (ng + 2) / 3;
    bool two_any = false;
    for (int r = 0; r < rows_n; ++r) two_any = two_any || (!big && row_two[static_cast<size_t>(r)] != 0);
    const int bgn = std::min(27, 6 * std::max(rows_n, 1) + 3), sgn = rows_n == 1 ? 6 : 11;
    o_s2.I("s2.bgn", bgn);
    o_s2.I("s2.bgy", (bgn - 27) * 20);
    o_s2.I("s2.sgn", sgn);
    o_s2.I("s2.sgy", (sgn - 11) * 20);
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
            continue;
        }
        const Slot& g = grid[static_cast<size_t>(i)];
        const std::string nm = name_of(g.id, g.free);
        o_s2.I(p + "on", 1);
        o_s2.T(p + "icon", icon(g.id, 96));
        o_s2.T(p + "name", nm);
        // "x2" 10 px after the name's drawn ink (26 px); an unmeasured name leaves the count out. shop9 (owner 12-07):
        // a name wider than GridNameW takes two lines (l2) and the price line moves under them; a count that does not
        // fit after the name goes after the price (cx2), never over the price or the next column
        const std::string tx = Num(g.each * g.count), ct = !g.tag.empty() ? g.tag : "x" + std::to_string(g.count);
        const int nmw = DrawnW(widths, nm, 26), cw = DrawnW(widths, ct, 26), tw = DrawnW(widths, tx, 34);
        const bool cnt = (g.count > 1 || !g.tag.empty()) && nmw > 0, two = nmw > NameFits(GridNameW),
                   low = cnt && (row_low[static_cast<size_t>(i / 3)] || !g.tag.empty() || two || nmw + 10 + cw > NameFits(GridNameW));
        o_s2.I(p + "cx", cnt && !low ? nmw + 10 : 0);
        o_s2.I(p + "cx2", low && tw > 0 ? tw + 10 : 0);
        o_s2.I(p + "l2", two ? 1 : 0);
        const bool rtwo = row_two[static_cast<size_t>(i / 3)] != 0;
        // a widget takes one y_bind: the slot's offset (the section shift; in the tall card the rows 23 px further
        // apart), and the name line's and the price line's (two lines: -16 / +10)
        // shops14e (r5 M8: nookstop rows 180 apart for 70 of content, nookshopping 100 px under each row, cjflick's one
        // row 90 px under its title): the rows keep their pitch (the tall card 120, the short 97) from the card's top
        // and the card ends under its last row (s2.bgn / s2.sgn below). r5 M13 (redd): a two-line row in the short
        // card moves up 8, so the grid sits as far from the card's foot as from its title
        const int y = (lift ? -320 : 0) + (big ? (i / 3) * 23 : two_any ? -8 : 0);
        o_s2.I(p + "y", y);
        // r5 M13 (redd, visitor-shop: a one-line name in a two-line row left a blank line over its price): it takes
        // the two-line name's second line (32 px down), over its price like the others
        
        // shops14f (r5 visitor-shop: one-line names a blank line above their price, the lone last row 16 px lower
        // with its price 26 px closer): Leif's list puts every price on the two-line price line when any name wraps,
        // and a one-line name sits on the line just above its price, so all ten cells keep one pitch
        const bool leif = id == 6 && big && std::find(row_two.begin(), row_two.end(), 1) != row_two.end();
                o_s2.I(p + "yn", leif ? y + (two ? -16 : 10) : y - (rtwo ? (two ? 16 : -16) : 0)); // int14b: leif (shops14f) over the redd rule (home)
        o_s2.I(p + "yp", y + (rtwo || leif ? 10 : 0));
        o_s2.T(p + "count", cnt ? ct : "");
        o_s2.T(p + "txt", tx);
    }
    const bool m_on = !grid_on && u.empty() && !msg.empty();
    o_s2.I("s2.m.on", m_on ? 1 : 0);
    o_s2.T("s2.m.txt", m_on ? msg : "");
    o_s2.T("s2.m.sub", m_on && msg.find("not read") != std::string::npos ? "It shows here once the module reads it" : "");
}

} // namespace acnh
