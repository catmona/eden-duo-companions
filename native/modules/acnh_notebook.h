// SPDX-License-Identifier: GPL-3.0-or-later
// The notebook's text, caret, keys, the packing into kept flags and the way they are saved and loaded. No game access,
// nothing drawn: the page (acnh_publish_notebook.cpp, acnh_ui_notebook.cpp) only reads and calls this.
//
// Keeping: 7 areas of 48 flags (kept slots 18 + 48 * area + j) for at most 6 notes, so one area is always free. A save writes
// the whole note into a free area (its header is 0), then writes that area's header (one flag: the commit), then sets the
// old area's header to 0. Flag 0 of an area is the header, flags 1..47 hold 6 bytes each (little endian, 48 bits, exact in
// expressions). Header bits: 0-7 magic 0x4E, 8-11 version 2, 12-14 the note's id (0..5), 15-17 icon, 18-26 length in bytes,
// 27-33 counter (7 bits, newer = ahead by 1..63 modulo 128), 34-49 crc16 of the text bytes.
// Text bytes: title, 0x0C, then every line followed by 0x0A (0x0B when crossed off). A character is one byte for
// 0x20..0x7E, else two bytes 0x80|(v>>8), v&255 with v = cp (0x80..0x3FFF) or 0x4000 + cp - 0xAC00 for Hangul.
// An area whose header, length, crc or text is wrong does not count (it is freed at the next save); of two good areas with the
// same id the newer counter wins. A cut save therefore loads as the old note or the new one. Delete = header 0.
//
// The manifest side (keptflags.py + page_notekeep.py): nb.wp (0 = idle, else group + 1, a group = 16 flags) and
// nb.w.0..15 (what these 16 flags must hold) are published every tick; enforce rules write a flag only in the
// group named by nb.wp.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace acnh::note {

constexpr int MaxNotes = 6;
constexpr int FlagsPerNote = 48;
constexpr int Group = 16;                                   ///< flags per write step
constexpr int Areas = MaxNotes + 1;                         ///< one is always free
constexpr int Groups = Areas * FlagsPerNote / Group;        ///< 21
constexpr int FirstSlot = 18;                               ///< kept slot of note 0, flag 0 (see keptflags.py NB)
constexpr int Slots = Areas * FlagsPerNote;                 ///< 336
constexpr int MaxBytes = (FlagsPerNote - 1) * 6;            ///< 282 bytes of text per note
constexpr int IconCount = 8;
constexpr int TitleMax = 30;                                ///< characters
constexpr int LinesMax = 60;
constexpr int64_t SaveDelayMs = 1000;                       ///< after the last key (Flush: at once)
constexpr int64_t StepMs = 72;                              ///< one write step (4 ticks: the guard flag needs 2 to be seen)

enum class Kind { Letter, Space, Enter, Backspace, DeleteWord };
enum class Mark { Dakuten, Handakuten, Small };

struct Line {
    std::u32string text;
    bool crossed = false;
};

struct Caret {
    int note = -1; ///< open note (index into the list, -1 = none)
    int line = 0;  ///< -1 = the title
    int index = 0; ///< in characters
};

class Notebook {
public:
    // ---- the list ----
    int Count() const { return static_cast<int>(order_.size()); }
    bool Ready() const { return loaded_; }                 ///< everything handed over; edits are refused before
    std::string Title(int n) const;                        ///< UTF-8, "" for an untitled note
    int LineCount(int n) const;
    std::string LineText(int n, int line) const;           ///< UTF-8
    bool Crossed(int n, int line) const;
    int Icon(int n) const;
    int Open() const { return caret_.note; }
    const Caret& GetCaret() const { return caret_; }
    /// UTF-8 of the open line before and after the caret (line -1 = title), for placing the caret in pixels.
    std::string BeforeCaret() const;
    std::string AfterCaret() const;
    bool Full() const;                                     ///< no character fits any more (the keyboard says so)
    int BytesUsed(int n) const;                            ///< out of MaxBytes
    bool CanNew() const { return loaded_ && Count() < MaxNotes; }

    // ---- editing (all return false when nothing changed) ----
    bool New();                                            ///< opens a new empty note
    bool OpenNote(int n);
    bool Delete(int n);                                    ///< the caret goes to a neighbour or none
    bool Cross(int n, int line);                           ///< toggles
    bool SetCaret(int line, int index);                    ///< in the open note; clamped
    bool NextIcon();                                       ///< the open note's icon
    /// Letters and signs: any code point Accepts() allows. Hangul jamo join into syllables; Kind selects the rest.
    bool Key(Kind k, char32_t cp = 0);
    bool Key(char32_t cp) { return Key(Kind::Letter, cp); }
    bool PutAccent(char32_t cp) { return Key(Kind::Letter, cp); } ///< an accented letter picked from Accents()
    bool Mod(Mark m);                                      ///< dakuten, handakuten or small kana on the char before the caret
    static bool Accepts(char32_t cp);                      ///< can be typed and kept
    /// Variants of a letter for the hold popup, in the order shown (empty when none).
    static std::u32string Accents(char32_t base);

    // ---- how wide a line may be: a word that does not fit goes to the next line by itself ----
    void SetMeasure(std::function<int(std::u32string_view)> width, int max_px) { measure_ = std::move(width); max_px_ = max_px; }

    // ---- keeping ----
    /// Every tick. Starts the save about SaveDelayMs after the last key, or at once after Flush().
    void Tick(int64_t now_ms);
    void Flush() { flush_ = true; }                        ///< the page closes
    bool Dirty() const { return dirty_any_ || saving_; }
    enum class Save { Clean, Waiting, Writing };
    Save SaveState() const { return saving_ ? Save::Writing : dirty_any_ ? Save::Waiting : Save::Clean; }
    int WriteGroup() const { return saving_ ? step_group_ + 1 : 0; }   ///< nb.wp
    int64_t WriteWord(int j) const { return word_[static_cast<size_t>(j)]; } ///< nb.w.<j>
    /// Called with every kept flag the manifest hands over. Returns the next slot wanted, 0 = all in (the Publisher's
    /// KeptIn calls Begin() when slot 17 is in, which returns the first slot of the notebook).
    int Begin();
    int LoadIn(int slot, int64_t value);
    /// For the host test: the flags as the module believes them to be (what the manifest has been told to write).
    const std::array<int64_t, Slots>& Mirror() const { return mirror_; }

    // pack and unpack, public so the host test can read them
    static int64_t PackHeader(const std::string& bytes, int icon, int id, int counter);
    static std::string EncodeText(const std::u32string& title, const std::vector<Line>& lines, bool* ok = nullptr);
    static bool DecodeText(const std::string& bytes, std::u32string& title, std::vector<Line>& lines);
    static uint16_t Crc16(const std::string& bytes);
    static std::string ToUtf8(std::u32string_view s);

private:
    struct Note {
        int slot = 0; ///< position 0..5 in the flags
        std::u32string title;
        std::vector<Line> lines;
        int icon = 0;
        bool dirty = false;
        bool remove = false; ///< header to be cleared
    };
    // the notes in the order shown; notes_[slot]
    std::array<Note, MaxNotes> notes_{};
    std::array<bool, MaxNotes> used_{};
    std::array<int, MaxNotes> area_{};  ///< the area holding the living copy of a note, -1 none
    std::array<int, MaxNotes> ctr_{};   ///< its counter
    std::vector<int> zero_;             ///< areas to free at the next save (broken or stale copies found by the load)
    std::vector<int> order_; ///< slots of the used notes, shown in this order
    Caret caret_;
    bool loaded_ = false;
    bool composing_ = false; ///< the char before the caret was typed as Hangul and may still join
    std::function<int(std::u32string_view)> measure_;
    int max_px_ = 0;

    // load
    std::array<int64_t, Slots> mirror_{};
    std::vector<int> pending_; ///< slots still to ask for
    size_t pending_at_ = 0;
    int phase_ = 0;

    // save
    bool dirty_any_ = false, saving_ = false, flush_ = false;
    int64_t last_edit_ms_ = 0, step_until_ms_ = 0, now_ms_ = 0;
    struct Step {
        int group;
        std::array<int64_t, Group> words;
    };
    std::vector<Step> steps_;
    size_t step_at_ = 0;
    int step_group_ = 0;
    std::array<int64_t, Group> word_{};

    Note* Cur() { return caret_.note >= 0 ? &notes_[static_cast<size_t>(order_[static_cast<size_t>(caret_.note)])] : nullptr; }
    const Note* Cur() const { return caret_.note >= 0 ? &notes_[static_cast<size_t>(order_[static_cast<size_t>(caret_.note)])] : nullptr; }
    const Note* At(int n) const { return n >= 0 && n < Count() ? &notes_[static_cast<size_t>(order_[static_cast<size_t>(n)])] : nullptr; }
    std::u32string& CurText(Note& n) { return caret_.line < 0 ? n.title : n.lines[static_cast<size_t>(caret_.line)].text; }
    int Bytes(const Note& n) const;
    void Touch(Note& n);
    void Wrap(Note& n);
    bool Insert(Note& n, char32_t cp);
    bool InsertHangul(Note& n, char32_t cp);
    void BeginSave();
    void Words(const Step& s);
    void LoadAll();
    void BuildSteps();
};

} // namespace acnh::note
