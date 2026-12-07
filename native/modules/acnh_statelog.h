// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// State line for tests (v5 pagelog): ONE logcat line, only when something changed, so a test reads what the companion
// asked for instead of sampling screenshots:
//
//   ACNH state pg=5(main) why=tab stage=Field player=cNormalField cam=cNormalField phone=cIdle talk=- claims=- \
//              ready=1 title=0 kwait=0 ever=1 page=5 nav=0
//
// pg   the page the manifest's ui.pg chain picks from the values the module publishes (a mirror of the chain in
//      h/patch_v5*.py: ui.pg > ui.pg.base > base2 > base3). The tab leaf (pg=5, 6, 12 ...) uses ui.page only; the flag
//      parts of the chain (the museum / mystery / event / new-day pages the player opened, the Checklist and Turnip
//      sub-pages, the Calendar) are not readable by a module, so there pg is the tab's number and why says "tab".
//      The runtime's own "page_bind 'ui.pg' == N -> page" line is the ground truth for the number actually drawn.
// why  the rule that won: the .on value that raised the page, or tab / title / waiting / firstboot.
// claims  the module's page-priority claims (acnh_page_priority.h) by name, '+' joined, "-" when none.
//
// Cost: the publisher's Emit passes every published name through Watch::Note, which looks at names of 5 to 11 characters
// by their first letter only; the line is built only on a change (Logger::Step compares a few small values per tick).
// At most one line per MinGapMs (a change in the gap is held and written with the values of that later tick).

#include <cstdint>
#include <cstring>
#include <string>

namespace acnh::statelog {

constexpr uint64_t MinGapMs = 250;

/// The values of the manifest's ui.pg chain that the module publishes (last published value of each).
struct Inputs {
    int ready = 0, title = 0, kwait = 0, ever = 0, font = 0;
    int tailor = 0, pmo = 0, pg2 = 0, s2 = 0, m2 = 0, abd = 0, cpedia = 0, tk = 0, ward = 0, shop = 0;
    int nd = 0, ev3 = 0, mz = 0;
    int page = 0, nav = 0;
    bool operator==(const Inputs& o) const {
        return std::memcmp(this, &o, sizeof *this) == 0;
    }
};

/// Reads the published names the chain needs; everything else returns after one or two compares.
class Watch {
public:
    Inputs in;
    void Note(const std::string& n, int64_t v) {
        const size_t L = n.size();
        if (L < 5 || L > 11)
            return;
        int* p = nullptr;
        switch (n[0]) {
        case 'a':
            p = n == "acnh.ready" ? &in.ready : n == "acnh.font" ? &in.font : n == "abd.on" ? &in.abd : nullptr;
            break;
        case 'b':
            p = n == "boot.kwait" ? &in.kwait : n == "boot.ever" ? &in.ever : nullptr;
            break;
        case 'c':
            p = n == "cpedia.on" ? &in.cpedia : nullptr;
            break;
        case 'e':
            p = n == "ev3.on" ? &in.ev3 : nullptr;
            break;
        case 'm':
            p = n == "m2.on" ? &in.m2 : n == "mz.on" ? &in.mz : nullptr;
            break;
        case 'n':
            p = n == "nd.on" ? &in.nd : nullptr;
            break;
        case 'p':
            p = n == "pmo.on" ? &in.pmo : n == "pg2.on" ? &in.pg2 : nullptr;
            break;
        case 's':
            p = n == "s2.on" ? &in.s2 : n == "shop.on" ? &in.shop : n == "scene.title" ? &in.title : nullptr;
            break;
        case 't':
            p = n == "tailor.on" ? &in.tailor : n == "tk.on" ? &in.tk : nullptr;
            break;
        case 'u':
            p = n == "ui.page" ? &in.page : n == "ui.nav" ? &in.nav : nullptr;
            break;
        case 'w':
            p = n == "ward.on" ? &in.ward : nullptr;
            break;
        default:
            break;
        }
        if (p)
            *p = static_cast<int>(v);
    }
};

struct PgPick {
    int n = 0;
    const char* why = "";
};

/// The ui.pg chain, as far as the module's values decide it.
inline PgPick Decide(const Inputs& i) {
    const bool g = i.ready && !i.title;
    if (i.kwait == 0 && i.ever == 0 && i.font != 0 && !i.ready && !i.title)
        return {140, "firstboot"};
    if (g) {
        if (i.tailor == 1)
            return {130, "tailor.on"};
        if (i.nd == 1 && i.mz != 1)
            return {65, "mappg?nd.on"}; // unless the player closed it (a kept flag: not readable here)
        if (i.ev3 == 1 && i.mz != 1)
            return {64, "mappg?ev3.on"};
        if (i.mz == 1)
            return {62, "mappg?mz.on"};
        if (i.pmo == 1)
            return {50, "pmo.on"};
        if (i.pg2 >= 1)
            return {110, "pg2.on"};
        if (i.s2)
            return {40, "s2.on"};
        if (i.m2 >= 1)
            return {70, "m2.on"};
        if (i.abd)
            return {30, "abd.on"};
        if (i.cpedia)
            return {31, "cpedia.on"};
        if (i.tk >= 1)
            return {22, "tk.on"};
        if (i.ward == 1)
            return {21, "ward.on"};
        if (i.shop)
            return {20, "shop.on"};
    }
    if (i.title)
        return {9, "title"};
    if (i.ready)
        return {i.page == 1 || i.page == 2 ? 5 : i.page, "tab"};
    return {0, "waiting"};
}

inline const char* PgName(int pg) {
    switch (pg) {
    case 0: return "waiting";
    case 1: return "error";
    case 3: return "critters";
    case 4: return "diy";
    case 5: return "main";
    case 6: return "check";
    case 7: return "main";
    case 9: return "title";
    case 10: return "calendar";
    case 11: return "main";
    case 12: return "turnips";
    case 13: return "check";
    case 14: return "art";
    case 15: return "flowers";
    case 16: return "note";
    case 17: return "main";
    case 20: return "shop";
    case 21: return "wardrobe";
    case 22: return "talk";
    case 30: return "abd";
    case 31: return "cpedia";
    case 40: return "shops2";
    case 50: return "pmobag";
    case 60: return "museum";
    case 62: return "mystery";
    case 64: return "event";
    case 65: return "newday";
    case 70: return "home2";
    case 110: return "pg2";
    case 114: return "art";
    case 115: return "flowers";
    case 130: return "tailor";
    case 140: return "firstboot";
    default: return "?";
    }
}

/// The names the game's machines report (a space would split the line's fields).
inline std::string Tok(const std::string& s) {
    if (s.empty())
        return "-";
    std::string r = s;
    for (char& c : r)
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t')
            c = '_';
    return r;
}

/// The slow side of the line: what the game reports (strings) and the module's claims.
struct Scene {
    std::string stage, player, cam, phone, talk, claims;
    bool operator==(const Scene& o) const {
        return stage == o.stage && player == o.player && cam == o.cam && phone == o.phone && talk == o.talk &&
               claims == o.claims;
    }
};

class Logger {
public:
    /// One tick: true and `line` set when a line is due. Nothing is built unless something changed and the gap is over.
    bool Step(const Inputs& in, const Scene& sc, uint64_t now_ms, std::string& line) {
        if (have_ && in == last_in_ && sc == last_sc_)
            return false;
        if (have_ && now_ms - last_ms_ < MinGapMs)
            return false; // held: the next tick after the gap writes the values it then has
        have_ = true;
        last_in_ = in;
        last_sc_ = sc;
        last_ms_ = now_ms;
        const PgPick p = Decide(in);
        line = "ACNH state pg=" + std::to_string(p.n) + "(" + PgName(p.n) + ") why=" + p.why +
               " stage=" + Tok(sc.stage) + " player=" + Tok(sc.player) + " cam=" + Tok(sc.cam) +
               " phone=" + Tok(sc.phone) + " talk=" + Tok(sc.talk) + " claims=" + Tok(sc.claims) +
               " ready=" + std::to_string(in.ready) + " title=" + std::to_string(in.title) +
               " kwait=" + std::to_string(in.kwait) + " ever=" + std::to_string(in.ever) +
               " font=" + std::to_string(in.font) + " page=" + std::to_string(in.page) +
               " nav=" + std::to_string(in.nav);
        return true;
    }

private:
    bool have_ = false;
    Inputs last_in_;
    Scene last_sc_;
    uint64_t last_ms_ = 0;
};

} // namespace acnh::statelog
