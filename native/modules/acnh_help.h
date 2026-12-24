// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <string>

namespace acnh::help {

// WHY: the runtime wraps at the drawn size, where glyph advances round up, so a line measured here stays below 94 % of the label's 860
inline constexpr int Px = 26, Wide = 808, Lines = 7;
inline constexpr int Line = 32, Over = 116, Under = 126, Middle = 540, Top = 300, Room = 480;

struct Text {
    std::string words;
    int lines = 0;
    int height = 0;
};

template <class Width>
Text Fit(const std::string& t, const Width& width, int wide = Wide) {
    Text out;
    std::string line;
    const auto done = [&] {
        out.words += (out.lines++ ? "\n" : "") + line;
        line.clear();
    };
    for (size_t a = 0; a < t.size();) {
        const size_t e = std::min(t.find_first_of(" \n", a), t.size());
        const std::string word = t.substr(a, e - a);
        if (!line.empty() && width(line + " " + word) > wide)
            done();
        if (!line.empty())
            line += " " + word;
        else if (width(word) <= wide)
            line = word;
        else
            // WHY: the runtime breaks a word wider than the label between its characters (mod_ui_text.cpp WrapText)
            for (size_t i = 0; i < word.size();) {
                size_t j = i + 1;
                while (j < word.size() && (static_cast<unsigned char>(word[j]) & 0xc0) == 0x80)
                    ++j;
                const std::string unit = word.substr(i, j - i);
                if (!line.empty() && width(line + unit) > wide)
                    done();
                line += unit;
                i = j;
            }
        if (e < t.size() && t[e] == '\n')
            done();
        a = e + 1;
    }
    if (!line.empty())
        done();
    out.height = Over + std::min(out.lines, Lines) * Line + Under;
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
