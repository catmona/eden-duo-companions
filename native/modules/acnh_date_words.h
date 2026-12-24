// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>

#include "acnh_lang.h"

namespace acnh::dates {

inline constexpr const char* MonthEn[] = {"Jan.", "Feb.", "Mar.", "Apr.", "May", "June", "July", "Aug.", "Sept.", "Oct.", "Nov.", "Dec."};

template <class Msg>
std::string Month(Lang l, const Msg& msg, int m) {
    m = std::clamp(m, 1, 12);
    if (l == Lang::JPja)
        return std::to_string(m) + "月";
    char lab[16];
    std::snprintf(lab, sizeof lab, "%04d", 200 + m);
    return msg("LayoutMsg/MenuBookDetail", lab, MonthEn[m - 1]);
}

template <class Msg>
std::string Day(Lang l, const Msg& msg, int m, int d) {
    std::string mon = Month(l, msg, m);
    if (l == Lang::JPja)
        return mon + std::to_string(d) + "日";
    if (l == Lang::USfr || l == Lang::EUfr) {
        // WHY: the game writes its French month alone ("Déc."); inside a date it is lower case
        if (!mon.empty())
            mon[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(mon[0])));
        return std::to_string(d) + (d == 1 ? "er " : " ") + mon;
    }
    return l == Lang::EUde ? std::to_string(d) + ". " + mon : mon + " " + std::to_string(d);
}

}
