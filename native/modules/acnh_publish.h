// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: the host clears the snapshot every sample, so composed values are cached and re-emitted, and rebuilt only when their inputs change
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "acnh_ahead.h"
#include "acnh_lab.h"
#include "acnh_museum.h"
#include "acnh_pop.h"
#include "acnh_press.h"
#include "acnh_calendar.h"
#include "acnh_closed.h"
#include "acnh_craft_gate.h"
#include "acnh_crit_day.h"
#include "acnh_field.h"
#include "acnh_field_watch.h"
#include "acnh_flowers.h"
#include "acnh_guest.h"
#include "acnh_home_stock.h"
#include "acnh_tabs.h"
#include "acnh_motion.h"
#include "acnh_chk_pop.h"
#include "acnh_ev_new.h"
#include "acnh_crit_sky.h"
#include "acnh_facts.h"
#include "acnh_home_bar.h"
#include "acnh_kept.h"
#include "acnh_seen.h"
#include "acnh_shops.h"
#include "acnh_sold_best.h"
#include "acnh_ribbon.h"
#include "acnh_turnip_book.h"
#include "acnh_turnip_page.h"
#include "acnh_catalog.h"
#include "acnh_collection.h"
#include "acnh_live.h"
#include "acnh_live_extra.h"
#include "acnh_live_save.h"
#include "acnh_map_layout.h"
#include "acnh_new_day.h"
#include "acnh_note_page.h"
#include "acnh_pick.h"
#include "acnh_page_priority.h"
#include "acnh_page_read.h"
#include "acnh_phone_drive.h"
#include "acnh_notebook.h"
#include "acnh_sheet_gate.h"
#include "acnh_statelog.h"
#include "acnh_talk.h"
#include "acnh_tour_wild.h"
#include "acnh_types.h"

namespace acnh {

/// Clock hours (bit h) critter `item` of `kind` (0 insect, 1 fish, 2 sea) appears in month `mo`
/// (1-12), hemisphere `hemi`: 0 = not this month (acnh_publish_pages.cpp ActiveHours)
uint32_t CritterHours(Catalog& cat, int kind, uint16_t item, int mo, int hemi);
bool CritterHoursRead(Catalog& cat, int kind);
critday::Months CritterMonths(Catalog& cat, int kind, uint16_t item, const live::LiveSnapshot& s);
std::string CrittersUnread(const live::LiveSnapshot& s, bool de);
inline std::string NameList(const std::vector<std::string>& names, bool de, const char* last = nullptr) {
    std::string out;
    for (size_t i = 0; i < names.size(); ++i)
        out += (i == 0 ? "" : i + 1 < names.size() ? ", " : last ? last : de ? " und " : " and ") + names[i];
    return out;
}
inline const char* MoreDe(int n, int kind) {
    return n != 1 ? " weitere" : kind == 1 ? " weiterer" : " weiteres";
}

/// Width the runtime measures for `text` at text_scale 10 with the package font ("ui:40":
/// Seurat-B + ParkExt from the player's romfs), i.e. Canvas::MeasureText(text, 10).
class TextWidth {
public:
    /// `fonts` = the module's faces; null = a private Fonts on `romfs` (tests).
    TextWidth(Romfs* romfs, Fonts* fonts);
    ~TextWidth();
    int Measure(const std::string& utf8);
    bool Has(uint32_t cp); ///< the font draws it (true where no font is loaded)

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

/// The manifest's text_scale for each type size (the pipeline's type_table.py SCALE, checked equal at
/// build time by patch_v5anchor.py): 20 -> 3, 26 -> 4, 34 -> 5, 44 -> 7; 0 = not a table size.
constexpr int TypeScale(int px) {
    return px == 20 ? 3 : px == 26 ? 4 : px == 34 ? 5 : px == 44 ? 7 : 0;
}

/// The one width rule for "label + icon + value" lines: `text`'s drawn width at type size `px`
/// (the runtime's measure at text_scale 10, times the table scale). Icons after a label sit at
/// label x + DrawnW + 10, so they follow the type table instead of a typed scale.
inline int DrawnW(TextWidth& w, const std::string& text, int px) {
    return w.Measure(text) * TypeScale(px) / 10;
}

// WHY: the pipeline's patch_r1220sold.py NAME_W wraps the Sold! receipt's names at this width
inline constexpr int SoldNameW = 272;
/// The runtime wraps at the drawn size, where glyph advances round up, so a name past 94 % of its line already takes two lines.
constexpr int NameFits(int wrap) { return wrap * 94 / 100; }
// WHY: patch_r1223fu30.py _bare_x wraps the words of a Home bar line at this width; the first row has the X
constexpr int LiveLabelW(size_t row) { return row == 0 ? 566 : 608; }
// WHY: the pipeline's patch_r1221fu19.py SMALL_NAME wraps a 20 px Nook Miles+ name at this width from the row's bar
inline constexpr int NmSmallNameW = 240;
// WHY: the pipeline's patch_r1221fu16cal.py sets the month card's "Next" line (cal.v.now) to this wrap at one size
inline constexpr int NowLineW = 695;
/// A Nook Miles+ task title as the Home list draws it: the full title at 26 px, else the shorter forms (bare, at 20 px,
/// name only, the hand-written short of acnh_nm_short.h); `small` = drawn at 20 px, `fits` = one line on the device.
struct NmTitle {
    std::string text;
    bool small = false;
    bool fits = false;
};
NmTitle NmFitTitle(Catalog& cat, TextWidth& widths, Lang l, const std::string& lab, uint32_t item, const std::string& reward,
                   const std::vector<uint16_t>* case_table);
/// The mystery tour's critter name column (pipeline patch_r1223fu30.py _tour).
inline constexpr int MzNameW = 152;
inline constexpr int MzMoreW = 400;
enum class NameCuts { None, Seams, Syllables };
std::string BreakName(TextWidth& w, const std::string& t, int px, int wrap, int* extra, NameCuts cuts,
                      bool words_first = false);
bool WithoutSpaces(const std::string& t);
struct WordCut {
    size_t at;
    bool clear;
};
std::vector<WordCut> WordStarts(const std::string& t);

// WHY: critic 12-20/21 (D1): facts as plates sharing one row, icon, word and number on one centred line; pipeline patch_r1220pages.py tags() places the widgets
constexpr int TagRow = 872, TagOne = 340, TagGap2 = 34, TagIcon = 40, TagGap = 10;
constexpr int TagW(int n) { return n <= 0 ? 0 : n == 1 ? TagOne : (TagRow - (n - 1) * TagGap2) / n; }
template <class O, size_t N>
void FactTags(O& o, TextWidth& w, const std::string& pre, const std::array<const char*, N>& keys,
              const std::array<std::string, N>& words, const std::array<std::string, N>& vals) {
    const auto shown = [](const std::string& v) { return !v.empty() && v != "0" && v != "-"; };
    int n = 0;
    for (const auto& v : vals)
        n += shown(v) ? 1 : 0;
    const int pw = TagW(n);
    int slot = 0;
    for (size_t k = 0; k < N; ++k) {
        const bool on = shown(vals[k]);
        const std::string v = words[k] + " " + vals[k];
        const int px = slot * (pw + TagGap2);
        const std::string p = pre + keys[k];
        o.T(p, on ? v : std::string{});
        o.I(p + ".on", on ? 1 : 0);
        o.I(p + ".px", px);
        o.I(p + ".ix", px + pw / 2 - (TagIcon + TagGap + DrawnW(w, v, 26)) / 2);
        slot += on ? 1 : 0;
    }
    for (int c = 1; c <= 3; ++c)
        o.I(pre + "n" + std::to_string(c), n == c ? 1 : 0);
}

class Publisher {
public:
    static constexpr int CardPieceCount = 13; ///< rows of CardPieces (acnh_publish_scene.cpp)
    explicit Publisher(const Services& services);
    ~Publisher();

    /// Which parts the next sample has to read (the open page).
    live::Need WhatToRead() const;
    void Publish(const EdenDsmodHostApi& host, const live::LiveSnapshot& s, const live::Now& read, int64_t sample_us);
    bool Action(const char* action, int64_t argument);
    /// A tap's press stamp (acnh_press.h). Queue: a page change waits for the dip (true = taken, ok =
    /// the answer); Stamp: any other tap that ran.
    bool PressQueue(std::string_view action, int64_t argument, bool& ok);
    void PressStamp(std::string_view action, int64_t argument);

    int Page() const {
        return page;
    }
    /// The Pockets page's selected slot, -1 = none (the default).
    int BagSel() const {
        return bag_sel;
    }
    bool PhoneDriveBusy() const {
        return pdrv.Busy();
    }
    /// The lab (acnh_lab.h): the data lane takes `xs` instead of reading the game; null = normal run.
    void LabExtra(const live::ExtraSnapshot* xs) {
        lab_xs = xs;
        fw_loaded = fw_loaded || xs;
    }
    /// The lab's fresh Publisher per step takes the start gates the game already passed (the ready hold, the
    /// picture prewarm), so a step opens on its page and not on "waiting" for about a second. It also carries the
    /// nav token on, one past the last step's: the runtime keeps @flag values across steps, and a card a step's tap
    /// stamped with its ui.nav (v5.vis, chk.open, v5.mus, ...) must not match the next step's restarted ui.nav.
    struct LabGates {
        bool ready = false, warm = false;
        uint64_t cover_all = 0;
        int64_t nav = 1;
    };
    LabGates LabGatesNow() const {
        return {ready_shown, prewarm_done, cover_all, ui_nav};
    }
    void LabGatesSet(const LabGates& g) {
        ready_shown = g.ready, prewarm_done = g.warm, cover_all = g.cover_all;
        ui_nav = (g.nav > 0 ? g.nav : 0) + 1;
    }
    void LabNewScenario() {
        villager_last.clear();
        villager_seen.clear();
    }
    bool LabNoteReady() const { return note.Ready(); } ///< the lab holds note_write until the kept notebook is in
    bool LabCalReady() const { return cal_today != 0; } ///< ... and cal_open / cal_close until the game day is known

private:
    struct Out {
        std::vector<std::pair<std::string, int64_t>> ints;
        std::vector<std::pair<std::string, double>> floats;
        std::vector<std::pair<std::string, std::string>> texts;
        uint64_t key = ~uint64_t{0}; ///< hash of the inputs it was built from
        void Clear() {
            ints.clear();
            floats.clear();
            texts.clear();
        }
        void I(std::string n, int64_t v) {
            ints.emplace_back(std::move(n), v);
        }
        void F(std::string n, double v) {
            floats.emplace_back(std::move(n), v);
        }
        void T(std::string n, std::string v) {
            texts.emplace_back(std::move(n), std::move(v));
        }
        /// The last values of a row that is not in the list any more: they stand while it fades out
        void KeepRow(const Out& was, const std::string& row) {
            const auto keep = [&](const auto& from, auto& to) {
                for (const auto& e : from)
                    if (e.first.starts_with(row) && std::none_of(to.begin(), to.end(), [&](const auto& x) { return x.first == e.first; }))
                        to.push_back(e);
            };
            keep(was.ints, ints);
            keep(was.texts, texts);
        }
        /// Replace a value already in the list (or add it): the per-tick flags over a cached body
        void SetI(const std::string& n, int64_t v) {
            for (auto& e : ints)
                if (e.first == n) {
                    e.second = v;
                    return;
                }
            ints.emplace_back(n, v);
        }
        void SetT(const std::string& n, std::string v) {
            for (auto& e : texts)
                if (e.first == n) {
                    e.second = std::move(v);
                    return;
                }
            texts.emplace_back(n, std::move(v));
        }
    };
    // WHY: the runtime turns a page only while no finger is down (mod_pages.cpp:88) and draws the left one once more from the values of its next free publish, which a map raster holds up (mod_redraw.cpp:775-801), so these stand until motion::PageTailMs after "__page" changed; the gate and `never`, which ui.pg reads, turn at once; the host does not say that a finger is down, so without a turn they end after motion::PageWaitMs, marks and sheets over a page that stays (over_page) after PageTailMs, and a part `of` a page that is still up at once
    struct PageOut : Out {
        PageOut() = default;
        explicit PageOut(std::string_view g, std::initializer_list<std::string_view> n = {}, const PageOut* page = nullptr)
            : gate(g), never(n), of(page) {}
        PageOut& operator=(Out o) {
            Out::operator=(std::move(o));
            return *this;
        }
        void Leave(double now, bool off);
        std::string_view gate;
        std::vector<std::string_view> never;
        const PageOut* of = nullptr;
        bool over_page = false; ///< a mark or a sheet over a page that stays
        Out was;
        bool open = false;
        double left = -1.0; ///< when it was left; below 0 nothing stands
        uint64_t sent = 0;
        const Out* top = nullptr; ///< what EmitTop sent over it
    };
    uint64_t sends = 0;
    std::string page_id;      ///< the page the runtime shows ("__page"), empty on a host that does not say it
    double page_turned = 0.0; ///< when it changed
    double page_before = 0.0; ///< when it changed the time before: a page left two turns ago is not drawn again
    bool Stands(PageOut& p, double now) const;
    void Send(const EdenDsmodHostApi& host, const Out& o); ///< what is sent in every tick, whatever page is up
    void Send(const EdenDsmodHostApi& host, const PageOut& p) = delete;
    void Emit(const EdenDsmodHostApi& host, PageOut& p);
    std::vector<PageOut*> pages_out; ///< every PageOut that was sent once
    void Give(const EdenDsmodHostApi& host, const Out& o);
    void EmitTop(const EdenDsmodHostApi& host, PageOut& p, const Out& top); ///< live values over the kept ones of a group, right after it
    void SendLeft(const EdenDsmodHostApi& host);
    // WHY: what Home alone reads and a building changes in the tick it is entered (the neighbours, the place, the ribbon) stands as it was while the runtime fades Home out
    void HoldHome(const EdenDsmodHostApi& host);
    uint32_t HomeLeaves(const EdenDsmodHostApi& host) const;
    PageOut o_home;
    uint32_t gates_was = 0, home_left_by = 0;
    int home_rows = 0;
    uint64_t home_sig = 0;
#if EDEN_ACNH_LAB
    void LabOwn(const EdenDsmodHostApi& host, const Out& o, const PageOut* who);
    std::unordered_map<std::string, const PageOut*> lab_own; ///< which group sends a name; null: Send
#endif

    void BuildStatic(const live::LiveSnapshot& s); ///< txt.* in the game language
    void BuildClock(const live::LiveSnapshot& s);
    void BuildMap(const live::LiveSnapshot& s);
    bool map_shops = false; ///< the board beside the map: false residents, true shops
    PageOut o_shops;
    void BuildShops(const live::LiveSnapshot& s);
    std::unordered_map<std::string, std::string> npc_labels;
    std::string NpcLabel(const char* en);
    /// The map pin (player.x / player.z): the position outdoors, the building's icon indoors.
    void PublishPin(const EdenDsmodHostApi& host, const live::LiveSnapshot& s);
    /// Map page: the live villager markers (npc.<slot>.x / .z / .key), acnh_publish_map.cpp
    void PublishVillagers(const EdenDsmodHostApi& host, const live::LiveSnapshot& s);
    /// Map page: a tapped resident who stands outdoors is framed and ringed at their live spot,
    /// not at their house (called after Emit(o_map), so it overrides the cached house values)
    void PublishVillagerFocus(const EdenDsmodHostApi& host, const live::LiveSnapshot& s);
    std::vector<std::string> mres_label; ///< villager label per mres entry (empty: a player)
    /// world (x, z) of each mres entry's house (NaN: none), for the at-home badges
    std::vector<std::pair<float, float>> mres_home;
    std::vector<std::string> mres_sel;
    std::vector<int> mres_plate_w;
    std::vector<std::array<double, 5>> plate_icons;
    std::vector<std::array<double, 3>> plate_badges;
    std::vector<std::array<double, 5>> fac_plates, res_fac_plates;
    std::array<long, 2> FacPlate(const std::array<double, 5>& f, const live::LiveSnapshot& s, bool res) const;
    std::map<std::string, int, std::less<>> plate_w_seen;
    /// the at-home badges pushed apart (pilot3 home.py spread), worked out once per house list and
    /// map scale: the list it was made from, the gap (world units) and the result
    std::vector<std::pair<float, float>> home_spread_src, home_spread;
    float home_spread_gap = 0, home_spread_max = 0;
    std::vector<live::LiveSnapshot::Villager> villager_last; ///< the last live spots read outdoors
    hold::Seen villager_seen;
    std::vector<std::string> villager_were; ///< mres_label when villager_last was last checked
    uint64_t villager_save = 0; ///< the save (main.dat) and the game day villager_last is from
    int64_t villager_day = 0;
    uint64_t houses_save = 0; ///< the save the last good villager houses are from
    std::string villager_pub_sig; ///< PublishVillagers: the badge list last logged
    static constexpr int VillagerSlots = 16;
    /// special NPCs: where each label was first seen today, and the ones seen walking (roamers)
    std::map<std::string, std::pair<float, float>, std::less<>> sp_first;
    std::set<std::string, std::less<>> sp_roam;
    std::map<std::string, std::pair<float, float>, std::less<>> villager_shown; ///< where each badge stands
public:
    SwimPin swim_pin;

private:
    void BuildBag(const live::LiveSnapshot& s);
    void BagRows(const live::LiveSnapshot& s, Catalog& cat);
    void PocketsV5(const live::LiveSnapshot& s, Catalog& cat); ///< Pockets page: pk.v.* (the item looked at)
    static bool CanCraft(const Catalog::Recipe& r, std::unordered_map<uint16_t, int>& have_p,
                         std::unordered_map<uint16_t, int>& have_s, bool storage);
    void BuildCritters(const live::LiveSnapshot& s);
    /// the Critterpedia's values (acnh_publish_v5pages.cpp): `todo` = rows of Critters(k) not caught, book order
    void CritV5(const live::LiveSnapshot& s, int k, const std::vector<int>& todo);
    void BuildDiy(const live::LiveSnapshot& s);
    void BuildToday(const live::LiveSnapshot& s);
    void TodoFacts(const live::LiveSnapshot& s, int gm, int gdd,
                   const std::vector<std::pair<int, std::string>>& bd, const std::vector<std::string>& vis);
    void BuildEvents(const live::LiveSnapshot& s);
    PageOut o_events;
    int rib_w_px = 360;
    int ev_live_n = 0;
    ev_new::Arrivals ev_bar_new;
    home_bar::Bar home_bar;
    int bar_rows = 0;
    int map_dy_now = 0;
    int bar_sink_now = 0;
    void PublishHomeBar(const EdenDsmodHostApi& host);
    int ev_live_n_held = 0;        ///< last nonzero ev.live.n: the Today chips hide on it (kept through their fade)
    std::vector<int> ev_live_list; ///< live events in priority order, as the chips show them
    std::vector<std::string> ev_live_who; ///< ... and whose card each chip opens
    ev_new::NewLead ev_new;        ///< which event in Home's list is new (ev.new.ms, acnh_ev_new.h)
    struct EvDay {
        std::vector<std::string> born;    ///< labels of the residents whose birthday it is
        std::string vis, kat, host; ///< labels: visitor, Katrina, season host
        int tourney = 0, tour_state = 0, kk_state = 0, season = 0, season_in = -1, season_more = 0, wish = -1;
        int season_end = -1, tour_end = 18;
        int64_t gd = 0, kk_on = 0;
    } ev;
    struct CardLine {
        int icon = 0;
        std::string text;
        bool pair = false;
        int form = 0;
        std::string sub;
        int got = 0, all = 0;
    };
    /// What today's visitors do, by label; empty: no such visitor
    static std::string VisitWhat(const std::string& who, bool de);
    std::vector<std::string> vis_today; ///< every visitor on the island today, the bar's order
    /// What the day adds to `who`'s talk card; false: nothing
    bool EventCard(const live::LiveSnapshot& s, const std::string& who, std::string& kick, std::vector<CardLine>& lines);
    struct Wing {
        std::vector<uint16_t> items;
        int got = 0;
    };
    std::array<Wing, 5> wings;
    std::vector<uint16_t> mus_give;
    uint64_t mus_key = 0;
    bool mus_known = false; ///< the donations and the pockets were read for this save (wings, mus_give are true)
    void UpdateMuseum(const live::LiveSnapshot& s);
    museum::Desk MuseumDesk() const {
        return museum::DeskOf(xs.museum_level, xs.museum_construction[0], xs.museum_construction[1], xs.museum_construction[2]);
    }
    museum::Desk MuseumDesk(const live::LiveSnapshot& s, museum::Find f) const {
        return museum::DeskFor(MuseumDesk(), f, xs.museum_level, s.donated_ok ? static_cast<int>(s.donated.size()) : -1);
    }
    uint64_t MuseumKey(const live::LiveSnapshot& s) const {
        return (static_cast<uint64_t>(std::min<size_t>(s.donated.size(), museum::TentTakes)) << 11) | (static_cast<uint64_t>(MuseumDesk()) << 8) | (static_cast<uint64_t>(xs.museum_level + 1) << 4) | (s.donated_ok ? 1 : 0);
    }
    std::array<int, 5> wing_shown{}, wing_from{}; ///< as drawn (counts up) and when the card rose
    uint64_t wing_ms = 0;
    unsigned wing_rise = ~0u;
    bool wing_known = false;
    /// the pockets (item, count; a recipe card keyed by its recipe) when this talk rose, and
    /// what came into them since (the villager's hand-over: a gift, a DIY or a purchase); gift_id 0xFFFE none
    std::vector<std::pair<uint32_t, int>> gift_base;
    unsigned gift_rise = ~0u;
    bool gift_ok = false;
    uint16_t gift_id = 0xFFFE;
    uint32_t gift_free = 0;
    std::vector<uint8_t> gift_collect; ///< the catalog bits when the talk rose (empty: not read)
    void BuildPhone(const live::LiveSnapshot& s);
    /// The talk session and scene.sheet (0 none, 1 the talk card), acnh_publish_scene.cpp
    void BuildScene(const live::LiveSnapshot& s, bool ready, Out& o);
    /// Talk card (tc.*), one per speaker, acnh_publish_scene.cpp; its pictures are the routes ui/t* (acnh_ui_tcard.cpp)
    void BuildCard(const live::LiveSnapshot& s, Out& o, bool up);
    void DrivePhone(const live::Now& s, bool data_ready, Out& o);
    /// acnh.diag.* (hidden overlay ui.diag, 5 taps on the phone clock) + one log line per change
    void BuildDiag(const EdenDsmodHostApi& host, const live::LiveSnapshot& s, int64_t sample_us);
    bool DiagAction(std::string_view action);
    std::vector<int> InstalledApps(const live::LiveSnapshot& s, bool& from_game);

    std::string Msg(std::string_view path, std::string_view label, std::string_view fallback = {});
    /// A message whose date tags (group 90: 34 year, 35 month = String/STR_Month, 36 day =
    /// String/STR_Day) are filled in, in the message's own order; "" when the label is missing.
    std::string DateMsg(std::string_view path, std::string_view label, int y, int m, int d);
    std::string Num(int64_t v) const; ///< thousands grouping
    /// Player event flag value by EventFlagsPlayerParam key (-1 = unknown).
    int PlayerFlag(const live::LiveSnapshot& s, std::string_view name);
    bool StorageServes(const live::LiveSnapshot& s);
    int64_t Cash(const live::LiveSnapshot& s) const;
    uint32_t KeyOf(const live::Item& it) const;
    const HomeStock& Stored(const live::LiveSnapshot& s);
    int StoredCount(const live::LiveSnapshot& s, uint32_t key);
    HomeStock home_stock;
    /// one bit per row of DropFlags (acnh_publish_today.cpp): that visit is done today
    uint32_t DropMask(const live::LiveSnapshot& s);
    /// The characters today's calendar event brings to the island (guest::Hosts, and Zipper on the day he looks in before Bunny Day).
    std::vector<guest::Host> HostsToday(const live::LiveSnapshot& s);
    /// Home's fourth checklist tile: who is on the island now, else a chore of the Daily checklist.
    /// Everybody who can come by today, with his hours and whether he was met.
    std::vector<guest::Guest> GuestsToday(const live::LiveSnapshot& s, const std::vector<std::string>& vis);
    /// The name of a character by the key the save has for it.
    std::string NpcName(const std::string& lab);
    void HomeTile(const std::vector<guest::Guest>& all, int hour);
    shops::Ordinance Ordinance() const {
        return shops::OrdinanceOf(xs.early_bird, xs.night_owl);
    }
    /// UniqueID of an EventFlags<table> key ("EventFlagsPlayerParam" / "EventFlagsLandParam"), -1.
    int FlagUid(std::string_view table, std::string_view name);
    /// SeasonCalendar column `name` (_N/_S by hemisphere) of the game day (hours 0-4 = the day
    /// before): the first row whose Month/Day is on or after that day (0x98ae20); -1 unknown.
    int SeasonColumn(const live::LiveSnapshot& s, const char* name);
    std::vector<int> WeatherDay() const;
    uint64_t WeatherKey() const;
    void ReadWeather(const live::LiveSnapshot& s);
    void ReadWild(const live::LiveSnapshot& s);
    uint64_t WildKey() const;
    std::string MonthName(int mo);
    std::string MonthWord(int mo);
    std::string SoonText(int kind, uint16_t item, const critday::Soon& c, const live::LiveSnapshot& s);
    std::vector<int> WildSky() const;
    critday::Months WildMonths(int kind, uint16_t uid, uint16_t item, const live::LiveSnapshot& s);
    tourwild::Here wild;
    std::vector<int> weather_day;
    uint64_t weather_key = 0;
    /// The game's weather type at the current hour (GetWeatherType 0x98d8a8), -1 unknown.
    int WeatherNow(const live::LiveSnapshot& s);
    /// Calendar-event day test of the event manager (CalendarEventParam), for IsSeasonal's
    /// SelectCalendarEvent rows: `label` on the game day (or within its ReadyDays before it).
    bool EventOn(const live::LiveSnapshot& s, std::string_view label, bool with_ready);
    bool EventDay(std::string_view label, int64_t day, int hemi) const;
    facts::Part EventPart(std::string_view label, int h, int* until = nullptr);
    std::unordered_map<std::string, std::pair<int, int>> event_hours;
    static constexpr int SeasonDays = 29;
    std::array<int8_t, SeasonDays> season_run{};
    std::tuple<const void*, int64_t, int> season_of{nullptr, -1, -2};
    const std::array<int8_t, SeasonDays>& SeasonsFrom(int64_t day, int hemi);
    /// The event manager's date test for one CalendarEventParam row on `day` (days since
    /// 1970-01-01; 0x775530 without the label dispatch): year rule, date columns, Term span.
    bool RowOn(const Bcsv& t, size_t row, int64_t day, int hemi) const;
    /// K.K. Slider's concert on the game day (0x27d4550): 0 none, 1 NormalLive,
    /// 2 BirthdayLive, 3 FirstLive, -1 unknown (inputs not read).
    int KkDay(const live::LiveSnapshot& s, const live::ExtraSnapshot& x);
    int NextKk(const live::LiveSnapshot& s);
    bool CrannyShut(const live::LiveSnapshot& s) const;
    int64_t TurnipPrice(const live::LiveSnapshot& s) const;
    int64_t NookUnit(const live::LiveSnapshot& s, uint16_t item) const;
    int64_t NookPays(const live::LiveSnapshot& s, uint16_t item) const;
    /// The DIY app's Seasonal Recipes rule for one recipe (today, hemisphere).
    bool SeasonalRecipe(const live::LiveSnapshot& s, const Catalog::Recipe& r);
    /// `text` as the game writes it into message `path`/`label`: when the label starts with the
    /// capitalise tag (group 50 type 3) the first character goes through the game's case table
    /// (snapshot case_table; Dutch "ij" -> "IJ"), else unchanged.
    std::string GameCase(const live::LiveSnapshot& s, std::string_view path, std::string_view label,
                         std::string text);
    /// THE display name of an item (every page's title, row and list name): the game's name
    /// (PocketItemName: a recipe card or a wrapped item as the pockets name it; the plural form
    /// for a stack) as its item-name balloon writes it, LayoutMsg/MainScreen 0101 "{50:3}{item}"
    /// (GameCase: "sea bass" -> "Sea bass"). Before the case table is read the first ASCII
    /// letter is raised, so no page shows a lower-case name. Mid-sentence names ("3 Nook Miles
    /// Tickets", the grammar messages) keep the raw Catalog::ItemName.
    std::string ItemTitle(const live::LiveSnapshot& s, uint16_t id, uint32_t contents = 0, bool plural = false);

    const Services services;
    TextWidth widths;
    int lang = -1; ///< Lang of the texts built so far

    int page = 5; ///< 1 map .. 6 phone; opens on Home (5)
    int ui_from = 0;          ///< the page a return to Home left (3, 4, 2 Pockets, 14 / 15 art / flowers), for its shrink
    uint64_t cal_close_ms = 0, note_close_ms = 0, coll_close_ms = 0;
    uint64_t ui_from_ms = 0;  ///< ... set at that ui_open; "ui.from" holds it UiFromMs only (acnh_publish.cpp)
    int page_at = 0, tab_at = 0; ///< shown last tick; page_ms: when that changed (the chk.ms clock)
    int64_t page_ms = 0;
    /// the page's paper (manifest pg.cover.<page>) lifts on the change itself when nothing has loaded
    /// since this page was last seen whole (cover_warm) or since the prewarm ended (cover_all), after
    /// motion::CoverQuietMs when no picture was asked for since the change or all it asked for has landed,
    /// at motion::CoverHoldMs at the latest
    static constexpr int64_t PageCoverMs = motion::CoverMaxMs;
    uint64_t cover_act = 0;     ///< services.image_activity_ms at the page change
    bool cover_enter = false;   ///< that change was a page change (a page transition plays into it)
    uint64_t cover_all = 0;     ///< ... when the prewarm ended (every page's pictures loaded then)
    std::map<int, uint64_t> cover_warm; ///< page_seen id -> image_activity_ms when it was last quiet on screen
    tabs::Sim tab_sim;
    bool tab_slide = false;
    static constexpr double TabSyncMs = 0.0;
    static constexpr double TabTailMs = motion::TabTailMs;      ///< how long a tab stays sent after it left the sim's screen
    std::array<double, 3> tab_seen{-1e9, -1e9, -1e9}; ///< Map, Pockets, Today: last on the screen (the sim's clock)
    std::array<bool, 3> tab_leaves{};                 ///< moving out right now: sent as it stood
    int page_seen = 0; ///< the page or Collection tab whose paper may fade (PageCoverMs after it came)
    bool today_on = false, td_pics = false; ///< tab.t as sent; Today's pictures shown (td.pics, latched)
    int64_t td_ms = -1;                     ///< when Today came on the screen before td_pics (chk.ms clock)
    bool first_in = false;                  ///< pg.first: the first main page (Map, Pockets or Today, whichever shows first) is in (latched)
    uint64_t first_act = 0;                 ///< image_activity_ms when it came
    int64_t first_ms = -1;                  ///< when that page came on the screen before first_in (chk.ms clock)
    bool cover_capped = false; ///< the cover lifted at CoverHoldMs, not because the pictures were in
    int pics_at = 0;           ///< the page pg.pics belongs to
    bool pics_in = true;       ///< pg.pics: DIY's or Critterpedia's pictures shown (latched per open)
    int64_t ui_nav = 1;
    uint64_t press_ms = 0;     ///< the last tap's press (0 = none); press_key carries its dip
    uint64_t press_first = 0;  ///< the first tap since a page change waits
    uint32_t press_claims = 0; ///< the game's pages that were up at the tap
    std::string press_key;     ///< acnh::press::Key of that tap
    std::string press_name;
    std::string press_run;     ///< a page change waiting for the dip and for the page's pictures ("" = none)
    ahead::Queue ahead_q;
    int ahead_said = -1; ///< what the log said last: look, pages asked, store full
    int ahead_to = ahead::None;       ///< the page that press opens
    bool AheadReady() const;
    bool AheadWaits() const;
    void AskAhead(const EdenDsmodHostApi& host, const live::LiveSnapshot& s);
    bool ahead_in = false, ahead_hit = false; ///< its pictures were in when it opened; the page that shows opened so
    bool ahead_first = false;                 ///< ... for the first time
    int64_t press_arg = 0;
    int press_go = 0, press_v = 0; ///< a pr_f flag tap: group + 1 and value, published once
    acnh::pop::Panels pops;
    int pops_page = -1;
    bool cal_chooser = false; ///< the Calendar opened from the Pages chooser's tile (cal_open 1), not Home's clock (0)
    int64_t ui_back = 0; ///< the ui_nav of a page change to or from a Pages chooser page (ui.back): the chooser stays under its grow and shrink
    uint64_t clock_press_ms = 0; ///< Home's Clock: its press dip runs, then the Calendar opens (0 = none)
    uint64_t land_ms = 0;        ///< a tile grow-open ran (0 = none): its title pop and list entrance (pop::Land)
    int64_t chk_day = 0;
    int chk_who = -1;
    std::unordered_map<std::string, chk_pop::Auto> chk_auto;
    int64_t chk_auto_day = 0;
    std::array<std::string, 12> todo_what;
    std::array<std::string, 3> todo_often;
    std::string word_diy, word_react; ///< txt.chk.diy, txt.chk.react
    int64_t ChkAutoMs(const std::string& key, bool on);
    /// every checklist row the game decides, by its name in chk.auto.<name>; 1 = done, 0 = open or
    /// not known (then the saved tap stands). UpdateDaily runs on each sample, on any page.
    struct ChkRow {
        std::string key;
        bool on = false;      ///< the game reports it
        bool counted = false; ///< Home, the checklist or the to-dos count it, so a tick by hand counts too
        bool hand = false;    ///< ticked by hand today
    };
    std::vector<ChkRow> chk_rows;
    chk_pop::Kept chk_kept;
    int64_t own_day = 0;
    uint32_t own_land = 0;
    field_watch::DayCounts OwnDay() const { return fw.Counts(own_day, own_land); }
    field::Count chk_field;
    uint32_t chk_field_rev = 0;
    field::Bottle chk_gyro;
    void UpdateDaily(const EdenDsmodHostApi& host, const live::LiveSnapshot& s);
    // WHY: the prewarm ends once no load_image has run for PrewarmIdleMs, which means the host's asset queue is empty
    static constexpr uint64_t PrewarmMinMs = 800, PrewarmIdleMs = 400, PrewarmMaxMs = 6000;
    bool prewarm_done = false;
    uint64_t prewarm_start_ms = 0;
    // WHY: the raw ready signal drops for a few samples at a door (player actor gone, cWaitAfterWarp, a torn read), so the published value changes only after the new state holds
    static constexpr uint64_t ReadyDownMs = 400, ReadyUpMs = 150;
    static constexpr uint64_t TitleIntroMs = 4600, TitleMaxMs = 25000; ///< scene open to "Press A"; no villager walks
    uint64_t title_ms = 0, title_open_ms = 0, been_ms = 0; ///< the title's stage and scene; the first page shown
    struct TitleWalk {
        float x, z, walked;
    };
    std::unordered_map<std::string, TitleWalk> title_at; ///< the title's villagers
    bool ready_shown = false;
    uint64_t ready_edge_ms = 0;
    bool Prewarming() const {
        return services.image_activity_ms && !prewarm_done;
    }
    critday::Card crit_card;
    int bag_sel = -2, crit_kind = 0, crit_filter = 0, crit_sel = 0; ///< bag: -2 = first item at next publish
    int diy_cat = 0, diy_filter = 0, diy_sel = 0;
    int bench_filter = 0;
    pick::Picks diy_pick;
    int diy_strip = 0;
    int diy_shown = -1;
    bool diy_app = false;
    int diy_popped = -1; ///< the recipe whose card last popped open
    // WHY: the game's pop is MenuRecipe_In, 267 ms; the manifest's diy.pop curve ends at diy.age 267 (patch_v5restore11.py)
    chk_pop::Once diy_pop{267};
    uint64_t diy_flt_ms = 0;          ///< NowMs of the last DIY filter change
    int app_sel = -1;
    bool phone_available = false;
    // WHY: runtime 15 hit-tests the incoming pager page at its final rects from the first frame (no "group moving" value, anim groups do not hold input), so the module times the 250 ms slide and refuses phone_open while it runs
    int phone_pg = 0;
    uint64_t phone_pg_ms = 0;
    uint32_t crit_list = 0, diy_list = 0;
    /// crit.sel.par: flips whenever the Critterpedia selection (or its list) changes
    int crit_par = 0, crit_par_sel = -2;
    uint32_t crit_par_list = 0;
    /// Since when the selected entry's picture springs up, and where the hand comes from (px).
    uint64_t crit_pop_ms = 0;
    int crit_hand_dx = 0, crit_hand_dy = 0;
    /// the caught row (Post_ListOut 400, then the caught band fades in over 267): the Here rows
    /// the last build showed (kind, list), and the row that went from the list while the page watched it
    std::vector<int> crit_shown;
    int crit_shown_k = -1, crit_shown_n = -1;
    uint32_t crit_shown_list = 0;
    int crit_gone_i = -1, crit_gone_r = -1, crit_gone_h = 0, crit_gone_mi = 0;
    uint64_t crit_caught_ms = 0; ///< NowMs of the catch, 0 = none
    std::string crit_band_t1, crit_band_t2;
    int crit_band_y = 0;
    uint64_t crit_band_off = 0; ///< NowMs of the tick the band closed in: it keeps what it shows motion::PageTailMs long, 0 = none
    /// 0 none, 1 the row fades out (ListOutMs), 2 the band in its place (CaughtBandMs), the build key reads it
    int CritCaughtPhase() const;
    /// Motion of the Critterpedia's cells: another kind slides them in (crit.slide, px, from the side
    /// of its tab), another filter fades them in (crit.flt.par flips). Never on opening the page
    /// (crit_quiet) and never from or to an empty list.
    int crit_was_kind = -1, crit_was_filter = -1, crit_flt_par = 0, crit_slide_from = 0;
    size_t crit_was_n = 0;
    bool crit_quiet = true;
    uint64_t crit_slide_ms = 0;
    void PublishCritSlide(const EdenDsmodHostApi& host);

    turnips::Page turn_page;
    PageOut o_turn;
    int64_t turn_seen = 0; ///< when Today was last on the screen
    turnips::Book book;
    void TurnipBook(const live::LiveSnapshot& s, Out& o);
    bool turn_moves = false;
    void BuildTurnips(const live::LiveSnapshot& s);

    PageOut o_shop{"shop.on"};
    bool shop_dismissed = false; ///< the Island button sent it away until the next visit
    bool shop_in = false;        ///< the player is inside Nook's Cranny
    static bool ShopInside(const live::LiveSnapshot& s);
    void BuildShopMoment(const live::LiveSnapshot& s);
    PageOut o_catch;
    std::array<std::vector<uint16_t>, 3> catch_last;
    bool catch_synced = false;
    int catch_k = -1;
    uint16_t catch_item = 0;
    uint64_t catch_at = 0;
    Out catch_kept;
    uint64_t catch_off_ms = 0;
    void BuildCatch(const live::LiveSnapshot& s);
    PageOut o_fw; ///< map-fishing: fw.* Wanted now and the pockets not donated
    void BuildFishWanted(const live::LiveSnapshot& s);
    PageOut o_nw; ///< map-net: nw.* bugs Wanted now and Later today
    PageOut o_dw; ///< map-dive: dw.* sea creatures Wanted now and Later today
    void BuildToolWanted(const live::LiveSnapshot& s, int kind, Out& o, const char* p);
    PageOut o_td[4]; ///< map-dig, map-rocks, map-trees, map-water: gd.*, gr.*, gt.*, gw.* what is left today
    void BuildToolDaily(const live::LiveSnapshot& s, int screen, Out& o, const char* p);
    PageOut o_mm{"mm.here", {"mm.visit"}}; ///< map-museum: mm.* the wing, pockets to donate, out now, fossil sets, not caught yet
    void BuildMuseumPage(const live::LiveSnapshot& s);
    PageOut o_mz{"mz.on", {"mz.visit"}}; ///< map-mystery: mz.* on a mystery tour island, what is worth catching there
    void BuildMystery(const live::LiveSnapshot& s);
    bool mz_was = false;
    bool mz_guest = false;
    PageOut o_tour{"mz.tour.on", {}, &o_mz}; ///< map-mystery: mz.tour.* which tour island (MysteryTourParam UniqueID) and its preset ids
    void BuildTour(const live::LiveSnapshot& s);
    bool mm_was = false;
    int mm_visit = 0;
    int mz_visit = 0;
    PageOut o_ev3{"ev3.on"}, o_nd{"nd.on", {"nd.visit"}};
    void BuildEvent3(const live::LiveSnapshot& s);
    void BuildNewDay(const live::LiveSnapshot& s);
    bool FestiveDays(const live::LiveSnapshot& s, int64_t& xe, int64_t& r2s, int64_t& r2e);
    new_day::Morning morning;
    PageOut o_ndm;
    void NewDayMotion();
    bool nd_show = false, nd_was = false; ///< nd.on this tick / last tick
    int nd_mvisit = 0, nd_rows = 0;
    uint64_t nd_t0 = 0;
    bool ev3_live = false; ///< the event page could show
    int ev3_learned = 0, ev3_total = 0, ev3_craft = 0;
    PageOut o_abd{"abd.on"};
    bool abd_in = false, abd_dismissed = false;
    int phone_app_last = -1;       ///< the app under the home cursor, kept for cExecContent if the grid is gone
    bool cpedia_dismissed = false;
    bool cpedia_up = false;
    int CpediaKind(const live::LiveSnapshot& s);
    int64_t abd_voucher = -1; ///< a Bell voucher's Nook's price (0 = not found)
    void BuildAbd(const live::LiveSnapshot& s);
    PageOut o_m2{"m2.on"};
    bool m2_dismissed = false; ///< the Island button closed it until the moment changes
    CraftGate craft;           ///< the workbench craft screen's gate (acnh_craft_gate.h)
    CraftPage craft_pg;
    int m2_was = 0, m2_scr = 0; ///< the moment asked for last tick; the one up
    std::string m2_who;        ///< the speaker of the talk that is up (BuildCard), "" none
    int MomentAt(const live::LiveSnapshot& s) const;
    int Moment2Of(const live::LiveSnapshot& s);
    bool MomentRead(int moment, const live::LiveSnapshot& s);
    bool MomentTalkRead(const std::string& who, const live::LiveSnapshot& s);
    bool ShopTalkRead(const std::string& who, const live::LiveSnapshot& s) const;
    bool TalkNamed(const std::string& who);
    bool VisitorHere(const std::string& who);
    bool VisitorRead(const std::string& who, const live::LiveSnapshot& s);
    void BuildMoments2(const live::LiveSnapshot& s);
    PageOut o_s2{"s2.on", {"s2.id"}};
    ClosedPages s2_closed;
    bool s2_in = false;        ///< one of its screens is up
    bool nookstop_in = false;  ///< the Nook Stop terminal / Nook Shopping is up (page_priority NookStop; s2 id 1)
    bool NookStopAt(const live::LiveSnapshot& s) const; ///< Resident Services, at the terminal (not a counter talk)
    void BuildShops2(const live::LiveSnapshot& s);
    PageOut o_nx{"nx.on", {"nx.page", "nx.s1", "nx.s2", "nx.s3"}}; ///< the new-family screens (acnh_publish_new.cpp): nx.* overlay over Home
    Out o_nx_day; ///< nx.wx.* weather, mp.* players
    int nx_scr = 0, nx_page = 0;
    int clock_night = 0; ///< the night/day the clock last showed: the theme keeps it while the clock can't be read
    bool nx_v2 = false;
    void BuildNew(const live::LiveSnapshot& s);
    bool NewAction(std::string_view n, int64_t v);
    PageOut o_pg2{"pg2.on"};
    bool pg2_dismissed = false;
    int pg2_was = 0, pg2_scr = 0;
    int Pg2Of(const live::LiveSnapshot& s) const;
    void BuildProgress2(const live::LiveSnapshot& s);
    PageOut o_rp{"rp.on", {"rp.base"}};
    PageOut o_rs{"rs.on"}, o_rv{"rv.on", {}, &o_mz}; ///< the one-fact sheet over Home; the villager on the mystery island
    PageOut o_scene, o_card, o_pin{"pin.on"}, o_npc{"npc.on"}, o_slide, o_names;
    Out o_focus;
    struct {
        bool up = false, at_home = false, who = false;
    } card_in;
    int tk_on_last = 0;
    int tk_sent = 0;
    void StepTabs(Out& o, int page, bool warm, bool under);
    bool HomeUnder() const { return rs_up || tk_sent == 2; }
    bool rs_up = false; ///< the one-fact sheet is over Home (acnh_publish_rdplaces.cpp); the talk card stays away under it
    uint32_t rp_closed = 0;
    bool PlaceHeld(int scr, const std::string& who, const live::LiveSnapshot& s);
    bool RatingRead() const;
    int rp_was = 0;
    uint64_t rp_t0 = 0; ///< when the places screen last changed (its forms fade in after it)
    int s2_id = 0;      ///< BuildShops2's screen this tick (0 none)
    void BuildPlacesRd(const live::LiveSnapshot& s);
    PageOut o_ward;
    bool ward_dismissed = false; ///< the Island button closed it until the pockets close
    bool ward_chooser = false;   ///< opened from the Pages chooser's Wardrobe tile (no game signal needed); the Island button ends it
    bool ward_bag = false, ward_shown = false;
    uint16_t ward_last_id = 0xFFFE; ///< the piece the Wardrobe showed last (acnh_publish_wardrobe.cpp)
    void BuildWardrobe(const live::LiveSnapshot& s);
    PageOut o_pmo;
    bool pmo_dismissed = false; ///< the Island button closed it until the pockets close
    bool pmo_bag = false, pmo_shown = false;
    void BuildPmo(const live::LiveSnapshot& s);
    PageOut o_sold{"sold.on", {}, &o_shop};
    bool sold_on = false, sold_base_ok = false;
    std::unordered_map<uint16_t, int> sold_base, sold_from; ///< pockets counts before the last wallet change, before the sale
    std::vector<std::pair<uint16_t, int>> sold_rows;
    sold_best::Till sold_till;
    int64_t sold_total = 0;
    int64_t sold_forced_last = 0; ///< the debug sale last opened (per publisher, so a new one opens its sheet again)
    uint64_t sold_at = 0, sold_drop_at = 0;
    void BuildSold(const live::LiveSnapshot& s);
    /// The island as it is after the debug sale (the sold kinds gone from the pockets, the wallet raised) for
    /// every builder but BuildSold; `s` itself when no debug sale is up
    const live::LiveSnapshot& SoldView(const live::LiveSnapshot& s);
    live::LiveSnapshot sold_view;
    PageOut o_tailor{"tailor.on"};
    bool tailor_dismissed = false;
    void BuildTailor(const live::LiveSnapshot& s);
    PageOut o_place; ///< map places (acnh_publish_places.cpp): place.kind, place.rib, place.a.*, place.b.*
    int place_kind = 0;
    int hold_tool = 0; ///< the held tool's class (held::Tool), for the bar's museum line
    std::string place_bar_lab, place_bar_ic, place_bar_who; ///< the bar's first line there (BuildEvents sheet 12)
    void BuildPlace(const live::LiveSnapshot& s);

    int coll_tab = 14, coll_open = 0; ///< the Collection: last tab (14 art, 15 flowers), open or not
    flowers::Page flow_page;
    PageOut o_flow;
    int64_t flow_seen = 0; ///< when the page was last on the screen
    bool flow_moves = false, flow_ok = false; ///< flow_ok: the island was read at least once
    int flow_sp = 0;       ///< the species chosen, 0 = roses
    void BuildFlowers();

    coll::ArtPage art_page;
    PageOut o_coll, o_art, o_artv5;
    void BuildArtV5(const live::LiveSnapshot& s); ///< the Art page (acnh_publish_collection.cpp)
    bool coll_by_tab = false, coll_closed = false;
    bool coll_home = false; ///< opened from Home's Pages chooser: its Island button goes back to Home
    void CollStatus(Out& o);
    bool CollAction(std::string_view action, int64_t a);
    void BuildCollection(const live::LiveSnapshot& s);

    cal::View cal_view;
    PageOut o_cal;
    void CritKind(int kind);
    int64_t cal_today = 0; ///< game day, 0 = no clock yet
    void BuildCalendar(const live::LiveSnapshot& s);
    void CalStatus(const EdenDsmodHostApi& host, Out& o);
    bool CalAction(std::string_view action, int64_t a);

    field_watch::Watch fw;
    bool fw_loaded = false; ///< the companion handed over the number it kept
    KeptFlags kept;         ///< the way the kept numbers come in
    seen::Seen seen;        ///< "a save was ever read", kept in slot seen::Slot (acnh_seen.h)
    sold_best::Best sold_best; ///< the best sale ever, kept in slot sold_best::Slot (acnh_sold_best.h)
    int64_t sold_before = -1;  ///< the best sale before the one on the sheet, -1 = not known
    note::Notebook note;    ///< the notebook (text and keeping; the page reads and calls it)
    acnh::note::Page note_page;
    PageOut o_note;
    bool note_open = false, note_closed = false, note_attached = false;
    int note_lang = -1;
    void NoteStatus(Out& o);
    bool NoteAction(std::string_view action, int64_t v);
    void BuildNotebook(const EdenDsmodHostApi& host);
    int KeptIn(int slot, int64_t v);
    ribbon::State rib;
    int64_t rib_name_w = 0; ///< island.name.w, for the band's width
    void PublishRibbonPick(Out& o);

    PhoneDrive pdrv;
    std::vector<int> apps; ///< published app ids (phone order)
    bool diag_on = false;
    int diag_taps = 0;
    uint64_t diag_tap_ms = 0, diag_log_key = 0, diag_log_ms = 0;

    TalkSession talk;   ///< who the player talks to, from the first sample to the end (acnh_talk.h)
    int conv_sheet = 0; ///< scene.sheet
    int sheet_held = 0;
    std::string talk_trace;     ///< diagnostics: "ACNH talk:" lines BuildDiag logs (on change)
    uint64_t talk_trace_key = 0;
    Out tc_out;           ///< the card's binds, kept through the close fade
    std::string house_stage;
    std::string house_who;
    std::string house_closed;
    bool tk_house = false;  ///< the talk page is up for the house, not for a talk
    bool tk_live = false;   ///< the talk page is up for a talk or a villager's card (not the house): a moment (acnh_page_priority.h)
    uint32_t claims = 0;    ///< the pages that want the screen (page_priority::Bit), set once a tick by Claims
    statelog::Watch sl_watch; ///< the published values the ui.pg chain reads (Emit feeds it)
    statelog::Logger sl_log;  ///< "ACNH state" line on a change (acnh_statelog.h)
    void LogState(const EdenDsmodHostApi& host, const live::LiveSnapshot& s);
    uint32_t Claims(const live::LiveSnapshot& s);
    std::string card_who;  ///< whose card is up or built beforehand, "" none
    std::string tc_key;    ///< (who, day, language) tc_out was built for
    int tc_on = 0;         ///< tc.on: the card art is up (the clock's phase is not idle)
    int tk_mode = 0;
    /// What the talk page's villager card shows, each kind of fact in its own form (TalkPage): the likes line under
    /// the kicker, a notice band (moving away, a gift just handed over), the friendship path, the birthday line and the
    /// photo and poster slots. A section with nothing read is left out and the card closes up.
    struct TalkFacts {
        std::string likes;          ///< "Hobby: play · Style: simple"
        int notice = 0;             ///< 0 none, 1 packed up to move away, 2 a gift handed over in this talk, 3 talked today (at home)
        std::string notice_text, notice_icon;
        int tier = -1;              ///< friendship: -1 not read, 0 level 1, 1 levels 2-3, 2 level 4, 3 levels 5-6
        std::string bday_n;         ///< "in 213 days", "tomorrow", "today!" (the long form, under "Birthday")
        std::string bday_wd;        ///< "Falls on a Wednesday" (empty on the day and the day before)
        std::string bday, bday_m, bday_in;  ///< the day "8", the month "Jul.", "Birthday in 213 days" ("" no birthday)
        bool bday_warm = false;
        int keep = 0;               ///< bit 0: they have a photo item, bit 1: a poster item
        int own = -1;               ///< bit 0: photo collected, bit 1: poster collected; -1 not read
        int talked = -1;            ///< at home: this player talked to them today (1), not yet (0), -1 not read
        int hobby = 0;              ///< NmlNpcParam Hobby 1-6, 0 unknown
        std::string hobby_t, style_t; ///< "Hobby: play", "Style: simple" (the likes section when the column has room)
    };
    TalkFacts tk_facts;
    static constexpr int TalkSections = 5; ///< notice, friendship, birthday, keepsakes, likes
    std::array<int, TalkSections> tk_sec_y{};      ///< each section's offset from its manifest place
    std::array<int, TalkSections> tk_sec_piece{};  ///< the drop-in piece it rides (CardPieces f0 .. f3), -1 off
    std::array<int, TalkSections> tk_sec_rule{};   ///< the dashed rule above it: its offset, or -1 for none
    int tk_variant = -1;                           ///< 0 a villager card is built, -1 none
    struct TalkMove {                              ///< a section's place while the card is up (CardAnim)
        float at = 0, from = 0, to = 0;
        uint64_t t0 = 0, fade0 = 0;
        bool on = false;
    };
    std::array<TalkMove, TalkSections> tk_move{};
    std::array<int, TalkSections> tk_form{};       ///< 1 the long form, 0 the short form (h/patch_tta.py)
    int tk_pad = 18;                               ///< the column's pad above and below each section rule this card (TalkPage)
    int tk_keep_sz = 0;                            ///< the photo and poster's size step (TalkKeepH), the largest the column has room for
    void TalkPage(const live::LiveSnapshot& s, Out& t, const std::string& who, const std::string& name,
                  const std::string& kick, bool resident);
    /// The card's animation clock (BuildCard / CardAnim): the renderer has no overshoot and no
    /// per-widget delay, so each piece's progress is computed here and published every tick as
    /// tc.a.<piece> (tint index), tc.s.<piece> (scale x1000), tc.x / tc.y.<piece> (canvas px).
    struct CardClock {
        int phase = 0;     ///< 0 idle, 1 in, 2 shown, 3 out
        uint64_t t0 = 0;   ///< steady-clock ms the phase (in / out) began
        struct At { float a = 0, s = 1, dy = 0; };
        std::array<At, CardPieceCount> at{};   ///< each piece as last published
        std::array<At, CardPieceCount> from{}; ///< ... when the out began: a close mid-way in goes on from there
    } cc;
    /// A text of the card: it moves and fades with its piece (CardAnim writes the markup).
    struct CardLabel {
        std::string bind, text;
        uint32_t rgb = 0;
        int piece = 0, x = 0, y = 0;
        int half = 0; ///< from x to the text's middle (0: centred)
    };
    std::vector<CardLabel> tc_labels;
    std::array<std::pair<int, int>, CardPieceCount> tc_base{}; ///< each piece's settled (x, y)
    /// Advances the clock for `wanted` (a card is wanted now) and publishes the piece binds, the
    /// labels and tc.on into `o`.
    void CardSend(Out& o);
    void CardAnim(Out& o, bool wanted);
    /// Diagnostics only: the card forced by the property debug.acnh.card (PollCardPreview).
    struct CardPreview {
        std::string raw, who;
        int lang = -1, own = -1; ///< -1 = the game's
        uint64_t polled = 0;
    } pv;
    void PollCardPreview(uint64_t now);
    std::string tex_prop; ///< diagnostics: debug.acnh.tex as last handled (BuildDiag)
    std::string card_trace; ///< diagnostics: "ACNH card:" lines BuildDiag logs
    std::string find_prop, refind_prop, dump_prop; ///< diagnostics: debug.acnh.find / refind / dump (MemProbe)
    std::vector<uint64_t> find_hits; ///< diagnostics: guest addresses MemProbe kept
    /// scene.title / scene.phone / scene.loading publish through the same debounce
    /// (2 samples on, 600 ms off), so one stray "Title" sample cannot flip ui.pg
    SheetGate g_title, g_phone, g_load; ///< debounced open / close: one epoch per talk (acnh_sheet_gate.h)
    Out o_static, o_clock, o_status;
    PageOut o_map, o_bag, o_crit, o_diy, o_today, o_phone;
    std::vector<int> crit_rows; ///< catalog critter indices shown (kind crit_kind, filtered)
    std::array<std::vector<uint16_t>, 3>
        book_items; ///< Critterpedia lists (PictureBook BYML item ids)
    bool book_tried = false;
    void LoadBook();
    std::array<std::vector<int>, 3>
        book_art;              ///< critters with book art (the list without the BYML)
    std::vector<int> diy_rows; ///< recipe indices shown
    std::vector<int> diy_cats; ///< RECIPE_CATS indices present
    uint32_t island_rev_sent = 0, island_land = 0;
    /// StructureInfoParam UniqueID -> its map icon centre in world units (x, z), from
    /// the Map page's icon list (BuildMap)
    std::unordered_map<int, std::pair<float, float>> pin_anchor;
    std::vector<std::pair<float, float>> icon_spots; ///< every drawn structure icon's centre, world units
    std::pair<float, float> plaza_spot{NAN, NAN}; ///< the plaza (Resident Services or its tent), world units
    std::unordered_map<std::string, int> flag_uid; ///< "<table>/<key>" -> UniqueID
    live::ExtraReader extra; ///< data lane: Critterpedia mirror, NM+ x5, special visitors
    live::ExtraSnapshot xs;
    hold::ExtraValues xs_hold;
    bool whole_read = false;
    /// the lab (acnh_lab.h): when set, the data lane takes this instead of reading the game; null on a normal run
    const live::ExtraSnapshot* lab_xs = nullptr;
    uint32_t lab_field_rev = 0; ///< the lab island layer last handed to the flower watch (field_rev + 1)
    uint32_t lab_field_n = 0;   ///< times that layer was handed over: twice, as the watch takes a layer seen twice
};

}
