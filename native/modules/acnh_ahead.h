// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: the host draws a page in the frame it opens and asks for its pictures only then, and until one has landed it shows the last picture that widget had, which is the old look's after a change of the look; so a page's pictures are asked for before it opens
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "acnh_ahead_keys.h"
#include "acnh_press.h"

namespace acnh::ahead {

inline constexpr int Looks = 4, Most = 160, Batch = 8, Kept = 64, KeptRest = 512;
/// A press waits at most this long after its dip for the page's pictures; a background batch comes this often.
inline constexpr uint64_t HoldMs = 250, QuietMs = 34, AskMs = 50, StepMs = 250;

enum Page : int { None = -1, Pockets, Critters, Diy, Check, Calendar, Turnips, Note, Art, Flowers, Pg2, Pages, Rest = Pages, Lists };

inline constexpr std::array<std::span<const std::string_view>, Pages> Fixed = {{
    Keys_pockets, Keys_critters, Keys_diy, Keys_check, Keys_calendar, Keys_turnips, Keys_note, Keys_art, Keys_flowers, Keys_pg2}};

/// The list of the page that is shown: a page of the card, or the rest (Home, and every page the game opens).
inline Page Shown(int page, int tab, bool calendar, bool note, bool check, bool turnips) {
    if (page == 2)
        return tab == 14 ? Art : tab == 15 ? Flowers : tab == 16 || tab == 17 ? Pg2 : Pockets;
    return page == 3 ? Critters : page == 4 ? Diy : page != 5 ? Rest : turnips ? Turnips : check ? Check : calendar ? Calendar : note ? Note : Rest;
}

/// The page a press opens. The arguments are the package's (actions tab.*, chk.open, turn.open, coll_open).
inline Page Target(std::string_view action, int64_t a) {
    if (action == "ui_open") {
        const int64_t v = a > 40 ? a - 40 : a > 20 ? a - 20 : a;
        return v == 2 ? Pockets : v == 3 ? Critters : v == 4 ? Diy : None;
    }
    if (action == "coll_open")
        return a == 14 ? Art : a == 15 ? Flowers : a == 16 || a == 17 ? Pg2 : None;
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

/// A picture's address without its look; empty when it has none.
inline std::string NoLook(std::string_view key) {
    const size_t at = key.find("th=");
    if (at == std::string_view::npos || at == 0 || (key[at - 1] != '&' && key[at - 1] != '?') || at + 3 >= key.size() ||
        key[at + 3] < '0' || key[at + 3] > '3')
        return {};
    std::string out{key};
    out[at + 3] = '@';
    return out;
}

/// The addresses a page asked for by itself (they follow the save): the host's asset thread tells them, the publisher reads them.
class Learned {
public:
    void At(int page) {
        std::scoped_lock l{lock};
        now = page;
    }
    void Saw(std::string_view key) {
        const std::string k = NoLook(key);
        std::scoped_lock l{lock};
        if (now < 0 || k.empty())
            return;
        auto& own = keys[static_cast<size_t>(now)];
        const std::span<const std::string_view> fixed = now < Pages ? Fixed[static_cast<size_t>(now)] : std::span<const std::string_view>{};
        if (std::find(own.begin(), own.end(), k) != own.end() || std::find(fixed.begin(), fixed.end(), k) != fixed.end())
            return;
        own.push_back(k);
        if (own.size() > (now < Pages ? Kept : KeptRest))
            own.pop_front();
    }
    std::vector<std::string> Of(int page) const {
        std::scoped_lock l{lock};
        const auto& own = keys[static_cast<size_t>(page)];
        return {own.begin(), own.end()};
    }

private:
    mutable std::mutex lock;
    int now = None;
    std::array<std::deque<std::string>, Lists> keys;
};

inline std::vector<std::string> List(int page, int look, const std::vector<std::string>& own) {
    std::vector<std::string> out;
    const auto put = [&](std::string_view k) {
        std::string s = InLook(k, look);
        if (!s.empty() && (page >= Pages || out.size() < Most))
            out.push_back(std::move(s));
    };
    if (page < Pages)
        for (const auto k : Fixed[static_cast<size_t>(page)])
            put(k);
    for (const auto& k : own)
        put(k);
    return out;
}

/// What the package's one pixel pictures (ahead.0 ..) ask for on this tick.
class Queue {
public:
    std::vector<std::string> now;

    /// A press on the way to a page: all of its pictures at once.
    void Press(int page, int look, uint64_t ms, const std::vector<std::string>& own) {
        now = List(page, look, own);
        pressed = page;
        press_look = look;
        asked_ms = ms;
    }
    /// The look turned between the press and the opening (dusk with "Time of day"): ask again.
    bool Stale(int look) const { return pressed >= 0 && press_look != look; }
    /// The pressed page's pictures are in: the host has asked, nothing is on its way.
    bool Ready(uint64_t ms, bool busy, uint64_t act) const {
        return pressed < 0 || (ms - asked_ms >= AskMs && !busy && ms - act >= QuietMs);
    }
    void Opened() {
        if (pressed >= 0)
            seen[static_cast<size_t>(pressed)] = true;
        pressed = None;
        now.clear();
    }

    /// In the quiet, while a page that asks ahead is shown: eight pictures at a time, the pages seen before the others. Rest was seen by definition.
    void Idle(int look, uint64_t ms, bool free, bool busy, uint64_t act, const Learned& own) {
        if (look != look_now) {
            done.fill(false);
            done[Rest] = look_now < 0;
            seen[Rest] = true;
            look_now = look;
            page = None;
        }
        if (pressed >= 0)
            return;
        if (!free || busy || ms - act < QuietMs || ms - asked_ms < StepMs)
            return;
        if (page >= 0 && at >= todo.size()) {
            done[static_cast<size_t>(page)] = true;
            page = None;
        }
        if (page < 0) {
            for (const bool first : {true, false})
                for (int p = 0; page < 0 && p < Lists; ++p)
                    if (!done[static_cast<size_t>(p)] && seen[static_cast<size_t>(p)] == first)
                        page = p;
            if (page < 0) {
                now.clear();
                return;
            }
            todo = List(page, look, own.Of(page));
            at = 0;
        }
        now.assign(todo.begin() + static_cast<ptrdiff_t>(at), todo.begin() + static_cast<ptrdiff_t>(std::min(at + Batch, todo.size())));
        at = std::min(at + Batch, todo.size());
        asked_ms = ms;
    }
    bool Pressed() const { return pressed >= 0; }
    bool Seen(int p) const { return seen[static_cast<size_t>(p)]; }
    bool Done(int p) const { return done[static_cast<size_t>(p)]; }

private:
    int look_now = -1, page = None, pressed = None, press_look = -1;
    uint64_t asked_ms = 0;
    size_t at = 0;
    std::vector<std::string> todo;
    std::array<bool, Lists> done{}, seen{};
};

}
