// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_note_page.h"

#include <algorithm>
#include <cmath>

namespace acnh::note {

namespace {

constexpr int TurnMs = 320, CoverMs = 420, CrossMs = 220, PopMs = 140, PressMs = 150, BoardMs = 220, ScrollMs = 140, AskMs = 5000,
              BlinkMs = 530;
// the languages, in the order of Lang (acnh_lang.h)
enum { USen, USes, USfr, EUen, EUde, EUes, EUfr, EUit, EUnl, EUru, JPja, KRko, CNzh, TWzh };

const char* const Icons[IconCount] = {"ui/icon/bell",  "icon/menu/Leaf",   "ui/icon/turnip",    "icon/menu/StarPiece",
                                         "ui/icon/daisy", "icon/menu/Fossil", "icon/menu/Present", "icon/menu/BookRecipe"};

double Out3(double t) { // ease out
    t = std::clamp(t, 0.0, 1.0);
    return 1 - std::pow(1 - t, 3);
}
double InOut(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3 - 2 * t);
}
double Pop(double t) { // from 0 over 1 and back to 1
    t = std::clamp(t, 0.0, 1.0);
    return 1 + 2.7 * std::pow(t - 1, 3) + 1.7 * std::pow(t - 1, 2);
}

/// The UTF-8 text cut after `n` characters.
size_t Cut(const std::string& s, int n) {
    size_t i = 0;
    for (; i < s.size() && n > 0; --n)
        for (++i; i < s.size() && (static_cast<uint8_t>(s[i]) & 0xC0) == 0x80;)
            ++i;
    return i;
}
int Chars(const std::string& s) {
    return static_cast<int>(std::count_if(s.begin(), s.end(), [](char c) { return (static_cast<uint8_t>(c) & 0xC0) != 0x80; }));
}
char32_t Upper(char32_t c) {
    if (c == U'ß' || c == U'÷' || c == U'ÿ')
        return c;
    if ((c >= U'a' && c <= U'z') || (c >= 0xE0 && c <= 0xFE) || (c >= U'а' && c <= U'я'))
        return c - 32;
    if (c >= 0x450 && c <= 0x45F)
        return c - 80;
    if (c == U'œ')
        return U'Œ';
    const std::u32string_view pairs = U"ㅂㅃㅈㅉㄷㄸㄱㄲㅅㅆㅐㅒㅔㅖ";
    for (size_t i = 0; i < pairs.size(); i += 2)
        if (pairs[i] == c)
            return pairs[i + 1];
    return c;
}

// the kana board: ten columns, five rows, read row by row
constexpr std::u32string_view Hira = U"あかさたなはまやらわいきしちにひみ、りをうくすつぬふむゆるんえけせてねへめ。れーおこそとのほもよろ？";
constexpr std::u32string_view Kata = U"アカサタナハマヤラワイキシチニヒミ、リヲウクスツヌフムユルンエケセテネヘメ。レーオコソトノホモヨロ？";
static_assert(Hira.size() == 50 && Kata.size() == 50);

} // namespace

void Page::Use(std::function<int(const std::string&)> width, std::function<bool(char32_t)> drawn) {
    width_ = std::move(width), drawn_ = std::move(drawn);
}

void Page::Attach(Notebook& b) { // 6 % to spare: the app's letters are a little wider than measured
    b.SetMeasure([this](std::u32string_view t) { return Width(Notebook::ToUtf8(t), 6) * 106 / 100; }, LineMax);
}

int Page::Width(std::string_view utf8, int ts) const {
    return utf8.empty() || !width_ ? 0 : width_(std::string{utf8}) * ts / 10;
}

std::pair<std::string, std::string> Page::TwoLines(const std::string& t) const {
    const auto fits = [&](const std::string& s) { return Width(s, 5) * 106 / 100 <= ListMax; };
    const auto most = [&](const std::string& s, const char* end) { // the bytes of `s` that fit with `end` behind them
        int n = Chars(s);
        while (n > 1 && !fits(s.substr(0, Cut(s, n)) + end))
            --n;
        return Cut(s, n);
    };
    if (fits(t))
        return {t, ""};
    size_t cut = most(t, "");
    std::string one, two;
    if (const size_t sp = t.rfind(' ', cut); sp != std::string::npos && sp > 0) {
        one = t.substr(0, sp), two = t.substr(sp + 1);
    } else { // one long word; letters are parted with a hyphen, kana, Hangul and signs without
        const bool letters = static_cast<uint8_t>(t[0]) < 0xE0;
        cut = most(t, letters ? "-" : "");
        if (letters && Chars(t.substr(cut)) < 4) // no single letter on the second line
            cut = Cut(t, Chars(t) - 4);
        while (letters && cut > 3 && (t[cut] == 'h' || t[cut] == 'k' || t[cut] == 'c') && (t[cut - 1] == 'c' || t[cut - 1] == 's'))
            --cut; // "sch", "ch" and "ck" stay whole
        one = t.substr(0, cut) + (letters ? "-" : ""), two = t.substr(cut);
    }
    if (!fits(two))
        two = two.substr(0, most(two, "…")) + "…";
    return {one, two};
}

void Page::SetLang(int lang) {
    if (lang < 0 || lang == lang_)
        return;
    lang_ = lang;
    latin_ = kata_ = false;
    signs_ = shift_ = 0;
    Layout();
    dirty_ = true;
}

void Page::Layout() {
    group_ = 0;
    if (signs_) {
        rows_[0] = signs_ == 1 ? U"1234567890" : U"[]{}<>~^_|";
        rows_[1] = signs_ == 1 ? U"-/:;()&@\"#" : U"€$£¥§°+=\\`";
        rows_[2] = signs_ == 1 ? U"!?'+*=%" : U"¿¡«»„“”";
        return;
    }
    if (lang_ == JPja && !latin_) {
        group_ = 2;
        return;
    }
    if (lang_ == EUru && !latin_) {
        group_ = 1;
        rows_[0] = U"йцукенгшщзхъ", rows_[1] = U"фывапролджэ", rows_[2] = U"ячсмитьбю";
        return;
    }
    if (lang_ == KRko && !latin_) {
        rows_[0] = U"ㅂㅈㄷㄱㅅㅛㅕㅑㅐㅔ", rows_[1] = U"ㅁㄴㅇㄹㅎㅗㅓㅏㅣ", rows_[2] = U"ㅋㅌㅊㅍㅠㅜㅡ";
        return;
    }
    rows_[0] = U"qwertyuiop", rows_[1] = U"asdfghjkl", rows_[2] = U"zxcvbnm";
    if (lang_ == EUde)
        rows_[0][5] = U'z', rows_[2][0] = U'y';
    else if (lang_ == EUfr)
        rows_[0] = U"azertyuiop", rows_[1] = U"qsdfghjklm", rows_[2] = U"wxcvbn'";
    else if (lang_ == USes || lang_ == EUes)
        rows_[1] += U'ñ';
}

char32_t Page::Letter(int slot) const {
    char32_t c = 0;
    if (slot < 0)
        return 0;
    if (group_ == 2) {
        c = slot < Keys ? (kata_ ? Kata : Hira)[static_cast<size_t>(slot)] : 0;
        if (c == U'？' && drawn_ && !drawn_(c))
            c = U'?';
    } else {
        const int wide = group_ == 1 ? 12 : 10, row = slot / wide, i = slot % wide;
        if (row > 2 || i >= static_cast<int>(rows_[row].size()))
            return 0;
        c = rows_[row][static_cast<size_t>(i)];
        if (shift_ && !signs_)
            c = Upper(c);
    }
    return c && Notebook::Accepts(c) && (!drawn_ || drawn_(c)) ? c : 0;
}

Page::At Page::Place(int slot) const {
    // v5 (notebook.png): every key inside the keyboard card; row 2 starts after the wide shift key
    if (group_ == 2)
        return {KeyX + KeyPitch * (slot % 10), KeyY + 78 * (slot / 10), KeyW};
    const int wide = group_ == 1 ? 12 : 10, pitch = group_ == 1 ? 96 : KeyPitch, w = pitch - 12, row = slot / wide, i = slot % wide;
    const int n = static_cast<int>(rows_[row].size()), x0 = row == 2 ? KeyX + WideKey + 14 : KeyX + (wide - n) * pitch / 2;
    return {x0 + pitch * i, KeyY + KeyRowH * row, w};
}

double Page::BoardY(int64_t ms) const {
    const double t = Out3(static_cast<double>(ms - kb_ms_) / BoardMs);
    return kb_ ? KbH * (1 - t) : KbH * t;
}

void Page::Board(bool up, int64_t ms) {
    if (up == kb_)
        return;
    kb_ = up;
    kb_ms_ = ms;
    accent_slot_ = -1;
    Moves(ms, BoardMs);
}

void Page::Limit(const Notebook& b) {
    const int n = b.Open() >= 0 ? b.LineCount(b.Open()) : 0;
    top_ = std::clamp(top_, 0, std::max(0, n - Visible() + (n < LinesMax && !kb_ ? 1 : 0)));
    if (n <= Visible())
        top_ = 0;
}

void Page::Follow(const Notebook& b) {
    const int line = b.GetCaret().line;
    if (line >= 0 && line < top_)
        top_ = line;
    else if (line >= top_ + Visible())
        top_ = line - Visible() + 1;
    Limit(b);
}

void Page::Fresh(Notebook& b) {
    if (b.Open() < 0 && !(b.Count() > 0 ? b.OpenNote(0) : b.New()))
        return;
    const int last = b.LineCount(b.Open()) - 1;
    b.SetCaret(last, 1 << 20);
    if (last < 0 || !b.LineText(b.Open(), last).empty())
        b.Key(Kind::Enter);
}

std::vector<int> Page::Listed(const Notebook& b) const {
    std::vector<int> out;
    const int open = b.Open(), at = ov_ ? -2 : b.GetCaret().line;
    for (int line = 0; open >= 0 && line < b.LineCount(open); ++line)
        if (line != at && !b.LineText(open, line).empty())
            out.push_back(line);
    return out;
}

void Page::AutoShift(const Notebook& b) { // a capital where a line or the title begins; Korean shift means other letters
    if (shift_ == 2 || signs_ || group_ == 2 || (lang_ == KRko && !latin_))
        return;
    shift_ = b.BeforeCaret().empty() ? 1 : 0;
}

void Page::Open(Notebook& b, int64_t ms) {
    // an empty notebook stays empty: one "New note" pill and a bare sheet, the first note is made by that pill
    if (b.Open() < 0 && b.Count() > 0)
        b.OpenNote(0);
    ov_ = true;
    kb_ = false, signs_ = 0, shift_ = 0, latin_ = false, accent_slot_ = -1, ask_note_ = -1, top_ = 0, fresh_ = -1;
    kb_ms_ = turn_ms_ = cross_ms_ = pop_ms_ = press_ms_ = fn_ms_ = scroll_ms_ = -10000;
    cover_ms_ = ms + 190; // while the page grows out of its door the book is still shut
    Layout();
    Moves(ms, 190 + CoverMs);
}

void Page::Close(Notebook& b) {
    b.Flush();
    kb_ = false;
    kb_ms_ = -10000;
    dirty_ = true;
}

bool Page::Type(Notebook& b, char32_t c, int64_t ms) {
    const Caret before = b.GetCaret();
    if (before.line < 0 && Width(b.BeforeCaret() + Notebook::ToUtf8(std::u32string_view{&c, 1}) + b.AfterCaret(), 7) * 106 / 100 > TitleMaxPx)
        return false;
    if (!b.Key(Kind::Letter, c))
        return false;
    popping_ = true;
    pop_ms_ = ms;
    blink_ms_ = ms;
    if (shift_ == 1)
        shift_ = 0;
    Follow(b);
    Moves(ms, PopMs);
    return true;
}

bool Page::Do(Notebook& b, std::string_view n, int64_t v, int64_t ms) {
    if (n == "note_write" || n == "note_list") {
        const bool ov = n == "note_list";
        if (ov == ov_)
            return false;
        ov_ = ov;
        if (ov)
            kb_ = false, kb_ms_ = -10000;
        if (!ov && b.Ready() && b.Open() < 0 && b.Count() > 0)
            b.OpenNote(v >= 0 && v < b.Count() ? static_cast<int>(v) : 0);
        else if (!ov && b.Ready() && v >= 0 && v < b.Count() && v != b.Open())
            b.OpenNote(static_cast<int>(v));
        if (!ov && b.Ready()) { // v5: straight to a new note, the keyboard up
            Fresh(b);
            list_top_ = 0, popping_ = false, blink_ms_ = ms;
            Board(true, ms);
            signs_ = 0, Layout();
            shift_ = 0, AutoShift(b);
        }
        Moves(ms, 200);
        return true;
    }
    if (!b.Ready())
        return false;
    const int open = b.Open();
    dirty_ = true;
    if (n != "note_accent" && n != "note_hold")
        accent_slot_ = -1;
    const auto changed = [&] { // another note lies open
        turn_ms_ = ms, top_ = 0, ask_note_ = -1, popping_ = false, cross_row_ = -1, blink_ms_ = ms;
        Moves(ms, TurnMs);
    };
    if (n == "note_pick") {
        if (v < 0 || v >= b.Count())
            return false;
        if (v == open) {
            b.NextIcon();
            icon_ms_ = ms;
            Moves(ms, 200);
            return true;
        }
        b.OpenNote(static_cast<int>(v));
        Board(false, ms);
        changed();
        return true;
    }
    if (n == "note_new") {
        if (!b.New())
            return false;
        fresh_ = b.Open(), fresh_ms_ = ms;
        changed();
        Board(true, ms);
        signs_ = 0, Layout();
        shift_ = 0, AutoShift(b);
        return true;
    }
    if (open < 0)
        return false;
    if (n == "note_bin") { // 0 asks, 1 deletes, 2 leaves it
        if (v == 1 && ask_note_ == open) {
            b.Delete(open);
            if (b.Open() < 0 && b.Count() > 0)
                b.OpenNote(0);
            Board(false, ms);
            changed();
        } else {
            ask_note_ = v == 0 ? open : -1, ask_ms_ = ms;
        }
        return true;
    }
    if (n == "note_wtick") { // v5 list card: row v of the list
        const std::vector<int> l = Listed(b);
        const int i = list_top_ + static_cast<int>(v);
        if (v < 0 || i >= static_cast<int>(l.size()))
            return false;
        const int line = l[static_cast<size_t>(i)];
        b.Cross(open, line);
        cross_row_ = line, cross_note_ = open, cross_on_ = b.Crossed(open, line), cross_ms_ = ms;
        Moves(ms, 420);
        return true;
    }
    if (n == "note_wmore") { // v5 list card: the next four, then back to the top
        const int count = static_cast<int>(Listed(b).size());
        list_top_ = list_top_ + ListRows < count ? list_top_ + ListRows : 0;
        Moves(ms, 120);
        return true;
    }
    if (n == "note_scroll") {
        const int was = top_;
        top_ += static_cast<int>(v) * (kb_ ? 2 : 5);
        Limit(b);
        if (top_ == was)
            return true;
        scroll_dir_ = top_ > was ? 1 : -1, scroll_ms_ = ms, cross_row_ = -1;
        Moves(ms, ScrollMs);
        return true;
    }
    if (n == "note_hole") { // a row of the paper, 1 = the first line shown
        const int line = top_ + static_cast<int>(v);
        if (v < 0 || line >= b.LineCount(open) || b.LineText(open, line).empty())
            return false;
        b.Cross(open, line);
        cross_row_ = line, cross_note_ = open, cross_on_ = b.Crossed(open, line), cross_ms_ = ms;
        Moves(ms, 420);
        return true;
    }
    if (n == "note_tap") {
        const int row = static_cast<int>(v) / Cols, x = ColX + static_cast<int>(v) % Cols * ColW + ColW / 2 - TextX;
        int line = row ? top_ + row - 1 : -1;
        const int count = b.LineCount(open);
        if (line >= count) { // below the last line: a new one, unless the last is still empty
            b.SetCaret(count - 1, 1 << 20);
            if (count && !b.LineText(open, count - 1).empty())
                b.Key(Kind::Enter);
        } else {
            const std::string t = line < 0 ? b.Title(open) : b.LineText(open, line);
            int best = 0, at = 0;
            for (int i = 1; i <= Chars(t); ++i) {
                const int w = Width(std::string_view{t}.substr(0, Cut(t, i)), line < 0 ? 7 : 6);
                if (std::abs(w - x) < std::abs(at - x))
                    best = i, at = w;
            }
            b.SetCaret(line, best);
        }
        popping_ = false, blink_ms_ = ms;
        Board(true, ms);
        Follow(b);
        AutoShift(b);
        return true;
    }
    if (n == "note_key") {
        const char32_t c = Letter(static_cast<int>(v));
        if (!kb_ || !c)
            return false;
        press_slot_ = static_cast<int>(v), press_char_ = c, press_ms_ = ms;
        Moves(ms, PressMs);
        Type(b, c, ms);
        return true;
    }
    if (n == "note_hold") {
        if (!kb_)
            return false;
        if (v < 0) { // backspace held: the word before the caret
            press_fn_ = 2, fn_ms_ = ms, blink_ms_ = ms, popping_ = false;
            b.Key(Kind::DeleteWord);
            Follow(b), AutoShift(b), Moves(ms, PressMs);
            return true;
        }
        const char32_t c = Letter(static_cast<int>(v));
        accents_.clear();
        for (const char32_t a : c ? Notebook::Accents(c) : std::u32string{})
            if (!drawn_ || drawn_(a))
                accents_ += a;
        accent_slot_ = accents_.empty() ? -1 : static_cast<int>(v), accent_ms_ = ms;
        Moves(ms, PressMs);
        return true;
    }
    if (n == "note_accent") {
        if (accent_slot_ >= 0 && v >= 0 && v < static_cast<int64_t>(accents_.size()))
            Type(b, accents_[static_cast<size_t>(v)], ms);
        accent_slot_ = -1;
        return true;
    }
    if (n == "note_fn") {
        if (!kb_)
            return false;
        press_fn_ = static_cast<int>(v), fn_ms_ = ms, blink_ms_ = ms;
        Moves(ms, PressMs);
        switch (v) {
        case 1:
            if (signs_)
                signs_ = 3 - signs_, Layout();
            else
                shift_ = (shift_ + 1) % 3;
            return true;
        case 2:
            b.Key(Kind::Backspace), popping_ = false;
            break;
        case 3:
            b.Key(Kind::Space), popping_ = false;
            break;
        case 4:
            b.Key(Kind::Enter), popping_ = false;
            break;
        case 5:
            signs_ = signs_ ? 0 : 1, shift_ = 0, Layout();
            break;
        case 6:
            latin_ = !latin_, signs_ = 0, shift_ = 0, Layout();
            break;
        case 7:
            Board(false, ms);
            Follow(b);
            return true;
        case 8:
            b.Mod(Mark::Dakuten);
            break;
        case 9:
            b.Mod(Mark::Handakuten);
            break;
        case 10:
            b.Mod(Mark::Small);
            break;
        case 11:
            kata_ = !kata_;
            break;
        case 12:
            Type(b, U',', ms);
            break;
        case 13:
            Type(b, U'.', ms);
            break;
        case 16:
            Type(b, U'?', ms);
            break;
        case 14:   // v5 Save: the note is kept as written, back to the To-dos
        case 15: { // v5 Cancel: the line being written is wiped first
            if (v == 15 && b.GetCaret().line >= 0) {
                const int line = b.GetCaret().line;
                b.SetCaret(line, 1 << 20);
                for (int k = 0; k < 400 && !b.BeforeCaret().empty() && b.GetCaret().line == line; ++k)
                    b.Key(Kind::Backspace);
            }
            b.Flush();
            ov_ = true, kb_ = false, kb_ms_ = -10000, accent_slot_ = -1, popping_ = false;
            Moves(ms, 200);
            return true;
        }
        default:
            return false;
        }
        Follow(b);
        AutoShift(b);
        return true;
    }
    return false;
}

bool Page::Facts(Notebook& b, int64_t ms) {
    if (ask_note_ >= 0 && ms - ask_ms_ > AskMs)
        ask_note_ = -1, dirty_ = true;
    const bool caret = kb_ && (ms - blink_ms_) / BlinkMs % 2 == 0;
    if (!dirty_ && caret == caret_shown_)
        return false;
    caret_shown_ = caret;
    dirty_ = ms < until_; // the values at rest are written once, after the last motion
    ints.clear(), texts.clear();
    const auto I = [&](std::string n, double v) { ints.emplace_back(std::move(n), static_cast<int64_t>(std::lround(v))); };
    const auto T = [&](std::string n, std::string v) { texts.emplace_back(std::move(n), std::move(v)); };
    const auto since = [&](int64_t from, int span) { return std::clamp(static_cast<double>(ms - from) / span, 0.0, 1.0); };
    const auto utf8 = [](char32_t c) { return c ? Notebook::ToUtf8(std::u32string_view{&c, 1}) : std::string{}; };

    // the notes
    const int count = b.Count(), open = b.Open();
    I("note.n", count);
    I("note.new", b.CanNew());
    I("note.newy", 104 * count);
    for (int i = 0; i < count; ++i) {
        const std::string p = "note." + std::to_string(i) + ".";
        const bool on = i == open;
        const auto [t, t2] = TwoLines(b.Title(i).empty() ? untitled_ : b.Title(i));
        I(p + "on", on);
        I(p + "x", i == fresh_ ? -372 * (1 - Out3(since(fresh_ms_, 240))) : 0);
        I(p + "s", on && icon_ms_ > 0 ? 1000 * (0.7 + 0.3 * Pop(since(icon_ms_, 200))) : 1000);
        T(p + "pic", "module:acnh/" + std::string{Icons[std::clamp(b.Icon(i), 0, IconCount - 1)]} + "?s=56");
        T(p + "t", on ? "" : t);
        T(p + "w", on ? t : "");
        T(p + "t2", on ? "" : t2);
        T(p + "w2", on ? t2 : "");
        I(p + "ty", t2.empty() ? 0 : -17);
    }

    // the paper
    const Caret at = b.GetCaret();
    const int lines = open >= 0 ? b.LineCount(open) : 0;
    const std::string title = open >= 0 ? b.Title(open) : "";
    const bool pop = popping_ && ms - pop_ms_ < PopMs && at.index > 0;
    const double rise = 14 * (1 - Out3(since(pop_ms_, PopMs)));
    std::string head, letter, tail;
    if (pop) {
        const std::string before = b.BeforeCaret();
        const size_t cut = Cut(before, Chars(before) - 1);
        head = before.substr(0, cut), letter = before.substr(cut), tail = b.AfterCaret();
    }
    const int row = at.line < 0 ? 0 : at.line - top_ + 1; // on the paper, 0 = the title
    const bool seen = row >= 0 && row <= Visible() && (at.line < 0 || at.line >= top_);
    T("note.title", pop && at.line < 0 ? head : title);
    T("note.titleph", open >= 0 && title.empty() ? untitled_ : "");
    const int ts = at.line < 0 ? 7 : 6, hx = Width(head, ts);
    const bool ink = !(at.line >= 0 && open >= 0 && b.Crossed(open, at.line));
    for (const int k : {7, 6}) { // the new letter and what stands after it, at the title's and at the lines' size
        const std::string p = k == 7 ? "note.pt." : "note.pl.";
        const bool mine = pop && k == ts && seen;
        T(p + "c", mine && ink ? letter : "");
        T(p + "t", mine && ink ? tail : "");
        I(p + "x", hx);
        I(p + "y", k == 7 ? rise : 74 * (row - 1) + rise);
        I(p + "tx", hx + Width(letter, ts));
        I(p + "ty", k == 7 ? 0 : 74 * (row - 1));
    }
    const double settle = scroll_dir_ * 24 * (1 - Out3(since(scroll_ms_, ScrollMs)));
    I("note.sy", settle);
    for (int r = 0; r < Rows; ++r) {
        const std::string k = "." + std::to_string(r);
        const int line = top_ + r;
        std::string t = line < lines ? b.LineText(open, line) : "";
        const bool off = line < lines && b.Crossed(open, line);
        const int full = Width(t, 6);
        double strike = off ? 1 : 0, tick = strike;
        if (line == cross_row_ && open == cross_note_ && line < lines) {
            strike = cross_on_ ? InOut(since(cross_ms_, CrossMs)) : 1 - Out3(since(cross_ms_, 160));
            tick = cross_on_ ? (ms < cross_ms_ + 90 ? 0 : Pop(since(cross_ms_ + 90, 260))) : 1 - Out3(since(cross_ms_, 120));
        }
        if (pop && ink && line == at.line)
            t = head;
        T("note.l" + k, off ? "" : t);
        T("note.x" + k, off ? t : "");
        I("note.s" + k, full > 0 && strike > 0 ? (full + 10) * strike : 0);
        I("note.k" + k, full > 0 ? 1000 * tick : 0);
    }
    I("note.up", top_ > 0);
    I("note.down", top_ + Visible() < lines);
    I("note.downy", kb_ ? -370 : 0);
    I("note.c.on", caret && seen);
    I("note.c.x", Width(b.BeforeCaret(), ts));
    I("note.c.y", 74 * row);
    I("note.ask", ask_note_ >= 0);
    I("note.bin", open >= 0 && ask_note_ < 0);

    // a sheet turns about its left edge; the same when the book opens
    const auto leaf = [&](const char* name, int64_t from, int span) {
        const double t = since(from, span), w = t < 1 ? std::cos(InOut(t) * 1.5708) : 0;
        I(std::string{"note."} + name, PaperW * w);
        I(std::string{"note."} + name + "x", PaperW * w);
        I(std::string{"note."} + name + "on", w > 0);
    };
    leaf("turn", turn_ms_, TurnMs);
    leaf("cov", cover_ms_, CoverMs);

    // the keyboard
    const bool shown = kb_ || ms < kb_ms_ + BoardMs;
    I("note.kb", shown);
    I("note.kby", BoardY(ms));
    I("note.g0", shown && group_ == 0);
    I("note.g1", shown && group_ == 1);
    I("note.g01", shown && group_ < 2);
    I("note.g2", shown && group_ == 2);
    if (shown) {
        const bool other = lang_ == EUru || lang_ == JPja || lang_ == KRko;
        I("note.ln", group_ < 2 && other);
        I("note.nl", group_ < 2 && !other);
        T("note.lang", latin_ ? (lang_ == EUru ? "АБВ" : lang_ == JPja ? "かな" : "한글") : "ABC");
        T("note.num", signs_ ? (latin_ || !other ? "ABC" : lang_ == EUru ? "АБВ" : lang_ == JPja ? "かな" : "한글") : "123");
        T("note.kana", kata_ ? "あ" : "ア");
        T("note.page", signs_ == 1 ? "[ ]" : "1 ?");
        I("note.sg", signs_ > 0);
        for (int k = 0; k < 3; ++k) {
            const std::string p = "note.sh" + std::to_string(k);
            const bool arrow = !signs_ && shift_ == k;
            I(p + ".0", arrow && group_ == 0);
            I(p + ".1", arrow && group_ == 1);
        }
        if (group_ < 2) {
            const int wide = group_ == 1 ? 12 : 10, n1 = static_cast<int>(rows_[1].size());
            I("note.r1n", n1);
            I("note.r1x", Place(wide).x - KeyX);
        }
        for (int s = 0; s < (group_ == 2 ? Keys : group_ == 1 ? 33 : 27); ++s)
            T("note.q." + std::to_string(s), utf8(Letter(s)));
        const int used = open >= 0 ? b.BytesUsed(open) : 0;
        const bool full = b.Full();
        T("note.room", !full && used * 10 >= MaxBytes * 6 ? std::to_string(used) + " / " + std::to_string(MaxBytes) : "");
        T("note.full", full ? full_ : "");
        T("note.sp", full ? full_ : used * 10 >= MaxBytes * 6 ? std::to_string(used) : "空白"); // the kana space key
        // the key under the finger: pressed at once, its letter rises back
        const double t = since(press_ms_, PressMs);
        const bool on = press_slot_ >= 0 && t < 1;
        const At k = on ? Place(press_slot_) : At{0, 0, 0};
        for (int g = 0; g < 3; ++g)
            I("note.p" + std::to_string(g), on && g == group_);
        I("note.px", k.x);
        I("note.py", k.y + BoardY(ms));
        I("note.pty", k.y + BoardY(ms) - 12 * Out3(t) + 6);
        T("note.pc", on ? utf8(press_char_) : "");
        const int f = ms - fn_ms_ < PressMs ? press_fn_ : 0; // the pressed key, on the boards that are shown
        I("note.f.g0", group_ == 0 ? f : 0), I("note.f.g1", group_ == 1 ? f : 0), I("note.f.g2", group_ == 2 ? f : 0);
        I("note.f.g01", group_ < 2 ? f : 0), I("note.f.ln", group_ < 2 && other ? f : 0), I("note.f.nl", group_ < 2 && !other ? f : 0);
    } else {
        for (const char* k : {"note.ln", "note.nl", "note.sg", "note.p0", "note.p1", "note.p2", "note.sh0.0", "note.sh0.1", "note.sh1.0", "note.sh1.1",
                              "note.sh2.0", "note.sh2.1", "note.f.g0", "note.f.g1", "note.f.g2", "note.f.g01", "note.f.ln", "note.f.nl"})
            I(k, 0);
    }
    const bool acc = accent_slot_ >= 0;
    I("note.acc", acc);
    if (acc) {
        const int n = static_cast<int>(accents_.size());
        const At k = Place(accent_slot_);
        I("note.an", n);
        I("note.ax", std::clamp(k.x + k.w / 2 - 42 * n, 24, 1216 - 84 * n));
        I("note.ay", k.y - 104 + 12 * (1 - Out3(since(accent_ms_, 120))));
        I("note.atx", k.x + k.w / 2);
        for (int i = 0; i < 8; ++i)
            T("note.a." + std::to_string(i), i < n ? utf8(accents_[static_cast<size_t>(i)]) : "");
    }
    // v5 To-dos overview: the open note (else the first) as up to five lines, crossed ones marked
    I("note.ov", ov_);
    {
        const int vn = b.Open() >= 0 ? b.Open() : 0;
        int k = 0;
        if (b.Ready() && vn < b.Count())
            for (int line = 0; line < b.LineCount(vn) && k < 5; ++line) {
                const std::string t = b.LineText(vn, line);
                if (t.empty())
                    continue;
                T("note.v." + std::to_string(k) + ".t", t);
                I("note.v." + std::to_string(k) + ".x", b.Crossed(vn, line));
                ++k;
            }
        I("note.v.n", k);
        for (int i = 0; i < 5; ++i) // the rule goes between lines, not after the last one
            I("note.v." + std::to_string(i) + ".d", i + 1 < k);
        // v5 writing view (notebook.png): the list card and the line being written
        const std::vector<int> l = ov_ ? std::vector<int>{} : Listed(b);
        const int total = static_cast<int>(l.size()), top = std::min(list_top_, std::max(0, total - 1));
        const int shown = std::clamp(total - top, 0, ListRows);
        I("note.w.n", shown);
        for (int i = 0; i < ListRows; ++i) {
            const bool has = i < shown;
            const int line = has ? l[static_cast<size_t>(top + i)] : -1;
            T("note.w." + std::to_string(i) + ".t", has ? b.LineText(b.Open(), line) : "");
            I("note.w." + std::to_string(i) + ".x", has && b.Crossed(b.Open(), line));
        }
        const int rest = total - top - shown;
        I("note.w.more", rest > 0 || top > 0);
        T("note.w.moret", rest > 0 ? std::to_string(rest) + (rest == 1 ? " more note" : " more notes") : top > 0 ? "Back to the first notes" : "");
        T("note.w.head", ov_ ? "" : std::to_string(total) + (total == 1 ? " note" : " notes"));
        T("note.e.t", ov_ || at.line < 0 || open < 0 ? "" : b.LineText(open, at.line));
        I("note.e.cx", Width(b.BeforeCaret(), 5)); // the editor line is drawn at the ROW size (scale 5)
        I("note.e.c", caret && !ov_ && at.line >= 0);
        I("note.v.none", k == 0);
        T("note.v.title", b.Ready() && vn < b.Count() ? b.Title(vn) : "");
    }
    return true;
}

} // namespace acnh::note
