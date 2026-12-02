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
#include "acnh_catalog.h"
#include "acnh_live.h"
#include "acnh_live_extra.h"
#include "acnh_sheet_gate.h"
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

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

class Publisher {
public:
    static constexpr int CardPieceCount = 12; ///< rows of CardPieces (acnh_publish_scene.cpp)
    explicit Publisher(const Services& services);
    ~Publisher();

    /// Which parts the next sample has to read (the open page).
    live::Need WhatToRead() const;
    void Publish(const EdenDsmodHostApi& host, const live::LiveSnapshot& s, int64_t sample_us);
    bool Action(const char* action, int64_t argument);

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
    };
    void Emit(const EdenDsmodHostApi& host, const Out& o);

    void BuildStatic(const live::LiveSnapshot& s); ///< txt.* in the game language
    void BuildClock(const live::LiveSnapshot& s);
    void BuildMap(const live::LiveSnapshot& s);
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
    std::set<std::string, std::less<>> villager_home; ///< residents whose at-home badge is up
    /// the at-home badge (owner pick pending: "a" roof, "b" house chip)
    static constexpr const char* MapHouseStyle = "a";
    void BuildBag(const live::LiveSnapshot& s);
    void BagRows(const live::LiveSnapshot& s, Catalog& cat);
    static bool CanCraft(const Catalog::Recipe& r, std::unordered_map<uint16_t, int>& have_p,
                         std::unordered_map<uint16_t, int>& have_s, bool storage);
    void BuildCritters(const live::LiveSnapshot& s);
    void BuildDiy(const live::LiveSnapshot& s);
    void BuildToday(const live::LiveSnapshot& s);
    void BuildEvents(const live::LiveSnapshot& s);
    int EventSheet(const live::LiveSnapshot& s) const;
    // EV: event sheets (acnh_publish_events.cpp). BuildEvents caches the auto-picked sheet (0 or
    // 2-9) and its epoch; a tab tap (ui_open) dismisses it until the epoch changes.
    Out o_events;
    int ev_live = 0;            ///< sheet BuildEvents picked from the live state
    uint64_t ev_key = 0;        ///< (sheet, game day, state) of ev_live
    int64_t ev_don_n = -1;      ///< museum donations last read (-1 unread)
    uint64_t ev_don_ms = 0;     ///< steady ms of the last donation rise (0 none)
    int ev_don_add = 0;         ///< donations added in that rise
    // owner rule (Nov 30, 10:30 PM): a sheet rises only on its Today chip tap (ev_open, shown
    // EvShowMs) or while the player talks to its NPC (TalkPartner); never on its own. A tab or
    // backdrop tap closes it (ev_gate.Dismiss).
    static constexpr uint64_t EvShowMs = 8000;
    int ev_show = 0;             ///< sheet shown or closing (2-9), 0 none
    int ev_tap = 0;              ///< sheet the last chip tap opened (0 none)
    uint64_t ev_tap_ms = 0;      ///< steady ms of that tap
    SheetGate ev_gate{.wait_ms = 80}; ///< debounced open / close + epoch (acnh_sheet_gate.h)
    uint64_t ev_up_ms = 0; ///< last sample with the sheet up: its content stays 1 s more (the fade)
    int ev_talk = 0;             ///< sheet whose NPC the player talks to now, before the debounce (0 none)
    int ev_live_n_held = 0;      ///< last nonzero ev.live.n: the Today chips hide on it (kept through their fade)
    /// Talk-partner hook: the NPC label the player is talking to ("owl", "ows", a villager label),
    /// empty when none or unknown (LiveSnapshot::talk_label, Reader::FindTalkPartner).
    std::string TalkPartner(const live::LiveSnapshot& s) const;
    std::vector<int> ev_live_list;  ///< live sheets in priority order (ev_open checks it)
    void BuildPhone(const live::LiveSnapshot& s);
    /// T10 sheet selector (scene.sheet) + Conversation v4 binds (conv.*), acnh_publish_scene.cpp
    void BuildScene(const live::LiveSnapshot& s, bool ready, Out& o);
    /// Talk card (tc.*, owner's pick D, Dec 2): the talk card (sheet 1) and the visitor card
    /// (sheet 2), acnh_publish_scene.cpp; its pictures are the routes ui/t* (acnh_ui_tcard.cpp)
    void BuildCard(const live::LiveSnapshot& s, Out& o, bool talk);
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

    const Services services;
    TextWidth widths;
    int lang = -1; ///< Lang of the texts built so far

    // UI state (module actions)
    int page = 1; ///< 1 map .. 6 phone
    // checklist: ui.nav counts ui_open calls (from 1), so a checklist opened under one count closes
    // when any tab is tapped; chk_day mirrors chk.day for chk.stamp (day * 1e8 + ms clock)
    int64_t ui_nav = 1;
    int64_t chk_day = 0;
    // checklist slice 4: when an auto item (Nook Miles+ task, turnip slot) turned done, in the
    // chk.ms clock (mod 1e8), so the page pops its check once; first sight = no pop (NoPopMs)
    struct ChkAuto {
        bool on = false;
        int64_t ms = 0;
    };
    std::unordered_map<std::string, ChkAuto> chk_auto;
    int64_t chk_auto_day = 0;
    int64_t ChkAutoMs(const std::string& key, bool on);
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
    bool ready_shown = false;
    uint64_t ready_edge_ms = 0;
    bool Prewarming() const {
        return services.image_activity_ms && !prewarm_done;
    }
    int bag_sel = -2, crit_kind = 0, crit_filter = 0, crit_sel = 0; ///< bag: -2 = first item at next publish
    int diy_cat = 0, diy_filter = 0, diy_sel = 0;
    int diy_strip = 0;  // the first category in the header when they do not all fit
    int diy_shown = -1; // the recipe (index) whose details the panel has, also while it fades out
    int app_sel = -1;
    bool phone_available = false;
    // NookPhone pager (round 7): the page shown (0 = companion apps, 1 = apps 1-12, 2 = 13-24) and when it last
    // changed. The page's slide is a 250 ms anim group, and runtime 15 hit-tests the incoming
    // page at its final rects from the first frame (no "group moving" value, anim groups do not
    // hold input like page transitions do), so the module times the slide: ui.phone.pg drives the
    // anim, ui.phone.slide is 1 while it runs, and phone_open is refused inside that window.
    int phone_pg = 0;
    uint64_t phone_pg_ms = 0;
    uint32_t crit_list = 0, diy_list = 0;
    /// crit.sel.par: flips whenever the Critterpedia selection (or its list) changes, so the page
    /// re-fades the caption plate that follows the selected cell (r9 polish)
    int crit_par = 0, crit_par_sel = -2;
    uint32_t crit_par_list = 0;
    /// Motion of the Critterpedia's cells: another kind slides them in (crit.slide, px, from the side
    /// of its tab), another filter fades them in (crit.flt.par flips). Never on opening the page
    /// (crit_quiet) and never from or to an empty list.
    int crit_was_kind = -1, crit_was_filter = -1, crit_flt_par = 0, crit_slide_from = 0;
    size_t crit_was_n = 0;
    bool crit_quiet = true;
    uint64_t crit_slide_ms = 0;
    void PublishCritSlide(const EdenDsmodHostApi& host);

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

    // T10 Conversation v4 (acnh_publish_scene.cpp): the detected kind (0 none, 1 chat, 2 load,
    // 3 in use) holds 2 samples before it changes; each rise is a new epoch, and a tab or pill tap
    // while the sheet shows dismisses that epoch (ui.sheet.dismissed) until the next rise.
    int conv_raw = 0, conv_kind = 0, conv_hold = 0, conv_sheet = 0;
    int sheet_held = 0; // last nonzero scene.sheet: the sheet widgets hide on it, so a closing sheet fades whole
    SheetGate conv_gate;
    /// The talk partner named in this conv_gate epoch, kept for the whole talk: the reader finds
    /// it only while the NPC is in a talk state or within reach, which a villager leaves after
    /// the greeting while the dialogue goes on (Mira, push24, Dec 1: card up 4.5 s, then gone).
    std::string talk_latch;
    uint32_t talk_latch_epoch = 0;
    std::string talk_trace;     ///< diagnostics: "ACNH talk:" lines BuildDiag logs (on change)
    uint64_t talk_trace_key = 0;
    Out tc_out;           ///< the card's binds, kept through the close fade
    std::string tc_key;    ///< (who, day, language) tc_out was built for
    int tc_on = 0;         ///< tc.on: the card art is up (the clock's phase is not idle; 0 on sheets 3-9)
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
        bool visitor = false;
        uint64_t polled = 0;
    } pv;
    void PollCardPreview(uint64_t now);
    std::string tex_prop; ///< diagnostics: debug.acnh.tex as last handled (BuildDiag)
    std::string card_trace; ///< diagnostics: "ACNH card:" lines BuildDiag logs
    /// today's visitor as BuildEvents read it (case 2): label, errand, where, until when
    std::string ev_vis_lab, ev_vis_what, ev_vis_where, ev_vis_gone;
    /// A5: scene.title / scene.phone / scene.loading publish through the same debounce
    /// (2 samples on, 600 ms off), so one stray "Title" sample cannot flip ui.pg
    SheetGate g_title, g_phone, g_load; ///< debounced open / close: one epoch per talk (acnh_sheet_gate.h)
    std::array<int, 2> conv_pill{}; ///< page (ui_open argument) each pill opens, 0 = none
    Out o_static, o_clock, o_map, o_bag, o_crit, o_diy, o_today, o_phone, o_status;
    std::vector<int> crit_rows; ///< catalog critter indices shown (kind crit_kind, filtered)
    std::array<std::vector<uint16_t>, 3>
        book_items; ///< Critterpedia lists (PictureBook BYML item ids)
    bool book_tried = false;
    std::array<std::vector<int>, 3>
        book_art;              ///< critters with book art (the list without the BYML)
    std::vector<int> diy_rows; ///< recipe indices shown
    std::vector<int> diy_cats; ///< RECIPE_CATS indices present
    uint32_t island_rev_sent = 0;
    /// r9 indoor: StructureInfoParam UniqueID -> its map icon centre in world units (x, z), from
    /// the Map page's icon list (BuildMap)
    std::unordered_map<int, std::pair<float, float>> pin_anchor;
    std::unordered_map<std::string, int> flag_uid; ///< "<table>/<key>" -> UniqueID
    live::ExtraReader extra; ///< data lane: Critterpedia mirror, NM+ x5, special visitors
    live::ExtraSnapshot xs;
};

} // namespace acnh
