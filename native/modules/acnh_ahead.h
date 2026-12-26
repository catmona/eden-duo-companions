// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: the host asks for a page's pictures only when it draws the page, and takes four a tick, first come first served (mod_module_services.cpp); so the ones a page draws whatever the save says are asked for in the dip of the tap, and those that follow the save have the host for themselves when the page opens
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "acnh_ahead_keys.h"
#include "acnh_press.h"

namespace acnh::ahead {

/// Most: the pixels that ask, in the package (ahead.0 ..).
inline constexpr int Looks = 4, Most = 40;

/// When a waiting page change runs: after the last tap's dip; however often a tile is tapped, the same or another (first: the first tap), two dips after that.
constexpr uint64_t OpensAt(uint64_t first, uint64_t last) {
    return std::min(last, first + press::DownMs) + press::DownMs;
}

enum Page : int { None = -1, Pockets, Critters, Diy, Check, Calendar, Turnips, Note, Art, Flowers, Pages };

inline constexpr std::array<std::span<const std::string_view>, Pages> Fixed = {{
    Keys_pockets, Keys_critters, Keys_diy, Keys_check, Keys_calendar, Keys_turnips, Keys_note, Keys_art, Keys_flowers}};

// WHY: the host loads what the page it shows draws, and only these two draw the pixels that ask; "" is a host that does not name its page
constexpr bool Asks(std::string_view page_id) {
    return page_id.empty() || page_id == "main" || page_id == "check";
}

/// The page a press opens. The arguments are the package's (actions tab.*, chk.open, turn.open, coll_open).
inline Page Target(std::string_view action, int64_t a) {
    if (action == "ui_open") {
        const int64_t v = a > 40 ? a - 40 : a > 20 ? a - 20 : a;
        return v == 2 ? Pockets : v == 3 ? Critters : v == 4 ? Diy : None;
    }
    if (action == "coll_open")
        return a == 14 ? Art : a == 15 ? Flowers : None;
    if (action == "cal_open")
        return Calendar;
    if (action == "note_open")
        return Note;
    if (action == "pr_f") {
        const press::Flag f = press::FlagArg(a);
        return !f.page || f.value != 0 ? None : f.group == 1 ? Check : f.group == 4 ? Turnips : None;
    }
    return None;
}

/// The look a page draws with, as the package's derived value "thv" has it.
inline int Look(int64_t panel, int64_t theme, bool night) {
    if (panel >= 1 && panel <= 3)
        return static_cast<int>(panel) - 1;
    return theme == 21 ? 1 : theme == 22 ? 2 : night ? 3 : 0;
}

/// "&th=@" and "<look>|<address>" (ahead_keys.py) as the address in that look; empty = not in this look.
inline std::string InLook(std::string_view key, int look) {
    if (key.size() > 2 && key[1] == '|') {
        if (key[0] - '0' != look)
            return {};
        key.remove_prefix(2);
    }
    std::string out{key};
    if (const size_t at = out.find("th=@"); at != std::string::npos)
        out[at + 3] = static_cast<char>('0' + look);
    return out;
}

/// The pictures a page draws in this look whatever the save says; none for no page.
inline std::vector<std::string> List(int page, int look) {
    std::vector<std::string> out;
    if (page < 0 || page >= Pages)
        return out;
    for (const auto k : Fixed[static_cast<size_t>(page)])
        if (std::string s = InLook(k, look); !s.empty())
            out.push_back(std::move(s));
    return out;
}

}
