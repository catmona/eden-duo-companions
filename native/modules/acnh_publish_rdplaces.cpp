// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_event_card.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

#include "acnh_catalog.h"
#include "acnh_facts.h"
#include "acnh_goods.h"
#include "acnh_lang.h"
#include "acnh_motion.h"
#include "acnh_shops.h"
#include "acnh_visit.h"

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {

using namespace pub;

namespace {
std::string HourMin(int m) {
    const std::string mins = std::to_string(m % 60) + " min";
    return m < 60 ? mins : std::to_string(m / 60) + " h" + (m % 60 ? " " + mins : std::string{});
}


int ForcedRp() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.rp", b) > 0 && b[0] >= '0' && b[0] <= '9')
        return std::atoi(b);
#endif
    return 0;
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
              StarsShort = 260, StampH = 640, FeatureH = 480, FeatureS = 360, HeroBig = 460;
// WHY: patch_left3shops.py draws these: the tall hero's card grows by one 20 px band (the card's tiled middle keeps its
// night grain phase) to hold its facts as plates; the big hero's facts are plates 112 tall (3 px of it shadow room), 16 apart, all one width (kPlateW)
constexpr int HeroTallPlates = 316, FactPlateH = 112, FactGap = 16, BigColW = 718;
constexpr int kPlateW[] = {228, 260, 300, 351, 718};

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

namespace {
constexpr const char* kFacility[][2] = {{"OtgTipsCompleteSchoolBuild", "School"},
                                        {"OtgTipsCompleteCafeBuild", "Café"},
                                        {"OtgTipsCompleteRestaulantBuild", "Restaurant"},
                                        {"OtgTipsCompleteHospitalBuild", "Hospital"},
                                        {"OtgTipsCompleteBoutiqueBuild", "Boutique"}};
}

bool Publisher::VisitorHere(const std::string& who) {
    return !who.empty() && (who == "seo" || who == "ows" || who == "otg" || who == "otgB" || who == NpcLabel("Wisp"));
}

bool Publisher::VisitorRead(const std::string& who, const live::LiveSnapshot& s) {
    if (who == "seo")
        return page_read::Pockets(s) || s.flags_ok;
    if (who == "ows")
        return s.wish >= 0 || s.flags_ok;
    if (who == "otg" || who == "otgB")
        return std::all_of(std::begin(kFacility), std::end(kFacility),
                           [&](const auto& f) { return PlayerFlag(s, f[0]) >= 0; });
    return true;
}

bool Publisher::RatingRead() const {
    using X = live::ExtraSnapshot;
    const int unlock = xs.rating[X::REvalUnlock];
    return unlock == 0 || (unlock > 0 && (xs.rating[X::RStars] >= 0 || xs.rating[X::RLife] >= 0 || xs.rating[X::RNature] >= 0));
}

bool Publisher::PlaceHeld(int scr, const std::string& who, const live::LiveSnapshot& s) {
    switch (scr) {
    case Rating:
        return !who.empty() && who == NpcLabel("Isabelle");
    case Visitor:
        return VisitorHere(who);
    case Office:
        return MomentAt(s) == 6;
    case Gulliver:
        return MomentAt(s) == 8;
    case Stop:
        return NookStopAt(s);
    case House:
        return Pg2Of(s) == 2;
    case Bridge:
        return Pg2Of(s) == 3;
    case Stamps:
        return Pg2Of(s) == 4;
    case Abd:
        return live::SceneStructure(s.stage_name) == 20;
    case Hotel:
        return place_kind == 5;
    default:
        return false;
    }
}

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
    if (!forced && cat && lang >= 0) {
        using page_priority::Pg;
        const std::string sza = NpcLabel("Isabelle");
        const bool talk_shows = !page_priority::Yields(Pg::TalkLive, claims);
        if (talk_shows && !who.empty() && who == sza && RatingRead())
            scr = Rating;
        else if (talk_shows && VisitorHere(who) && VisitorRead(who, s))
            scr = Visitor;
        else if (m2_scr == 6)
            scr = Office, base = kHome2;
        else if (m2_scr == 8)
            scr = Gulliver, base = kHome2;
        else if (s2_in && nookstop_in)
            scr = Stop, base = kShops2;
        else if (pg2_scr == 2)
            scr = House, base = kPg2;
        else if (pg2_scr == 3)
            scr = Bridge, base = kPg2;
        else if (pg2_scr == 4)
            scr = Stamps, base = kPg2;
        else if (abd_in)
            scr = Abd, base = kAbd;
        else if (place_kind == 5 && pg2_scr == 0 && !page_priority::Yields(Pg::OwnHouse, claims) &&
                 (page_read::Pockets(s) || xs.place[live::ExtraSnapshot::HotelRooms] >= 0))
            scr = Hotel;
        else if (!who.empty() && stage::NookTour(s.stage_name))
            scr = Dreamie;
    }
    const bool at_hotel =
        s.stage_name.rfind("IdrHotel", 0) == 0 || s.stage_name.rfind("Hotel", 0) == 0;
    // WHY: a shopkeeper gets no talk screen of their own, the shop screen stays (DESIGN.md, owner 12-16); Wendell,
    // and Lottie at the hotel, have only a fact every player knows (the save keeps nothing of the visit): no card
    if (scr <= None || scr >= Count || scr == Mabel || scr == Cranny || !cat || lang < 0 ||
        (scr == Visitor && (who == "wrl" || ((who == "otg" || who == "otgB") && at_hotel))))
        scr = None;
    if (scr != rp_was)
        rp_t0 = live::NowMs();
    rp_was = scr;
    for (int k = 0; k < Count && s.SceneKnown(); ++k)
        if (rp_closed >> k & 1 && k != scr && !PlaceHeld(k, who, s))
            rp_closed &= ~(1u << k);
    const bool on = scr != None && !(rp_closed >> scr & 1);
    o.I("rp.on", on ? scr : 0);
    o.I("rp.base", base);
    if (!rs_up)
        o_rs.never = page_id == "main" ? std::vector<std::string_view>{"rs.in"} : std::vector<std::string_view>{};
    rs_up = false;
    mz_guest = false;
    o_rs.Clear();
    o_rs.I("rs.on", 0);
    o_rs.I("rs.in", 0);
    o_rv.Clear();
    o_rv.I("rv.on", 0);
    o_rv.T("rv.pic", "");
    o_rv.T("rv.name", "");
    o_rv.T("rv.state", "");
    o_rv.T("rv.head", "");
    if (on && scr == Dreamie) {
        // WHY: the villager is part of the mystery island screen (owner 12-16: "just keep the mystery island screen
        // and work the villager being there into it"); patch_v5rdplaces.mystery_villager draws it there
        o.SetI("rp.on", 0);
        int residents = -1;
        if (s.save_ok) {
            residents = 0;
            for (const auto& r : s.residents)
                residents += r.present ? 1 : 0;
        }
        const std::string nm = Msg("String/Npc/STR_NNpcName", who, who);
        mz_guest = true;
        o_rv.SetI("rv.on", 1);
        o_rv.T("rv.head", "On this island");
        o_rv.T("rv.pic", std::string{Key} + "ui/npcphoto?who=" + who + "&s=288");
        o_rv.T("rv.name", nm);
        o_rv.T("rv.state", residents < 0 ? std::string{}
                        : residents < 10
                            ? Num(10 - residents) + (10 - residents == 1 ? " plot free" : " plots free")
                            : std::string{"Your island is full"});
        o.key = Mix(Mix(0x7e11a6e, std::hash<std::string>{}(who)), static_cast<uint64_t>(residents + 1));
        return;
    }
    if (!on)
        return;
    // WHY: the big hero's and the feature card's finer binds are set here once for every screen, so a screen
    // without that form never leaves the last screen's values up (hero_big / feature set them with SetI)
    for (const char* n : {"rp.H.g", "rp.H.gbar", "rp.H.gbt", "rp.H.gb1", "rp.H.gb2", "rp.H.gb3", "rp.H.gpm",
                          "rp.H.gbx", "rp.H.f0.gon", "rp.H.f1.gon", "rp.H.f2.gon", "rp.F.sm", "rp.F.cx"})
        o.I(n, 0);
    for (int k = 0; k < 3; ++k) {
        const std::string p = "rp.H.f" + std::to_string(k) + ".";
        o.I(p + "px", -2000);
        o.I(p + "pvx", 0);
    }
    o.I("rp.H.pc", 0);
    o.T("rp.Hn.bicon", "");
    o.T("rp.Hn.btxt", "");
    o.I("rp.F.ion", 0);
    o.I("rp.F.bon", 0);
    for (int k = 0; k < 5; ++k)
        for (const char* e : {".on", ".done", ".todo"})
            o.I("rp.F.c" + std::to_string(k) + e, 0);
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
    int col_y = 0, plate_y = 0;
    const auto hero = [&](const std::string& pic, const std::string& kind, const std::string& big,
                          int band, const std::string& bicon, const std::string& btxt,
                          std::vector<Fact> fs) {
        fs.erase(std::remove_if(fs.begin(), fs.end(), [](const Fact& f) { return f.l.empty() || f.v.empty(); }), fs.end());
        const bool tall = std::any_of(fs.begin(), fs.end(), [](const Fact& f) { return !f.l.empty() && !f.v.empty(); });
        const bool b0 = band > 0 && !btxt.empty();
        const int hk = tall ? 1 : b0 ? 0 : 2;
        o.T("rp.H.pic", pic);
        o.I("rp.Hc", pic.find("npcphoto") != std::string::npos ? 1 : 0);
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
        col_y = !tall ? 0 : b ? -5 : 29;
        plate_y = !tall ? 0 : b ? 2 : -32;
        const int shown = std::min(3, static_cast<int>(fs.size()));
        for (int k = 1; k <= 3; ++k)
            o.I("rp.H.p" + std::to_string(k), tall && shown == k ? 1 : 0);
        o.I("rp.H.f1.tx", shown == 2 ? 147 : 0);
        for (size_t k = 0; k < 3; ++k) {
            const std::string p = "rp.H.f" + std::to_string(k) + ".";
            const Fact f = k < fs.size() ? fs[k] : Fact{};
            o.T(p + "l", f.l);
            o.T(p + "i", f.i);
            o.T(p + "v", f.v);
            o.I(p + "vx", (f.i.empty() ? 0 : 44) + (k == 1 && shown == 2 ? 147 : 0));
            o.I(p + "on", f.l.empty() || f.v.empty() ? 0 : 1);
        }
        put("H", hk == 1 ? HeroTallPlates : hk == 0 ? HeroShort : HeroCompact);
    };

    // the big hero (owner 12-16, Tom Nook: "make the top thing bigger so that the picture with him looks better"):
    // the picture at 364 in a 404 frame; beside it, centred on the frame, the kicker and the big line, a bar when
    // there is one, the state band when there is one, and up to three facts (rp.Hk / Hb / Hn / Hf, each with its
    // own y so the column closes up when a part is missing)
    int big_off[4] = {-1, -1, -1, -1};
    const auto hero_big = [&](const std::string& pic, const std::string& kind, const std::string& big,
                              int bar, int band, const std::string& bicon, const std::string& btxt,
                              const std::vector<Fact>& fs) {
        hero(pic, kind, big, 0, "", "", {});
        stack.pop_back();
        o.SetI("rp.H.hk", 3);
        o.SetI("rp.H.nc", 0);
        o.SetI("rp.H.c", 0);
        for (int k = 0; k <= 2; ++k)
            o.SetI("rp.H.t" + std::to_string(k), 0);
        o.SetI("rp.H.g", 1);
        o.SetI("rp.H.gbar", bar >= 0 ? 1 : 0);
        o.SetI("rp.H.gpm", std::clamp(bar, 0, 1000));
        const bool b = band > 0 && !btxt.empty();
        o.SetI("rp.H.gbt", b ? 1 : 0);
        if (b)
            o.SetI("rp.H.gb" + std::to_string(band), 1);
        o.SetT("rp.Hn.bicon", b ? bicon : std::string{});
        o.SetT("rp.Hn.btxt", b ? btxt : std::string{});
        o.SetI("rp.H.gbx", bicon.empty() ? -56 : 0);
        // WHY: the facts stand on plates of one width, the smallest of patch_left3shops.PLATE_W that holds every icon, label and
        // value 18 px inside the plate's ink (3 px in from its key's edge; digits drawn up to 6 % wider than measured);
        // facts that do not fit beside the frame are left out from the last
        int need = 0;
        for (size_t k = 0; k < 3 && k < fs.size(); ++k)
            if (!fs[k].l.empty() && !fs[k].v.empty())
                need = std::max(need, (fs[k].i.empty() ? 0 : 44) +
                                          std::max(DrawnW(widths, fs[k].l, 26), DrawnW(widths, fs[k].v, 34) * 106 / 100) +
                                          2 * (18 + 3));
        int pc = 0, facts_n = 0;
        while (pc + 1 < static_cast<int>(std::size(kPlateW)) && kPlateW[pc] < need)
            ++pc;
        for (size_t k = 0; k < 3 && k < fs.size(); ++k)
            facts_n += !fs[k].l.empty() && !fs[k].v.empty() ? 1 : 0;
        const int row_n = std::clamp((BigColW + FactGap) / (kPlateW[pc] + FactGap), 1, std::max(1, facts_n));
        while (pc + 1 < static_cast<int>(std::size(kPlateW)) && row_n * (kPlateW[pc + 1] + FactGap) - FactGap <= BigColW)
            ++pc;
        o.SetI("rp.H.pc", pc);
        bool any = false;
        int px = 0;
        for (size_t k = 0; k < 3; ++k) {
            const std::string p = "rp.H.f" + std::to_string(k) + ".";
            const Fact f = k < fs.size() ? fs[k] : Fact{};
            const int vx = f.i.empty() ? 0 : 44;
            const bool on = !f.l.empty() && !f.v.empty() && px + kPlateW[pc] <= BigColW;
            o.SetT(p + "l", on ? f.l : std::string{});
            o.SetT(p + "i", on ? f.i : std::string{});
            o.SetT(p + "v", on ? f.v : std::string{});
            o.SetI(p + "vx", vx);
            o.SetI(p + "gon", on ? 1 : 0);
            o.SetI(p + "px", on ? px : -2000);
            o.SetI(p + "pvx", px + vx);
            if (on)
                px += kPlateW[pc] + FactGap;
            any = any || on;
        }
        // WHY: the column's parts in px (patch_v5rdplaces.hero_big, patch_left3shops.big_plates): kicker and big line 88,
        // a bar 20 + 18, a band 28 + 64, the fact plates 24 + 102; the column is centred on the 460 card
        const int hk = 88, hb = bar >= 0 ? 38 : 0, hn = b ? 92 : 0, hf = any ? 24 + FactPlateH : 0;
        const int top = (HeroBig - (hk + hb + hn + hf)) / 2;
        big_off[0] = top;
        big_off[1] = top + hk + 20;
        big_off[2] = top + hk + hb + 28;
        big_off[3] = top + hk + hb + hn + 24;
        put("H", HeroBig);
    };

    const auto slots = [&](const char* id, const std::string& t,
                           const std::vector<std::pair<std::string, bool>>& v, const std::string& note = {}) {
        const std::string p = std::string{"rp."} + id + ".";
        pill(p, t);
        o.T(p + "n", note);
        const int n = std::min(static_cast<int>(v.size()), 10);
        // WHY: the manifest's tile picture (patch_r1223fu25.slot_rows) has its ink 3 px inside its rect
        constexpr int RowW = 1192 - 48, TileGap = 18, TileW = 94;
        const bool fill = n >= 3;
        const int ink = fill ? (RowW - (n - 1) * TileGap) / n : TileW;
        for (int k = 0; k <= 10; ++k)
            o.I(p + "w" + std::to_string(k), (fill ? k == n : k == 0) ? n : 0);
        for (int k = 0; k < 10; ++k) {
            const std::string q = p + "s" + std::to_string(k) + ".";
            const bool live = k < n;
            const int x = 48 - 3 + (fill ? k * (RowW - ink) / (n - 1) : k * (TileW + TileGap));
            o.I(q + "x", live ? x : -2000);
            o.I(q + "ix", live ? x + (ink - TileW) / 2 : -2000);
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
            332 + (1216 - 24 - 332) * std::clamp(mark, 0, 1000) / 1000);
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
            o.I(p + "vx", c.vi.empty() ? 0 : 44);
        }
        const int rows = std::max(1, (n + 2) / 3);
        const int h = GridHead + rows * GridRow + (rows - 1) * GridGap + 18;
        for (int r = 1; r <= 3; ++r)
            o.I("rp.G.r" + std::to_string(r), r == rows ? 1 : 0);
        put("G", h);
    };

    const auto goods_card = [&](const std::string& t, const std::vector<pub::Good>& v, bool tickets) {
        pill("rp.W.", t);
        o.T("rp.W.n", "");
        const int n = std::min(pub::GoodsMax, static_cast<int>(v.size()));
        const pub::GoodsForm form = tickets ? pub::GoodsTickets3 : pub::GoodsListForm(widths, v);
        pub::GoodsTiles(o, widths, "rp.W", {pub::GoodsBig3, pub::GoodsTall3, pub::GoodsTickets3, pub::GoodsWide3, pub::GoodsMid5}, form,
                        tickets ? pub::TicketW : pub::BellW, v);
        // WHY: the manifest (patch_r1223fu25.places) starts the tiles 92 px down the section; its foot piece, 6 px shadow in it, is 78 high
        const int h = 92 + form.Height(n) + 18 + 6;
        o.I("rp.W.mid", (h - 78 + 19) / 20);
        put("W", h);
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

    // WHY: the column's parts in px (patch_v5rdplaces.feature): kicker 28, big line 56, the line under it 32, a bar 18,
    // the checklist 40 + 56 a row, the slots 110, the caption 28, 32 apart; centred on the 480 card
    int f_off[7] = {-1, -1, -1, -1, -1, -1, -1};
    const auto feature =
        [&](const std::string& pic, const std::string& kind, const std::string& big,
            const std::string& icon, const std::string& sub, int bar,
            const std::vector<std::pair<std::string, bool>>& checks,
            const std::vector<std::pair<std::string, bool>>& sl, const std::string& cap) {
            o.T("rp.F.kind", kind);
            o.T("rp.F.big", big);
            o.T("rp.F.icon", icon);
            o.SetI("rp.F.ion", icon.empty() ? 0 : 1);
            o.SetI("rp.F.bon", bar >= 0 ? 1 : 0);
            o.T("rp.F.sub", sub);
            o.I("rp.F.pm", std::clamp(bar, 0, 1000));
            std::vector<std::pair<std::string, bool>> cs = checks;
            std::stable_sort(cs.begin(), cs.end(),
                             [](const auto& a, const auto& b) { return a.second > b.second; });
            for (int k = 0; k < 5; ++k) {
                const std::string p = "rp.F.c" + std::to_string(k) + ".";
                const bool live = k < static_cast<int>(cs.size());
                o.SetI(p + "on", live ? 1 : 0);
                o.SetI(p + "done", live && cs[static_cast<size_t>(k)].second ? 1 : 0);
                o.SetI(p + "todo", live && !cs[static_cast<size_t>(k)].second ? 1 : 0);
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
            const int nc = std::min(static_cast<int>(cs.size()), 5);
            const int hs[7] = {kind.empty() ? 0 : 28, 56, sub.empty() ? 0 : 32, bar >= 0 ? 18 : 0,
                               nc > 0 ? 40 + 56 * (nc - 1) : 0, sl.empty() ? 0 : 110,
                               cap.empty() ? 0 : 28};
            int tot = 0, n = 0;
            for (const int h : hs)
                if (h > 0)
                    tot += h, ++n;
            tot += 32 * std::max(n - 1, 0);
            // WHY: a short column stands beside a smaller poster on a shorter card (patch_left3shops.feature_short), so
            // the card fits what it holds; the column moves left with the poster's edge
            const bool sm = tot <= FeatureS - 2 * 36;
            const int fh = sm ? FeatureS : FeatureH, cx = sm ? -128 : 0;
            std::string fpic = pic;
            if (const size_t at = fpic.find("&s=404"); at != std::string::npos)
                fpic.replace(at, 6, sm ? "&s=276" : "&s=396");
            o.T("rp.F.pic", fpic);
            o.SetI("rp.F.sm", sm ? 1 : 0);
            o.SetI("rp.F.cx", cx);
            o.I("rp.F.bx", (icon.empty() ? 0 : 72) + cx);
            int y = (fh - tot) / 2;
            for (int q = 0; q < 7; ++q)
                if (hs[q] > 0) {
                    f_off[q] = y;
                    y += hs[q] + 32;
                }
            put("F", fh);
        };

    std::string bar_txt;
    const int lv = s.house_level;
    const int64_t loan = house::LoanLeft(s), paid = house::Paid(s);
    const int cap = house::Cap(s);
    const bool top = lv == house::Top;
    int stored = 0;
    for (const live::Item& it : s.chest)
        stored += it.Empty() ? 0 : 1;
    const auto rooms = [&](bool price) {
        std::vector<std::pair<std::string, bool>> v;
        for (int k = 1; k <= house::Top; ++k)
            v.push_back({ui + "icon/house?s=80&c=9a7a4a", k <= lv});
        std::string note = lv >= 1 ? Num(lv) + " of " + Num(house::Top) : std::string{};
        if (price && lv >= 1 && !top)
            note += std::string{", next "} + Num(house::Loan(lv)) + " Bells";
        slots("S1", "Rooms", v, note);
    };
    const auto miles_meter = [&] {
        if (s.miles < 0)
            return;
        const int64_t more = 500 - s.miles % 500;
        meter("M2", ui + "icon/milec?s=64", "Nook Miles", Num(s.miles) + " Miles",
              Num(more) + " to the next Bell voucher", static_cast<int>((500 - more) * 2), 0);
    };

    switch (scr) {
    case Office: {
        title("Resident Services", "");
        const std::string pic = ui + "npcphoto?who=rco&s=364";
        // WHY: the loan's own facts first; the wallet is the one left out when the plates do not fit beside the frame
        std::vector<Fact> fs{{"In the bank", ui + "pockets/savings?s=34&bare=1", s.bank >= 0 ? Num(s.bank) : ""},
                             {"Loans paid", bell34, paid >= 0 ? Num(paid) : ""},
                             {"In your wallet", bell34, s.wallet >= 0 ? Num(s.wallet) : ""}};
        const auto first_read = [&](std::vector<Fact> v, int band, const std::string& bicon, const std::string& btxt) {
            const auto f = std::find_if(v.begin(), v.end(), [](const Fact& x) { return !x.v.empty(); });
            if (f == v.end())
                return;
            const Fact first = *f;
            v.erase(f);
            hero_big(pic, first.l, first.v + " Bells", -1, band, bicon, btxt, v);
        };
        if (xs.home == 0) {
            first_read({{"Your savings", ui + "pockets/savings?s=34&bare=1", s.bank >= 0 ? Num(s.bank) : ""}, fs[2]}, 1,
                       ui + "icon/house?s=34", "Your house is on your own island");
            miles_meter();
            break;
        }
        if (loan > 0)
            hero_big(pic, "Home loan", Num(loan) + " Bells left", -1, s.bank < 0 ? 0 : s.bank >= loan ? 2 : 3, bell34,
                     s.bank < 0       ? std::string{}
                     : s.bank >= loan ? "Savings after paying: " + Num(s.bank - loan) + " Bells"
                                      : Num(loan - s.bank) + " Bells more than your savings",
                     fs);
        else if (loan == 0 && lv >= 1 && !top)
            hero_big(pic, "Home loan", "Paid off", -1, 2, bell34,
                     std::string{"He can build "} + Lower(house::Next(lv)) + " for " +
                         Num(house::Loan(lv)) + " Bells",
                     fs);
        else if (loan == 0)
            hero_big(pic, "Home loan", "Paid off", -1, 0, "", "", fs);
        else if (lv >= 1 && !top)
            hero_big(pic, std::string{"Next: "} + Lower(house::Next(lv)), Num(house::Loan(lv)) + " Bells", -1, 0, "", "", fs);
        else
            first_read(fs, 0, "", "");
        if (lv >= 1)
            rooms(loan >= 0);
        break;
    }
    case House: {
        title("Your house", "");
        if (cap > 0) {
            const std::string box34 = ui + "icon/box?s=34";
            const int free = std::max(cap - stored, 0);
            const bool low = free * 10 <= cap;
            std::vector<Fact> fs;
            if (const HomeStock::Kind most = Stored(s).Most(); most.slots >= 2)
                fs.push_back({"Most stored", item_icon(most.id, 34), Num(most.slots)});
            // WHY: the storage box is an icon, not a character's photo: it takes the hero that fits its lines, so no dead
            // band stands beside a 404 frame (the used count says what the bar said)
            hero(ui + "icon/box?s=190", "Home storage", Num(stored) + " of " + Num(cap) + " used", low ? 3 : 0, box34,
                 free == 0 ? "Storage is full" : "Only " + Num(free) + " spaces left", fs);
        }
        // WHY: the storage's own sorting, the game's storage categories by ItemParam.ItemUICategory (the names the
        // DIY app pairs with its LRecipeCategory icons, acnh_publish_pages.cpp DiyCatUi); the rest is "Other"
        struct Kind {
            const char* name;
            int icon;
            std::vector<std::string_view> ui;
        };
        static const Kind kKinds[] = {{"Furniture", 2, {"Floor"}},
                                      {"Small items", 3, {"Upper"}},
                                      {"Wall-mounted", 4, {"Wall"}},
                                      {"Ceiling decor", 5, {"Ceiling"}},
                                      {"Walls, floors, rugs", 6, {"RoomWall", "RoomFloor", "Ceiling_Rug"}},
                                      {"Clothing", 7, {"Clothes"}},
                                      {"Tools", 1, {"Tool"}},
                                      {"Food", 9, {"Food", "Desert"}},
                                      {"Other", 8, {}}};
        constexpr int kOther = 8;
        int per[std::size(kKinds)] = {};
        for (const live::Item& it : s.chest) {
            if (it.Empty())
                continue;
            const auto* ci = cat->FindItem(it.id);
            int k = kOther;
            for (int q = 0; ci && q < kOther && k == kOther; ++q)
                for (const auto& u : kKinds[q].ui)
                    if (ci->ui == Crc32(u))
                        k = q;
            ++per[k];
        }
        std::vector<std::pair<int, int>> order;
        for (int q = 0; q < static_cast<int>(std::size(kKinds)); ++q)
            if (per[q] > 0)
                order.push_back({q, per[q]});
        std::stable_sort(order.begin(), order.end(),
                         [](const auto& a, const auto& b) { return a.second > b.second; });
        std::vector<Cell> cs;
        for (const auto& [q, n] : order) {
            if (cs.size() >= 6)
                break;
            cs.push_back({ui + "diy/cat/" + std::to_string(kKinds[q].icon) + "?s=64", kKinds[q].name,
                          Num(n) + (n == 1 ? " space" : " spaces"), ""});
        }
        // WHY: the manifest gives a tile's number 217 px, too few for "1,207 spaces"
        const bool wide = std::any_of(cs.begin(), cs.end(), [&](const Cell& c) { return DrawnW(widths, c.v, 34) > NameFits(217); });
        if (wide)
            for (Cell& c : cs)
                c.v.resize(c.v.find(' '));
        if (!cs.empty())
            grid(wide ? "What fills it, in spaces" : "What fills it", "", cs);
        break;
    }
    case Abd: {
        title("ABD", "");
        std::string itxt;
        if (s.bank >= 0 && s.clock_ok && s.mo >= 1 && s.mo <= 12) {
            static const char* const mon[] = {"Jan.", "Feb.", "Mar.",  "Apr.", "May",  "June",
                                              "July", "Aug.", "Sept.", "Oct.", "Nov.", "Dec."};
            itxt = std::string{"Interest on "} + mon[pub::GameDate(s).m % 12] + " 1: " +
                   (facts::Interest(s.bank) < facts::MostInterest ? "about " : "") + Num(facts::Interest(s.bank)) + " Bells";
        }
        const std::string purse = s.wallet >= 0 ? Num(s.wallet) : "", owed = loan > 0 ? Num(loan) : "";
        if (s.bank >= 0)
            hero(ui + "pockets/savings?s=190&bare=1", "Savings", Num(s.bank) + " Bells", 1, bell34, itxt,
                 {{"In your wallet", bell34, purse},
                  {"Home loan left", bell34, owed},
                  {"After paying it", bell34, loan > 0 && s.bank >= loan ? Num(s.bank - loan) : ""}});
        else if (s.wallet >= 0 && loan > 0)
            hero(ui + "pockets/savings?s=190&bare=1", "In your wallet", purse + " Bells", 0, "", "",
                 {{"Home loan left", bell34, owed}});
        else if (s.wallet >= 0) {
            // WHY: the game's wallet holds 99,999 Bells
            constexpr int64_t Full = 99999;
            meter("M1", ui + "pockets/savings?s=190&bare=1", "In your wallet", purse + " Bells",
                  s.wallet < Full ? Num(Full - s.wallet) + " until it is full" : "It is full",
                  static_cast<int>(std::min<int64_t>(s.wallet, Full) * 1000 / Full), 0);
        }
        if (loan > 0 && lv >= 2) {
            const int64_t whole = house::Loan(lv - 1);
            if (whole >= loan)
                meter("M1", ui + "icon/house?s=64",
                      std::string{"Paying off "} + Lower(house::Next(lv - 1)),
                      Num(whole - loan) + " of " + Num(whole) + " paid", Num(loan) + " to go",
                      static_cast<int>((whole - loan) * 1000 / std::max<int64_t>(whole, 1)), 0);
        }
        miles_meter();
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
        if (s.miles >= 0)
            hero(ui + "icon/milec?s=190", "Nook Miles", Num(s.miles) + " Miles", got == 0 ? 1 : 0,
                 ui + "icon/milec?s=34", got == 0 ? "Today's login Miles are waiting" : "",
                 {{"Bell vouchers", voucher_id ? item_icon(voucher_id, 34) : std::string{},
                   nv > 0 ? Num(nv) : ""},
                  {"Worth", bell34, nv > 0 && abd_voucher > 0 ? Num(nv * abd_voucher) : ""}});
        else if (got >= 0)
            hero(ui + "icon/milec?s=190", "Today's login Miles", got == 0 ? "Waiting for you" : "Collected", 0, "", "", {});
        const int64_t cash = Cash(s);
        std::vector<pub::Good> cs;
        for (const live::Item& it : s.stock_catalog) {
            if (it.Empty() || cs.size() >= pub::GoodsMax)
                continue;
            const std::string nm = ItemTitle(s, it.id, it.free, false);
            if (nm.empty())
                continue;
            const auto* ci = cat->FindItem(it.id);
            const int64_t pr = ci && ci->price > 0 ? ci->price : 0;
            cs.push_back({item_icon(it.id, 96), nm, pr > 0 ? Num(pr) : "", "", false, cash >= 0 && pr > cash});
        }
        if (!cs.empty())
            goods_card("Today's selection", cs, false);
        break;
    }
    case Rating: {
        const int unlock = xs.rating[live::ExtraSnapshot::REvalUnlock];
        const int stars = xs.rating[live::ExtraSnapshot::RStars];
        const int life = xs.rating[live::ExtraSnapshot::RLife],
                  nat = xs.rating[live::ExtraSnapshot::RNature];
        if (unlock == 0 || stars == 0) {
            title("Island rating", "");
            {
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
        title("Island rating", up0 > 0 ? "Better since this morning" : "");
        o.I("rp.R.n", std::max(stars, 0));
        for (int k = 0; k < 5; ++k) {
            o.I("rp.R.s" + std::to_string(k) + ".on", k < stars ? 1 : 0);
            o.I("rp.R.s" + std::to_string(k) + ".off", k < stars ? 0 : 1);
        }
        o.T("rp.R.big", "");
        std::string held;
        if (life >= 0 && nat >= 0 && stars >= 1 && stars < 5) {
            const int td = TierOf(kDev, life), ts = TierOf(kSce, nat);
            const bool sce = ts <= td;
            const int need = sce ? kSce[stars + 1] - nat : kDev[stars + 1] - life;
            if (need > 0)
                held = std::string{sce ? "Scenery" : "Development"} +
                       " holds it back: " + Num(need) + " more points for " + Num(stars + 1) +
                       " stars";
        }

        o.T("rp.R.btxt", held);
        {
            o.T("rp.R.pic", ui + "npcphoto?who=sza&s=192");
            o.I("rp.R.hk", 0);
            o.I("rp.R.b", held.empty() ? 0 : 1);
            if (stars >= 1)
                put("R", StarsShort);
        }
        const auto cat_meter = [&](const char* id, const char* word, const int* t, int v,
                                   const std::string& icon) {
            const int k = TierOf(t, v);
            const int hi = k < 5 ? t[k + 1] : t[5];
            meter(id, icon, std::string{word} + ", worth " + Num(k) + (k == 1 ? " star" : " stars"),
                  Num(v) + " points",
                  k < 5 ? Num(hi - v) + " points to " + Num(k + 1) + " stars" : "",
                  k < 5 ? static_cast<int>(int64_t{v} * 1000 / std::max(hi, 1)) : 1000, 0);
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
            o.T("rp.T.g" + std::to_string(w) + ".n", "");
        }
        o.T("rp.T.n", "");
        pill("rp.T.", read ? "Your stamp card: " + Num(all) + " of 12" : "Your stamp card");
        put("T", StampH);
        break;
    }
    case Gulliver: {
        const std::string gul = NpcLabel("Gulliver");
        title(Msg("String/Npc/STR_SNpcName", gul.empty() ? "gul" : gul, "Gulliver"),
              "");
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
            left = HourMin(m) + " left";
        }
        if (need <= 5) {
            std::vector<std::pair<std::string, bool>> v;
            for (int k = 0; k < need; ++k)
                v.push_back({part ? item_icon(part, 90) : std::string{}, k < have});
            feature(ui + "npcphoto?who=" + (gul.empty() ? std::string{"gul"} : gul) + "&s=404", "",
                    left.empty() ? "Until 5 AM" : left, ui + "icon/timer?s=56",
                    have >= need ? "You have every part: give them to him" : "", -1, {}, v,
                    "Communicator parts");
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
            slots("S1", "Guest rooms", v, Num(open) + " of 8 open");
        }
        static const char* const kGift[] = {"FtrHotelSnowglobe", "FtrHotelMug", "FtrHotelClockW"};
        std::vector<pub::Good> cs;
        for (const char* g : kGift) {
            const uint16_t id = by_label(g);
            const auto* ci = id ? cat->FindItem(id) : nullptr;
            if (!ci || ci->price <= 0)
                continue;
            const int64_t t = ci->price / 100;
            cs.push_back({item_icon(id, 96), ItemTitle(s, id, 0, false), Num(t), "", false, have >= 0 && have < t});
        }
        if (!cs.empty())
            goods_card("Souvenirs", cs, true);
        break;
    }
    case Visitor: {
        // WHY: what the module reads per visitor: Pascal SeoExchangeItemToday and scallops
        // (FtrDiveFishHotate), mermaid DIYs = recipes whose item label holds "Mermaid"; Celeste
        // OwsPresentTodayRecipe / OwsPresentThisZodiacRecipe and today's wishes; Lottie the five
        // OtgTipsComplete*Build flags; Wisp's spirit pieces have no known save flag
        const std::string name = NpcName(who);
        const std::string pic = ui + "npcphoto?who=" + who + "&s=404";
        const auto until = [&](int h) {
            if (!s.clock_ok)
                return std::string{};
            const int now = s.h * 60 + s.mi, m = ((h * 60 - now) % 1440 + 1440) % 1440;
            return HourMin(m);
        };
        if (who == "seo") {
            title(name, "");
            const uint16_t sc = by_label("FtrDiveFishHotate");
            int n = 0;
            if (sc && s.pockets_ok)
                for (int i = 0;
                     i < std::clamp(s.pocket_slots, 0, static_cast<int>(s.pockets.size())); ++i)
                    if (!s.pockets[i].Empty() && s.pockets[i].id == sc)
                        n += StackCount(*cat, s.pockets[i]);
            int all = 0, got = 0;
            if (s.recipes_ok)
                for (const auto& r : cat->Recipes())
                    if (const auto* it = cat->FindItem(r.item);
                        it && it->label.find("Mermaid") != std::string::npos) {
                        ++all;
                        got += r.uid < 2048 && (s.recipe_collect[r.uid >> 3] >> (r.uid & 7)) & 1;
                    }
            const bool traded = PlayerFlag(s, "SeoExchangeItemToday") > 0;
            const bool counted = traded || page_read::Pockets(s);
            feature(pic, counted ? "For a scallop" : "",
                    !counted ? "Asks for a scallop"
                    : traded ? "Traded today"
                    : n > 0  ? Num(n) + (n == 1 ? " scallop to give" : " scallops to give")
                             : "No scallop with you",
                    sc ? item_icon(sc, 56) : "",
                    all ? "Mermaid DIYs learned: " + Num(got) + " of " + Num(all) : "",
                    all ? got * 1000 / all : -1, {}, {}, "");
        } else if (who == "ows") {
            title(name, "Tonight");
            std::vector<std::pair<std::string, bool>> gave;
            for (const auto& [flag, text] : {std::pair{"OwsPresentTodayRecipe", "Gave you a gift tonight"},
                                             std::pair{"OwsPresentThisZodiacRecipe", "Gave you this star sign's recipe"}})
                if (const int v = PlayerFlag(s, flag); v >= 0)
                    gave.push_back({text, v > 0});
            feature(pic, "", s.clock_ok && !evcard::CelesteSoon(s.h) ? "Walking around the island" : "Comes to the island",
                    ui + "icon/island?s=56", s.wish >= 0 ? Num(s.wish) + " wishes made tonight" : "",
                    -1, gave, {}, "");
        } else if (who == "otg" || who == "otgB") {
            title(name, "");
            std::vector<std::pair<std::string, bool>> fs;
            int built = 0;
            for (const auto& f : kFacility) {
                const bool have = PlayerFlag(s, f[0]) > 0;
                built += have ? 1 : 0;
                fs.push_back({f[1], have});
            }
            feature(pic, "Facilities built", Num(built) + " of 5", "", "", -1, fs, {}, "");
        } else {
            const std::string wl = NpcLabel("Wisp");
            title(Msg("String/Npc/STR_SNpcName", wl.empty() ? who : wl, "Wisp"), "Tonight");
            hero(ui + "npcphoto?who=" + who + "&s=220", "",
                 until(5).empty() ? "Visiting tonight" : until(5) + " left", 0, "", "", {});
            sh_pic = ui + "npcphoto?who=" + who + "&s=340";
            const visit::Stay stay = visit::Of(who);
            const bool out = stay.from < 0 || facts::PartOf(stay.from, stay.until, s.h) == facts::Part::On;
            const std::string left = until(out ? 5 : stay.from);
            const bool de = lang == static_cast<int>(Lang::EUde);
            sh_kind = Msg("String/Npc/STR_SNpcName", wl.empty() ? who : wl, "Wisp") + (out ? (de ? " geht in" : " leaves in") : de ? " kommt in" : " comes in");
            sh_big = left.empty() ? "Visiting tonight" : left;
        }
        break;
    }
    default:
        break;
    }

    if (!sh_big.empty()) {
        o.SetI("rp.on", 0);
        rs_up = true;
        o_rs.SetI("rs.on", 1);
        o_rs.SetI("rs.in", 1);
        o_rs.T("rs.pic", sh_pic);
        o_rs.T("rs.kind", sh_kind);
        o_rs.T("rs.big", sh_big);
        o_rs.T("rs.sub", sh_sub);
        o.T("rp.row", kRow[scr]);
        o.key = Mix(Mix(Mix(0x5ee7, static_cast<uint64_t>(scr)), std::hash<std::string>{}(sh_big)),
                    std::hash<std::string>{}(sh_kind + "|" + sh_sub));
        return;
    }

    int y = Y1;
    const uint64_t t = live::NowMs() - rp_t0;
    static const char* const kAll[] = {"H", "S1", "S2", "M1", "M2", "G", "W", "C", "R", "T"};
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
        if (p.f == "H") {
            static const char* const kPart[] = {"rp.Hk.y", "rp.Hb.y", "rp.Hn.y", "rp.Hf.y"};
            for (int q = 0; q < 4; ++q)
                o.I(kPart[q], big_off[q] >= 0 ? y + big_off[q] : -2000);
            o.I("rp.H.ty", y + col_y);
            o.I("rp.H.py", y + plate_y);
            const double u = std::clamp(
                (static_cast<double>(t) - k * motion::SectionMs / 2.0) / 600.0, 0.0, 1.0);
            int pm = 0;
            for (const auto& [n, v] : o.ints)
                if (n == "rp.H.gpm")
                    pm = static_cast<int>(v);
            o.I("rp.H.gb", static_cast<int>(pm * motion::EaseOut(u)));
        }
        if (p.f == "W")
            o.I("rp.W.low", y + p.h - 78);
        if (p.f == "F") {
            static const char* const kFp[] = {"rp.Fk.y", "rp.Fg.y", "rp.Fs.y", "rp.Fb.y",
                                              "rp.Fc.y", "rp.Fl.y", "rp.Fp.y"};
            for (int q = 0; q < 7; ++q)
                o.I(kFp[q], f_off[q] >= 0 ? y + f_off[q] : -2000);
        }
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
