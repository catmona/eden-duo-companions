// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion: everything the live lane publishes (CONTRACT.md "Published names" plus the
// names the pages need). Values come from the live snapshot
// (acnh_live.h) joined with the game's tables and text (acnh_catalog.h, the GAME language).
//
// Lazy: the open page (module action ui_open 1..6, echoed as ui.page) decides what is read and
// composed; the status, clock and language values are always published. The host clears the
// snapshot every sample, so composed values are cached and re-emitted, and only rebuilt when
// their inputs change. Module actions: ui_open, res_sel, bag_sel, crit_kind, crit_kind_step,
// crit_filter, crit_sel, diy_cat, diy_cat_step, diy_filter, diy_sel, phone_open.
#pragma once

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
#include "acnh_press.h"
#include "acnh_calendar.h"
#include "acnh_craft_gate.h"
#include "acnh_field.h"
#include "acnh_field_watch.h"
#include "acnh_flowers.h"
#include "acnh_tabs.h"
#include "acnh_motion.h"
#include "acnh_kept.h"
#include "acnh_seen.h"
#include "acnh_sold_best.h"
#include "acnh_ribbon.h"
#include "acnh_turnip_book.h"
#include "acnh_turnip_page.h"
#include "acnh_catalog.h"
#include "acnh_collection.h"
#include "acnh_live.h"
#include "acnh_live_extra.h"
#include "acnh_note_page.h"
#include "acnh_page_priority.h"
#include "acnh_notebook.h"
#include "acnh_sheet_gate.h"
#include "acnh_statelog.h"
#include "acnh_talk.h"
#include "acnh_types.h"

namespace acnh {

/// Clock hours (bit h) critter `item` of `kind` (0 insect, 1 fish, 2 sea) appears in month `mo`
/// (1-12), hemisphere `hemi`: 0 = not this month (acnh_publish_pages.cpp ActiveHours)
uint32_t CritterHours(Catalog& cat, int kind, uint16_t item, int mo, int hemi);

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

/// The three-column item grids (shops2 s2.g.#, the Cranny's shop.b.#): the width a name may take on its line, the
/// pipeline's patch_v5shop9.py NAME_W. A wider name takes two lines (".l2"), its price line moves down under them.
inline constexpr int GridNameW = 285;
/// shops11 (judges b07/b08: a name measured to fit wrapped on the device and ran into the price): the runtime wraps
/// at the drawn size, where glyph advances round up, so a name past 94 % of its line already takes two lines.
constexpr int NameFits(int wrap) { return wrap * 94 / 100; }

class Publisher {
public:
    static constexpr int CardPieceCount = 12; ///< rows of CardPieces (acnh_publish_scene.cpp)
    explicit Publisher(const Services& services);
    ~Publisher();

    /// Which parts the next sample has to read (the open page).
    live::Need WhatToRead() const;
    void Publish(const EdenDsmodHostApi& host, const live::LiveSnapshot& s, int64_t sample_us);
    bool Action(const char* action, int64_t argument);
    /// motion12a: a tap's press stamp (acnh_press.h). Queue: a page change waits for the dip (true = taken, ok =
    /// the answer); Stamp: any other tap that ran.
    bool PressQueue(std::string_view action, int64_t argument, bool& ok);
    void PressStamp(std::string_view action, int64_t argument);

    int Page() const {
        return page;
    }
    /// The Pockets page's selected slot, -1 = none (r9: the default).
    int BagSel() const {
        return bag_sel;
    }
    bool PhoneDriveBusy() const {
        return pdrv_target >= 0;
    }
    /// The lab (acnh_lab.h): the data lane takes `xs` instead of reading the game; null = normal run.
    void LabExtra(const live::ExtraSnapshot* xs) {
        lab_xs = xs;
        fw_loaded = fw_loaded || xs; // the lab has no kept flags: the day's island counts start empty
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
    bool LabNoteReady() const { return note.Ready(); } ///< the lab holds note_write until the kept notebook is in

private:
    struct Out {
        std::vector<std::pair<std::string, int64_t>> ints;
        std::vector<std::pair<std::string, std::string>> texts;
        uint64_t key = ~uint64_t{0}; ///< hash of the inputs it was built from
        void Clear() {
            ints.clear();
            texts.clear();
        }
        void I(std::string n, int64_t v) {
            ints.emplace_back(std::move(n), v);
        }
        void T(std::string n, std::string v) {
            texts.emplace_back(std::move(n), std::move(v));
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
    void Emit(const EdenDsmodHostApi& host, const Out& o);

    void BuildStatic(const live::LiveSnapshot& s); ///< txt.* in the game language
    void BuildClock(const live::LiveSnapshot& s);
    void BuildMap(const live::LiveSnapshot& s);
    // the Map page's Shops panel (acnh_publish_shops.cpp, hours in acnh_shops.h)
    bool map_shops = false; ///< the board beside the map: false residents, true shops
    Out o_shops;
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
    /// the at-home badges pushed apart (pilot3 home.py spread), worked out once per house list and
    /// map scale: the list it was made from, the gap (world units) and the result
    std::vector<std::pair<float, float>> home_spread_src, home_spread;
    float home_spread_gap = 0, home_spread_max = 0;
    std::vector<live::LiveSnapshot::Villager> villager_last; ///< the last live spots read outdoors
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
    /// the badges' order from left to right and how far each stands beside its spot (SideBySide)
    struct NpcRow {
        std::vector<std::string> order;
        std::map<std::string, float, std::less<>> shift;
        uint64_t ms = 0;
        /// where the badges must not stand (home10): the small faces at home and the player's pin, as tail
        /// tips in world units; set by the caller before SideBySide
        std::vector<std::pair<float, float>> fixed;
        float fixed_gap = 0;
        /// map11 (judge b02, b11: pins over houses, shops, the museum): the structure icons' centres; a pin's head
        /// (icon_up above its tip) stays icon_gap from each, all in world units
        std::vector<std::array<float, 4>> icons; ///< map13: boxes (centre x, z, half w, half h)
        float icon_gap = 0, icon_up = 0;
    };
    float pin_x = NAN, pin_z = NAN; ///< the player's pin as last published (PublishPin), NaN: none

private:
    NpcRow npc_row;
    void BuildBag(const live::LiveSnapshot& s);
    void BagRows(const live::LiveSnapshot& s, Catalog& cat);
    void PocketsV5(const live::LiveSnapshot& s, Catalog& cat); ///< v5 Pockets page: pk.v.* (the item looked at)
    static bool CanCraft(const Catalog::Recipe& r, std::unordered_map<uint16_t, int>& have_p,
                         std::unordered_map<uint16_t, int>& have_s, bool storage);
    void BuildCritters(const live::LiveSnapshot& s);
    /// the v5 Critterpedia's values (acnh_publish_v5pages.cpp): `todo` = rows of Critters(k) not caught, book order
    void CritV5(const live::LiveSnapshot& s, int k, const std::vector<int>& todo);
    void BuildDiy(const live::LiveSnapshot& s);
    void BuildToday(const live::LiveSnapshot& s);
    void TodoFacts(const live::LiveSnapshot& s, int gm, int gdd,
                   const std::vector<std::pair<int, std::string>>& bd, const std::vector<std::string>& vis,
                   uint32_t drop_mask);
    void BuildEvents(const live::LiveSnapshot& s);
    // the day's events (acnh_publish_events.cpp): the Today chips and what each speaker's card says
    Out o_events;
    int ev_live_n_held = 0;        ///< last nonzero ev.live.n: the Today chips hide on it (kept through their fade)
    std::vector<int> ev_live_list; ///< live events in priority order, as the chips show them
    std::vector<std::string> ev_live_who; ///< ... and whose card each chip opens
    struct EvDay {
        std::string bday, vis, kat, host; ///< labels: birthday resident, visitor, Katrina, season host
        int tourney = 0, tour_state = 0, kk_state = 0, season = 0, season_in = -1, wish = -1;
        int64_t gd = 0, kk_on = 0;
    } ev;
    struct CardLine {
        int icon = 0;
        std::string text;
        bool pair = false;
    };
    /// What today's visitors do, by label; empty: no such visitor
    static std::string VisitWhat(const std::string& who, bool de);
    static std::string VisitWhere(const std::string& who, bool de);
    std::vector<std::string> vis_today; ///< every visitor on the island today, the bar's order (map3 visitors)
    /// What the day adds to `who`'s talk card; false: nothing
    bool EventCard(const live::LiveSnapshot& s, const std::string& who, std::string& kick, std::vector<CardLine>& lines);
    // the museum (Blathers' card): per wing every item and how many are donated; what the pockets could add
    struct Wing {
        std::vector<uint16_t> items;
        int got = 0;
    };
    std::array<Wing, 5> wings;
    std::vector<uint16_t> mus_give;
    uint64_t mus_key = 0;
    bool mus_known = false; ///< the donations and the pockets were read for this save (wings, mus_give are true)
    void UpdateMuseum(const live::LiveSnapshot& s);
    std::array<int, 5> wing_shown{}, wing_from{}; ///< as drawn (counts up) and when the card rose
    uint64_t wing_ms = 0;
    unsigned wing_rise = ~0u;
    bool wing_known = false;
    /// visits14c offer: the pockets (item, count; a recipe card keyed by its recipe) when this talk rose, and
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
    /// Talk card (tc.*, owner's pick D, Dec 2), one per speaker, acnh_publish_scene.cpp; its pictures are the routes ui/t* (acnh_ui_tcard.cpp)
    void BuildCard(const live::LiveSnapshot& s, Out& o, bool up);
    void DrivePhone(const live::LiveSnapshot& s, Out& o);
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
    /// one bit per row of DropFlags (acnh_publish_today.cpp): that visit is done today
    uint32_t DropMask(const live::LiveSnapshot& s);
    /// UniqueID of an EventFlags<table> key ("EventFlagsPlayerParam" / "EventFlagsLandParam"), -1.
    int FlagUid(std::string_view table, std::string_view name);
    /// SeasonCalendar column `name` (_N/_S by hemisphere) of the game day (hours 0-4 = the day
    /// before): the first row whose Month/Day is on or after that day (0x98ae20); -1 unknown.
    int SeasonColumn(const live::LiveSnapshot& s, const char* name);
    /// The game's weather type at the current hour (GetWeatherType 0x98d8a8), -1 unknown.
    int WeatherNow(const live::LiveSnapshot& s);
    /// Calendar-event day test of the event manager (CalendarEventParam), for IsSeasonal's
    /// SelectCalendarEvent rows: `label` on the game day (or within its ReadyDays before it).
    bool EventOn(const live::LiveSnapshot& s, std::string_view label, bool with_ready);
    /// The event manager's date test for one CalendarEventParam row on `day` (days since
    /// 1970-01-01; 0x775530 without the label dispatch): year rule, date columns, Term span.
    bool RowOn(const Bcsv& t, size_t row, int64_t day, int hemi) const;
    /// K.K. Slider's concert on the game day (0x27d4550, round 7): 0 none, 1 NormalLive,
    /// 2 BirthdayLive, 3 FirstLive, -1 unknown (inputs not read).
    int KkDay(const live::LiveSnapshot& s, const live::ExtraSnapshot& x);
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

    // UI state (module actions)
    int page = 5; ///< 1 map .. 6 phone; v5 opens on Home (5): it has no tab row, so the Map layer (1) had no way back
    int ui_from = 0;          ///< the page a return to Home left (3, 4, 2 Pockets, 14 / 15 art / flowers), for its shrink
    uint64_t ui_from_ms = 0;  ///< ... set at that ui_open; "ui.from" holds it UiFromMs only (acnh_publish.cpp)
    int page_at = 0, tab_at = 0; ///< shown last tick; page_ms: when that changed (the chk.ms clock)
    int64_t page_ms = 0;
    /// the page's paper (manifest pg.cover.<page>) lifts on the change itself when nothing has loaded
    /// since this page was last seen whole (cover_warm) or since the prewarm ended (cover_all), after
    /// motion::CoverQuietMs when no picture was asked for since the change or all it asked for has landed,
    /// at motion::CoverHoldMs at the latest
    static constexpr int64_t PageCoverMs = motion::CoverMaxMs;
    uint64_t cover_act = 0;     ///< services.image_activity_ms at the page change
    uint64_t cover_all = 0;     ///< ... when the prewarm ended (every page's pictures loaded then)
    std::map<int, uint64_t> cover_warm; ///< page_seen id -> image_activity_ms when it was last quiet on screen
    // sliding tabs (acnh_tabs.h): a tab tap from a main layer to another one slides, every other change of
    // the layer (landing from a sub page, the first arrival) snaps. TabSyncMs: tunable lead of the sim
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
    // checklist: ui.nav counts ui_open calls (from 1), so a checklist opened under one count closes
    // when any tab is tapped; chk_day mirrors chk.day for chk.stamp (day * 1e8 + ms clock)
    int64_t ui_nav = 1;
    uint64_t press_ms = 0;     ///< motion12a: the last tap's press (0 = none); press_key carries its dip
    std::string press_key;     ///< acnh::press::Key of that tap
    std::string press_run;     ///< a page change waiting for the dip ("" = none)
    int64_t press_arg = 0;
    int press_go = 0, press_v = 0; ///< a pr_f flag tap: group + 1 and value, published once
    int64_t ui_back = 0; ///< motion12e: the ui_nav of a return to Home that left a Pages page (ui.back): the
                         ///< chooser reopens under its shrink, so the page lands on a tile you can see
    uint64_t clock_press_ms = 0; ///< v5 Home: the Clock's press dip runs, then the Calendar opens (0 = none)
    int64_t chk_day = 0;
    // checklist slice 4: when an auto item (Nook Miles+ task, turnip slot) turned done, in the
    // chk.ms clock (mod 1e8), so the page pops its check once; first sight = no pop (NoPopMs)
    struct ChkAuto {
        bool on = false;
        int64_t ms = 0;
        uint64_t off_at = 0; ///< home13b: when it was last seen open (live::NowMs); a flip pops only after 3 s open
    };
    std::unordered_map<std::string, ChkAuto> chk_auto;
    int64_t chk_auto_day = 0;
    int64_t ChkAutoMs(const std::string& key, bool on);
    /// every checklist row the game decides, by its name in chk.auto.<name>; 1 = done, 0 = open or
    /// not known (then the saved tap stands). UpdateDaily runs on each sample, on any page.
    std::vector<std::pair<std::string, bool>> chk_rows;
    field::Count chk_field;
    uint32_t chk_field_rev = 0;
    field::Bottle chk_gyro;
    void UpdateDaily(const live::LiveSnapshot& s);
    // r9 pop, picture prewarm: from the first sample with the island read (acnh.ready) every
    // page's values are published while ui.page stays 0, so the waiting page (whose hidden copies
    // of the six pages' pictures are gated on ui.prewarm) makes the runtime load each page's
    // pictures before the first page shows; it ends once no load_image has run for PrewarmIdleMs
    // (the host's asset queue is empty), after PrewarmMinMs, at the latest PrewarmMaxMs.
    static constexpr uint64_t PrewarmMinMs = 800, PrewarmIdleMs = 400, PrewarmMaxMs = 6000;
    bool prewarm_done = false;
    uint64_t prewarm_start_ms = 0;
    // acnh.ready hold (door flashing, 2026-11-26): the raw signal drops for a few samples at a
    // door (player actor gone, cWaitAfterWarp, a torn read) and each edge was a 160 ms page fade
    // to and from "waiting". The published value changes only once the raw one has held the new
    // state for ReadyDownMs (to not-ready) or ReadyUpMs (back to ready).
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
    int crit_card = -1; ///< v5 critter card: -1 shut, 0..4 a Here now row, 5..6 a Later today row
    int bag_sel = -2, crit_kind = 0, crit_filter = 0, crit_sel = 0; ///< bag: -2 = first item at next publish
    int diy_cat = 0, diy_filter = 0, diy_sel = 0;
    int diy_strip = 0;  // the first category in the header when they do not all fit
    int diy_shown = -1; // the recipe (index) whose details the panel has, also while it fades out
    int diy_popped = -1; ///< restore11: the recipe whose card last popped open
    int64_t diy_pop_ms = -1000000000; ///< restore11: chk.ms when it did
    uint64_t diy_flt_ms = 0;          ///< motion12c: NowMs of the last DIY filter change
    int app_sel = -1;
    bool phone_available = false;
    // NookPhone pager (round 7): the page shown (0 = companion apps, 1 = apps 1-12, 2 = 13-24) and when it last
    // changed. The page's slide is a 250 ms anim group, and runtime 15 hit-tests the incoming
    // page at its final rects from the first frame (no "group moving" value, anim groups do not
    // hold input like page transitions do), so the module times the slide: ui.phone.pg drives the
    // anim, and phone_open is refused while it runs.
    int phone_pg = 0;
    uint64_t phone_pg_ms = 0;
    uint32_t crit_list = 0, diy_list = 0;
    /// crit.sel.par: flips whenever the Critterpedia selection (or its list) changes
    int crit_par = 0, crit_par_sel = -2;
    uint32_t crit_par_list = 0;
    /// Since when the selected entry's picture springs up, and where the hand comes from (px).
    uint64_t crit_pop_ms = 0;
    int crit_hand_dx = 0, crit_hand_dy = 0;
    /// motion12c caught row (KEEP: Post_ListOut 400, then the caught band fades in over 267): the Here rows
    /// the last build showed (kind, list), and the row that went from the list while the page watched it
    std::vector<int> crit_shown;
    int crit_shown_k = -1, crit_shown_n = -1;
    uint32_t crit_shown_list = 0;
    int crit_gone_i = -1, crit_gone_r = -1, crit_gone_h = 0, crit_gone_mi = 0;
    uint32_t crit_gone_hours = 0;
    bool crit_gone_leaving = false;
    uint64_t crit_caught_ms = 0; ///< NowMs of the catch, 0 = none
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

    // the turnips page (acnh_publish_turnips.cpp, its values and motion in acnh_turnip_page.h)
    turnips::Page turn_page;
    Out o_turn;
    int64_t turn_seen = 0; ///< when Today was last on the screen
    // the turnip book (acnh_turnip_book.h): this week and the last three, kept in slots 355-362
    turnips::Book book;
    void TurnipBook(const live::LiveSnapshot& s, Out& o);
    bool turn_moves = false;
    void BuildTurnips(const live::LiveSnapshot& s);

    // the Nook's Cranny moment (acnh_publish_shop.cpp)
    Out o_shop;
    bool shop_dismissed = false; ///< the Island button sent it away until the next visit
    bool shop_in = false;        ///< the player is inside Nook's Cranny (WhatToRead reads its values)
    static bool ShopInside(const live::LiveSnapshot& s);
    void BuildShopMoment(const live::LiveSnapshot& s);
    // the catch moment (acnh_publish_catch.cpp): a first catch comes up as a card over Home
    Out o_catch;
    std::array<std::vector<uint16_t>, 3> catch_last;
    bool catch_synced = false;
    int catch_k = -1;
    uint16_t catch_item = 0;
    uint64_t catch_at = 0;
    void BuildCatch(const live::LiveSnapshot& s);
    Out o_fw; ///< map-fishing (v5 map2): fw.* Wanted now and the pockets not donated
    void BuildFishWanted(const live::LiveSnapshot& s);
    Out o_nw; ///< map-net (v5 tools): nw.* bugs Wanted now and Later today
    Out o_dw; ///< map-dive (v5 tools): dw.* sea creatures Wanted now and Later today
    void BuildToolWanted(const live::LiveSnapshot& s, int kind, Out& o, const char* p);
    Out o_td[4]; ///< map-dig, map-rocks, map-trees, map-water (v5 tools): gd.*, gr.*, gt.*, gw.* what is left today
    void BuildToolDaily(const live::LiveSnapshot& s, int screen, Out& o, const char* p);
    Out o_mm; ///< map-museum (v5 map3): mm.* the wing, pockets to donate, out now, fossil sets, not caught yet
    void BuildMuseumPage(const live::LiveSnapshot& s);
    Out o_vt; ///< map-visitors (v5 map3): vt.* every visitor today, what they do and where
    void BuildVisitorsToday(const live::LiveSnapshot& s);
    Out o_mz; ///< map-mystery (v5 map3): mz.* on a mystery tour island, what is worth catching there
    void BuildMystery(const live::LiveSnapshot& s);
    bool mz_was = false;
    bool mm_was = false; // map12: the player was in the museum on the last build
    int mm_visit = 0;     // map12: each museum arrival (the page follows the player in; Back puts it away)
    int mz_visit = 0;
    // talk3 (acnh_publish_talk3.cpp): the event page and the 5 AM new-day card
    Out o_ev3, o_nd;
    void BuildEvent3(const live::LiveSnapshot& s);
    void BuildNewDay(const live::LiveSnapshot& s);
    bool FestiveDays(const live::LiveSnapshot& s, int64_t& xe, int64_t& r2s, int64_t& r2e);
    int64_t nd_day = -1;
    int nd_visit = 0;
    bool nd_on = false;
    // the new-day card's scale-in (MOTION-SPEC.md MsgWinNotice_In): nd.s / nd.ds, every tick
    Out o_ndm;
    void NewDayMotion();
    bool nd_show = false, nd_was = false; ///< nd.on this tick / last tick
    int nd_mvisit = 0, nd_rows = 0;
    uint64_t nd_t0 = 0;
    bool ev3_live = false; ///< the event page could show (WhatToRead reads its recipes and storage)
    // the ABD moment (acnh_publish_abd.cpp): savings, wallet, interest day and Miles in Resident Services
    Out o_abd;
    bool abd_in = false, abd_dismissed = false;
    bool phone_was_open = false;   ///< the last sample had the phone up (WhatToRead then reads the home grid)
    int phone_app_last = -1;       ///< the app under the home cursor, kept for cExecContent if the grid is gone
    bool cpedia_dismissed = false; // the cpedia moment sent away (acnh_publish_abd.cpp CpediaKind)
    int CpediaKind(const live::LiveSnapshot& s);
    int64_t abd_voucher = -1; ///< a Bell voucher's Nook's price (0 = not found)
    void BuildAbd(const live::LiveSnapshot& s);
    // the v5 home2set moments (acnh_publish_moments2.cpp): page "home2", m2.*
    Out o_m2;
    bool m2_dismissed = false; ///< the Island button closed it until the moment changes
    CraftGate craft;           ///< the workbench craft screen's gate (acnh_craft_gate.h)
    bool craft_pg = false;     ///< the craft list is up: the DIY page shows in place of the page the player picked
    int m2_was = 0, m2_scr = 0; ///< the moment asked for last tick; the one up (WhatToRead reads for it)
    std::string m2_who;        ///< the speaker of the talk that is up (BuildCard), "" none
    int Moment2Of(const live::LiveSnapshot& s) const;
    void BuildMoments2(const live::LiveSnapshot& s);
    // the v5 shops 2 moments (acnh_publish_shops2.cpp): Daisy Mae, C.J., Flick, Redd, the visitors, Label
    Out o_s2;
    bool s2_dismissed = false; ///< the Island button sent it away until the talk ends
    bool s2_in = false;        ///< one of its screens is up (WhatToRead reads its values)
    bool nookstop_in = false;  ///< the Nook Stop terminal / Nook Shopping is up (page_priority NookStop; s2 id 1)
    bool NookStopAt(const live::LiveSnapshot& s) const; ///< Resident Services, at the terminal (not a counter talk)
    void BuildShops2(const live::LiveSnapshot& s);
    // the v5 progress2 screens (acnh_publish_progress2.cpp): page "pg2", pg2.*
    Out o_pg2;
    bool pg2_dismissed = false; ///< the Island button closed it until the screen changes
    int pg2_was = 0, pg2_scr = 0;
    int Pg2Of(const live::LiveSnapshot& s) const;
    void BuildProgress2(const live::LiveSnapshot& s);
    // the Wardrobe page (acnh_publish_wardrobe.cpp): up while the pocket cursor rests on clothing
    Out o_ward;
    bool ward_dismissed = false; ///< the Island button closed it until the pockets close
    bool ward_chooser = false;   ///< opened from the Pages chooser's Wardrobe tile (no game signal needed); the Island button ends it
    bool ward_bag = false, ward_shown = false;
    uint16_t ward_last_id = 0xFFFE; ///< the piece the Wardrobe showed last (acnh_publish_wardrobe.cpp)
    void BuildWardrobe(const live::LiveSnapshot& s);
    // the Pockets moment (acnh_publish_pmo.cpp): up while the pocket cursor rests on anything else
    Out o_pmo;
    bool pmo_dismissed = false; ///< the Island button closed it until the pockets close
    bool pmo_bag = false, pmo_shown = false;
    void BuildPmo(const live::LiveSnapshot& s);
    // the clothes set leftovers (acnh_publish_pmo2.cpp): the sale sheet over the shop, the Able Sisters page
    Out o_sold;
    bool sold_on = false, sold_base_ok = false;
    std::unordered_map<uint16_t, int> sold_base, sold_from; ///< pockets counts before the last wallet change, before the sale
    std::vector<std::pair<uint16_t, int>> sold_rows;
    int64_t sold_wallet = 0, sold_total = 0;
    int64_t sold_forced_last = 0; ///< the debug sale last opened (per publisher, so a new one opens its sheet again)
    uint64_t sold_at = 0, sold_drop_at = 0;
    void BuildSold(const live::LiveSnapshot& s);
    /// pop12: the island as it is after the debug sale (the sold kinds gone from the pockets, the wallet raised) for
    /// every builder but BuildSold; `s` itself when no debug sale is up
    const live::LiveSnapshot& SoldView(const live::LiveSnapshot& s);
    live::LiveSnapshot sold_view;
    Out o_tailor;
    bool tailor_in = false, tailor_dismissed = false;
    void BuildTailor(const live::LiveSnapshot& s);
    Out o_place; ///< map places (acnh_publish_places.cpp): place.kind, place.rib, place.a.*, place.b.*
    int place_kind = 0;
    int hold_tool = 0; ///< map13: the held tool's class (held::Tool), for the bar's museum line
    std::string place_bar_lab, place_bar_ic, place_bar_who; ///< the bar's first line there (BuildEvents sheet 12)
    void BuildPlace(const live::LiveSnapshot& s);

    int coll_tab = 14, coll_open = 0; ///< the Collection: last tab (14 art, 15 flowers), open or not
    // the flowers page of the Collection (acnh_publish_flowers.cpp, its values and motion in acnh_flowers.h)
    flowers::Page flow_page;
    Out o_flow;
    int64_t flow_seen = 0; ///< when the page was last on the screen
    bool flow_moves = false, flow_ok = false; ///< flow_ok: the island was read at least once
    int flow_sp = 0;       ///< the species chosen, 0 = roses
    void BuildFlowers();

    // the Collection, opened from Pockets (acnh_publish_collection.cpp, acnh_collection.h)
    coll::ArtPage art_page;
    Out o_coll, o_art, o_artv5;
    void BuildArtV5(const live::LiveSnapshot& s); ///< the v5 Art page (acnh_publish_collection.cpp)
    bool coll_by_tab = false, coll_closed = false;
    bool coll_home = false; ///< opened from Home's Pages chooser: its Island button goes back to Home
    void CollStatus(Out& o);
    bool CollAction(std::string_view action, int64_t a);
    void BuildCollection(const live::LiveSnapshot& s);

    // the calendar page (acnh_publish_calendar.cpp, dates in acnh_calendar.h)
    cal::View cal_view;
    Out o_cal;
    int64_t cal_today = 0; ///< game day, 0 = no clock yet
    void BuildCalendar(const live::LiveSnapshot& s);
    void CalStatus(Out& o);
    bool CalAction(std::string_view action, int64_t a);

    // what was done on the island today (acnh_field_watch.h), from the field layer in `xs`
    field_watch::Watch fw;
    bool fw_loaded = false; ///< the companion handed over the number it kept
    KeptFlags kept;         ///< the way the kept numbers come in
    seen::Seen seen;        ///< "a save was ever read", kept in slot seen::Slot (acnh_seen.h)
    sold_best::Best sold_best; ///< the best sale ever, kept in slot sold_best::Slot (acnh_sold_best.h)
    int64_t sold_before = -1;  ///< the best sale before the one on the sheet, -1 = not known
    note::Notebook note;    ///< the notebook (N1: text and keeping; the page reads and calls it)
    // its page (acnh_publish_notebook.cpp, acnh_note_page.h)
    acnh::note::Page note_page;
    Out o_note;
    bool note_open = false, note_closed = false, note_attached = false;
    int note_lang = -1;
    void NoteStatus(Out& o);
    bool NoteAction(std::string_view action, int64_t v);
    void BuildNotebook(const EdenDsmodHostApi& host);
    int KeptIn(int slot, int64_t v);
    // the island-name ribbon's colour on Home (acnh_ribbon.h): kept in slot ribbon::Slot
    ribbon::State rib;
    int64_t rib_name_w = 0; ///< island.name.w, for the band's width
    void PublishRibbonPick(Out& o);

    // NookPhone drive (P5R pattern): one press per settled state toward app id `pdrv_target`
    int pdrv_target = -1; ///< app id (0..17), -1 = idle
    bool pdrv_pressed_a = false;
    int pdrv_settle = 0, pdrv_waiting = 0, pdrv_steps = 0;
    uint64_t pdrv_start_ms = 0;
    uint64_t pdrv_home_ms =
        0; ///< first sample the home grid was up during this drive (0 = not yet)
    uint64_t pdrv_press_ms = 0; ///< time of the last press
    bool pdrv_last_dpad = false;
    std::string pdrv_seen;
    std::vector<int> apps; ///< published app ids (phone order)
    // diagnostics overlay (acnh_publish_diag.cpp)
    bool diag_on = false;
    int diag_taps = 0;
    uint64_t diag_tap_ms = 0, diag_log_key = 0, diag_log_ms = 0;

    TalkSession talk;   ///< who the player talks to, from the first sample to the end (acnh_talk.h)
    int conv_sheet = 0; ///< scene.sheet
    int sheet_held = 0; // last nonzero scene.sheet: the sheet widgets hide on it, so a closing sheet fades whole
    std::string talk_trace;     ///< diagnostics: "ACNH talk:" lines BuildDiag logs (on change)
    uint64_t talk_trace_key = 0;
    Out tc_out;           ///< the card's binds, kept through the close fade
    std::string house_who; ///< inside a villager's house (stage NpcHouse<N>): the owner's label (NpcHouseList), "" elsewhere
    std::string house_closed; ///< the owner whose house card was closed with its Island button (cleared when the house is left)
    bool tk_house = false;  ///< the v5 talk page is up for the house, not for a talk
    bool tk_staff = false;  ///< the v5 talk page is for someone who works here (Isabelle), not a visitor
    bool tk_live = false;   ///< the talk page is up for a talk or a villager's card (not the house): a moment (acnh_page_priority.h)
    uint32_t claims = 0;    ///< the pages that want the screen (page_priority::Bit), set once a tick by UpdateClaims
    statelog::Watch sl_watch; ///< the published values the ui.pg chain reads (Emit feeds it)
    statelog::Logger sl_log;  ///< "ACNH state" line on a change (acnh_statelog.h)
    void LogState(const EdenDsmodHostApi& host, const live::LiveSnapshot& s);
    void UpdateClaims(const live::LiveSnapshot& s);
    std::string card_who;  ///< whose card is up or built beforehand, "" none: what it draws from is read (WhatToRead)
    std::string tc_key;    ///< (who, day, language) tc_out was built for
    int tc_on = 0;         ///< tc.on: the card art is up (the clock's phase is not idle)
    int tk_mode = 0;       ///< the v5 talk page for the card built: 1 a villager, 2 someone not named, 0 none (TalkPage)
    struct TalkRow {       ///< one fact row of the v5 talk page
        int icon = 0;
        std::string one, a, b;
        bool warm = false;
    };
    void TalkPage(const live::LiveSnapshot& s, Out& t, const std::string& who, const std::string& name,
                  const std::string& kick, bool resident, const std::vector<TalkRow>& rows);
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
    /// A5: scene.title / scene.phone / scene.loading publish through the same debounce
    /// (2 samples on, 600 ms off), so one stray "Title" sample cannot flip ui.pg
    SheetGate g_title, g_phone, g_load; ///< debounced open / close: one epoch per talk (acnh_sheet_gate.h)
    Out o_static, o_clock, o_map, o_bag, o_crit, o_diy, o_today, o_phone, o_status;
    std::vector<int> crit_rows; ///< catalog critter indices shown (kind crit_kind, filtered)
    std::array<std::vector<uint16_t>, 3>
        book_items; ///< Critterpedia lists (PictureBook BYML item ids)
    bool book_tried = false;
    void LoadBook();
    std::array<std::vector<int>, 3>
        book_art;              ///< critters with book art (the list without the BYML)
    std::vector<int> diy_rows; ///< recipe indices shown
    std::vector<int> diy_cats; ///< RECIPE_CATS indices present
    uint32_t island_rev_sent = 0;
    /// r9 indoor: StructureInfoParam UniqueID -> its map icon centre in world units (x, z), from
    /// the Map page's icon list (BuildMap)
    std::unordered_map<int, std::pair<float, float>> pin_anchor;
    std::vector<std::pair<float, float>> icon_spots; ///< map11: every drawn structure icon's centre, world units
    std::pair<float, float> plaza_spot{NAN, NAN}; ///< map13: the plaza (Resident Services or its tent), world units
    std::vector<std::array<float, 4>> icon_box; ///< map12: every drawn structure icon: centre x, z, half w, half h (world)
    std::unordered_map<std::string, int> flag_uid; ///< "<table>/<key>" -> UniqueID
    live::ExtraReader extra; ///< data lane: Critterpedia mirror, NM+ x5, special visitors
    live::ExtraSnapshot xs;
    /// the lab (acnh_lab.h): when set, the data lane takes this instead of reading the game; null on a normal run
    const live::ExtraSnapshot* lab_xs = nullptr;
    uint32_t lab_field_rev = 0; ///< the lab island layer last handed to the flower watch (field_rev + 1)
    uint32_t lab_field_n = 0;   ///< times that layer was handed over: twice, as the watch takes a layer seen twice
};

} // namespace acnh
