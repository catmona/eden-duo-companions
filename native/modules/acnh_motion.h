// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// One timing table and one easing family for every motion of the ACNH companion: the manifest's
// widget groups and page transitions (h/patch_motion.py reads this file and rewrites every "ms",
// "duration_ms" and "easing" from it; a group missing here stops the build) and the module's own
// slides, cards and covers. The easing family is the runtime's cubic one (ApplyEasing,
// mod_types_page.h): ease_in t^3, ease_out 1-(1-t)^3, ease_in_out the symmetric pair; the talk
// card's pieces add one overshoot (BackOut) on top of ease_out. Header only.
#pragma once

#include <algorithm>
#include <cmath>

namespace acnh::motion {

// ---- durations, ms (h/patch_motion.py reads "inline constexpr int Name = N;")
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
inline constexpr int PicsMaxMs = 1500;   ///< DIY's / Critterpedia's pictures still loading when it lifts: fade in by then
inline constexpr int QuickMs = 110;      ///< chips, filters, details, empty notes: fade
inline constexpr int RingMs = 120;       ///< Pockets item rings, ease_out
inline constexpr int RevealMs = 150;     ///< event lines, hold notes: fade
inline constexpr int FromWidgetMs = 170; ///< equip / favourite pieces out of their widget
inline constexpr int PopMs = 280;        ///< the tab icon's pop after a page change
inline constexpr int BootMs = 600;       ///< the boot cover, ease_in_out
inline constexpr int PressMs = 350;      ///< "Press A", ease_out
inline constexpr int CardOutMs = 160;    ///< the talk card leaves (its pieces come in over 560)
inline constexpr int CardLeadMs = 133;   ///< the talk card's pieces start this long after the talk page's fade does
                                         ///< (half of PageOpenMs): they drop onto a page already half in
inline constexpr int SectionMs = 133;    ///< a section swaps inside a page (Home's tool layers): MOTION-SPEC MenuBook_Change, 4 frames
inline constexpr int LayerMs = 267;      ///< a layer over a page (Pages chooser, visitors, Pockets moment): Fade_In, 8 frames
inline constexpr int UiFromMs = 700;     ///< "ui.from" (the page a return to Home left) stays up this long: the shrink starts
                                         ///< on its first tick, a later ui.pg change must not shrink it again
inline constexpr int ListOutMs = 400;    ///< a list row leaves (Post_ListOut 400: holds, then fades; ease_in)
inline constexpr int CaughtBandMs = 4000; ///< the critter caught band stays this long in the caught row's place
inline constexpr int InstantMs = 1;      ///< a gate that must flip with no motion (tab_today)

enum class Easing { In, Out, InOut };

struct GroupTiming {
    const char* group; ///< a manifest anim group, or its prefix when it ends in '*'
    int ms;
    Easing easing;
};

// ---- manifest widget groups (h/patch_motion.py reads the {"group", Name, Easing::X} rows)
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
    {"v5_vis", LayerMs, Easing::InOut},       ///< the visitors layer
    {"v5_mompk", LayerMs, Easing::InOut},   ///< the Pockets moment layer
    {"bootcard", PageOpenMs, Easing::InOut}, ///< the waiting page's card: Fade_In
    {"crit_lv*", ListOutMs, Easing::In},     ///< motion12c: the caught critter's row leaves (crit_lv<r>)
    {"crit_band", PageOpenMs, Easing::InOut}, ///< motion12c: the caught band fades in (KEEP 267)
    {"pmo_band", PageOpenMs, Easing::InOut},  ///< motion12c: Pockets' band (G18)
};

// ---- manifest page transitions on ui.pg, by kind (h/patch_motion.py reads the rows)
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

// ---- the family, as the runtime applies it (mod_types_page.h ApplyEasing)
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

} // namespace acnh::motion
