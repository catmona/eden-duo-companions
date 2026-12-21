// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <vector>

namespace acnh::evcard {

template <class Line>
std::string LinesKey(const std::vector<Line>& lines) {
    std::string key;
    for (const Line& c : lines)
        key += "/" + std::to_string(c.icon) + "," + std::to_string(c.form) + "," + std::to_string(c.got) + "," +
               std::to_string(c.all) + (c.pair ? "p" : "") + ":" + c.text + "|" + c.sub;
    return key;
}

inline std::string PanelKey(bool tap) {
    return tap ? "/panel" : "/talk";
}

inline constexpr int PanelInset = 40, PanelSeam = 20;
inline constexpr int PanelTop = 121, PanelGap = 35, PanelFoot = 6;
inline constexpr int PanelPosterFoot = 86, PanelMinArt = 300;
inline constexpr int PanelCloseX = 405, PanelCloseY = 5;
inline constexpr int PanelTextW = 330, PanelTextScale = 5;

inline bool KeepsMoment(bool tap) {
    return !tap;
}

inline int RowHeight(int type, bool panel) {
    if (panel && (type == 1 || type == 2 || type == 4 || type == 8 || type == 9 || type == 10))
        return type == 2 || type == 8 || type == 10 ? 124 : type == 9 ? 116 : 96;
    return type == 2 || type == 8 || type == 10 ? 140 : type == 3 ? 164 : type == 6 || type == 9 ? 124 : 104;
}

struct ClockFace {
    std::string num, unit;
};

inline ClockFace ClockTag(int hour, bool de) {
    const int h = ((hour % 24) + 24) % 24;
    if (de)
        return {std::to_string(h), "Uhr"};
    return {std::to_string(h % 12 == 0 ? 12 : h % 12), h < 12 ? "AM" : "PM"};
}

// WHY: Celeste is out 8 PM-4 AM and listed as coming from 5 AM
inline bool CelesteSoon(int h) {
    return h >= 5 && h < 20;
}

inline bool CelesteListed(int h) {
    return h >= 20 || h < 4 || CelesteSoon(h);
}

inline bool VisitorRows(bool day_visitor, bool listed, bool tap) {
    return day_visitor || (tap && listed);
}

inline bool DotsFit(int all) {
    return all <= 8;
}

}
