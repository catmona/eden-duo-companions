// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <string_view>

namespace acnh::museum {

// WHY: the three StatusParam tables also hold junk, bait, petals and the Pearl; only what the museum takes has a tank as its ItemParam ResName
constexpr bool Takes(int kind, std::string_view res) {
    constexpr std::array<std::string_view, 3> tank{"FtrInsect", "FtrFish", "FtrDiveFish"};
    return kind >= 0 && kind < 3 && res.starts_with(tank[static_cast<size_t>(kind)]);
}

/// Museum.MuseumLevel (0 no tent, 1 the tent, 2 to 4 the building and its wings, -1 not read) with
/// Land.EventFlag MuseumConstruction1 to 3
constexpr bool Works(int level, int c1, int c2, int c3) {
    // WHY: renovation 0x2a5a970: stage 2 && MuseumConstruction1 >= 1, 3 && MuseumConstruction2 >= 1, 4 && MuseumConstruction3 > 0
    return (level == 2 && c1 >= 1) || (level == 3 && c2 >= 1) || (level == 4 && c3 > 0);
}

/// who takes a find today; Shut = builders are in the museum
enum class Desk { Unread, Nook, Tent, Shut, Open };

constexpr Desk DeskOf(int level, int c1, int c2, int c3) {
    return level < 0 ? Desk::Unread : level == 0 ? Desk::Nook : level == 1 ? Desk::Tent
           : Works(level, c1, c2, c3) ? Desk::Shut : Desk::Open;
}

struct Words {
    const char *band, *bring, *lack, *wants, *give, *where, *face;
};

constexpr Words Say(Desk d, bool de) {
    switch (d) {
    case Desk::Nook:
        return de ? Words{"Noch nicht gespendet - bring es zu Tom Nook", "Bring es Tom Nook", "Noch nicht gespendet",
                          "Tom Nook sammelt es für Eugen", "Gib es Tom Nook", "Er sammelt für das Museum", "rco"}
                  : Words{"Not donated yet - bring it to Tom Nook", "Bring it to Tom Nook to donate", "Not donated yet",
                          "Tom Nook collects it for Blathers", "Give it to Tom Nook", "He collects for the museum", "rco"};
    case Desk::Shut:
        return de ? Words{"Noch nicht gespendet - Museum gerade zu", "Das Museum ist gerade zu", "Noch nicht gespendet",
                          "Behalte es - Museum gerade zu", "Behalte es für Eugen", "Das Museum ist gerade zu", "owl"}
                  : Words{"Not donated yet - museum closed for now", "The museum is closed for now", "Not donated yet",
                          "Keep it - museum closed for now", "Keep it for Blathers", "The museum is closed for now", "owl"};
    case Desk::Tent:
        return de ? Words{"Noch nicht gespendet - bring es zu Eugen", "Bring es Eugen in sein Zelt", "Eugen braucht es noch",
                          "Eugen braucht es noch", "Gib es Eugen", "Spende es in seinem Zelt", "owl"}
                  : Words{"Not donated yet - bring it to Blathers", "Bring it to Blathers to donate", "Blathers still needs it",
                          "Blathers still wants this one", "Give it to Blathers", "Donate it in his tent", "owl"};
    case Desk::Open:
        return de ? Words{"Noch nicht gespendet - bring es zu Eugen", "Bring es Eugen ins Museum", "Eugen braucht es noch",
                          "Eugen braucht es noch", "Gib es Eugen", "Spende es im Museum", "owl"}
                  : Words{"Not donated yet - bring it to Blathers", "Bring it to Blathers to donate", "Blathers still needs it",
                          "Blathers still wants this one", "Give it to Blathers", "Donate it at the museum", "owl"};
    default:
        return de ? Words{"Noch nicht gespendet", "Noch nicht gespendet", "Noch nicht gespendet", "Noch nicht gespendet", "", "", "owl"}
                  : Words{"Not donated yet", "Not donated yet", "Not donated yet", "Not donated yet", "", "", "owl"};
    }
}

} // namespace acnh::museum
