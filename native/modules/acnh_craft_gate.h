// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: the game shows the craft question and the craft list as the same pair (cFtrWorkbenchThinking, camera cTalkFtrAction) and customizing moves the camera to cItemMenu and back, so the craft screen waits for the pair to hold DwellMs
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
            Reset();
            return None;
        }
        if (player == "cFtrWorkbenchMaking" || player == "cFtrWorkbenchGetDemo") {
            customized = false;
            pair_seen = false;
            return Craft;
        }
        if (player != "cFtrWorkbenchThinking") {
            pair_seen = false;
            return None;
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

/// The page the craft list opens. A page the player picks at the bench puts it away until they leave the bench.
struct CraftPage {
    bool up = false;
    bool shut = false;

    constexpr void Step(bool craft, bool at_bench) {
        up = craft;
        shut = shut && at_bench;
    }

    constexpr void Pick(int page) {
        shut = up && page != 4;
    }

    constexpr bool Shown() const {
        return up && !shut;
    }
};

}
