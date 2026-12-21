// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: h/patch_motion.py reads this file and rewrites the manifest's "ms", "duration_ms" and "easing" from it (a group missing here stops the build); the easing family is the runtime's cubic one (ApplyEasing, mod_types_page.h)
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>

namespace acnh::motion {

// WHY: h/patch_motion.py reads the lines "inline constexpr int Name = N;"
inline constexpr int TabMs = 260;        ///< tab layers slide (main: tab_map, tab_bag), ease_in_out
inline constexpr int TabTailMs = 100;    ///< a tab stays sent this long after it left the sim's screen
inline constexpr int PageOpenMs = 267;   ///< every page that fades in or back (a game moment, Home, art / flowers),
                                         ///< ease_in_out: MOTION-SPEC MenuBook_In / Post_ListIn / Fade_In, 8 frames
inline constexpr int GrowMs = 280;       ///< a card or Pages tile grows into its page (DIY, Critterpedia too), ease_out
inline constexpr int ShrinkMs = 260;     ///< the page closes into its card, ease_in_out
inline constexpr int BootPageMs = 260;   ///< waiting <-> title <-> main, ease_in_out
inline constexpr int SheetMs = 250;      ///< the theme sheet, from the bottom, ease_out
inline constexpr int CoverMs = 120;      ///< a page's paper over pictures still loading, ease_out
inline constexpr int CoverQuietMs = 34;  ///< no picture asked for this long after a page change: lift
inline constexpr int CoverMaxMs = 170;   ///< the cover lifts at the latest this long after the change
inline constexpr int CoverHoldMs = 300;  ///< ... but stays while the page's pictures still load, this long at most
inline constexpr int CoverEarlyMs = 50;  ///< WHY: eden-duo draws a page transition by gate and replays a group fade after it ends
inline constexpr int PicsMaxMs = 1500;   ///< DIY's / Critterpedia's pictures still loading when it lifts: fade in by then
inline constexpr int QuickMs = 110;      ///< chips, filters, details, empty notes: fade
inline constexpr int RingMs = 120;       ///< Pockets item rings, ease_out
inline constexpr int RevealMs = 150;     ///< event lines, hold notes: fade
inline constexpr int FromWidgetMs = 170; ///< equip / favourite pieces out of their widget
inline constexpr int PopMs = 280;        ///< the tab icon's pop after a page change
inline constexpr int BootMs = 600;       ///< the boot cover, ease_in_out
inline constexpr int PressMs = 350;      ///< "Press A", ease_out
inline constexpr int CardLeadMs = 133;   ///< the talk card's pieces start this long after the talk page's fade does
                                         ///< (half of PageOpenMs): they drop onto a page already half in
inline constexpr int SectionMs = 133;    ///< a section swaps inside a page (Home's tool layers): MOTION-SPEC MenuBook_Change, 4 frames
inline constexpr int LayerMs = 267;      ///< a layer over a page (Pages chooser, visitors, Pockets moment): Fade_In, 8 frames
inline constexpr int UiFromMs = 700;     ///< "ui.from" (the page a return to Home left) stays up this long: the shrink starts
                                         ///< on its first tick, a later ui.pg change must not shrink it again
inline constexpr int ListOutMs = 400;    ///< a list row leaves (Post_ListOut 400: holds, then fades; ease_in)
inline constexpr int CaughtBandMs = 4000; ///< the critter caught band stays this long in the caught row's place
inline constexpr int InstantMs = 1;      ///< a gate that must flip with no motion (tab_today)
inline constexpr int BreatheMs = 30000;  ///< a new top event row's icon on Home breathes this long (15 breaths), then rests
// WHY: CmnDialog_Out fades over f2..f8: Home's daily panel fades this long once its X has dipped, and back in
inline constexpr int BarFadeMs = 200;
// WHY: MainScreenSmartPhone_Out and LStorageNoticeWin_Out slide 20-30 px under their 200 ms fade, LChatLogNotice_In rises 10 px into its fade-in (ease_in_out): the daily panel sinks this far toward the card's bottom (its plates end 12 px above it) as it fades, and rises from there coming back
inline constexpr int BarSinkPx = 12;

enum class Easing { In, Out, InOut };

struct GroupTiming {
    const char* group; ///< a manifest anim group, or its prefix when it ends in '*'
    int ms;
    Easing easing;
};

// WHY: h/patch_motion.py reads the {"group", Name, Easing::X} rows
inline constexpr GroupTiming Groups[] = {
    {"tab_map", TabMs, Easing::InOut},
    {"tab_bag", TabMs, Easing::InOut},
    {"tab_today", InstantMs, Easing::Out},
    {"theme", SheetMs, Easing::Out},
    {"cover", CoverMs, Easing::Out},
    {"td_pics", RevealMs, Easing::Out}, ///< Today's pictures on the first open, once they are in
    {"first_veil", RevealMs, Easing::Out}, ///< the first main page after boot: its paper lifts once its pictures are in
    {"pg_pics", RevealMs, Easing::Out}, ///< DIY's and Critterpedia's pictures that came after the cover
    {"boot", BootMs, Easing::InOut},
    {"press", PressMs, Easing::Out},
    {"crt.cov*", QuickMs, Easing::In},
    {"crt.*", QuickMs, Easing::Out},
    {"ddet", QuickMs, Easing::Out},
    {"diyempty", QuickMs, Easing::Out},
    {"ui.chip.*", QuickMs, Easing::Out},
    {"pkring", RingMs, Easing::Out},
    {"evl", RevealMs, Easing::Out},
    {"nohold", RevealMs, Easing::Out},
    {"equip", FromWidgetMs, Easing::Out},
    {"dfav", FromWidgetMs, Easing::Out},
    // motion12 S2 (h/patch_v5motion12b.py applies these rows: the groups come after patch_motion runs)
    {"v5_nw", SectionMs, Easing::InOut},     ///< Home's tool sections (binds v5.nm / dm / fm / gm0-3) swap: MenuBook_Change
    {"v5_dw", SectionMs, Easing::InOut},
    {"v5_fish", SectionMs, Easing::InOut},
    {"v5_gd", SectionMs, Easing::InOut},
    {"v5_gr", SectionMs, Easing::InOut},
    {"v5_gt", SectionMs, Easing::InOut},
    {"v5_gw", SectionMs, Easing::InOut},
    {"v5_pages", LayerMs, Easing::InOut},       ///< the Pages chooser over Home: Fade_In
    {"v5_mompk", LayerMs, Easing::InOut},   ///< the Pockets moment layer
    {"bootcard", PageOpenMs, Easing::InOut}, ///< the waiting page's card: Fade_In
    {"crit_lv*", ListOutMs, Easing::In},     ///< the caught critter's row leaves (crit_lv<r>)
    {"crit_band", PageOpenMs, Easing::InOut}, ///< the caught band fades in
    {"pmo_band", PageOpenMs, Easing::InOut},  ///< Pockets' band
    // rd-1216 bag (h/patch_rdbag1.py applies these rows: the groups come after patch_motion runs)
    {"rdbag_pkband", QuickMs, Easing::Out},    ///< the Pockets item card's band (DIY, museum, catalog) as the cursor moves
    {"evbar", BarFadeMs, Easing::InOut},
    {"cal_in", SectionMs, Easing::Out}, ///< the calendar's month (h/patch_r1221fu20.py): MenuBook_Change, out then in, quick to show so its slide is seen
};

// WHY: h/patch_motion.py reads the page transition rows
struct PageTiming {
    const char* kind; ///< "fade" (equals 0 and 9: BootPageMs), "grow", "shrink" (h/patch_v5mapmo8.py: every fade)
    int ms;
    Easing easing;
};
inline constexpr PageTiming Pages[] = {
    {"fade", PageOpenMs, Easing::InOut},
    {"boot", BootPageMs, Easing::InOut},
    {"grow", GrowMs, Easing::Out},
    {"shrink", ShrinkMs, Easing::InOut},
};

static_assert(LayerMs == PageOpenMs && SectionMs == CardLeadMs, "a layer fades as a page does, a section swaps in half");
static_assert(CardLeadMs * 2 + 1 == PageOpenMs, "the talk card starts halfway through the page fade");

// WHY: the easing family as the runtime applies it (mod_types_page.h ApplyEasing)
inline double EaseIn(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * t;
}
inline double EaseOut(double t) {
    t = std::clamp(t, 0.0, 1.0);
    const double u = 1.0 - t;
    return 1.0 - u * u * u;
}
/// symmetric: e(1-t) = 1-e(t), so two layers moving in opposite roles keep touching edges
inline double EaseInOut(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return t < 0.5 ? 4.0 * t * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 3.0) / 2.0;
}
/// ease_out with an overshoot s (1.70158 = 10 %): the talk card's pieces
inline double BackOut(double t, double s) {
    const double q = std::clamp(t, 0.0, 1.0) - 1.0;
    return 1.0 + (s + 1.0) * q * q * q + s * q * q;
}

// WHY: the runtime has only cubic easings: the game's overshoots are bflan key tables (MOTION-SPEC.md, 30 fps)
inline constexpr double FrameMs = 1000.0 / 30.0;

struct Key {
    int frame;
    int value; ///< x1000
};

// WHY: h/motion_curves.py reads the lines "inline constexpr Key Name[] = {{f, v}, ...};"
inline constexpr Key PressCurve[] = {{0, 1000}, {1, 900}, {2, 962}, {3, 1000}};       ///< LCmnDecideBtnPlus_Decide
inline constexpr Key RingScaleCurve[] = {{0, 1000}, {2, 1200}, {8, 1200}};            ///< its ring fx grows 1.2 by f2
inline constexpr Key RingAlphaCurve[] = {{0, 400}, {2, 400}, {8, 0}};                 ///< ... and fades by f8
/// the ring is a copy of the plate drawn under it: more opaque than this it reads as the button growing and hides the dip
inline constexpr int RingMaxAlpha = 400;
inline constexpr Key PopInCurve[] = {{0, 950}, {5, 1020}, {8, 1000}};                 ///< LItemBalloon_In
inline constexpr Key PopInAlphaCurve[] = {{0, 0}, {1, 1000}};                         ///< alpha snaps on at f1
inline constexpr Key CloseCurve[] = {{0, 1000}, {2, 1000}, {8, 1040}};                ///< CmnDialog_Out: holds, grows
inline constexpr Key CloseAlphaCurve[] = {{0, 1000}, {2, 1000}, {8, 0}};              ///< ... fading
inline constexpr Key MarkPopCurve[] = {{0, 500}, {3, 1300}, {6, 900}, {8, 1000}};     ///< LPocketBtn_FavoriteIn
inline constexpr Key MarkPopAlphaCurve[] = {{0, 0}, {1, 1000}};
inline constexpr Key BreatheCurve[] = {{0, 1000}, {10, 988}, {20, 963}, {30, 950}, {40, 963}, {50, 988}, {60, 1000}}; ///< MainScreenSmartPhone Loop, 60 f (cosine 0.95-1)
/// a sliding tab's last px x1000 past its rest in the direction it travelled, then back (Telop_In lines overshoot and settle)
inline constexpr Key SettleCurve[] = {{0, 0}, {1, 2000}, {3, 0}};
inline constexpr int EnterStepFrames = 2; ///< a list's, card row's items pop in this many frames apart (the game has no row stagger)
inline constexpr int EnterMax = 4;        ///< ... the first this many only
// WHY: the Critterpedia's own view change (MenuBook_Change, romfs Layout/MenuBook: N_Makimono alpha 255 -> 0, N_Matrix 0 -> 255 over 4 frames) is a fade with no travel (SectionMs); the travel is LStorageNoticeWin_In's 40 px over 8 frames ease-out (MOTION-SPEC.md)
inline constexpr int MonthSlidePx = 40;   ///< the calendar's month slides in this far, clipped to its card while it fades in (cal_in)
inline constexpr int MonthSlideMs = 267;  ///< ... ease-out cubic
// WHY: the Critterpedia's x_bind slide is not clipped (eden-duo mod_ui.cpp clips only a moving anim group, and the rows' leave owns theirs): the tick band's tick sits 36 px inside the list card, the nearest of the moving pieces (h/patch_r1221fu20.py checks it)
inline constexpr int CritSlidePx = 36;
inline constexpr int CritSlideMs = 267;   ///< the Critterpedia's rows slide in from the side on a kind tab, ease-out cubic
inline constexpr int VeilSteps = 8;       ///< the Critterpedia list's paper (crit.veil) fades in this many alpha steps
inline constexpr int SlideWaitMs = 300;   ///< new content waits for its pictures this long at most (CoverHoldMs)
inline constexpr int PicsAskMs = 67;      ///< content drawn this long ago that asked for no picture had them all
inline constexpr int CardInsetPx = 17;    ///< the calendar's last day column sits this far inside its card
inline constexpr double SlideLeft(int px, int ms, double t) {
    return t >= ms ? 0.0 : px * (1 - t / ms) * (1 - t / ms) * (1 - t / ms);
}
static_assert(SlideLeft(MonthSlidePx, MonthSlideMs, SectionMs) < CardInsetPx,
              "the month is back inside its card when its fade, and the clip with it, ends");
inline constexpr Key TickOffCurve[] = {{0, 1000}, {4, 300}};                          ///< BtnOpt_Root_Check (0.3 -> 1) run back
inline constexpr Key TickOffAlphaCurve[] = {{0, 1000}, {4, 0}};                       ///< ... fading over the same 4 frames

template <std::size_t N>
constexpr int CurveMs(const Key (&k)[N]) {
    return static_cast<int>(k[N - 1].frame * 100 + 2) / 3;
}

/// a key table's value x1000 at t ms (linear between frames; before 0 the first key, after the end the last)
template <std::size_t N>
inline int Curve(const Key (&k)[N], double t_ms) {
    const double f = t_ms / FrameMs;
    if (f <= k[0].frame)
        return k[0].value;
    for (std::size_t i = 1; i < N; ++i)
        if (f < k[i].frame) {
            const double u = (f - k[i - 1].frame) / (k[i].frame - k[i - 1].frame);
            return static_cast<int>(std::lround(k[i - 1].value + (k[i].value - k[i - 1].value) * u));
        }
    return k[N - 1].value;
}

inline constexpr int PressCurveMs = CurveMs(PressCurve);
inline constexpr int RingCurveMs = CurveMs(RingAlphaCurve);
inline constexpr int PopInCurveMs = CurveMs(PopInCurve);
inline constexpr int CloseCurveMs = CurveMs(CloseCurve);
inline constexpr int MarkPopCurveMs = CurveMs(MarkPopCurve);
inline constexpr int SettleCurveMs = CurveMs(SettleCurve);
// WHY: Home's island moves to its new rest on MenuDevice_In's screen scaleX (0.5 -> 1.1 at f4 -> 0.98 -> 1.02 -> 1, MOTION-SPEC.md), x1000 of the way: 20 % past its rest at f4, a small swing back, at rest by f8
inline constexpr Key MapLandCurve[] = {{0, 0}, {1, 456}, {2, 840}, {3, 1100}, {4, 1200}, {5, 1080}, {6, 960}, {7, 1040}, {8, 1000}};
inline constexpr int MapLandMs = CurveMs(MapLandCurve);
inline constexpr int BarCloseLeadMs = static_cast<int>(FrameMs);
static_assert(MapLandCurve[4].value == 1200 && MapLandMs == PageOpenMs && BarCloseLeadMs == 33 &&
              PressCurve[1].value < PressCurve[2].value);
/// the first frame after the runtime's grow (GrowMs): the new page is drawn live again
inline constexpr int LandFrames = (GrowMs * 3 + 99) / 100;
inline constexpr int LandMs = 300;
static_assert(LandMs == (LandFrames * 100 + 2) / 3, "LandMs is the first frame after the grow");
static_assert(PageOpenMs <= GrowMs, "a page that fades in has landed by the time a grown one has");
/// item i of a page's list pops in (PopInCurve) at LandMs + i * EnterStepFrames frames
inline int Enter(int i, double since_ms) {
    return Curve(PopInCurve, since_ms - LandMs - i * EnterStepFrames * FrameMs);
}
inline constexpr int EnterMs = LandMs + static_cast<int>((EnterMax - 1) * EnterStepFrames * FrameMs) + PopInCurveMs + 1;
/// a slide that has come to rest `since_ms` ago, travelling in direction dir (+1 / -1): px past the rest
inline int Settle(int dir, double since_ms) {
    return static_cast<int>(std::lround(dir * Curve(SettleCurve, since_ms) / 1000.0));
}
inline constexpr int TickOffCurveMs = CurveMs(TickOffCurve);
static_assert(TickOffCurveMs == CurveMs(TickOffAlphaCurve) && TickOffCurveMs < PageOpenMs, "a tick goes off in 4 frames");
template <std::size_t N>
constexpr bool AtMost(const Key (&k)[N], int top) {
    for (const Key& x : k)
        if (x.value > top)
            return false;
    return true;
}
static_assert(AtMost(RingAlphaCurve, RingMaxAlpha), "an opaque ring hides the press dip");
inline constexpr int BreatheCurveMs = CurveMs(BreatheCurve);
static_assert(PressCurveMs == 100 && std::size(PressCurve) == 4 && RingCurveMs == PageOpenMs && PopInCurveMs == PageOpenMs &&
              CloseCurveMs == PageOpenMs && MarkPopCurveMs == PageOpenMs && BreatheCurveMs == 2000 &&
              BreatheMs % BreatheCurveMs == 0);

}
