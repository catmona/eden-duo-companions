// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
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
// WHY: CalendarEventParam NormalLive: K.K. sits in the plaza from 5 AM to midnight; no text of the game names Celeste's hours (8 PM to 4 AM in every account), so the page says tonight and no hour
constexpr Stay VisitorStay(std::string_view who) {
    if (who.starts_with("tkk"))
        return {5, 0};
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

/// Drop by's faces from three in a row on: their middles, cols in the first row, the rest under it. The step is the
/// widest that keeps names and plates apart and both rows in the card's room, up to 92 px, else each row takes its
/// own; a row whose outer names differ stands with the same space to both edges. A plate may stand 4 px further out than a name.
struct Seat {
    int name = 0, plate = 0;
    double Half() const { return std::max({70, name, plate - 8}) / 2.0; }
};
inline std::vector<long> Seats(const std::vector<Seat>& all, int cols, int mid, int room) {
    const int nd = static_cast<int>(all.size());
    const auto at = [&](int j) -> const Seat& { return all[static_cast<size_t>(j)]; };
    std::vector<long> x(all.size());
    const auto need = [&](int first, int end) {
        int step = 76;
        for (int j = first + 1; j < end; ++j) {
            const Seat &a = at(j - 1), &b = at(j);
            step = std::max({step, (a.name + b.name + 1) / 2 + 4, (std::max(70, a.plate) + std::max(70, b.plate) + 1) / 2 + 4});
        }
        return step;
    };
    const auto lay = [&](int first, int end, int step, bool middle) {
        const double l = at(first).Half(), r = at(end - 1).Half(), run = step * (end - 1 - first);
        if ((middle ? std::max(l, r) * 2 : l + r) + run > room)
            return false;
        const long from = std::lround(mid - run / 2 + (std::max(l, r) * 2 + run <= room ? 0 : (l - r) / 2));
        for (int j = first; j < end; ++j)
            x[static_cast<size_t>(j)] = from + step * (j - first);
        return true;
    };
    const int both = std::max(need(0, cols), need(cols, nd));
    for (const bool middle : {true, false})
        for (int step = 92; step >= both; --step)
            if (lay(0, cols, step, middle) && (cols == nd || lay(cols, nd, step, middle)))
                return x;
    for (int first = 0; first < nd; first += cols) {
        const int end = std::min(first + cols, nd);
        if (lay(first, end, need(first, end), false))
            continue;
        double sum = 0;
        for (int j = first; j < end; ++j)
            sum += at(j).Half() * 2;
        const double air = end - first > 1 ? std::clamp((room - sum) / (end - first - 1), 0.0, 8.0) : 0;
        double from = mid - (sum + air * (end - first - 1)) / 2;
        for (int j = first; j < end; ++j) {
            x[static_cast<size_t>(j)] = std::lround(from + at(j).Half());
            from += at(j).Half() * 2 + air;
        }
    }
    return x;
}

/// Home's tile is one of four, 97 px apart; its name is centred under the face. Room is the widest name that keeps
/// clear of the card's edge there; with a wider one all four names of the row take a smaller step.
constexpr int TileStep = 97, TileRoom = 100, TileGap = 5;
constexpr int TileScale(int name_w) {
    return name_w <= TileRoom ? 1000 : name_w <= 110 ? 870 : 800;
}
constexpr bool TileClear(int name_w, int left_w) {
    return TileStep - (name_w + left_w + 1) * TileScale(name_w) / 2000 >= TileGap;
}

}
