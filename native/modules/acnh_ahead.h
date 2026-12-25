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
#include <unordered_map>
#include <utility>
#include <vector>

#include "acnh_ahead_keys.h"
#include "acnh_press.h"

namespace acnh::ahead {

inline constexpr int Looks = 4, Most = 160, Batch = 8, Kept = 64, KeptRest = 512;
/// A press waits at most this long after its dip, and only for pictures that can be in by then; a background batch comes this often and gets this long, twice.
inline constexpr uint64_t HoldMs = 80, QuietMs = 34, AskMs = 50, StepMs = 250, BatchMs = 2000;
// WHY: the host keeps 64 MiB of pictures and drops the one used longest ago (mod_module_services.cpp ImageBudget); the rest is for what Home loads next
inline constexpr size_t StoreBytes = size_t{60} << 20;

/// When a waiting page change runs: after the last tap's dip, or its pictures' wait; however often tiles are tapped, two dips after the first tap.
constexpr uint64_t OpensAt(uint64_t first, uint64_t last, bool wait) {
    return std::min(last + press::DownMs + (wait ? HoldMs : 0), first + 2 * press::DownMs);
}

enum Page : int { None = -1, Pockets, Critters, Diy, Check, Calendar, Turnips, Note, Art, Flowers, Pages, Rest = Pages, Lists };

inline constexpr std::array<std::span<const std::string_view>, Pages> Fixed = {{
    Keys_pockets, Keys_critters, Keys_diy, Keys_check, Keys_calendar, Keys_turnips, Keys_note, Keys_art, Keys_flowers}};

/// The list of the page that is shown: a page of the card, or the rest (Home, and every page the game opens).
inline Page Shown(int page, int tab, bool calendar, bool note, bool check, bool turnips) {
    if (page == 2)
        return tab == 14 ? Art : tab == 15 ? Flowers : Pockets;
    return page == 3 ? Critters : page == 4 ? Diy : page != 5 ? Rest : turnips ? Turnips : check ? Check : calendar ? Calendar : note ? Note : Rest;
}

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

/// Whether a page of the card has this address in its fixed list (no_look: the same from NoLook).
inline bool Listed(int page, std::string_view key, std::string_view no_look) {
    const auto& fixed = Fixed[static_cast<size_t>(page)];
    return std::any_of(fixed.begin(), fixed.end(), [&](std::string_view f) { return f == no_look || (f.size() > 2 && f[1] == '|' ? f.substr(2) : f) == key; });
}

/// The addresses a page asked for by itself (they follow the save): the host's asset thread tells them, the publisher reads them.
class Learned {
public:
    /// A new look: the pictures of the old one are the first to go, those without a look stay counted.
    void Fresh() {
        std::scoped_lock l{lock};
        bytes = 0;
        for (auto& [k, g] : got) {
            g.here = g.here && !g.look;
            g.counted = g.counted && !g.look;
            bytes += g.counted ? g.bytes : 0;
        }
        pushed = false;
    }
    /// The host has this one now.
    void Gave(std::string_view key, size_t size) {
        std::scoped_lock l{lock};
        Got& g = got[std::hash<std::string_view>{}(key)];
        bytes += size - (g.counted ? g.bytes : 0);
        g = {size, !NoLook(key).empty(), !key.starts_with("font/"), true};
    }
    /// These are asked for ahead; what is in the store from an earlier look counts too, the host does not load it again.
    void Count(std::span<const std::string> asked) {
        std::scoped_lock l{lock};
        for (const auto& k : asked)
            if (const auto g = got.find(std::hash<std::string_view>{}(k)); g != got.end() && !std::exchange(g->second.counted, true))
                bytes += g->second.bytes;
    }
    // WHY: the host asks for a picture only when it is not in its store, and only another picture can push it out of there
    bool Full() const {
        std::scoped_lock l{lock};
        return pushed || bytes >= StoreBytes;
    }
    /// How many of these the host was not given in this look. Nothing is known of a full store: what it was given may be out of it again.
    size_t Missing(std::span<const std::string> asked) const {
        std::scoped_lock l{lock};
        return static_cast<size_t>(std::count_if(asked.begin(), asked.end(), [&](const std::string& k) {
            const auto g = got.find(std::hash<std::string_view>{}(k));
            return g == got.end() || !g->second.here;
        }));
    }
    void At(int page) {
        std::scoped_lock l{lock};
        now = page;
    }
    /// The host loads this one. Home and the Checklist hold the asking pixels: what another page has in a list is asked for there and is not theirs.
    void Saw(std::string_view key) {
        const std::string k = NoLook(key);
        std::scoped_lock l{lock};
        const auto had = got.find(std::hash<std::string_view>{}(key));
        pushed = pushed || (had != got.end() && had->second.here);
        if (now < 0 || k.empty())
            return;
        const bool asks = now == Rest || now == Check;
        for (int p = 0; p < Lists; ++p) {
            const auto& theirs = keys[static_cast<size_t>(p)];
            if ((p == now || asks) && ((p < Pages && Listed(p, key, k)) || std::find(theirs.begin(), theirs.end(), k) != theirs.end()))
                return;
        }
        auto& own = keys[static_cast<size_t>(now)];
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
    /// here: the host was given it in this look; counted: it takes room in the store
    struct Got {
        size_t bytes = 0;
        bool look = false, here = false, counted = false;
    };
    bool pushed = false;
    size_t bytes = 0;
    std::unordered_map<size_t, Got> got;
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
    void Press(int page, int look, uint64_t ms, const std::vector<std::string>& own, const Learned& store) {
        now = List(page, look, own);
        lacked = store.Missing(now);
        pressed = page;
        press_look = look;
        asked_ms = ms;
        at = from;
    }
    /// The tap goes to another page (or to none): the one before was never opened.
    void Turn(int page) {
        if (pressed < 0 || pressed == page)
            return;
        pressed = None;
        now.clear();
    }
    /// The look turned between the press and the opening (dusk with "Time of day"): ask again.
    bool Stale(int look) const { return pressed >= 0 && press_look != look; }
    /// The pressed page's pictures are in: the host has asked, nothing is on its way.
    bool Ready(uint64_t ms, bool busy, uint64_t act) const {
        return pressed < 0 || (ms - asked_ms >= AskMs && !busy && ms - act >= QuietMs);
    }
    // WHY: the host takes four pictures a tick (mod_module_services.cpp), so a page not seen yet needs half a second and more, and a wait that cannot see the end of it only makes the page late
    /// The pressed page's last pictures are in by then, at the pace they came since the press.
    bool Soon(uint64_t ms, uint64_t by, const Learned& store) const {
        if (pressed < 0 || store.Full())
            return false;
        const uint64_t left = store.Missing(now), came = lacked > left ? lacked - left : 0;
        return left == 0 || (came > 0 && ms + left * (ms - asked_ms) / came + QuietMs <= by);
    }
    void Opened() {
        if (pressed >= 0)
            ++opens[static_cast<size_t>(pressed)];
        pressed = None;
        now.clear();
    }

    /// In the quiet, while a page that holds the asking pixels is shown (free): eight pictures at a time, the page opened most first, until the store is full. Rest counts as opened once.
    void Idle(int look, uint64_t ms, bool free, bool busy, uint64_t act, Learned& own) {
        if (look != look_now) {
            done.fill(false);
            done[Rest] = look_now < 0;
            look_now = look;
            page = None;
            full = false;
            late = 0;
            own.Fresh();
        }
        if (pressed >= 0)
            return;
        if (full = full || own.Full(); full) {
            now.clear();
            return;
        }
        if (!free) {
            at = from;
            return;
        }
        if (busy || ms - act < QuietMs) {
            if (!now.empty() && ms - asked_ms >= BatchMs) {
                now.clear();
                at = from;
                full = ++late == 2;
            }
            return;
        }
        if (ms - asked_ms < StepMs)
            return;
        if (!now.empty())
            late = 0;
        if (page >= 0 && at >= todo.size()) {
            done[static_cast<size_t>(page)] = true;
            page = None;
        }
        if (page < 0) {
            for (int p = 0; p < Lists; ++p)
                if (!done[static_cast<size_t>(p)] && (page < 0 || Opens(p) > Opens(page)))
                    page = p;
            if (page < 0) {
                now.clear();
                return;
            }
            todo = List(page, look, own.Of(page));
            at = 0;
        }
        from = at;
        now.assign(todo.begin() + static_cast<ptrdiff_t>(at), todo.begin() + static_cast<ptrdiff_t>(std::min(at + Batch, todo.size())));
        at = std::min(at + Batch, todo.size());
        own.Count(now);
        asked_ms = ms;
    }
    bool Pressed() const { return pressed >= 0; }
    int Opens(int p) const { return p == Rest ? 1 : opens[static_cast<size_t>(p)]; }
    bool Seen(int p) const { return Opens(p) > 0; }
    bool Full() const { return full; }
    bool Done(int p) const { return done[static_cast<size_t>(p)]; }
    int Finished() const { return static_cast<int>(std::count(done.begin(), done.begin() + Pages, true)); }

private:
    int look_now = -1, page = None, pressed = None, press_look = -1, late = 0;
    bool full = false;
    uint64_t asked_ms = 0;
    size_t from = 0, at = 0, lacked = 0;
    std::vector<std::string> todo;
    std::array<bool, Lists> done{};
    std::array<int, Lists> opens{};
};

}
