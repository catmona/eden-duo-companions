// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The workbench craft screen's gate (v5 craft1, catalog S6): when the player stands at the workbench and is crafting,
// the companion shows the same DIY page the phone's DIY app opens. Pure (no game reads), so a compile-time check
// (native/tests/acnh_craft_gate_test.cpp) proves the decision table.
//
// What the game shows (probe1 2026-12-07, memory acnh-companion-game-state-names): "Let's craft!" and the craft list are
// the player's cFtrWorkbenchThinking with the camera in cTalkFtrAction, the SAME pair as the question before them;
// "Customize something." moves the camera cTalkFtrAction -> cItemMenu -> cTalkFtrAction (the pockets menu). Making is
// cFtrWorkbenchMaking / cFtrWorkbenchGetDemo (names from the state table, not yet seen on the Thor).
// The question step cannot be told from the craft list, so the craft screen waits for the pair to hold DwellMs
// before it opens (a quick customize pick moves the camera to cItemMenu first and never shows craft), and once the
// camera has gone to cItemMenu on this visit the pair means "back from customizing": no craft screen until the player
// has crafted (Making) or left the workbench.
#pragma once

#include <cstdint>
#include <string_view>

namespace acnh {

struct CraftGate {
    static constexpr uint64_t DwellMs = 1500; ///< cFtrWorkbenchThinking + cTalkFtrAction held this long = the craft list
    enum Verdict { None = 0, Craft = 1, Customize = 2 };

    bool customized = false; ///< the camera went to cItemMenu on this visit
    bool pair_seen = false;
    uint64_t pair_since = 0;

    constexpr void Reset() { *this = CraftGate{}; }

    /// One tick. `ok`: player and camera states were read; `phone_open`: the phone is up (never a workbench screen).
    constexpr Verdict Step(bool ok, std::string_view player, std::string_view camera, bool phone_open, uint64_t now) {
        constexpr std::string_view Bench = "cFtrWorkbench";
        if (!ok || phone_open || player.substr(0, Bench.size()) != Bench) {
            Reset(); // away from the workbench: the next visit starts clean
            return None;
        }
        if (player == "cFtrWorkbenchMaking" || player == "cFtrWorkbenchGetDemo") {
            customized = false; // crafting: whatever the camera does, this is the craft screen
            pair_seen = false;
            return Craft;
        }
        if (player != "cFtrWorkbenchThinking") {
            pair_seen = false;
            return None; // another workbench state: no guess
        }
        if (camera == "cItemMenu") {
            customized = true;
            pair_seen = false;
            return Customize;
        }
        if (camera != "cTalkFtrAction" || customized) {
            pair_seen = false;
            return None;
        }
        if (!pair_seen) {
            pair_seen = true;
            pair_since = now;
        }
        return now - pair_since >= DwellMs ? Craft : None;
    }
};

} // namespace acnh
