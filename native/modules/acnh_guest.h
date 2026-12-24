// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace acnh::guest {

/// The clock hours a character walks the island in; from == to is the whole day. The game's day turns at 5 AM.
struct Stay {
    int from = 5, to = 5;
    constexpr bool Now(int h) const {
        const int at = (h + 19) % 24, a = (from + 19) % 24, b = (to + 19) % 24;
        return from == to || (at >= a && at < (b ? b : 24));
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
constexpr Stay VisitorStay(std::string_view who) {
    if (who.starts_with("boc"))
        return {5, 12};
    if (who.starts_with("tkk"))
        return {18, 0};
    if (who.starts_with("ows"))
        return {20, 4};
    if (who.starts_with("gst"))
        return {19, 5};
    return {};
}

struct Guest {
    std::string who;
    Stay stay;
    bool done = false;
};

/// The guest one place can show at hour h: the first who is there and not done, else the first who is done; -1 = nobody.
inline int Pick(const std::vector<Guest>& all, int h) {
    int done = -1;
    for (size_t i = 0; i < all.size(); ++i) {
        if (!all[i].done && all[i].stay.Now(h))
            return static_cast<int>(i);
        if (all[i].done && done < 0)
            done = static_cast<int>(i);
    }
    return done;
}

/// Home's tile is one of four, 97 px apart; its name is centred under the face. Room is the widest name that keeps
/// clear of the card's edge there; a wider one moves the tile left by the rest.
constexpr int TileStep = 97, TileRoom = 100, TileGap = 5;
constexpr int TileShift(int name_w) {
    return name_w > TileRoom ? (name_w - TileRoom + 1) / 2 : 0;
}
constexpr bool TileClear(int name_w, int left_w) {
    return TileStep - TileShift(name_w) - (name_w + left_w + 1) / 2 >= TileGap;
}

}
