// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: a release module carries none of the lab: its parser and snapshot copies are 1.2 MB of the module file
#pragma once

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "acnh_config.h"
#include "acnh_live.h"
#include "acnh_live_extra.h"

#if EDEN_ACNH_DIAGNOSTICS || !defined(__ANDROID__)
#define EDEN_ACNH_LAB 1 ///< the lab is compiled in: the host harness and Android diagnostics builds
#else
#define EDEN_ACNH_LAB 0
#endif

namespace acnh::lab {

struct Step {
    int ms = 0;
    std::vector<std::pair<std::string, int64_t>> actions; ///< done at once, as a console does it, without a press
    std::vector<std::pair<std::string, int64_t>> taps;    ///< as a finger does it, with its press
    live::LiveSnapshot snap;
    live::ExtraSnapshot xs;
    std::map<std::string, double> f64;
};

struct Scenario {
    std::string id;
    live::LiveSnapshot snap;
    live::ExtraSnapshot xs;
    std::map<std::string, std::string> props;              ///< debug.acnh.* the screen forces (host: the shim answers)
    std::vector<std::pair<std::string, int64_t>> actions;  ///< module actions, in order, once (ui_open 5, ...)
    int own = -1;
    std::map<std::string, double> f64;                      ///< host get_f64 answers ("@view_zoom:acnh_map")
    std::map<int, int64_t> kept;
    int settle_ms = 3000; ///< simulated time the host runs (10 samples a second) before it takes the frame
    int loads = 0;        ///< "loads": ms a picture asked for ahead takes to land; 0 = the module hears of no pictures
    bool loads_late = false; ///< "loads_late": they begin to load a tick after they are asked for
    bool loads_full = false; ///< "loads_full": the store of pictures counts as full from the start, as on the device once the game has loaded
    int step_ms = 100;    ///< "step_ms": the host's sample step (a finer one for in-between animation frames)
    int tap_ms = -1;
    std::vector<std::pair<int, std::string>> pages; ///< "pages":[[ms, id],..]: the page the runtime turns to in the tick at ms, as its "__page" says it from the next tick on (none: a host without it)
    std::vector<std::pair<std::string, int64_t>> tap_actions;
    int later_ms = -1;    ///< "later":{"ms":..,"props":{..}}: at this simulated time the host adds later_props (-1 none)
    std::map<std::string, std::string> later_props; ///< props that change partway through the run (a read that fails)
    std::vector<std::pair<std::string, int64_t>> later_actions; ///< "later":{"actions":[..]}: module actions at later_ms, as taps (a tab change mid-run)
    bool later_has_xs = false;  ///< "later":{"extra":{..}}: the save's extras change at later_ms too (a friendship read arriving)
    live::ExtraSnapshot later_xs;
    bool later_has_snap = false; ///< "later":{"snap":{..}}: the snapshot changes at later_ms too (a clock read that fails)
    live::LiveSnapshot later_snap;
    std::vector<Step> steps;
    int gap = 0;
    std::vector<std::string> gap_parts = {"save"};
    /// "force":{bind:value}: module outputs the scenario pins after every publish (a whole number -> i64, else text),
    /// for runtime-owned states no snapshot field reaches (ui.phone.*, acnh.build_ok, ui.nav).
    std::map<std::string, std::string> force;
    /// "press":[arg,..]: module pr_f flag writes (acnh_press.h FlagArg), one per publish after the step's actions, for
    /// the runtime @flag states a scenario needs (lab.py makes them from its "render" @flag lines: theme, chk.open).
    std::vector<int64_t> press;
    /// "reset":[arg,..]: pr_f writes that put the kept flags this step changed back; run when the next step starts or
    /// the lab ends, so no step's theme or turn.true is left for the next step or on the device.
    std::vector<int64_t> reset;
    // WHY: the device runs a ui_open a tap sends in its turn; only those the row's own list begins with ("own": its length) may come before the first publish
    size_t Openings() const {
        const size_t most = own < 0 ? actions.size() : std::min(actions.size(), static_cast<size_t>(own));
        size_t n = 0;
        while (n < most && actions[n].first == "ui_open")
            ++n;
        return n;
    }
    std::vector<int> finger;
    /// A change timed `at` belongs to the first tick at or after it.
    bool Due(int at, int ms) const { return at >= 0 && at <= ms && ms - at < step_ms; }
    /// What of the row's own time never ran when its last tick was at `last_ms`, one line each.
    std::vector<std::string> NeverRan(int last_ms) const;
};

/// Parses one scenario. False (and `why`) on malformed JSON or a non-object; unknown keys and wrong types are skipped.
bool Parse(std::string_view json, Scenario& out, std::string& why);
void Unread(std::string_view part, live::LiveSnapshot& s, live::ExtraSnapshot& xs);
/// The device switch directory ("<files>/acnh-lab/") when it exists, else empty. Android only; empty elsewhere.
std::string SwitchDir();
/// The lab step the device asks for (prop debug.acnh.lab), -1 none.
int StepProp();
/// Host only: moves live::NowMs forward (simulated time). The device never calls it (the offset stays 0).
void AdvanceMs(int64_t ms);
void AdvanceTo(int64_t at);
/// Host only: live::NowMs stands at `at` and moves by AdvanceMs alone (0 lets it run again), so a film gives the same values on every run.
void HoldMs(int64_t at);

}

namespace acnh {
class Live;
/// Host lab: every later LiveSample publishes `scenario` instead of reading the game; its actions run now, once.
void LiveLabSet(Live* live, const lab::Scenario& scenario);
}
