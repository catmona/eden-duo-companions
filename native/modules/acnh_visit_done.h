// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <iterator>
#include <string_view>

namespace acnh::visit {

struct Deed {
    std::string_view who;
    const char* flags[3];
};

inline constexpr Deed Deeds[] = {
    {"fox", {"FoxBuyTodayFlag"}},
    {"cml", {"RollanBuyLargeCount", "RollanBuyMediumCount", "RollanBuySmallCount"}},
    {"skk", {"SkkTalkTodayFlag", "SkkPurchaseToday"}},
    {"tkk", {"TkkTalkToday"}},
    {"gst", {"GstQuestClearFlag"}},
    {"gulB", {"GulBQuestFinishFlag", "GulBAnotherPlayerClearFlag"}},
    {"gul", {"JohnnyQuestFinishFlag", "JohnnyAnotherPlayerClearFlag"}},
};

constexpr bool Has(std::string_view who) {
    for (const Deed& d : Deeds)
        if (who.starts_with(d.who))
            return true;
    return false;
}

template <class Flag>
bool Done(std::string_view who, const Flag& flag) {
    for (const Deed& d : Deeds)
        if (who.starts_with(d.who)) {
            for (const char* f : d.flags)
                if (f && flag(f) > 0)
                    return true;
            return false;
        }
    return false;
}

template <class Flag>
unsigned Mask(const Flag& flag) {
    unsigned m = 0;
    for (size_t k = 0; k < std::size(Deeds); ++k)
        m |= Done(Deeds[k].who, flag) ? 1u << k : 0;
    return m;
}

}
