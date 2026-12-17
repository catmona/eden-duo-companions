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

inline bool KeepsMoment(bool tap) {
    return !tap;
}

inline int RowHeight(int type, bool panel) {
    if (panel && (type == 1 || type == 2 || type == 4 || type == 8 || type == 9))
        return type == 2 || type == 8 ? 124 : type == 9 ? 116 : 96;
    return type == 2 || type == 8 ? 140 : type == 3 ? 164 : type == 6 || type == 9 ? 124 : 104;
}

inline bool VisitorRows(bool day_visitor, bool listed, bool tap) {
    return day_visitor || (tap && listed);
}

inline bool DotsFit(int all) {
    return all <= 8;
}

}
