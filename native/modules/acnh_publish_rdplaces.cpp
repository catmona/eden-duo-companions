// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

#include "acnh_catalog.h"
#include "acnh_lang.h"
#include "acnh_motion.h"
#include "acnh_shops.h"

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {

using namespace pub;

namespace {

// WHY: v1 keeps today's order (the state first); v2 is the alternative arrangement
// (acnh-v3/context/redesign-1216)
constexpr int kVariant = 2;

int ForcedRp() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.rp", b) > 0 && b[0] >= '0' && b[0] <= '9')
        return std::atoi(b);
#endif
    return 0;
}

// WHY: lab rows rdp-*-sheet draw the one-fact screens as the small sheet over Home (the proposal); unset, the
// full page stays, so the rdp-* rows keep their pictures
bool ForcedSheet() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    return __system_property_get("debug.acnh.rpsheet", b) > 0 && b[0] == '1';
#else
    return false;
#endif
}

// WHY: the page numbers of ui.pg.base the screens sit on (ui.pg.base2 / base3)
constexpr int kAny = -1, kAbd = 30, kShops2 = 40, kHome2 = 70, kPg2 = 110;

enum Scr {
    None,
    Office,
    House,
    Abd,
    Stop,
    Mabel,
    Cranny,
    Rating,
    Bridge,
    Stamps,
    Gulliver,
    Hotel,
    Dreamie,
    Visitor,
    Count
};
const char* const kRow[] = {"",         "office", "house",   "abd",    "stop",
                            "mabel",    "cranny", "rating",  "bridge", "stamps",
                            "gulliver", "hotel",  "dreamie", "visitor"};

constexpr int Y1 = 128, GAP = 24;
constexpr int HeroTall = 296, HeroShort = 208, HeroCompact = 164, PathH = 312, PathShort = 248,
              SlotsH = 214, MeterH = 164, GridHead = 92, GridRow = 120, GridGap = 16, MoneyH = 150,
              StarsH = 330, StarsShort = 260, StampH = 640, FeatureH = 460;

// WHY: the game shows no points; community tiers (Nookipedia "Island evaluation"): development /
// scenery minimum for 1-5 stars
constexpr int kDev[] = {0, 0, 80, 160, 400, 665}, kSce[] = {0, 0, 200, 270, 350, 450};
int TierOf(const int* t, int v) {
    int k = 1;
    for (int s = 2; s <= 5; ++s)
        if (v >= t[s])
            k = s;
    return k;
}

} // namespace

void Publisher::BuildPlacesRd(const live::LiveSnapshot& s) {
    Out& o = o_rp;
    o.Clear();
    int scr = ForcedRp();
    int base = kAny;
    const bool forced = scr > 0;
    Catalog* cat = services.catalog;
    const std::string who = talk.phase == TalkSession::Phase::Talk ? talk.who
                            : forced                               ? card_who
                                                                   : std::string{};
    const auto visitor = [&](const std::string& w) {
        return !w.empty() && (w == "seo" || w == "ows" || w == "otg" || w == "otgB" || w == "wrl" ||
                              w == NpcLabel("Wisp"));
    };
    if (!forced && cat && lang >= 0) {
        const std::string sza = NpcLabel("Isabelle"), tim = NpcLabel("Timmy"),
                          tom = NpcLabel("Tommy");
        if (!who.empty() && who == sza && xs.rating[live::ExtraSnapshot::REvalUnlock] >= 0)
            scr = Rating;
        else if (visitor(who))
            scr = Visitor;
        else if (!who.empty() && (who == tim || who == tom) && xs.market_construction2 == 0)
            scr = Cranny;
        else if (m2_scr == 6)
            scr = Office, base = kHome2;
        else if (m2_scr == 8)
            scr = Gulliver, base = kHome2;
        else if (s2_in && nookstop_in)
            scr = Stop, base = kShops2;
        else if (s2_in && s2_id == 10)
            scr = Mabel, base = kShops2;
        else if (pg2_scr == 2)
            scr = House, base = kPg2;
        else if (pg2_scr == 3)
            scr = Bridge, base = kPg2;
        else if (pg2_scr == 4)
            scr = Stamps, base = kPg2;
        else if (abd_in)
            scr = Abd, base = kAbd;
        else if (place_kind == 5 && pg2_scr == 0)
            scr = Hotel;
        else if (!who.empty() && s.stage_name.find("MysteryTour") != std::string::npos)
            scr = Dreamie;
    }
    if (scr <= None || scr >= Count || !cat || lang < 0)
        scr = None;
    if (scr != rp_was) {
        rp_dismissed = false;
        rp_t0 = live::NowMs();
    }
    rp_was = scr;
    const bool on = scr != None && !rp_dismissed;
    o.I("rp.on", on ? scr : 0);
    o.I("rp.base", base);
    o.I("rs.on", 0);
    rs_up = false;
    if (!on)
        return;
    std::string sh_pic, sh_kind, sh_big, sh_sub;
    const std::string ui = std::string{Key} + "ui/";
    const auto item_icon = [&](uint16_t id, int px) {
        return std::string{Key} + "icon/item/" + std::to_string(id) + "?s=" + std::to_string(px) +
               "&trim=1";
    };
    const auto by_label = [&](std::string_view lab) -> uint16_t {
        for (const auto& it : cat->Items())
            if (it.label == lab)
                return it.id;
        return 0;
    };
    const auto face = [&](const std::string& lab, int px) {
        return lab.empty()
                   ? std::string{}
                   : std::string{Key} + "icon/npc/" + lab + "?s=" + std::to_string(px) + "&trim=1";
    };
    const auto w44 = [&](const std::string& t) {
        return static_cast<int>(widths.Measure(t)) * 7 / 10;
    };
    const auto w34 = [&](const std::string& t) { return DrawnW(widths, t, 34); };
    const auto Lower = [](std::string t) {
        if (!t.empty() && t[0] >= 'A' && t[0] <= 'Z')
            t[0] = static_cast<char>(t[0] - 'A' + 'a');
        return t;
    };
    const std::string bell34 = ui + "icon/bellc?s=34";
    const auto pill = [&](const std::string& p, const std::string& t) {
        const int pw = std::clamp(w34(t) + 48, 120, 700);
        o.T(p + "t", t);
        o.T(p + "plate", t.empty()
                             ? std::string{}
                             : ui + "nameplate?w=" + std::to_string(pw) + "&h=56&c=2f7a5e&cw=700");
        o.I(p + "tw", pw);
    };

    struct Placed {
        std::string f;
        int h;
    };
    std::vector<Placed> stack;
    const auto put = [&](const std::string& f, int h) { stack.push_back({f, h}); };

    const auto title = [&](const std::string& t, const std::string& sub) {
        const int pw = std::clamp(w44(t) + 64, 160, 880);
        o.T("rp.title", t);
        o.T("rp.plate", ui + "nameplate?w=" + std::to_string(pw) + "&h=88&c=2f7a5e&cw=900");
        o.I("rp.subx", pw);
        o.T("rp.sub", sub);
    };

    struct Fact {
        std::string l, i, v;
    };
    const auto hero = [&](const std::string& pic, const std::string& kind, const std::string& big,
                          int band, const std::string& bicon, const std::string& btxt,
                          std::vector<Fact> fs) {
        const bool tall = !fs.empty();
        const bool b0 = band > 0 && !btxt.empty();
        const int hk = tall ? 1 : b0 ? 0 : 2;
        o.T("rp.H.pic", pic);
        o.T("rp.H.kind", kind);
        o.T("rp.H.big", big);
        const bool b = band > 0 && !btxt.empty();
        for (int k = 1; k <= 3; ++k) {
            o.I("rp.H.bk" + std::to_string(k), b && band == k && tall ? 1 : 0);
            o.I("rp.H.bs" + std::to_string(k), b && band == k && !tall ? 1 : 0);
        }
        o.T("rp.H.bicon", b ? bicon : std::string{});
        o.T("rp.H.btxt", b ? btxt : std::string{});
        const int tx = tall ? 0 : -88;
        o.I("rp.H.bx", (bicon.empty() ? -56 : 0) + tx);
        o.I("rp.H.b", b ? 1 : 0);
        o.I("rp.H.hk", hk);
        o.I("rp.H.tx", tx);
        o.I("rp.H.c", hk == 2 ? 1 : 0);
        o.I("rp.H.nc", hk == 2 ? 0 : 1);
        for (int k = 0; k <= 2; ++k)
            o.I("rp.H.t" + std::to_string(k), hk == k ? 1 : 0);
        for (size_t k = 0; k < 3; ++k) {
            const std::string p = "rp.H.f" + std::to_string(k) + ".";
            const Fact f = k < fs.size() ? fs[k] : Fact{};
            o.T(p + "l", f.l);
            o.T(p + "i", f.i);
            o.T(p + "v", f.v);
            o.I(p + "vx", f.i.empty() ? 0 : 44);
            o.I(p + "on", f.l.empty() || f.v.empty() ? 0 : 1);
        }
        put("H", hk == 1 ? HeroTall : hk == 0 ? HeroShort : HeroCompact);
    };

    struct Step {
        std::string icon, label;
        int state;
    };
    const auto path = [&](const std::string& t, const std::string& note,
                          const std::vector<Step>& st, const std::string& cap,
                          bool order_by_state = false) {
        pill("rp.P.", t);
        o.T("rp.P.n", note);
        std::vector<Step> sorted = st;
        if (order_by_state)
            std::stable_sort(sorted.begin(), sorted.end(), [](const Step& a, const Step& b) {
                const auto rank = [](int s) { return s == 1 ? 0 : s == 2 ? 1 : 2; };
                return rank(a.state) < rank(b.state);
            });
        const int n = std::clamp(static_cast<int>(st.size()), 1, 8);
        const int span = 976, step = n > 1 ? span / (n - 1) : 0;
        const int x0 = n > 1 ? 24 + 18 + 90 : 620;
        for (int k = 0; k < 8; ++k) {
            const std::string p = "rp.P.d" + std::to_string(k) + ".";
            const bool live = k < n && k < static_cast<int>(st.size());
            const Step d = live ? sorted[static_cast<size_t>(k)] : Step{};
            o.I(p + "x", live ? x0 + k * step : -2000);
            o.T(p + "i", d.icon);
            o.T(p + "l", d.label);
            o.I(p + "done", live && d.state == 1 ? 1 : 0);
            o.I(p + "cur", live && d.state == 2 ? 1 : 0);
            o.I(p + "todo", live && d.state == 0 ? 1 : 0);
            o.I(p + "lit", live && d.state != 0 ? 1 : 0);
        }
        o.I("rp.P.lx", x0);
        o.I("rp.P.lon", n > 1 ? 1 : 0);
        o.T("rp.P.cap", cap);
        o.I("rp.P.hk", cap.empty() ? 0 : 1);
        put("P", cap.empty() ? PathShort : PathH);
    };

    const auto slots = [&](const char* id, const std::string& t,
                           const std::vector<std::pair<std::string, bool>>& v) {
        const std::string p = std::string{"rp."} + id + ".";
        pill(p, t);
        const int n = std::min(static_cast<int>(v.size()), 10);
        const int pitch = 112;
        const int x0 = 24 + (1192 - n * pitch) / 2 + 6;
        for (int k = 0; k < 10; ++k) {
            const std::string q = p + "s" + std::to_string(k) + ".";
            const bool live = k < n;
            o.I(q + "x", live ? x0 + k * pitch : -2000);
            o.T(q + "i", live ? v[static_cast<size_t>(k)].first : std::string{});
            o.I(q + "have", live && v[static_cast<size_t>(k)].second ? 1 : 0);
            o.I(q + "miss", live && !v[static_cast<size_t>(k)].second ? 1 : 0);
        }
        put(id, SlotsH);
    };

    const auto meter = [&](const char* id, const std::string& icon, const std::string& lab,
                           const std::string& big, const std::string& note, int permille,
                           int mark) {
        const std::string p = std::string{"rp."} + id + ".";
        o.T(p + "i", icon);
        o.T(p + "l", lab);
        o.T(p + "v", big);
        o.T(p + "n", note);
        o.I(p + "pm", std::clamp(permille, 0, 1000));
        o.I(p + "mk", mark > 0 && mark < 1000 ? 1 : 0);
        o.I(p + "mx",
            24 + 18 + 64 + 24 + (1192 - 2 * 18 - 64 - 24) * std::clamp(mark, 0, 1000) / 1000);
        put(id, MeterH);
    };

    struct Cell {
        std::string i, n, v, vi;
        bool dim = false;
    };
    const auto grid = [&](const std::string& t, const std::string& note,
                          const std::vector<Cell>& cs) {
        pill("rp.G.", t);
        o.T("rp.G.n", note);
        const int n = std::min(static_cast<int>(cs.size()), 9);
        for (int k = 0; k < 9; ++k) {
            const std::string p = "rp.G.c" + std::to_string(k) + ".";
            const Cell c = k < n ? cs[static_cast<size_t>(k)] : Cell{};
            o.I(p + "on", k < n ? 1 : 0);
            o.I(p + "lit", k < n && !c.dim ? 1 : 0);
            o.I(p + "dim", k < n && c.dim ? 1 : 0);
            o.T(p + "i", c.i);
            o.T(p + "n", c.n);
            o.T(p + "v", c.v);
            o.T(p + "icon", c.vi);
            o.I(p + "vx", c.vi.empty() ? 0 : 40);
        }
        const int rows = std::max(1, (n + 2) / 3);
        const int h = GridHead + rows * GridRow + (rows - 1) * GridGap + 18;
        for (int r = 1; r <= 3; ++r)
            o.I("rp.G.r" + std::to_string(r), r == rows ? 1 : 0);
        put("G", h);
    };

    const auto money = [&](std::vector<Fact> fs) {
        for (size_t k = 0; k < 3; ++k) {
            const std::string p = "rp.C.k" + std::to_string(k) + ".";
            const Fact f = k < fs.size() ? fs[k] : Fact{};
            o.T(p + "l", f.l);
            o.T(p + "i", f.i);
            o.T(p + "v", f.v);
            o.I(p + "on", f.v.empty() ? 0 : 1);
        }
        put("C", MoneyH);
    };

    const auto feature =
        [&](const std::string& pic, const std::string& kind, const std::string& big,
            const std::string& icon, const std::string& sub, int bar,
            const std::vector<std::pair<std::string, bool>>& checks,
            const std::vector<std::pair<std::string, bool>>& sl, const std::string& cap) {
            o.T("rp.F.pic", pic);
            o.T("rp.F.kind", kind);
            o.T("rp.F.big", big);
            o.T("rp.F.icon", icon);
            o.I("rp.F.ion", icon.empty() ? 0 : 1);
            o.I("rp.F.bx", icon.empty() ? 0 : 72);
            o.T("rp.F.sub", sub);
            o.I("rp.F.bon", bar >= 0 ? 1 : 0);
            o.I("rp.F.pm", std::clamp(bar, 0, 1000));
            std::vector<std::pair<std::string, bool>> cs = checks;
            std::stable_sort(cs.begin(), cs.end(),
                             [](const auto& a, const auto& b) { return a.second > b.second; });
            for (int k = 0; k < 5; ++k) {
                const std::string p = "rp.F.c" + std::to_string(k) + ".";
                const bool live = k < static_cast<int>(cs.size());
                o.I(p + "on", live ? 1 : 0);
                o.I(p + "done", live && cs[static_cast<size_t>(k)].second ? 1 : 0);
                o.I(p + "todo", live && !cs[static_cast<size_t>(k)].second ? 1 : 0);
                o.T(p + "l", live ? cs[static_cast<size_t>(k)].first : std::string{});
            }
            for (int k = 0; k < 5; ++k) {
                const std::string p = "rp.F.s" + std::to_string(k) + ".";
                const bool live = k < static_cast<int>(sl.size());
                o.I(p + "on", live ? 1 : 0);
                o.T(p + "i", live ? sl[static_cast<size_t>(k)].first : std::string{});
                o.I(p + "have", live && sl[static_cast<size_t>(k)].second ? 1 : 0);
                o.I(p + "miss", live && !sl[static_cast<size_t>(k)].second ? 1 : 0);
            }
            o.T("rp.F.cap", cap);
            put("F", FeatureH);
        };

    std::string bar_txt;
    const int lv = s.house_level;
    const int64_t loan = house::LoanLeft(s), paid = house::Paid(s);
    const int cap = house::Cap(s);
    const bool top = lv == house::Top;
    int stored = 0;
    for (const live::Item& it : s.chest)
        stored += it.Empty() ? 0 : 1;
    const auto rooms = [&]() {
        std::vector<std::pair<std::string, bool>> v;
        for (int k = 1; k <= house::Top; ++k)
            v.push_back({ui + "icon/house?s=80&c=9a7a4a", k <= lv});
        std::string t =
            lv >= 1 ? "Rooms: " + Num(lv) + " of " + Num(house::Top) : std::string{"Rooms"};
        if (lv >= 1 && !top)
            t += std::string{", next "} + Num(house::Loan(lv)) + " Bells";
        slots("S1", t, v);
    };

    switch (scr) {
    case Office: {
        title("Resident Services", "Tom Nook");
        const std::string pic = ui + "npcphoto?who=rco&s=220";
        std::vector<Fact> fs{{"In the bank", bell34, s.bank >= 0 ? Num(s.bank) : ""},
                             {"In your wallet", bell34, s.wallet >= 0 ? Num(s.wallet) : ""},
                             {"Loans paid", bell34, paid >= 0 ? Num(paid) : ""}};
        if (loan > 0)
            hero(pic, "Home loan", Num(loan) + " Bells left", s.bank >= loan ? 2 : 3, bell34,
                 s.bank >= loan
                     ? "Paid from savings, " + Num(s.bank - loan) + " Bells would be left"
                     : Num(loan - std::max<int64_t>(s.bank, 0)) + " Bells more than your savings",
                 fs);
        else if (loan == 0 && lv >= 1 && !top)
            hero(pic, "Home loan", "Paid off", 2, bell34,
                 std::string{"He can build "} + house::Next(lv) + " for " + Num(house::Loan(lv)) +
                     " Bells",
                 fs);
        else
            hero(pic, "Home loan", loan == 0 ? "Paid off" : "Not read", 0, "", "", fs);
        rooms();
        if (cap > 0)
            meter("M1", ui + "icon/box?s=64", "Home storage",
                  Num(stored) + " of " + Num(cap) + " used", Num(cap - stored) + " free",
                  static_cast<int>(int64_t{stored} * 1000 / std::max(cap, 1)), 0);
        break;
    }
    case House: {
        title("Your house", lv >= 1 ? std::string{house::Stage(lv)} : std::string{});
        if (kVariant == 1 && cap > 0)
            feature(ui + "icon/box?s=500", "Home storage",
                    Num(stored) + " of " + Num(cap) + " used", "",
                    Num(cap - stored) + " spaces free",
                    static_cast<int>(int64_t{stored} * 1000 / std::max(cap, 1)), {}, {}, "");
        else if (cap > 0)
            meter("M1", ui + "icon/box?s=64", "Home storage",
                  Num(stored) + " of " + Num(cap) + " used", Num(cap - stored) + " free",
                  static_cast<int>(int64_t{stored} * 1000 / std::max(cap, 1)), 0);
        std::vector<std::pair<uint16_t, int>> kinds;
        for (const live::Item& it : s.chest) {
            if (it.Empty())
                continue;
            auto f = std::find_if(kinds.begin(), kinds.end(),
                                  [&](const auto& k) { return k.first == it.id; });
            if (f == kinds.end())
                kinds.push_back({it.id, 1});
            else
                ++f->second;
        }
        std::stable_sort(kinds.begin(), kinds.end(),
                         [](const auto& a, const auto& b) { return a.second > b.second; });
        std::vector<Cell> cs;
        for (const auto& [id, n] : kinds) {
            if (cs.size() >= 6 || n < 2)
                break;
            cs.push_back({item_icon(id, 64), ItemTitle(s, id, 0, true), Num(n) + " spaces", ""});
        }
        if (cs.size() >= 3)
            grid("Taking the most room", "", cs);
        rooms();
        if (kVariant == 2 && s.pockets_ok) {
            const int slots_n = std::clamp(s.pocket_slots, 0, static_cast<int>(s.pockets.size()));
            int used = 0;
            for (int i = 0; i < slots_n; ++i)
                used += s.pockets[i].Empty() ? 0 : 1;
            meter("M2", ui + "icon/pocket?s=64&c=8a6a3a", "Your pockets",
                  Num(used) + " of " + Num(slots_n) + " used", Num(slots_n - used) + " free",
                  static_cast<int>(int64_t{used} * 1000 / std::max(slots_n, 1)), 0);
        }
        break;
    }
    case Abd: {
        title("ABD", "");
        std::string itxt;
        if (s.bank >= 0 && s.clock_ok && s.mo >= 1 && s.mo <= 12) {
            static const char* const mon[] = {"Jan.", "Feb.", "Mar.",  "Apr.", "May",  "June",
                                              "July", "Aug.", "Sept.", "Oct.", "Nov.", "Dec."};
            itxt = std::string{"Interest on "} + mon[s.mo % 12] + " 1: about " +
                   Num(s.bank / 2000) + " Bells";
        }
        hero(ui + "pockets/savings?s=190", "Savings",
             s.bank >= 0 ? Num(s.bank) + " Bells" : "Not read", 1, bell34, itxt,
             {{"In your wallet", bell34, s.wallet >= 0 ? Num(s.wallet) : ""},
              {"Home loan left", bell34, loan > 0 ? Num(loan) : ""},
              {"After paying it", bell34, loan > 0 && s.bank >= loan ? Num(s.bank - loan) : ""}});
        if (loan > 0 && lv >= 2) {
            const int64_t whole = house::Loan(lv - 1);
            if (whole >= loan)
                meter("M1", ui + "icon/house?s=64",
                      std::string{"Paying off "} + Lower(house::Next(lv - 1)),
                      Num(whole - loan) + " of " + Num(whole) + " paid", Num(loan) + " to go",
                      static_cast<int>((whole - loan) * 1000 / std::max<int64_t>(whole, 1)), 0);
        }
        if (kVariant == 2 && s.miles >= 0) {
            const int64_t more = 500 - s.miles % 500;
            meter("M2", ui + "icon/milec?s=64", "Nook Miles", Num(s.miles) + " Miles",
                  Num(more) + " to the next Bell voucher", static_cast<int>((500 - more) * 2), 0);
        }
        break;
    }
    case Stop: {
        const int days = xs.daily[live::ExtraSnapshot::LoginDays];
        title("Nook Stop", days > 0 ? "Login day " + Num(days) : std::string{});
        const int got = xs.daily[live::ExtraSnapshot::Stop];
        if (abd_voucher < 0) {
            abd_voucher = 0;
            for (const auto& it : cat->Items())
                if (it.price > 0 && cat->ItemName(Lang::USen, it.id) == "Bell voucher") {
                    abd_voucher = it.price / 4;
                    break;
                }
        }
        const int64_t nv = s.miles >= 0 ? s.miles / 500 : 0;
        static uint16_t voucher_id = 0;
        if (!voucher_id)
            for (const auto& it : cat->Items())
                if (cat->ItemName(Lang::USen, it.id) == "Bell voucher") {
                    voucher_id = it.id;
                    break;
                }
        hero(ui + "icon/milec?s=190", "Nook Miles",
             s.miles >= 0 ? Num(s.miles) + " Miles" : "Not read", got == 0 ? 3 : 0,
             ui + "icon/milec?s=34", got == 0 ? "Today's login Miles are waiting" : "",
             {{"Bell vouchers", voucher_id ? item_icon(voucher_id, 34) : std::string{},
               nv > 0 ? Num(nv) : ""},
              {"Worth", bell34, nv > 0 && abd_voucher > 0 ? Num(nv * abd_voucher) : ""}});
        std::vector<Cell> cs;
        for (const live::Item& it : s.stock_catalog) {
            if (it.Empty() || cs.size() >= 9)
                continue;
            const std::string nm = ItemTitle(s, it.id, it.free, false);
            if (nm.empty())
                continue;
            const auto* ci = cat->FindItem(it.id);
            const int64_t pr = ci && ci->price > 0 ? ci->price : 0;
            cs.push_back({item_icon(it.id, 64), nm, pr > 0 ? Num(pr) : "", pr > 0 ? bell34 : "",
                          s.wallet >= 0 && pr > s.wallet});
        }
        if (!cs.empty())
            grid("Today's selection", "", cs);
        break;
    }
    case Mabel: {
        const bool ready = xs.tailor_ready > 0;
        title("Mabel", ready ? "Her shop is ready to be built" : "Visiting today");
        const std::string hgh = NpcLabel("Mabel");
        const auto yes = [](int v) { return v > 0; };
        std::vector<std::pair<std::string, bool>> gates{
            {"Nook's Cranny upgraded", yes(xs.market_construction2)},
            {"Resident Services upgraded", yes(xs.office_construction1)},
            {"Museum upgraded", yes(xs.museum_construction[0])}};
        if (kVariant == 1)
            gates.insert(gates.begin(), {"Bought from her on this visit", yes(xs.hgh_bought)});
        feature(ui + "npcphoto?who=" + (hgh.empty() ? std::string{"hgh"} : hgh) + "&s=360",
                kVariant == 1 ? "Toward the Able Sisters" : "On this visit",
                kVariant == 1        ? (ready ? "Ready to be built" : "Her shop: not yet")
                : xs.hgh_bought > 0  ? "You bought from her"
                : xs.hgh_bought == 0 ? "Nothing bought yet"
                                     : "Visiting today",
                "", kVariant == 2 ? (ready ? "Her shop is ready to be built" : "") : "", -1, gates,
                {}, "");
        break;
    }
    case Cranny: {
        const int days = xs.market_days;
        title("Nook's Cranny", "Timmy and Tommy");
        const std::string tim = NpcLabel("Timmy");
        if (days >= 0) {
            sh_pic = ui + "npcphoto?who=" + (tim.empty() ? std::string{"mmt"} : tim) + "&s=240";
            sh_kind = "Toward a bigger shop";
            sh_big = "Day " + Num(std::min(days, 30)) + " of 30";
            if (xs.tailor_count >= 0)
                sh_sub = xs.tailor_count > 0 ? "Mabel has visited" : "Mabel has not visited yet";
        }
        if (kVariant == 1 && days >= 0) {
            hero(ui + "npcphoto?who=" + (tim.empty() ? std::string{"mmt"} : tim) + "&s=220",
                 "Toward a bigger shop", "Day " + Num(std::min(days, 30)) + " of 30",
                 xs.tailor_count > 0 ? 2 : 1, "",
                 xs.tailor_count > 0 ? "Mabel has visited" : "Mabel has not visited yet", {});
            break;
        }
        if (days < 0)
            hero(ui + "npcphoto?who=" + (tim.empty() ? std::string{"mmt"} : tim) + "&s=220",
                 "Toward a bigger shop",
                 days >= 0 ? "Day " + Num(std::min(days, 30)) + " of 30"
                           : "Open since it was built",
                 0, "", "", {});
        std::vector<Step> st{
            {ui + "icon/timer?s=40", "30 days open",
             days >= 30  ? 1
             : days >= 0 ? 2
                         : 0},
            {ui + "icon/bellc?s=40", "Sales", 0},
            {ui + "npcphoto?who=" +
                 (NpcLabel("Mabel").empty() ? std::string{"hgh"} : NpcLabel("Mabel")) + "&s=40",
             "Mabel's visit", xs.tailor_count > 0 ? 1 : 0}};
        if (kVariant == 2 && days >= 0)
            hero(ui + "npcphoto?who=" + (tim.empty() ? std::string{"mmt"} : tim) + "&s=220",
                 "Toward a bigger shop", "Day " + Num(std::min(days, 30)) + " of 30", 0, "", "",
                 {{"Mabel's visit", "", xs.tailor_count > 0 ? "Done" : "Not yet"}});
        else
            path("What the upgrade needs", "", st, "", true);
        break;
    }
    case Rating: {
        const int unlock = xs.rating[live::ExtraSnapshot::REvalUnlock];
        const int stars = xs.rating[live::ExtraSnapshot::RStars];
        const int life = xs.rating[live::ExtraSnapshot::RLife],
                  nat = xs.rating[live::ExtraSnapshot::RNature];
        const bool given = unlock > 0 && stars >= 1;
        if (!given) {
            title("Island rating", "Isabelle");
            if (kVariant == 2) {
                hero(ui + "npcphoto?who=sza&s=220", "", "Not given yet", 0, "", "", {});
            } else {
                o.T("rp.R.pic", ui + "npcphoto?who=sza&s=192");
                for (int k = 0; k < 5; ++k) {
                    o.I("rp.R.s" + std::to_string(k) + ".on", 0);
                    o.I("rp.R.s" + std::to_string(k) + ".off", 1);
                }
                o.T("rp.R.big", "Not given yet");
                o.T("rp.R.btxt", "");
                o.I("rp.R.hk", 0);
                o.I("rp.R.b", 0);
                put("R", StarsShort);
            }
            break;
        }
        const int up0 = std::max({xs.rating[live::ExtraSnapshot::RUpLife],
                                  xs.rating[live::ExtraSnapshot::RUpNature],
                                  xs.rating[live::ExtraSnapshot::RUpDev]});
        title("Island rating", up0 > 0 ? "Better since this morning" : "Isabelle's last report");
        o.I("rp.R.n", stars);
        for (int k = 0; k < 5; ++k) {
            o.I("rp.R.s" + std::to_string(k) + ".on", k < stars ? 1 : 0);
            o.I("rp.R.s" + std::to_string(k) + ".off", k < stars ? 0 : 1);
        }
        o.T("rp.R.big", Num(stars) + (stars == 1 ? " star" : " stars"));
        std::string held;
        if (life >= 0 && nat >= 0 && stars < 5) {
            const int td = TierOf(kDev, life), ts = TierOf(kSce, nat);
            const bool sce = ts <= td;
            const int need = sce ? kSce[stars + 1] - nat : kDev[stars + 1] - life;
            if (need > 0)
                held = std::string{sce ? "Scenery" : "Development"} +
                       " holds it back: " + Num(need) + " more points for " + Num(stars + 1) +
                       " stars";
        }

        o.T("rp.R.btxt", held);
        if (kVariant == 2) {
            hero(ui + "npcphoto?who=sza&s=220", "Her last rating",
                 Num(stars) + (stars == 1 ? " star" : " stars"), held.empty() ? 0 : 3, "", held,
                 {});
        } else {
            o.T("rp.R.pic", ui + "npcphoto?who=sza&s=192");
            o.I("rp.R.hk", held.empty() ? 0 : 1);
            o.I("rp.R.b", held.empty() ? 0 : 1);
            put("R", held.empty() ? StarsShort : StarsH);
        }
        const auto cat_meter = [&](const char* id, const char* word, const int* t, int v,
                                   const std::string& icon) {
            const int k = TierOf(t, v);
            const int lo = t[std::max(k, 1)], hi = k < 5 ? t[k + 1] : t[5] + 200;
            meter(id, icon, std::string{word} + ", worth " + Num(k) + (k == 1 ? " star" : " stars"),
                  Num(v) + " points",
                  k < 5 ? Num(hi - v) + " points to " + Num(k + 1) + " stars" : "",
                  static_cast<int>(int64_t{v} * 1000 / std::max(t[5] + 100, 1)), 0);
            (void)lo;
        };
        if (life >= 0)
            cat_meter("M1", "Development", kDev, life, ui + "icon/island?s=64");
        if (nat >= 0)
            cat_meter("M2", "Scenery", kSce, nat, std::string{Key} + "icon/menu/Cosmos0?s=64");
        break;
    }
    case Bridge: {
        int bridges = 0, slopes = 0;
        const bool read = s.structures.size() >= 47 * 0x14;
        for (size_t e = 0; read && e < 47; ++e) {
            const uint8_t* p = s.structures.data() + e * 0x14;
            if (p[7] & 1)
                continue;
            const int uid = p[0] | p[1] << 8;
            bridges += uid == 26 ? 1 : 0;
            slopes += uid == 27 ? 1 : 0;
        }
        // WHY: 8 of each, 2 more of each once the Pro Construction License is bought: Land
        // EventFlag RcoUnlockBridgeSlopePlus2 (EventFlagsLandParam; Nookipedia Resident Services)
        const int plus = xs.bridge_plus2;
        const int kMax = plus > 0 ? 10 : 8;
        title("Bridges and inclines", "");
        if (read) {
            std::vector<std::pair<std::string, bool>> b, i;
            for (int k = 0; k < kMax; ++k) {
                b.push_back({std::string{Key} + "icon/menu/Bridge?s=80", k < bridges});
                i.push_back({std::string{Key} + "icon/menu/Slope?s=80", k < slopes});
            }
            const auto of = [&](int n) {
                return plus < 0 ? Num(n) + " built" : Num(n) + " of " + Num(kMax);
            };
            slots("S1", "Bridges: " + of(bridges), b);
            slots("S2", "Inclines: " + of(slopes), i);
        }
        break;
    }
    case Stamps: {
        title("Stamp rally", "Museum Day");
        static const char* const kWing[] = {"Insect", "Fish", "Fossil", "Art"};
        static const char* const kLab[] = {"Bugs", "Fish", "Fossils", "Art"};
        static const char* const kW[] = {"i", "f", "o", "a"};
        static const char* const kC[] = {"4f8f3a", "3a74a8", "8a5a2e", "a8486a"};
        int all = 0;
        bool read = true;
        for (int w = 0; w < 4; ++w) {
            int n = 0;
            for (int k = 1; k <= 3; ++k) {
                const int f =
                    PlayerFlag(s, std::string{"Owl"} + kWing[w] + "StampRally" + std::to_string(k));
                read = read && f >= 0;
                const bool got = f > 0;
                n += got ? 1 : 0;
                const std::string q = "rp.T.s" + std::to_string(w * 3 + k - 1) + ".";
                o.T(q + "i", ui + "icon/stamp?s=132&w=" + kW[w] + "&c=" + (got ? kC[w] : "b09a64"));
                o.I(q + "have", got ? 1 : 0);
                o.I(q + "miss", got ? 0 : 1);
            }
            all += n;
            o.T("rp.T.g" + std::to_string(w) + ".t", kLab[w]);
            o.T("rp.T.g" + std::to_string(w) + ".n", read ? Num(n) + " of 3" : "");
        }
        o.T("rp.T.n", read ? Num(all) + " of 12 stamps" : "");
        pill("rp.T.", read ? "Your stamp card: " + Num(all) + " of 12" : "Your stamp card");
        put("T", StampH);
        break;
    }
    case Gulliver: {
        const std::string gul = NpcLabel("Gulliver");
        title(Msg("String/Npc/STR_SNpcName", gul.empty() ? "gul" : gul, "Gulliver"),
              "On your beach");
        const uint16_t part = by_label("JohnnyQuest1");
        const int need_r = xs.place[live::ExtraSnapshot::JohnnyNeed];
        const int need = need_r > 0 && need_r <= 9 ? need_r : 5;
        const int got_r = PlayerFlag(s, "JohnnyPartsCount");
        int parts = 0;
        if (part)
            for (int i = 0; i < std::clamp(s.pocket_slots, 0, static_cast<int>(s.pockets.size()));
                 ++i)
                if (!s.pockets[i].Empty() && s.pockets[i].id == part)
                    parts += StackCount(*cat, s.pockets[i]);
        const int have = got_r >= 0 ? std::min(got_r, need) : std::min(parts, need);
        std::string left;
        if (s.clock_ok) {
            const int now = s.h * 60 + s.mi, m = ((5 * 60 - now) % 1440 + 1440) % 1440;
            left = std::to_string(m / 60) + " h " + std::to_string(m % 60) + " min left";
        }
        if (kVariant == 1 && need <= 5) {
            std::vector<std::pair<std::string, bool>> v;
            for (int k = 0; k < need; ++k)
                v.push_back({part ? item_icon(part, 90) : std::string{}, k < have});
            feature(ui + "npcphoto?who=" + (gul.empty() ? std::string{"gul"} : gul) + "&s=360", "",
                    left.empty() ? "Until 5 AM" : left, ui + "icon/timer?s=56",
                    have >= need ? "You have every part: give them to him" : "", -1, {}, v,
                    Num(have) + " of " + Num(need) + " communicator parts found");
            break;
        }
        hero(ui + "npcphoto?who=" + (gul.empty() ? std::string{"gul"} : gul) + "&s=220",
             "He sails away at 5 AM", left.empty() ? "Until 5 AM" : left, have >= need ? 2 : 0,
             part ? item_icon(part, 40) : "",
             have >= need ? "You have every part: give them to him" : "", {});
        std::vector<std::pair<std::string, bool>> v;
        for (int k = 0; k < need; ++k)
            v.push_back({part ? item_icon(part, 72) : std::string{}, k < have});
        slots("S1", "Communicator parts: " + Num(have) + " of " + Num(need), v);
        break;
    }
    case Hotel: {
        title("Hotel", "");
        const uint16_t tid = by_label("HotelTicket");
        int64_t have = -1;
        if (tid && s.pockets_ok) {
            have = 0;
            for (int i = 0; i < std::clamp(s.pocket_slots, 0, static_cast<int>(s.pockets.size()));
                 ++i)
                if (!s.pockets[i].Empty() && s.pockets[i].id == tid)
                    have += StackCount(*cat, s.pockets[i]);
        }
        const int open = xs.place[live::ExtraSnapshot::HotelRooms];
        if (have >= 0)
            hero(ui + "icon/ticket?s=190", "Hotel Tickets in your pockets", Num(have), 0, "", "",
                 {});
        if (open >= 0 && open <= 8) {
            std::vector<std::pair<std::string, bool>> v;
            for (int k = 0; k < 8; ++k)
                v.push_back({ui + "icon/hotel?s=72", k < open});
            slots("S1", "Guest rooms open: " + Num(open) + " of 8", v);
        }
        static const char* const kGift[] = {"FtrHotelSnowglobe", "FtrHotelMug", "FtrHotelClockW"};
        std::vector<Cell> cs;
        for (const char* g : kGift) {
            const uint16_t id = by_label(g);
            const auto* ci = id ? cat->FindItem(id) : nullptr;
            if (!ci || ci->price <= 0)
                continue;
            const int64_t t = ci->price / 100;
            cs.push_back({item_icon(id, 64), ItemTitle(s, id, 0, false), Num(t),
                          ui + "icon/ticket?s=34", have >= 0 && have < t});
        }
        if (!cs.empty())
            grid("Souvenirs", "", cs);
        break;
    }
    case Dreamie: {
        const std::string nm = Msg("String/Npc/STR_NNpcName", who, who);
        title(nm.empty() ? "Visitor" : nm, "On a mystery island");
        int residents = -1;
        if (s.save_ok) {
            residents = 0;
            for (const auto& r : s.residents)
                residents += r.present ? 1 : 0;
        }
        const bool room = residents >= 0 && residents < 10;
        const std::string state =
            residents < 0 ? nm
            : room ? Num(10 - residents) + (10 - residents == 1 ? " plot free" : " plots free")
                   : "Your island is full";
        if (kVariant == 2)
            feature(ui + "npcphoto?who=" + who + "&s=360", "Ask them to move in?", state, "", "",
                    -1, {}, {}, "");
        else
            hero(ui + "npcphoto?who=" + who + "&s=220", "Ask them to move in?", state, 0, "", "",
                 {});
        break;
    }
    case Visitor: {
        // WHY: what the module reads per visitor: Pascal SeoExchangeItemToday and scallops
        // (FtrDiveFishHotate), mermaid DIYs = recipes whose item label holds "Mermaid"; Celeste
        // OwsPresentTodayRecipe / OwsPresentThisZodiacRecipe and today's wishes; Lottie the five
        // OtgTipsComplete*Build flags; Lottie and Wendell VIP rooms at the hotel
        // (acnh_publish_events.cpp EventCard); Wisp's spirit pieces have no known save flag
        const std::string name = Msg("String/Npc/STR_SNpcName", who, who);
        const std::string pic = ui + "npcphoto?who=" + who + "&s=360";
        const auto until = [&](int h) {
            if (!s.clock_ok)
                return std::string{};
            const int now = s.h * 60 + s.mi, m = ((h * 60 - now) % 1440 + 1440) % 1440;
            return std::to_string(m / 60) + " h " + std::to_string(m % 60) + " min left";
        };
        const std::string& st = s.stage_name;
        const bool hotel = st.rfind("IdrHotel", 0) == 0 || st.rfind("Hotel", 0) == 0;
        if (who == "seo") {
            title(name, "On the beach");
            const uint16_t sc = by_label("FtrDiveFishHotate");
            int n = 0;
            if (sc && s.pockets_ok)
                for (int i = 0;
                     i < std::clamp(s.pocket_slots, 0, static_cast<int>(s.pockets.size())); ++i)
                    if (!s.pockets[i].Empty() && s.pockets[i].id == sc)
                        n += StackCount(*cat, s.pockets[i]);
            int all = 0, got = 0;
            if (s.save_ok)
                for (const auto& r : cat->Recipes())
                    if (const auto* it = cat->FindItem(r.item);
                        it && it->label.find("Mermaid") != std::string::npos) {
                        ++all;
                        got += r.uid < 2048 && (s.recipe_collect[r.uid >> 3] >> (r.uid & 7)) & 1;
                    }
            const bool traded = PlayerFlag(s, "SeoExchangeItemToday") > 0;
            feature(pic, "For a scallop",
                    traded  ? "Traded today"
                    : n > 0 ? Num(n) + (n == 1 ? " scallop to give" : " scallops to give")
                            : "No scallop with you",
                    sc ? item_icon(sc, 56) : "",
                    all ? "Mermaid DIYs learned: " + Num(got) + " of " + Num(all) : "",
                    all ? got * 1000 / all : -1, {}, {}, "");
        } else if (who == "ows") {
            title(name, "Tonight");
            feature(pic, "", until(4).empty() ? "Visiting tonight" : until(4),
                    ui + "icon/timer?s=56", s.wish >= 0 ? Num(s.wish) + " wishes made tonight" : "",
                    -1,
                    {{"Gave you a recipe tonight", PlayerFlag(s, "OwsPresentTodayRecipe") > 0},
                     {"Gave you this star sign's recipe",
                      PlayerFlag(s, "OwsPresentThisZodiacRecipe") > 0}},
                    {}, "");
        } else if ((who == "otg" || who == "otgB" || who == "wrl") && hotel) {
            title(name, "At the hotel");
            hero(ui + "npcphoto?who=" + who + "&s=220", "", "VIP guest", 0, "", "", {});
            sh_pic = ui + "npcphoto?who=" + who + "&s=240";
            const bool vip = st.rfind("IdrHotelVipRoom", 0) == 0;
            sh_kind = vip ? name + " at the hotel" : name;
            sh_big = vip ? "In this VIP room" : "At the hotel";
        } else if (who == "otg" || who == "otgB") {
            title(name, "");
            static const char* const kF[][2] = {{"OtgTipsCompleteSchoolBuild", "School"},
                                                {"OtgTipsCompleteCafeBuild", "Café"},
                                                {"OtgTipsCompleteRestaulantBuild", "Restaurant"},
                                                {"OtgTipsCompleteHospitalBuild", "Hospital"},
                                                {"OtgTipsCompleteBoutiqueBuild", "Boutique"}};
            std::vector<std::pair<std::string, bool>> fs;
            int built = 0;
            bool read = true;
            for (const auto& f : kF) {
                const int v = PlayerFlag(s, f[0]);
                read = read && v >= 0;
                built += v > 0 ? 1 : 0;
                fs.push_back({f[1], v > 0});
            }
            feature(pic, "Facilities built", read ? Num(built) + " of 5" : "Not read", "", "", -1,
                    read ? fs : std::vector<std::pair<std::string, bool>>{}, {}, "");
        } else if (who == "wrl") {
            title(name, "Visiting today");
            hero(ui + "npcphoto?who=" + who + "&s=220", "",
                 until(5).empty() ? "Visiting today" : until(5), 0, "", "", {});
        } else {
            const std::string wl = NpcLabel("Wisp");
            title(Msg("String/Npc/STR_SNpcName", wl.empty() ? who : wl, "Wisp"), "Tonight");
            hero(ui + "npcphoto?who=" + who + "&s=220", "",
                 until(4).empty() ? "Visiting tonight" : until(4), 0, "", "", {});
            sh_pic = ui + "npcphoto?who=" + who + "&s=240";
            sh_kind = Msg("String/Npc/STR_SNpcName", wl.empty() ? who : wl, "Wisp") + " tonight";
            sh_big = until(4).empty() ? "Visiting tonight" : until(4);
        }
        break;
    }
    default:
        break;
    }

    if (ForcedSheet() && !sh_big.empty()) {
        o.SetI("rp.on", 0);
        o.SetI("rs.on", 1);
        rs_up = true;
        o.T("rs.pic", sh_pic);
        o.T("rs.kind", sh_kind);
        o.T("rs.big", sh_big);
        o.T("rs.sub", sh_sub);
        // WHY: patch_v5rdsheet.py draws one card per width step (W0 640 + 20 a step, 7 steps, 760 the widest) and
        // places the words for the widest; the card is the picture (240, 40 in) + 32 + the longest line + 40 to its edge
        constexpr int kW0 = 640, kStep = 20, kSteps = 7, kWide = kW0 + kStep * (kSteps - 1);
        const int tw = std::max({DrawnW(widths, sh_kind, 26), DrawnW(widths, sh_big, 44),
                                 sh_sub.empty() ? 0 : DrawnW(widths, sh_sub, 26)});
        const int k = std::clamp((40 + 240 + 32 + tw + 40 - kW0 + kStep - 1) / kStep, 0, kSteps - 1);
        o.I("rs.wk", k);
        o.I("rs.dx", (kWide - (kW0 + kStep * k)) / 2);
        o.I("rs.dy", sh_sub.empty() ? 28 : 0);
        o.T("rp.row", kRow[scr]);
        o.key = Mix(Mix(Mix(0x5ee7, static_cast<uint64_t>(scr)), std::hash<std::string>{}(sh_big)),
                    std::hash<std::string>{}(sh_kind + "|" + sh_sub));
        return;
    }

    // WHY: the order each version asks the owner about (report-places.md open questions)
    if (stack.size() >= 2 &&
        ((kVariant == 2 && (scr == Office || scr == Stop || scr == Gulliver)) ||
         (kVariant == 1 && scr == Mabel)))
        std::swap(stack[0], stack[1]);
    int y = Y1;
    const uint64_t t = live::NowMs() - rp_t0;
    static const char* const kAll[] = {"H", "P", "S1", "S2", "M1", "M2", "G", "C", "R", "T"};
    for (const char* f : kAll) {
        o.I(std::string{"rp."} + f + ".on", 0);
        o.I(std::string{"rp."} + f + ".in", 0);
    }
    int k = 0;
    for (const auto& p : stack) {
        o.SetI("rp." + p.f + ".on", 1);
        o.I("rp." + p.f + ".y", y);
        // WHY: each form fades in one section step after the one above it (acnh_motion.h SectionMs)
        o.SetI("rp." + p.f + ".in", t >= static_cast<uint64_t>(k * motion::SectionMs / 2) ? 1 : 0);
        if (p.f == "M1" || p.f == "M2" || p.f == "F") {
            const double u = std::clamp(
                (static_cast<double>(t) - k * motion::SectionMs / 2.0) / 600.0, 0.0, 1.0);
            int pm = 0;
            for (const auto& [n, v] : o.ints)
                if (n == "rp." + p.f + ".pm")
                    pm = static_cast<int>(v);
            o.I("rp." + p.f + ".b", static_cast<int>(pm * motion::EaseOut(u)));
        }
        y += p.h + GAP;
        ++k;
    }
    o.T("rp.row", kRow[scr]);
    o.key = Mix(Mix(0x7a1ace, static_cast<uint64_t>(scr)), t);
}

} // namespace acnh
