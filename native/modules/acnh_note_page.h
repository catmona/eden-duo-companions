// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The notebook page: what is shown of acnh_notebook.h, the keyboard and the motion. No game access, nothing drawn:
// facts note.* for page_note.py. The numbers below are the page's own (canvas 1240 x 1080).
#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "acnh_notebook.h"

namespace acnh::note {

class Page {
public:
    static constexpr int Rows = 10, RowH = 74, TextX = 486, LineMax = 590, TitleMaxPx = 640,
                         ListMax = 232;
    static constexpr int PaperX = 374, PaperW = 844, KbH = 460;
    /// v5 keyboard card (notebook.png): keys 104 x 88 on a 116 x 100 step, the card from 24, 620 to 1216, 1056
    static constexpr int KeyX = 46, KeyY = 644, KeyW = 104, KeyPitch = 116, KeyRowH = 100, WideKey = 160;
    static constexpr int ListRows = 4;                      ///< v5: notes shown in the list card
    static constexpr int Cols = 14, ColW = 54, ColX = 470; ///< the tap grid over the paper (row 0 = the title)
    static constexpr int Keys = 50;                        ///< most keys of one layout

    /// `width`: px of a UTF-8 text at text scale 10; `drawn`: the font has the letter.
    void Use(std::function<int(const std::string&)> width, std::function<bool(char32_t)> drawn);
    void Attach(Notebook& b);                ///< once, before the first call with it (sets its line width)
    void SetLang(int lang);                  ///< the game's language, in the order of Lang
    void SetWords(std::string untitled, std::string full) { untitled_ = std::move(untitled), full_ = std::move(full), dirty_ = true; }
    void Open(Notebook& b, int64_t ms);      ///< the page opens
    void Close(Notebook& b);
    /// note_write (the overview gives way to the notebook), note_list (back to the overview), note_tap, note_hole, note_pick, note_new, note_icon, note_bin, note_key, note_hold, note_fn, note_accent, note_scroll
    bool Do(Notebook& b, std::string_view action, int64_t arg, int64_t ms);
    /// Writes ints and texts; false = nothing changed since the last call.
    bool Facts(Notebook& b, int64_t ms);
    bool Keyboard() const { return kb_; }

    std::vector<std::pair<std::string, int64_t>> ints;
    std::vector<std::pair<std::string, std::string>> texts;

private:
    struct At {
        int x, y, w;
    };
    int Visible() const { return kb_ ? 5 : Rows; }
    int Width(std::string_view utf8, int ts) const;
    std::pair<std::string, std::string> TwoLines(const std::string& t) const; ///< a title of the list, the second line cut with "…"
    void Follow(const Notebook& b);
    void Fresh(Notebook& b);                 ///< v5: the caret on an empty last line, the new note
    std::vector<int> Listed(const Notebook& b) const; ///< v5: the open note's written lines but the one being written          ///< scrolls so that the caret's line is on the screen
    void Limit(const Notebook& b);
    void Board(bool up, int64_t ms);
    void Layout();
    void AutoShift(const Notebook& b);
    bool Type(Notebook& b, char32_t c, int64_t ms);
    char32_t Letter(int slot) const;         ///< what a key types now, 0 = no key
    At Place(int slot) const;                ///< of a letter key
    double BoardY(int64_t ms) const;

    std::function<int(const std::string&)> width_;
    std::function<bool(char32_t)> drawn_;
    std::string untitled_, full_;
    int lang_ = 0;

    int top_ = 0, scroll_dir_ = 0, list_top_ = 0;
    bool ov_ = true;                         ///< v5: the To-dos overview lies over the notebook
    bool kb_ = false, latin_ = false, kata_ = false;
    int signs_ = 0, shift_ = 0;              ///< signs 0 letters, 1, 2; shift 0 off, 1 once, 2 held
    int group_ = 0;                          ///< 0 ten columns, 1 twelve (Russian), 2 kana
    std::u32string rows_[3];
    std::u32string accents_;
    int accent_slot_ = -1;

    int ask_note_ = -1;
    int cross_row_ = -1, cross_note_ = -1;
    bool cross_on_ = false, popping_ = false;
    int press_slot_ = -1, press_fn_ = 0;
    char32_t press_char_ = 0;
    int fresh_ = -1;                         ///< a note card that slides in
    // when each motion began
    int64_t kb_ms_ = -10000, turn_ms_ = -10000, cover_ms_ = -10000, cross_ms_ = -10000, pop_ms_ = -10000, press_ms_ = -10000,
            fn_ms_ = -10000, scroll_ms_ = -10000, ask_ms_ = -10000, icon_ms_ = -10000, fresh_ms_ = -10000, accent_ms_ = -10000,
            blink_ms_ = 0;
    int64_t until_ = 0;                      ///< something moves until then
    bool dirty_ = true, caret_shown_ = false;
    void Moves(int64_t ms, int64_t span) { until_ = std::max(until_, ms + span), dirty_ = true; }
};

} // namespace acnh::note
