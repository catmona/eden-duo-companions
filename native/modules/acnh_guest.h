// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "acnh_visit.h"

namespace acnh::guest {

enum class When { Later, Here, Gone };

/// The clock hours a character walks the island in; from == to is the whole day. The game's day turns at 5 AM.
struct Stay {
    int from = 5, to = 5;
    constexpr When At(int h) const {
        const int at = (h + 19) % 24, a = (from + 19) % 24, b = (to + 19) % 24;
        return from == to ? When::Here : at < a ? When::Later : at < (b ? b : 24) ? When::Here : When::Gone;
    }
};

/// A character an event of the game's calendar brings. event is the row's LabelLong in CalendarEventParam, who
/// the character's key in String/Npc/STR_SNpcName.
struct Host {
    std::string_view event, who;
    Stay stay;
};
// WHY: the fishing and bug tourney's host stands in the plaza from 5 AM to 8 PM; Jack and the fireworks come at the event's own hours in CalendarEventParam (17-0, 19-0)
inline constexpr Host Hosts[] = {
    {"XmasEve", "rei"},
    {"Halloween", "pkn", {17, 0}},
    {"HarvestFestival", "tuk"},
    {"Carnival", "pck"},
    {"Easter", "pyn"},
    {"FishingConventionSpring", "bey", {5, 20}},
    {"FishingConventionSummer", "bey", {5, 20}},
    {"FishingConventionAutumn", "bey", {5, 20}},
    {"FishingConventionWinter", "bey", {5, 20}},
    {"InsectConvention1", "chy", {5, 20}},
    {"InsectConvention2", "chy", {5, 20}},
    {"InsectConvention3", "chy", {5, 20}},
    {"InsectConvention4", "chy", {5, 20}},
    {"Fireworks1", "fox", {19, 0}},
    {"Fireworks2", "fox", {19, 0}},
    {"Fireworks3", "fox", {19, 0}},
    {"Fireworks4", "fox", {19, 0}},
    {"Fireworks5", "fox", {19, 0}},
};

/// The hours of a visitor the game names itself (TodayVisitor and the special visitors).
// WHY: no text of the game names Celeste's hours; from 8 PM to 4 AM she is out in every account of them
constexpr Stay VisitorStay(std::string_view who) {
    if (who.starts_with("tkk"))
        return {18, 0};
    if (who.starts_with("ows"))
        return {20, 4};
    const visit::Stay s = visit::Of(who);
    return s.from >= 0 && s.until >= 0 ? Stay{s.from, s.until} : Stay{};
}

struct Guest {
    std::string who;
    Stay stay;
    bool done = false;
};

/// The guest one place can show at hour h: the first who is there and not done, else the first who is there; -1 = nobody.
inline int Pick(const std::vector<Guest>& all, int h) {
    int done = -1;
    for (size_t i = 0; i < all.size(); ++i) {
        if (all[i].stay.At(h) != When::Here)
            continue;
        if (!all[i].done)
            return static_cast<int>(i);
        if (done < 0)
            done = static_cast<int>(i);
    }
    return done;
}

/// The day's list at hour h: who has left and was not met is off it. Past room places the ones still to do come first
/// and the last place says how many more there are.
struct Listed {
    std::vector<Guest> show;
    int more = 0, all = 0, done = 0;
};
inline Listed List(std::vector<Guest> all, int h, size_t room) {
    std::erase_if(all, [&](const Guest& g) { return !g.done && g.stay.At(h) == When::Gone; });
    Listed l;
    l.all = static_cast<int>(all.size());
    l.done = static_cast<int>(std::count_if(all.begin(), all.end(), [](const Guest& g) { return g.done; }));
    if (all.size() > room) {
        std::stable_partition(all.begin(), all.end(), [](const Guest& g) { return !g.done; });
        l.more = l.all - static_cast<int>(room) + 1;
        all.resize(room);
    }
    l.show = std::move(all);
    return l;
}

/// Home's tile is one of four, 97 px apart; its name is centred under the face. Room is the widest name that keeps
/// clear of the card's edge there; with a wider one all four names of the row take the smaller step.
constexpr int TileStep = 97, TileRoom = 100, TileGap = 5, TileSmall = 870;
constexpr int TileScale(int name_w) {
    return name_w > TileRoom ? TileSmall : 1000;
}
constexpr bool TileClear(int name_w, int left_w) {
    return TileStep - (name_w + left_w + 1) * TileScale(name_w) / 2000 >= TileGap;
}

}
