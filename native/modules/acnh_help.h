// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <string>

namespace acnh::help {

/// 94 % of the label's wrap of 860 (NameFits), so the runtime never wraps a line again.
inline constexpr int Px = 26, Wide = 808, Line = 32, Over = 116, Under = 126, Middle = 540, Top = 300, Room = 480;

struct Text {
    std::string words;
    int lines = 0;
    int height = 0;
};

template <class Width>
Text Fit(const std::string& t, const Width& width, int wide = Wide) {
    Text out;
    std::string line;
    for (size_t a = 0; a < t.size();) {
        const size_t e = std::min(t.find(' ', a), t.size());
        const std::string word = t.substr(a, e - a);
        a = e + 1;
        if (!line.empty() && width(line + " " + word) > wide) {
            out.words += line + "\n";
            ++out.lines;
            line.clear();
        }
        line += (line.empty() ? "" : " ") + word;
    }
    out.words += line;
    out.lines += !line.empty();
    out.height = Over + out.lines * Line + Under;
    return out;
}

template <class Out, class Width>
void Put(Out& o, const std::string& id, const std::string& t, const Width& width) {
    const Text f = Fit(t, width);
    const std::string p = "help." + id + ".";
    o.T(p + "t", f.words);
    o.T(p + "k", "module:acnh/ui/paper/sheet?w=940&seam=1&h=" + std::to_string(f.height) + "&ch=" + std::to_string(Room));
    o.I(p + "dy", Middle - f.height / 2 - Top);
    o.I(p + "by", Middle - f.height / 2 - Top + f.height);
}

}
