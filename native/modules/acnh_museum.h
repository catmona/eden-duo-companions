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

/// who takes a find today; Site = the first building goes up, Shut = builders are in the museum, Keep = nobody yet, Blathers later
enum class Desk { Unread, Nook, Tent, Site, Shut, Open, Keep };

constexpr Desk DeskOf(int level, int c1, int c2, int c3) {
    const int flag = level == 1 || level == 2 ? c1 : level == 3 ? c2 : level == 4 ? c3 : 0;
    if (level < 0 || flag < 0)
        return Desk::Unread;
    if (level < 2)
        return level == 0 ? Desk::Nook : flag > 0 ? Desk::Site : Desk::Tent;
    return !Works(level, c1, c2, c3) ? Desk::Open : level == 2 ? Desk::Site : Desk::Shut;
}

enum class Find { Bug, Fish, Sea, Fossil, Art };

// WHY: SP_rco_04_DonationReward 015_04 (Tom Nook has "five outstanding specimens" and Blathers comes), SP_owl_22_Museum_RenualQuest 204 (no art in the tent), SP_owl_01_MuseumTent 191 and 192 (once he has his 15 he takes nothing more)
inline constexpr int NookTakes = 5, TentTakes = 15;

/// An item's kind (ItemParam ItemKind) as what the museum has a wing for: the place in `kinds` (Insect, Fish, DiveFish, Fossil, Picture, Sculpture).
constexpr Find FindOf(size_t kind) {
    return static_cast<Find>(kind < 4 ? kind : 4);
}

/// The same for one kind of find, with what the museum has already (-1 not read). Unread = the game says nothing sure.
constexpr Desk DeskFor(Desk d, Find f, int level, int given) {
    if (d == Desk::Nook)
        return f == Find::Fossil || f == Find::Art || given >= NookTakes ? Desk::Keep : f == Find::Sea || given < 0 ? Desk::Unread : d;
    if (d == Desk::Tent)
        return f == Find::Art ? Desk::Keep : given < 0 || given >= TentTakes ? Desk::Unread : d;
    return d == Desk::Open && f == Find::Art && level < 3 ? Desk::Unread : d;
}

struct Words {
    const char *band, *bring, *lack, *wants, *give, *where, *face;
};

constexpr Words Say(Desk d, bool de) {
    switch (d) {
    case Desk::Nook:
        return de ? Words{"Nicht gespendet - bring es Tom Nook", "Bring es Tom Nook", "Noch nicht gespendet",
                          "Tom Nook sammelt es für Eugen", "Gib es Tom Nook", "Er sammelt für das Museum", "rco"}
                  : Words{"Not donated - bring it to Tom Nook", "Bring it to Tom Nook to donate", "Not donated yet",
                          "Tom Nook collects it for Blathers", "Give it to Tom Nook", "He collects for the museum", "rco"};
    case Desk::Keep:
        return de ? Words{"Nicht gespendet - für Eugen behalten", "Behalte es für Eugen", "Noch nicht gespendet", "Behalte es für Eugen", "", "", "owl"}
                  : Words{"Not donated yet - keep it for Blathers", "Keep it for Blathers", "Not donated yet", "Keep it for Blathers", "", "", "owl"};
    case Desk::Site:
        return de ? Words{"Nicht gespendet - für Eugen behalten", "Behalte es für Eugen", "Noch nicht gespendet", "Behalte es für Eugen",
                          "Gib es Eugen später", "Das Museum wird gebaut", "owl"}
                  : Words{"Not donated yet - keep it for Blathers", "Keep it for Blathers", "Not donated yet", "Keep it for Blathers",
                          "Give it to Blathers later", "The museum is being built", "owl"};
    case Desk::Shut:
        return de ? Words{"Nicht gespendet - Museum gerade zu", "Das Museum ist gerade zu", "Noch nicht gespendet",
                          "Behalte es - Museum gerade zu", "Gib es Eugen später", "Das Museum ist gerade zu", "owl"}
                  : Words{"Not donated yet - museum is closed", "The museum is closed for now", "Not donated yet",
                          "Keep it - museum closed for now", "Give it to Blathers later", "The museum is closed for now", "owl"};
    case Desk::Tent:
        return de ? Words{"Nicht gespendet - bring es zu Eugen", "Bring es Eugen in sein Zelt", "Eugen braucht es noch",
                          "Eugen braucht es noch", "Gib es Eugen", "Spende es in seinem Zelt", "owl"}
                  : Words{"Not donated yet - bring it to Blathers", "Bring it to Blathers to donate", "Blathers still needs it",
                          "Blathers still wants this one", "Give it to Blathers", "Donate it in his tent", "owl"};
    case Desk::Open:
        return de ? Words{"Nicht gespendet - bring es zu Eugen", "Bring es Eugen ins Museum", "Eugen braucht es noch",
                          "Eugen braucht es noch", "Gib es Eugen", "Spende es im Museum", "owl"}
                  : Words{"Not donated yet - bring it to Blathers", "Bring it to Blathers to donate", "Blathers still needs it",
                          "Blathers still wants this one", "Give it to Blathers", "Donate it at the museum", "owl"};
    default:
        return de ? Words{"Noch nicht gespendet", "Noch nicht gespendet", "Noch nicht gespendet", "Noch nicht gespendet", "", "", "owl"}
                  : Words{"Not donated yet", "Not donated yet", "Not donated yet", "Not donated yet", "", "", "owl"};
    }
}

/// The words for a find that is given already: on the card of a catch, on the critter's card, in Pockets, at the drop-off box, and whose face stands there.
struct Has {
    const char *catch_band, *card, *bag, *box, *face;
};

constexpr Has Given(Desk d, bool de) {
    if (d == Desk::Open || d == Desk::Shut)
        return de ? Has{"Schon im Museum", "Schon im Museum", "Im Museum ausgestellt", "Eugen hat es schon", "owl"}
                  : Has{"Already in the museum", "In the museum", "Donated to the museum", "Blathers has this one", "owl"};
    const char* const given = de ? "Schon gespendet" : "Already donated";
    return {given, given, given, d == Desk::Nook ? (de ? "Tom Nook hat es schon" : "Tom Nook has this one") : d == Desk::Unread ? given : de ? "Eugen hat es schon" : "Blathers has this one",
            d == Desk::Nook ? "rco" : "owl"};
}

} // namespace acnh::museum
