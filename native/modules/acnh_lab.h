// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Animal Crossing: New Horizons companion: the lab. A scenario (acnh-v3/lab/scenarios/<id>.json in the pipeline) is the
// game state one screen needs: a LiveSnapshot, an ExtraSnapshot, the module actions that open the screen and the debug
// props it forces. The same publish code runs on it in two places:
//   host    lab_host.cpp (native/lab, MSVC) feeds one scenario per run and writes every bind as a values JSON;
//   device  with <files>/acnh-lab/ present at start (absent: one stat, nothing else), each sample reads the prop
//           debug.acnh.lab (a step number); a new step loads <files>/acnh-lab/<step>.json instead of reading the game
//           and logs "ACNH lab: step <n> id=<id> ok|bad <why>". Without the directory the module never looks again.
// The device side is in diagnostics builds only (EDEN_ACNH_LAB): the scenarios' debug.acnh.* props are read only there,
// and a release module carries none of the lab (its parser and snapshot copies were 1.2 MB of the module file).
#pragma once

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

struct Scenario {
    std::string id;
    live::LiveSnapshot snap;
    live::ExtraSnapshot xs;
    std::map<std::string, std::string> props;              ///< debug.acnh.* the screen forces (host: the shim answers)
    std::vector<std::pair<std::string, int64_t>> actions;  ///< module actions, in order, once (ui_open 5, ...)
    std::map<std::string, double> f64;                      ///< host get_f64 answers ("@view_zoom:acnh_map")
    int settle_ms = 3000; ///< simulated time the host runs (10 samples a second) before it takes the frame
    int later_ms = -1;    ///< "later":{"ms":..,"props":{..}}: at this simulated time the host adds later_props (-1 none)
    std::map<std::string, std::string> later_props; ///< props that change partway through the run (a read that fails)
    /// "force":{bind:value}: module outputs the scenario pins after every publish (a whole number -> i64, else text),
    /// for runtime-owned states no snapshot field reaches (ui.phone.*, acnh.build_ok, ui.nav).
    std::map<std::string, std::string> force;
    /// "press":[arg,..]: module pr_f flag writes (acnh_press.h FlagArg), one per publish after the step's actions, for
    /// the runtime @flag states a scenario needs (lab.py makes them from its "render" @flag lines: theme, chk.open).
    std::vector<int64_t> press;
    /// "reset":[arg,..]: pr_f writes that put the kept flags this step changed back; run when the next step starts or
    /// the lab ends, so no step's theme or turn.true is left for the next step or on the device.
    std::vector<int64_t> reset;
};

/// Parses one scenario. False (and `why`) on malformed JSON or a non-object; unknown keys and wrong types are skipped.
bool Parse(std::string_view json, Scenario& out, std::string& why);
/// The device switch directory ("<files>/acnh-lab/") when it exists, else empty. Android only; empty elsewhere.
std::string SwitchDir();
/// The lab step the device asks for (prop debug.acnh.lab), -1 none.
int StepProp();
/// Host only: moves live::NowMs forward (simulated time). The device never calls it (the offset stays 0).
void AdvanceMs(int64_t ms);

} // namespace acnh::lab

namespace acnh {
class Live;
/// Host lab: every later LiveSample publishes `scenario` instead of reading the game; its actions run now, once.
void LiveLabSet(Live* live, const lab::Scenario& scenario);
} // namespace acnh
