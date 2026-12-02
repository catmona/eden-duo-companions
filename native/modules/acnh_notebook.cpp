// SPDX-License-Identifier: GPL-3.0-or-later
#include "acnh_notebook.h"

#include <algorithm>

namespace acnh::note {

namespace {

constexpr int kMagic = 0x4E;
constexpr int kVersion = 2;
constexpr char kTitleEnd = 0x0C, kLineEnd = 0x0A, kLineCrossed = 0x0B;

constexpr char32_t kCho[19] = {0x3131, 0x3132, 0x3134, 0x3137, 0x3138, 0x3139, 0x3141, 0x3142, 0x3143, 0x3145,
                               0x3146, 0x3147, 0x3148, 0x3149, 0x314A, 0x314B, 0x314C, 0x314D, 0x314E};
constexpr char32_t kJong[28] = {0,      0x3131, 0x3132, 0x3133, 0x3134, 0x3135, 0x3136, 0x3137, 0x3139, 0x313A,
                                0x313B, 0x313C, 0x313D, 0x313E, 0x313F, 0x3140, 0x3141, 0x3142, 0x3144, 0x3145,
                                0x3146, 0x3147, 0x3148, 0x314A, 0x314B, 0x314C, 0x314D, 0x314E};
struct Pair {
    char32_t a, b, c;
};
constexpr Pair kCompT[] = {{0x3131, 0x3145, 0x3133}, {0x3134, 0x3148, 0x3135}, {0x3134, 0x314E, 0x3136}, {0x3139, 0x3131, 0x313A},
                           {0x3139, 0x3141, 0x313B}, {0x3139, 0x3142, 0x313C}, {0x3139, 0x3145, 0x313D}, {0x3139, 0x314C, 0x313E},
                           {0x3139, 0x314D, 0x313F}, {0x3139, 0x314E, 0x3140}, {0x3142, 0x3145, 0x3144}};
constexpr Pair kCompV[] = {{0x3157, 0x314F, 0x3158}, {0x3157, 0x3150, 0x3159}, {0x3157, 0x3163, 0x315A}, {0x315C, 0x3153, 0x315D},
                           {0x315C, 0x3154, 0x315E}, {0x315C, 0x3163, 0x315F}, {0x3161, 0x3163, 0x3162}};

bool IsCons(char32_t c) { return c >= 0x3131 && c <= 0x314E; }
bool IsVow(char32_t c) { return c >= 0x314F && c <= 0x3163; }
bool IsSyl(char32_t c) { return c >= 0xAC00 && c <= 0xD7A3; }
int ChoIdx(char32_t c) {
    for (int i = 0; i < 19; ++i)
        if (kCho[i] == c)
            return i;
    return -1;
}
int JongIdx(char32_t c) {
    for (int i = 1; i < 28; ++i)
        if (kJong[i] == c)
            return i;
    return -1;
}
char32_t Syl(int l, int v, int t) { return static_cast<char32_t>(0xAC00 + l * 588 + v * 28 + t); }
const Pair* Comp(const Pair* t, size_t n, char32_t a, char32_t b) {
    for (size_t i = 0; i < n; ++i)
        if (t[i].a == a && t[i].b == b)
            return &t[i];
    return nullptr;
}
const Pair* Split(const Pair* t, size_t n, char32_t c) {
    for (size_t i = 0; i < n; ++i)
        if (t[i].c == c)
            return &t[i];
    return nullptr;
}
#define COMP(t, a, b) Comp(t, sizeof(t) / sizeof(t[0]), a, b)
#define SPLIT(t, c) Split(t, sizeof(t) / sizeof(t[0]), c)


void Put(std::string& o, char32_t cp) {
    if (cp < 0x80) {
        o += static_cast<char>(cp);
        return;
    }
    const uint32_t v = IsSyl(cp) ? 0x4000 + (cp - 0xAC00) : cp & 0x7FFF; // U+FFxx as 0x7Fxx
    o += static_cast<char>(0x80 | (v >> 8));
    o += static_cast<char>(v & 0xFF);
}

} // namespace

// ---------------------------------------------------------------- text helpers

std::string Notebook::ToUtf8(std::u32string_view s) {
    std::string o;
    for (char32_t c : s) {
        if (c < 0x80)
            o += static_cast<char>(c);
        else if (c < 0x800) {
            o += static_cast<char>(0xC0 | (c >> 6));
            o += static_cast<char>(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            o += static_cast<char>(0xE0 | (c >> 12));
            o += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            o += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            o += static_cast<char>(0xF0 | (c >> 18));
            o += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            o += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            o += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return o;
}

bool Notebook::Accepts(char32_t c) {
    return (c >= 0x20 && c <= 0x7E) || (c >= 0xA0 && c <= 0x17F && c != 0xAD) || (c >= 0x2018 && c <= 0x201F) || c == 0x2026 ||
           c == 0x20AC || (c >= 0x400 && c <= 0x4FF) || (c >= 0x3041 && c <= 0x3096) || (c >= 0x30A1 && c <= 0x30FC) ||
           c == 0x3001 || c == 0x3002 || c == 0x300C || c == 0x300D || c == 0x30FB || (c >= 0x3131 && c <= 0x3163) ||
           c == 0xFF01 || c == 0xFF1F || IsSyl(c);
}

std::u32string Notebook::Accents(char32_t b) {
    struct E {
        char32_t base;
        const char32_t* v;
    };
    static const E t[] = {
        {'a', U"àáâäãåāą"}, {'c', U"çćč"},     {'d', U"ď"},      {'e', U"èéêëēęě"}, {'g', U"ğ"},       {'i', U"ìíîïī"},
        {'l', U"ł"},        {'n', U"ñńň"},     {'o', U"òóôöõøō"}, {'r', U"ř"},       {'s', U"ßśšş"},    {'t', U"ť"},
        {'u', U"ùúûüūů"},   {'y', U"ýÿ"},      {'z', U"źżž"},    {'A', U"ÀÁÂÄÃÅĀĄ"}, {'C', U"ÇĆČ"},    {'D', U"Ď"},
        {'E', U"ÈÉÊËĒĘĚ"},  {'G', U"Ğ"},       {'I', U"ÌÍÎÏĪ"},  {'L', U"Ł"},       {'N', U"ÑŃŇ"},     {'O', U"ÒÓÔÖÕØŌ"},
        {'R', U"Ř"},        {'S', U"ŚŠŞ"},     {'T', U"Ť"},      {'U', U"ÙÚÛÜŪŮ"},  {'Y', U"ÝŸ"},      {'Z', U"ŹŻŽ"},
        {'?', U"¿"},        {'!', U"¡"},       {'.', U"…"},      {'$', U"€"},
        {U'？', U"！"}};
    for (const E& e : t)
        if (e.base == b)
            return e.v;
    return {};
}

uint16_t Notebook::Crc16(const std::string& s) {
    uint16_t crc = 0xFFFF;
    for (unsigned char b : s) {
        crc ^= static_cast<uint16_t>(b << 8);
        for (int i = 0; i < 8; ++i)
            crc = static_cast<uint16_t>((crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1);
    }
    return crc;
}

std::string Notebook::EncodeText(const std::u32string& title, const std::vector<Line>& lines, bool* ok) {
    std::string o;
    for (char32_t c : title)
        Put(o, c);
    o += kTitleEnd;
    for (const Line& l : lines) {
        for (char32_t c : l.text)
            Put(o, c);
        o += l.crossed ? kLineCrossed : kLineEnd;
    }
    if (ok)
        *ok = static_cast<int>(o.size()) <= MaxBytes;
    return o;
}

bool Notebook::DecodeText(const std::string& s, std::u32string& title, std::vector<Line>& lines) {
    title.clear();
    lines.clear();
    bool in_title = true;
    std::u32string cur;
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char b = static_cast<unsigned char>(s[i++]);
        if (b >= 0x80) {
            if (i >= s.size())
                return false;
            const uint32_t v = (static_cast<uint32_t>(b & 0x7F) << 8) | static_cast<unsigned char>(s[i++]);
            char32_t cp;
            if (v >= 0x7F00) { // the wide ! and ?
                cp = v | 0x8000;
                if (!Accepts(cp))
                    return false;
            } else if (v >= 0x4000) {
                cp = 0xAC00 + (v - 0x4000);
                if (!IsSyl(cp))
                    return false;
            } else {
                cp = v;
                if (cp < 0x80 || !Accepts(cp))
                    return false;
            }
            cur += cp;
        } else if (b == kTitleEnd) {
            if (!in_title)
                return false;
            in_title = false;
            title = cur;
            cur.clear();
        } else if (b == kLineEnd || b == kLineCrossed) {
            if (in_title)
                return false;
            lines.push_back({cur, b == kLineCrossed});
            cur.clear();
        } else if (b >= 0x20 && b <= 0x7E && Accepts(b)) {
            cur += static_cast<char32_t>(b);
        } else {
            return false;
        }
    }
    if (in_title || !cur.empty() || lines.empty())
        return false;
    return static_cast<int>(title.size()) <= TitleMax && static_cast<int>(lines.size()) <= LinesMax;
}

int64_t Notebook::PackHeader(const std::string& bytes, int icon, int id, int counter) {
    return int64_t{kMagic} | (int64_t{kVersion} << 8) | (int64_t{id & 7} << 12) | (int64_t{icon & 7} << 15) |
           (static_cast<int64_t>(bytes.size()) << 18) | (int64_t{counter & 127} << 27) | (static_cast<int64_t>(Crc16(bytes)) << 34);
}

// ---------------------------------------------------------------- the list

int Notebook::Bytes(const Note& n) const { return static_cast<int>(EncodeText(n.title, n.lines).size()); }
int Notebook::BytesUsed(int i) const { const Note* n = At(i); return n ? Bytes(*n) : 0; }
std::string Notebook::Title(int i) const { const Note* n = At(i); return n ? ToUtf8(n->title) : ""; }
int Notebook::LineCount(int i) const { const Note* n = At(i); return n ? static_cast<int>(n->lines.size()) : 0; }
std::string Notebook::LineText(int i, int l) const {
    const Note* n = At(i);
    return n && l >= 0 && l < static_cast<int>(n->lines.size()) ? ToUtf8(n->lines[static_cast<size_t>(l)].text) : "";
}
bool Notebook::Crossed(int i, int l) const {
    const Note* n = At(i);
    return n && l >= 0 && l < static_cast<int>(n->lines.size()) && n->lines[static_cast<size_t>(l)].crossed;
}
int Notebook::Icon(int i) const { const Note* n = At(i); return n ? n->icon : 0; }

std::string Notebook::BeforeCaret() const {
    const Note* n = Cur();
    if (!n)
        return "";
    const std::u32string& t = caret_.line < 0 ? n->title : n->lines[static_cast<size_t>(caret_.line)].text;
    return ToUtf8(std::u32string_view{t}.substr(0, static_cast<size_t>(caret_.index)));
}
std::string Notebook::AfterCaret() const {
    const Note* n = Cur();
    if (!n)
        return "";
    const std::u32string& t = caret_.line < 0 ? n->title : n->lines[static_cast<size_t>(caret_.line)].text;
    return ToUtf8(std::u32string_view{t}.substr(static_cast<size_t>(caret_.index)));
}

bool Notebook::Full() const {
    const Note* n = Cur();
    if (!n)
        return false;
    if (caret_.line < 0)
        return static_cast<int>(n->title.size()) >= TitleMax || Bytes(*n) > MaxBytes - 1;
    return Bytes(*n) > MaxBytes - 2;
}

void Notebook::Touch(Note& n) {
    n.dirty = true;
    dirty_any_ = true;
    last_edit_ms_ = now_ms_;
}

bool Notebook::New() {
    if (!CanNew())
        return false;
    int s = 0;
    while (used_[static_cast<size_t>(s)])
        ++s;
    Note& n = notes_[static_cast<size_t>(s)];
    n = Note{};
    n.slot = s;
    n.lines.push_back({});
    used_[static_cast<size_t>(s)] = true;
    order_.clear();
    for (int i = 0; i < MaxNotes; ++i)
        if (used_[static_cast<size_t>(i)])
            order_.push_back(i);
    caret_ = {static_cast<int>(std::find(order_.begin(), order_.end(), s) - order_.begin()), -1, 0};
    composing_ = false;
    Touch(n);
    return true;
}

bool Notebook::OpenNote(int n) {
    if (!loaded_ || n < 0 || n >= Count())
        return false;
    const bool same = caret_.note == n;
    if (!same)
        caret_ = {n, -1, 0};
    composing_ = false;
    return !same;
}

bool Notebook::Delete(int i) {
    if (!loaded_ || i < 0 || i >= Count())
        return false;
    const int s = order_[static_cast<size_t>(i)];
    Note& n = notes_[static_cast<size_t>(s)];
    n = Note{};
    n.slot = s;
    n.remove = true;
    Touch(n);
    used_[static_cast<size_t>(s)] = false;
    order_.erase(order_.begin() + i);
    if (caret_.note == i)
        caret_ = Count() ? Caret{std::min(i, Count() - 1), -1, 0} : Caret{};
    else if (caret_.note > i)
        --caret_.note;
    composing_ = false;
    return true;
}

bool Notebook::Cross(int i, int l) {
    if (!loaded_ || i < 0 || i >= Count())
        return false;
    Note& n = notes_[static_cast<size_t>(order_[static_cast<size_t>(i)])];
    if (l < 0 || l >= static_cast<int>(n.lines.size()))
        return false;
    n.lines[static_cast<size_t>(l)].crossed = !n.lines[static_cast<size_t>(l)].crossed;
    Touch(n);
    return true;
}

bool Notebook::SetCaret(int line, int index) {
    Note* n = Cur();
    if (!n)
        return false;
    line = std::clamp(line, -1, static_cast<int>(n->lines.size()) - 1);
    const size_t len = line < 0 ? n->title.size() : n->lines[static_cast<size_t>(line)].text.size();
    index = std::clamp(index, 0, static_cast<int>(len));
    composing_ = false;
    if (line == caret_.line && index == caret_.index)
        return false;
    caret_.line = line;
    caret_.index = index;
    return true;
}

bool Notebook::NextIcon() {
    Note* n = Cur();
    if (!n)
        return false;
    n->icon = (n->icon + 1) % IconCount;
    Touch(*n);
    return true;
}

// ---------------------------------------------------------------- editing

bool Notebook::InsertHangul(Note& n, char32_t cp) {
    std::u32string& s = CurText(n);
    int& idx = caret_.index;
    if (!composing_ || idx <= 0 || !(IsCons(cp) || IsVow(cp)))
        return false;
    const char32_t p = s[static_cast<size_t>(idx) - 1];
    char32_t& pc = s[static_cast<size_t>(idx) - 1];
    if (IsSyl(p)) {
        const int S = p - 0xAC00, L = S / 588, V = (S % 588) / 28, T = S % 28;
        if (IsVow(cp)) {
            if (T) { // the last consonant starts the next syllable
                const Pair* sp = SPLIT(kCompT, kJong[T]);
                int nl;
                if (sp) {
                    pc = Syl(L, V, JongIdx(sp->a));
                    nl = ChoIdx(sp->b);
                } else {
                    pc = Syl(L, V, 0);
                    nl = ChoIdx(kJong[T]);
                }
                if (nl < 0)
                    return false;
                s.insert(s.begin() + idx, Syl(nl, cp - 0x314F, 0));
                ++idx;
                return true;
            }
            if (const Pair* c = COMP(kCompV, 0x314F + V, cp)) {
                pc = Syl(L, c->c - 0x314F, 0);
                return true;
            }
            return false;
        }
        if (!T) {
            const int j = JongIdx(cp);
            if (j < 0)
                return false;
            pc = Syl(L, V, j);
            return true;
        }
        if (const Pair* c = COMP(kCompT, kJong[T], cp)) {
            pc = Syl(L, V, JongIdx(c->c));
            return true;
        }
        return false;
    }
    if (IsCons(p) && IsVow(cp) && ChoIdx(p) >= 0) {
        pc = Syl(ChoIdx(p), cp - 0x314F, 0);
        return true;
    }
    if (IsVow(p) && IsVow(cp))
        if (const Pair* c = COMP(kCompV, p, cp)) {
            pc = c->c;
            return true;
        }
    return false;
}

void Notebook::Wrap(Note& n) {
    if (!measure_ || max_px_ <= 0 || caret_.line < 0)
        return;
    for (int guard = 0; guard < LinesMax; ++guard) {
        const size_t li = static_cast<size_t>(caret_.line);
        std::u32string text = n.lines[li].text;
        if (static_cast<int>(text.size()) < 2 || measure_(text) <= max_px_)
            return;
        size_t cut = text.rfind(U' ');
        size_t tail_from;
        if (cut != std::u32string::npos && cut > 0) {
            tail_from = cut + 1;
        } else {
            cut = tail_from = text.size() - 1;
        }
        Line nl{text.substr(tail_from), false};
        n.lines[li].text = text.substr(0, cut);
        n.lines.insert(n.lines.begin() + static_cast<long>(li) + 1, nl);
        if (static_cast<size_t>(caret_.index) >= tail_from) {
            ++caret_.line;
            caret_.index -= static_cast<int>(tail_from);
        } else if (static_cast<size_t>(caret_.index) > cut) {
            caret_.index = static_cast<int>(cut);
        }
        // the line below may be too wide as well (a long paste of words): the caret line is checked again
        if (caret_.line == static_cast<int>(li))
            return;
    }
}

bool Notebook::Insert(Note& n, char32_t cp) {
    const Note backup = n;
    const Caret cb = caret_;
    const bool comp = composing_;
    std::u32string& s = CurText(n);
    if (caret_.line < 0 && static_cast<int>(s.size()) >= TitleMax)
        return false;
    const bool hangul = IsCons(cp) || IsVow(cp);
    if (!InsertHangul(n, cp)) {
        std::u32string& t = CurText(n);
        t.insert(t.begin() + caret_.index, cp);
        ++caret_.index;
    }
    composing_ = hangul;
    Wrap(n);
    if (Bytes(n) > MaxBytes || static_cast<int>(n.lines.size()) > LinesMax) {
        n = backup;
        caret_ = cb;
        composing_ = comp;
        return false;
    }
    return true;
}

bool Notebook::Key(Kind k, char32_t cp) {
    Note* n = Cur();
    if (!loaded_ || !n)
        return false;
    bool changed = false;
    switch (k) {
    case Kind::Letter:
        if (!Accepts(cp))
            return false;
        changed = Insert(*n, cp);
        break;
    case Kind::Space:
        changed = Insert(*n, U' ');
        break;
    case Kind::Enter: {
        composing_ = false;
        if (caret_.line < 0) { // from the title to the first line
            caret_.line = 0;
            caret_.index = 0;
            return true;
        }
        if (static_cast<int>(n->lines.size()) >= LinesMax)
            return false;
        const Note backup = *n;
        Line& l = n->lines[static_cast<size_t>(caret_.line)];
        Line rest{l.text.substr(static_cast<size_t>(caret_.index)), false};
        l.text.erase(static_cast<size_t>(caret_.index));
        n->lines.insert(n->lines.begin() + caret_.line + 1, rest);
        if (Bytes(*n) > MaxBytes) {
            *n = backup;
            return false;
        }
        ++caret_.line;
        caret_.index = 0;
        changed = true;
        break;
    }
    case Kind::Backspace:
    case Kind::DeleteWord: {
        std::u32string& s = CurText(*n);
        if (caret_.index > 0) {
            const size_t at = static_cast<size_t>(caret_.index);
            if (k == Kind::DeleteWord) {
                size_t b = at;
                while (b > 0 && s[b - 1] == U' ')
                    --b;
                while (b > 0 && s[b - 1] != U' ')
                    --b;
                s.erase(b, at - b);
                caret_.index = static_cast<int>(b);
                composing_ = false;
            } else {
                char32_t& c = s[at - 1];
                bool done = false;
                if (IsSyl(c)) {
                    const int S = c - 0xAC00, L = S / 588, V = (S % 588) / 28, T = S % 28;
                    if (T) {
                        const Pair* sp = SPLIT(kCompT, kJong[T]);
                        c = Syl(L, V, sp ? JongIdx(sp->a) : 0);
                    } else if (const Pair* sp = SPLIT(kCompV, 0x314F + V)) {
                        c = Syl(L, sp->a - 0x314F, 0);
                    } else {
                        c = kCho[L];
                    }
                    done = true;
                } else if (const Pair* sp = IsCons(c) ? SPLIT(kCompT, c) : IsVow(c) ? SPLIT(kCompV, c) : nullptr) {
                    c = sp->a;
                    done = true;
                }
                if (done)
                    composing_ = true;
                else {
                    s.erase(at - 1, 1);
                    --caret_.index;
                    composing_ = false;
                }
            }
            changed = true;
        } else if (caret_.line > 0) { // join with the line above
            Line cur = n->lines[static_cast<size_t>(caret_.line)];
            Line& up = n->lines[static_cast<size_t>(caret_.line) - 1];
            const int at = static_cast<int>(up.text.size());
            up.text += cur.text;
            n->lines.erase(n->lines.begin() + caret_.line);
            --caret_.line;
            caret_.index = at;
            composing_ = false;
            changed = true;
        } else {
            return false;
        }
        break;
    }
    }
    if (changed)
        Touch(*n);
    return changed;
}

bool Notebook::Mod(Mark m) {
    Note* n = Cur();
    if (!loaded_ || !n || caret_.index <= 0)
        return false;
    char32_t& c = CurText(*n)[static_cast<size_t>(caret_.index) - 1];
    const bool kata = c >= 0x30A1 && c <= 0x30F6;
    const char32_t h = kata ? c - 0x60 : c;
    if (h < 0x3041 || h > 0x3096)
        return false;
    char32_t r = 0;
    static const char32_t base[] = {0x304B, 0x304D, 0x304F, 0x3051, 0x3053, 0x3055, 0x3057, 0x3059, 0x305B, 0x305D, 0x305F,
                                    0x3061, 0x3064, 0x3066, 0x3068, 0x306F, 0x3072, 0x3075, 0x3078, 0x307B, 0x3046};
    auto semi = [](char32_t b) { return b == 0x306F || b == 0x3072 || b == 0x3075 || b == 0x3078 || b == 0x307B; };
    if (m == Mark::Small) {
        static const char32_t sm[][2] = {{0x3041, 0x3042}, {0x3043, 0x3044}, {0x3045, 0x3046}, {0x3047, 0x3048}, {0x3049, 0x304A},
                                         {0x3063, 0x3064}, {0x3083, 0x3084}, {0x3085, 0x3086}, {0x3087, 0x3088}, {0x308E, 0x308F},
                                         {0x3095, 0x304B}, {0x3096, 0x3051}};
        for (const auto& p : sm) {
            if (h == p[0])
                r = p[1];
            else if (h == p[1])
                r = p[0];
        }
    } else {
        for (char32_t b : base) {
            const char32_t v = b == 0x3046 ? 0x3094 : b + 1;
            if (m == Mark::Dakuten) {
                if (h == b)
                    r = v;
                else if (h == v)
                    r = b;
                else if (semi(b) && h == b + 2)
                    r = v;
            } else if (semi(b)) {
                if (h == b)
                    r = b + 2;
                else if (h == v)
                    r = b + 2;
                else if (h == b + 2)
                    r = b;
            }
        }
    }
    if (!r)
        return false;
    c = kata ? r + 0x60 : r;
    composing_ = false;
    Touch(*n);
    return true;
}

// ---------------------------------------------------------------- loading

int Notebook::Begin() {
    mirror_.fill(0);
    used_.fill(false);
    area_.fill(-1);
    ctr_.fill(0);
    zero_.clear();
    order_.clear();
    pending_.clear();
    pending_at_ = 0;
    phase_ = 0;
    loaded_ = false;
    return FirstSlot;
}

namespace {
bool Plausible(int64_t h) {
    const int len = static_cast<int>((h >> 18) & 511);
    return (h & 0xFF) == kMagic && ((h >> 8) & 15) == kVersion && ((h >> 12) & 7) < MaxNotes && len >= 2 && len <= MaxBytes;
}
bool Newer(int a, int b) { return a != b && ((a - b) & 127) < 64; }
} // namespace

void Notebook::LoadAll() {
    struct Cand {
        int id = 0, ctr = 0, icon = 0;
        std::u32string title;
        std::vector<Line> lines;
    };
    std::array<Cand, Areas> c{};
    std::array<int, MaxNotes> best;
    best.fill(-1);
    for (int a = 0; a < Areas; ++a) {
        const int64_t h = mirror_[static_cast<size_t>(a * FlagsPerNote)];
        if (h == 0)
            continue;
        Cand& k = c[static_cast<size_t>(a)];
        bool ok = Plausible(h);
        if (ok) {
            const int len = static_cast<int>((h >> 18) & 511);
            std::string bytes;
            for (int i = 0; i < len; ++i)
                bytes += static_cast<char>((mirror_[static_cast<size_t>(a * FlagsPerNote + 1 + i / 6)] >> (8 * (i % 6))) & 0xFF);
            ok = Crc16(bytes) == static_cast<uint16_t>((h >> 34) & 0xFFFF) && DecodeText(bytes, k.title, k.lines);
        }
        if (!ok) {
            zero_.push_back(a);
            continue;
        }
        k.id = static_cast<int>((h >> 12) & 7);
        k.ctr = static_cast<int>((h >> 27) & 127);
        k.icon = static_cast<int>((h >> 15) & 7);
        int& b = best[static_cast<size_t>(k.id)];
        if (b < 0) {
            b = a;
        } else if (Newer(k.ctr, c[static_cast<size_t>(b)].ctr)) {
            zero_.push_back(b);
            b = a;
        } else {
            zero_.push_back(a);
        }
    }
    for (int s = 0; s < MaxNotes; ++s) {
        Note& n = notes_[static_cast<size_t>(s)];
        n = Note{};
        n.slot = s;
        if (best[static_cast<size_t>(s)] < 0)
            continue;
        const Cand& k = c[static_cast<size_t>(best[static_cast<size_t>(s)])];
        n.title = k.title;
        n.lines = k.lines;
        n.icon = k.icon;
        used_[static_cast<size_t>(s)] = true;
        area_[static_cast<size_t>(s)] = best[static_cast<size_t>(s)];
        ctr_[static_cast<size_t>(s)] = k.ctr;
    }
}

int Notebook::LoadIn(int slot, int64_t v) {
    const int i = slot - FirstSlot;
    if (loaded_ || i < 0 || i >= Slots)
        return 0;
    mirror_[static_cast<size_t>(i)] = v;
    if (phase_ == 0) {
        if (i % FlagsPerNote == 0 && i / FlagsPerNote < Areas - 1)
            return slot + FlagsPerNote;
        // all headers are in: ask for the flags of the plausible ones only
        for (int a = 0; a < Areas; ++a) {
            const int64_t h = mirror_[static_cast<size_t>(a * FlagsPerNote)];
            if (Plausible(h))
                for (int j = 1; j <= (static_cast<int>((h >> 18) & 511) + 5) / 6; ++j)
                    pending_.push_back(FirstSlot + a * FlagsPerNote + j);
        }
        phase_ = 1;
        pending_at_ = 0;
    } else {
        ++pending_at_;
    }
    if (pending_at_ < pending_.size())
        return pending_[pending_at_];
    LoadAll();
    for (int s = 0; s < MaxNotes; ++s)
        if (used_[static_cast<size_t>(s)])
            order_.push_back(s);
    caret_ = Caret{};
    loaded_ = true;
    if (!zero_.empty()) { // free the broken and stale copies
        dirty_any_ = true;
        flush_ = true;
    }
    return 0;
}

// ---------------------------------------------------------------- saving

void Notebook::BuildSteps() {
    steps_.clear();
    std::array<int64_t, Slots> sim = mirror_;
    auto step = [&](int g, const std::array<int64_t, Slots>& target) {
        Step st{g, {}};
        for (int j = 0; j < Group; ++j)
            st.words[static_cast<size_t>(j)] = target[static_cast<size_t>(g * Group + j)];
        steps_.push_back(st);
        for (int j = 0; j < Group; ++j)
            sim[static_cast<size_t>(g * Group + j)] = st.words[static_cast<size_t>(j)];
    };
    auto header = [&](int area, int64_t h) { // the group of the header with only that flag changed
        std::array<int64_t, Slots> t = sim;
        t[static_cast<size_t>(area * FlagsPerNote)] = h;
        step(area * FlagsPerNote / Group, t);
    };
    auto live = [&](int a) {
        for (int s = 0; s < MaxNotes; ++s)
            if (area_[static_cast<size_t>(s)] == a)
                return true;
        return false;
    };
    for (int a : zero_)
        if (!live(a) && sim[static_cast<size_t>(a * FlagsPerNote)] != 0)
            header(a, 0);
    zero_.clear();
    for (int s = 0; s < MaxNotes; ++s) {
        Note& n = notes_[static_cast<size_t>(s)];
        if (!n.dirty)
            continue;
        n.dirty = false;
        int& area = area_[static_cast<size_t>(s)];
        if (n.remove || !used_[static_cast<size_t>(s)]) {
            n.remove = false;
            if (area >= 0)
                header(area, 0);
            area = -1;
            continue;
        }
        bool ok = true;
        const std::string bytes = EncodeText(n.title, n.lines, &ok);
        if (!ok)
            continue;
        int t = -1;
        for (int a = 0; a < Areas && t < 0; ++a)
            if (!live(a) && sim[static_cast<size_t>(a * FlagsPerNote)] == 0)
                t = a;
        for (int a = 0; a < Areas && t < 0; ++a)
            if (!live(a))
                t = a;
        if (sim[static_cast<size_t>(t * FlagsPerNote)] != 0)
            header(t, 0); // a broken copy: freed before anything is written into it
        std::array<int64_t, Slots> want = sim;
        for (int k = 1; k < FlagsPerNote; ++k) {
            int64_t w = 0;
            for (int b = 0; b < 6; ++b) {
                const size_t at = static_cast<size_t>((k - 1) * 6 + b);
                if (at < bytes.size())
                    w |= static_cast<int64_t>(static_cast<unsigned char>(bytes[at])) << (8 * b);
            }
            want[static_cast<size_t>(t * FlagsPerNote + k)] = w;
        }
        for (int g = 0; g < FlagsPerNote / Group; ++g) {
            const int fg = t * FlagsPerNote + g * Group;
            bool differs = false;
            for (int j = 0; j < Group; ++j)
                differs |= want[static_cast<size_t>(fg + j)] != sim[static_cast<size_t>(fg + j)];
            if (differs)
                step(fg / Group, want);
        }
        const int ctr = (ctr_[static_cast<size_t>(s)] + 1) & 127;
        header(t, PackHeader(bytes, n.icon, s, ctr)); // the commit
        const int old = area;
        area = t;
        ctr_[static_cast<size_t>(s)] = ctr;
        if (old >= 0)
            header(old, 0);
    }
}

void Notebook::Words(const Step& s) {
    step_group_ = s.group;
    word_ = s.words;
    for (int j = 0; j < Group; ++j)
        mirror_[static_cast<size_t>(s.group * Group + j)] = s.words[static_cast<size_t>(j)];
}

void Notebook::BeginSave() {
    BuildSteps();
    dirty_any_ = false;
    for (const Note& n : notes_)
        dirty_any_ |= n.dirty;
    step_at_ = 0;
    saving_ = !steps_.empty();
    if (saving_) {
        Words(steps_[0]);
        step_until_ms_ = now_ms_ + StepMs;
    }
}

void Notebook::Tick(int64_t now) {
    now_ms_ = now;
    if (saving_) {
        if (now < step_until_ms_)
            return;
        if (++step_at_ < steps_.size()) {
            Words(steps_[step_at_]);
            step_until_ms_ = now + StepMs;
            return;
        }
        saving_ = false;
        steps_.clear();
        return;
    }
    if (!dirty_any_) {
        flush_ = false;
        return;
    }
    if (loaded_ && (flush_ || now - last_edit_ms_ >= SaveDelayMs)) {
        flush_ = false;
        BeginSave();
    }
}

} // namespace acnh::note
