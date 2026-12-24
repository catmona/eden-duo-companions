// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_critters.h"
#include "acnh_lang.h"

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {
using namespace pub;

namespace {
bool Vowel(uint32_t c) {
    static constexpr std::u32string_view V = U"\u0430\u0435\u0451\u0438\u043e\u0443\u044b\u044d\u044e\u044f\u0410\u0415\u0401\u0418\u041e\u0423\u042b\u042d\u042e\u042f"
                                              U"aeiouyAEIOUY\u00e4\u00f6\u00fc\u00c4\u00d6\u00dc\u00e9\u00e8\u00ea\u00eb\u00e0\u00e2\u00ee\u00ef\u00f4\u00fb\u00f9\u00e6\u0153";
    return V.find(static_cast<char32_t>(c)) != std::u32string_view::npos;
}
bool Consonant(uint32_t c) {
    return ((c | 0x20) >= 'a' && (c | 0x20) <= 'z' && !Vowel(c)) || c == 0xdf || c == 0xe7 ||
           (c >= 0x410 && c <= 0x44f && !Vowel(c) && (c | 0x20) != 0x44a && (c | 0x20) != 0x44c);
}
bool Unspaced(uint32_t c) {
    return (c >= 0x1100 && c <= 0x11ff) || (c >= 0x2e80 && c <= 0x9fff) || (c >= 0xac00 && c <= 0xd7ff) ||
           (c >= 0xf900 && c <= 0xfaff) || (c >= 0xff00 && c <= 0xffef) || c >= 0x20000;
}
bool Kata(uint32_t c) {
    return (c >= 0x30a1 && c <= 0x30ff) || (c >= 0xff66 && c <= 0xff9f);
}
bool Hira(uint32_t c) {
    return c >= 0x3041 && c <= 0x309f;
}
// WHY: Japanese and Chinese typesetting starts no line with these signs and ends none with an opening bracket
bool StartsNoLine(uint32_t c) {
    static constexpr std::u32string_view S = U"\u3041\u3043\u3045\u3047\u3049\u3063\u3083\u3085\u3087\u308e\u30a1\u30a3\u30a5\u30a7\u30a9\u30c3"
                                              U"\u30e3\u30e5\u30e7\u30ee\u30f5\u30f6\u30fc\u30fb\u3001\u3002\u300d\u300f\u3011\uff09\uff01\uff1f\u301c\uff5e"
                                              U"\u3005\u3095\u3096\u3099\u309a\u309b\u309c\u309d\u309e\u30fd\u30fe\u3009\u300b\uff0c\uff0e\uff1a\uff1b\uff61\uff63"
                                              U"\uff64\uff65\uff67\uff68\uff69\uff6a\uff6b\uff6c\uff6d\uff6e\uff6f\uff70\uff9e\uff9f)!?.,:;";
    return S.find(static_cast<char32_t>(c)) != std::u32string_view::npos;
}
bool EndsNoLine(uint32_t c) {
    return c == 0x3008 || c == 0x300a || c == 0x300c || c == 0x300e || c == 0x3010 || c == 0xff08 || c == 0xff62 || c == '(';
}
bool Digit(uint32_t c) {
    return (c >= '0' && c <= '9') || (c >= 0xff10 && c <= 0xff19);
}
bool MayPart(uint32_t a, uint32_t b) {
    return (Unspaced(a) || Unspaced(b)) && !StartsNoLine(b) && !EndsNoLine(a) && !Digit(a);
}
bool AfterOf(uint32_t a) {
    return a == 0x306e || a == 0x7684;
}
bool WordStart(uint32_t a, uint32_t b) {
    return MayPart(a, b) && !Hira(b) && (Kata(a) != Kata(b) || Hira(a) || Unspaced(a) != Unspaced(b));
}
// WHY: the last words the game's German ItemName lists use in 2 or more compounds, then those of its Dutch creatures; without one a name is cut at a plain syllable
constexpr std::string_view Tails[] = {
    "modell", "boden", "tapete", "kleid", "wand", "teppich", "spross", "setzling", "rucksack", "tisch", "brille",
    "schirm", "schuhe", "shirt", "tasche", "jacke", "stiefel", "türkranz", "gemälde", "türschild", "mütze",
    "fliesenwand", "fliesenboden", "faltermodell", "helm", "turnschuhe", "lampe", "pulli", "perücke", "regal",
    "stuhl", "rock", "mantel", "socken", "statue", "maschine", "schild", "reif", "strumpfhose", "hose", "uniform",
    "sonnenbrille", "krone", "wandschmuck", "schürze", "ventilator", "wandschirm", "stapel", "bäumchen", "tischchen",
    "maske", "sandalen", "figur", "söckchen", "girlande", "schrank", "anzug", "kopftuch", "täschchen", "falter",
    "krebs", "kasten", "gewand", "schnecke", "tulpe", "schaufel", "wanduhr", "hemd", "kimono", "frisiertisch",
    "spieler", "zaun", "leggings", "strümpfe", "stab", "pantoffeln", "barschmodell", "becken", "pfannkuchen", "bett",
    "schwert", "brett", "waschbecken", "trennwand", "kamera", "fernseher", "kommode", "aufsteller", "tafel", "gerät",
    "kostüm", "anlage", "jeanshose", "pullover", "robe", "hocker", "geschenk", "shorts", "weste", "trägertop",
    "strickmütze", "laterne", "kissen", "kanne", "skulptur", "hängelampe", "kuchen", "dose", "werkzeugkasten",
    "hortensienspross",
    "vlinder", "sprinkhaan", "kever", "schelp", "garnaal", "kreeft", "inktvis", "pissebed", "anemoon", "komkommer",
    "makreel", "goudvis", "schildpad", "beestje", "mandje",
};
struct Cp {
    size_t at;
    uint32_t c;
};
std::vector<Cp> Points(const std::string& t) {
    std::vector<Cp> out;
    for (size_t i = 0; i < t.size();) {
        const auto b = static_cast<unsigned char>(t[i]);
        const int n = b < 0x80 ? 1 : b < 0xe0 ? 2 : b < 0xf0 ? 3 : 4;
        uint32_t c = n == 1 ? b : b & (0x3f >> (n - 1));
        for (int k = 1; k < n && i + k < t.size(); ++k)
            c = (c << 6) | (static_cast<unsigned char>(t[i + k]) & 0x3f);
        out.push_back({i, c});
        i += n;
    }
    return out;
}
bool Onset(const std::vector<Cp>& c, size_t p, size_t e) {
    static constexpr std::string_view Two[] = {"ch", "ph", "th", "qu", "st", "sp", "pl", "pr", "bl", "br", "kl", "kr",
                                               "gl", "gr", "fl", "fr", "dr", "tr", "pf", "zw", "kn", "gn", "wr", "vl", "sch",
                                               "spr", "str", "spl", "pfl", "pfr"};
    const auto low = [&](size_t i) { return i < e && c[i].c < 0x80 ? static_cast<char>(c[i].c | 0x20) : '\0'; };
    if (p + 1 < e && Consonant(c[p].c) && Vowel(c[p + 1].c))
        return true;
    for (const std::string_view o : Two) {
        size_t i = 0;
        while (i < o.size() && low(p + i) == o[i])
            ++i;
        if (i == o.size() && p + i < e && (Vowel(c[p + i].c) || (o == "sch" && Consonant(c[p + i].c) && p + i + 1 < e &&
                                                                  Vowel(c[p + i + 1].c))))
            return true;
    }
    return false;
}

bool Digraph(const std::vector<Cp>& c, size_t p) {
    const auto low = [&](size_t i) { return c[i].c < 0x80 ? static_cast<char>(c[i].c | 0x20) : '\0'; };
    const char x = low(p - 1), y = low(p);
    return (y == 'h' && (x == 'c' || x == 'p' || x == 't' || x == 's')) || (x == 'c' && y == 'k') ||
           (x == 'q' && y == 'u') || (x == 's' && y == 'c' && p + 1 < c.size() && low(p + 1) == 'h');
}

size_t Seam(const std::vector<Cp>& c, size_t s, size_t e, const std::string& t) {
    std::string word;
    for (size_t p = s; p < e; ++p) {
        const std::string one = t.substr(c[p].at, (p + 1 < c.size() ? c[p + 1].at : t.size()) - c[p].at);
        word += one.size() == 1 && one[0] >= 'A' && one[0] <= 'Z' ? std::string(1, static_cast<char>(one[0] | 0x20)) : one;
    }
    size_t best = 0;
    for (const std::string_view tail : Tails)
        if (tail.size() > best && tail.size() < word.size() && word.ends_with(tail))
            best = tail.size();
    for (size_t p = s + 3; best && p < e; ++p)
        if (c[p].at - c[s].at == word.size() - best)
            return p;
    return 0;
}

bool Lines(TextWidth& w, const std::string& t, int px, int fit, int left, NameCuts how, bool unspaced, std::vector<std::string>* out) {
    if (DrawnW(w, t, px) <= fit)
        return out->push_back(t), true;
    if (left <= 1)
        return false;
    for (size_t i = t.size(); i-- > 1;) {
        if ((t[i] != ' ' && t[i] != '-') || (i + 1 < t.size() && (t[i + 1] == ' ' || (t[i] == ' ' && t[i + 1] == '-'))))
            continue;
        const std::string a = t.substr(0, t.find_last_not_of(' ', i) + 1), b = t.substr(i + 1);
        std::vector<std::string> rest;
        if (!a.empty() && !b.empty() && DrawnW(w, a, px) <= fit && Lines(w, b, px, fit, left - 1, how, unspaced, &rest)) {
            out->push_back(a), out->insert(out->end(), rest.begin(), rest.end());
            return true;
        }
    }
    if (how == NameCuts::None)
        return false;
    const std::vector<Cp> c = Points(t);
    struct Cut {
        int rank;
        size_t at;
        bool hyphen;
    };
    std::vector<Cut> cuts;
    for (size_t s = 0; s < c.size();) {
        size_t e = s;
        while (e < c.size() && c[e].c != ' ' && c[e].c != '-')
            ++e;
        const auto off = [&](size_t p) { return std::abs(static_cast<int>(s + e) - 2 * static_cast<int>(p)); };
        for (size_t p = s + 1; unspaced && p < e; ++p) {
            const uint32_t a = c[p - 1].c, b = c[p].c;
            if (!MayPart(a, b))
                continue;
            cuts.push_back({off(p) + (WordStart(a, b) ? 0 : AfterOf(a) ? 100 : 200), c[p].at, false});
        }
        const size_t seam = unspaced ? 0 : Seam(c, s, e, t);
        if (seam)
            cuts.push_back({off(seam), c[seam].at, true});
        for (size_t p = s + 3; !unspaced && how == NameCuts::Syllables && p + 3 <= e; ++p) {
            if (Digraph(c, p))
                continue;
            bool nice = Onset(c, p, e);
            for (size_t q = p; nice && q-- > s && q + 3 >= p && Consonant(c[q].c);)
                nice = !Onset(c, q, e);
            if (nice)
                cuts.push_back({off(p) + 200, c[p].at, true});
        }
        s = e + 1;
    }
    std::stable_sort(cuts.begin(), cuts.end(), [](const Cut& x, const Cut& y) { return x.rank < y.rank; });
    for (const Cut& k : cuts) {
        const std::string a = t.substr(0, k.at) + (k.hyphen ? "-" : "");
        std::vector<std::string> rest;
        if (DrawnW(w, a, px) <= fit && Lines(w, t.substr(k.at), px, fit, left - 1, how, unspaced, &rest)) {
            out->push_back(a), out->insert(out->end(), rest.begin(), rest.end());
            return true;
        }
    }
    return false;
}
} // namespace

bool WithoutSpaces(const std::string& t) {
    const std::vector<Cp> c = Points(t);
    return std::any_of(c.begin(), c.end(), [](const Cp& p) { return Unspaced(p.c); });
}

std::vector<WordCut> WordStarts(const std::string& t) {
    std::vector<WordCut> out;
    const std::vector<Cp> c = Points(t);
    for (size_t p = 1; p < c.size(); ++p) {
        const uint32_t a = c[p - 1].c, b = c[p].c;
        const bool clear = WordStart(a, b);
        if (a != ' ' && a != '-' && b != ' ' && b != '-' && (clear || (AfterOf(a) && MayPart(a, b))))
            out.push_back({c[p].at, clear});
    }
    return out;
}

// WHY: the runtime wraps a name past NameFits on its own and the lab does not, so the break is made here for both
std::string BreakName(TextWidth& w, const std::string& t, int px, int wrap, int* extra, NameCuts cuts) {
    *extra = 0;
    const int fit = NameFits(wrap);
    std::vector<std::string> lines;
    const bool unspaced = WithoutSpaces(t);
    bool done = false;
    for (const int n : {2, 3})
        for (const NameCuts how : {NameCuts::None, NameCuts::Seams, NameCuts::Syllables})
            if (!done && (how <= cuts || (unspaced && how == NameCuts::Seams)) && (n == 2 || cuts != NameCuts::None)) {
                lines.clear();
                done = Lines(w, t, px, fit, n, how, unspaced, &lines);
            }
    if (!done) {
        *extra = 1;
        size_t sp = t.find(' ');
        while (sp != std::string::npos && (sp + 1 >= t.size() || t[sp + 1] == ' ' || t[sp + 1] == '-'))
            sp = t.find(' ', sp + 1);
        return sp == std::string::npos ? t : t.substr(0, t.find_last_not_of(' ', sp) + 1) + "\n" + t.substr(sp + 1);
    }
    std::string out;
    for (const std::string& l : lines)
        out += (out.empty() ? "" : "\n") + l;
    *extra = static_cast<int>(lines.size()) - 1;
    return out;
}

namespace {
constexpr int MusTextW = 198, NameLine = 22;

bool Prop(const char* name) {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char v[PROP_VALUE_MAX] = {};
    return __system_property_get(name, v) > 0 && v[0] == '1';
#else
    (void)name;
    return false;
#endif
}

std::string Cap(std::string s) {
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z')
        s[0] = static_cast<char>(s[0] - 'a' + 'A');
    return s;
}

std::string Lower(std::string s) {
    if (!s.empty() && s[0] >= 'A' && s[0] <= 'Z')
        s[0] = static_cast<char>(s[0] - 'A' + 'a');
    return s;
}

std::string ClockText(int h, bool de) {
    h = ((h % 24) + 24) % 24;
    return de ? std::to_string(h) + " Uhr"
              : std::to_string(h % 12 == 0 ? 12 : h % 12) + (h < 12 ? " AM" : " PM");
}

// WHY: the game day turns at 5 AM
std::vector<int> HoursLeft(int h) {
    std::vector<int> v;
    for (int x = h;; x = (x + 1) % 24) {
        v.push_back(x);
        if (x == 4 || v.size() >= 24)
            break;
    }
    return v;
}

std::string WhenText(uint32_t hrs, int h, bool de, bool* now) {
    *now = hrs & (1u << h);
    if (hrs == 0xffffffu)
        return de ? "ganztags" : "all day";
    if (*now) {
        int e = h, n = 0;
        while (n < 24 && (hrs & (1u << ((e + 1) % 24))))
            e = (e + 1) % 24, ++n;
        return (de ? "bis " : "until ") + ClockText(e + 1, de);
    }
    for (const int x : HoursLeft(h))
        if (hrs & (1u << x))
            return (de ? "ab " : "from ") + ClockText(x, de);
    return {};
}

const char* KindWord(int k, bool de) {
    static const char* const En[] = {"Bug", "Fish", "Sea creature", "Fossil", "Art"};
    static const char* const De[] = {"Insekt", "Fisch", "Meerestier", "Fossil", "Kunst"};
    return (de ? De : En)[std::clamp(k, 0, 4)];
}

void FossilSplit(const std::string& en, std::string& set, std::string& part) {
    static const std::unordered_set<std::string> Parts = {"skull", "torso", "tail", "tip", "chest", "pelvis",
                                                          "neck", "body", "wing", "side"};
    std::vector<std::string> w;
    for (size_t a = 0; a < en.size();) {
        size_t b = en.find(' ', a);
        if (b == std::string::npos)
            b = en.size();
        if (b > a)
            w.push_back(en.substr(a, b - a));
        a = b + 1;
    }
    std::string side;
    if (!w.empty() && (w[0] == "right" || w[0] == "left"))
        side = w[0], w.erase(w.begin());
    std::vector<std::string> tail;
    while (w.size() > 1 && Parts.contains(w.back()))
        tail.insert(tail.begin(), w.back()), w.pop_back();
    set.clear();
    for (const auto& x : w)
        set += (set.empty() ? "" : " ") + x;
    part = side;
    for (const auto& x : tail)
        part += (part.empty() ? "" : " ") + x;
    if (tail.empty())
        part.clear(), set = en;
}

}

// WHY: the game has no fossil set table we read, so sets come from splitting English names; no rarity value is read, so the price stands in
void Publisher::BuildMuseumPage(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    const bool force = Prop("debug.acnh.museum");
    const bool ok = cat && lang >= 0 && mus_known && !wings[0].items.empty();
    const bool clk = ok && s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12;
    const bool here = force || s.stage_name.starts_with("IdrMuseum");
    if (here && !mm_was)
        mm_visit = (mm_visit + 1) % 900;
    mm_was = here;
    uint64_t key = Mix(0x3a43, static_cast<uint64_t>(lang + 2));
    key = Mix(key, (uint64_t(ok) << 1) | uint64_t(clk) | (uint64_t(force) << 2) | (uint64_t(here) << 3) |
                       (uint64_t(mm_visit) << 4));
    key = Mix(key, clk ? (uint64_t(s.mo) << 16) | (uint64_t(s.h) << 8) | uint64_t(s.hemi + 1) : 0);
    key = Mix(key, mus_key);
    key = Mix(key, xs.collect_ok ? MixBytes(1, xs.collect_bits.data(), xs.collect_bits.size()) : 0);
    if (o_mm.key == key)
        return;
    o_mm.Clear();
    o_mm.key = key;
    Out& o = o_mm;
    o.I("mm.force", force ? 1 : 0);
    o.I("mm.ok", ok ? 1 : 0);
    o.I("mm.here", here ? 1 : 0);
    o.I("mm.in", here ? 1 : 0);
    o.I("mm.visit", mm_visit);
    const bool de = lang == static_cast<int>(Lang::EUde);
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const auto name = [&](uint16_t id) { return ItemTitle(s, id); };
    std::unordered_set<uint16_t> donated(s.donated.begin(), s.donated.end());
    const auto wing_of = [&](uint16_t id) {
        for (int k = 0; k < 5; ++k)
            if (std::find(wings[k].items.begin(), wings[k].items.end(), id) != wings[k].items.end())
                return k;
        return -1;
    };
    int got = 0, all = 0;
    for (int k = 0; ok && k < 3; ++k)
        got += wings[k].got, all += static_cast<int>(wings[k].items.size());
    o.T("mm.wing", ok ? (de ? "Tiere" : "Critters") : "");
    o.T("mm.wing.n", ok ? std::to_string(got) + " / " + std::to_string(all) : "");
    o.I("mm.wing.pct", ok && all ? got * 1000 / all : 0);
    const std::string owl = NpcLabel("Blathers");
    o.T("mm.owl.name", owl.empty() ? std::string{} : Msg("String/Npc/STR_SNpcName", owl, "Blathers"));
    o.T("mm.owl.poster", owl.empty() ? std::string{} : std::string{Key} + "ui/tposter?k=3&w=384&h=480&who=" + owl);
    const int slots = std::min<int>(s.pocket_slots, 40);
    const int give = ok ? std::min<int>(static_cast<int>(mus_give.size()), 4) : 0;
    for (int j = 0; j < 4; ++j) {
        const std::string p = "mm.give." + std::to_string(j) + ".";
        if (j >= give) {
            for (const char* f : {"icon", "name", "kind", "n", "line"})
                o.T(p + f, "");
            continue;
        }
        const uint16_t id = mus_give[static_cast<size_t>(j)];
        int cnt = 0;
        for (int i = 0; i < slots; ++i)
            cnt += !s.pockets[i].Empty() && s.pockets[i].id == id;
        o.T(p + "icon", std::string{Key} + "icon/item/" + std::to_string(id) + "?s=96&trim=1");
        o.T(p + "name", name(id));
        o.T(p + "kind", KindWord(std::max(wing_of(id), 0), de));
        o.T(p + "n", cnt > 1 ? "x" + std::to_string(cnt) : "");
        o.T(p + "line", name(id) + (cnt > 1 ? " x" + std::to_string(cnt) : ""));
    }
    o.I("mm.give.n", ok ? give : -1);
    o.T("mm.give.more", ok && mus_give.size() > 4
                            ? (de ? "und " + std::to_string(mus_give.size() - 4) + " weitere"
                                  : "and " + std::to_string(mus_give.size() - 4) + " more")
                            : "");
    struct Row {
        int k;
        uint16_t uid, item;
        int64_t price;
        uint32_t hrs;
    };
    std::vector<Row> now, later, rare;
    if (clk)
        for (int k = 0; k < 3; ++k)
            for (const auto& c : cat->Critters(k)) {
                const uint32_t hrs = CritterHours(*cat, k, c.item, s.mo, s.hemi);
                if (!hrs)
                    continue;
                const auto* it = cat->FindItem(c.item);
                const Row r{k, c.uid, c.item, it && it->price > 0 ? it->price / 4 : 0, hrs};
                bool out_now = false;
                const bool today = !WhenText(hrs, s.h, de, &out_now).empty();
                if (!donated.contains(c.item)) {
                    if (out_now)
                        now.push_back(r);
                    else if (today)
                        later.push_back(r);
                }
                if (xs.collect_ok && today && !xs.Collected(c.item))
                    rare.push_back(r);
            }
    const auto by_price = [](const Row& a, const Row& b) { return a.price > b.price; };
    std::stable_sort(now.begin(), now.end(), by_price);
    std::stable_sort(rare.begin(), rare.end(), by_price);
    const auto pic = [](const Row& r, int w, int h) {
        return std::string{Key} + "ui/crit/pic/" + std::to_string(r.k) + "/" + std::to_string(r.uid) +
               "?w=" + std::to_string(w) + "&h=" + std::to_string(h);
    };
    {
        const auto out_k = [&](int k) { return std::count_if(now.begin(), now.end(), [k](const Row& r) { return r.k == k; }); };
        const auto nb = out_k(0), ns = out_k(2);
        std::string t;
        if (clk && (nb || ns)) {
            t = (de ? "Museum: " : "Museum: ") + std::to_string(nb + ns) + (de ? " jetzt zu fangen" : " to catch now");
        } else if (clk) {
            t = de ? "Museum: alle Insekten und Meerestiere von jetzt gespendet"
               : "Museum: all bugs and sea creatures out now donated";
        }
        o.T("mm.bar", t);
        o.I("mm.bar.ok", t.empty() ? 0 : 1);
    }
    const size_t rr = xs.collect_ok ? std::min<size_t>(rare.size(), 3) : 0;
    std::erase_if(now, [&](const Row& r) {
        return std::any_of(rare.begin(), rare.begin() + static_cast<std::ptrdiff_t>(rr),
                           [&](const Row& q) { return q.item == r.item; });
    });
    const size_t rows = std::min<size_t>(now.size(), 5);
    for (size_t i = 0; i < 5; ++i) {
        const std::string p = "mm.out." + std::to_string(i) + ".";
        if (i >= rows) {
            for (const char* f : {"icon", "name", "sub", "price"})
                o.T(p + f, "");
            o.I(p + "bx", 0);
            o.I(p + "ny", 0);
            continue;
        }
        const Row& r = now[i];
        const CritterInfo info = FindCritterInfo(*cat, r.k, r.item);
        bool on = false;
        std::string place = r.k == 2 ? (de ? "Tauchen" : "Diving") : info.place[de ? 1 : 0];
        const std::string when = WhenText(r.hrs, s.h, de, &on);
        const auto join = [&] { return place + (place.empty() ? "" : ", ") + when; };
        // WHY: the line under the name is one line (pipeline patch_rdmap1.py MUS_W) so the price row stays level across the row
        if (DrawnW(widths, join(), 20) > NameFits(MusTextW))
            place = place.substr(0, place.find(" ("));
        std::string sub = DrawnW(widths, join(), 20) > NameFits(MusTextW) ? when : join();
        int two = 0;
        const std::string nm = BreakName(widths, name(r.item), 26, MusTextW, &two, NameCuts::None);
        o.T(p + "icon", pic(r, 96, 58));
        o.T(p + "name", nm);
        o.I(p + "ny", two ? -28 : 0);
        o.T(p + "sub", sub);
        o.T(p + "price", r.price ? Num(r.price) : "");
        o.I(p + "bx", r.price ? -DrawnW(widths, Num(r.price), 26) : 0);
    }
    o.I("mm.out.n", clk ? static_cast<int64_t>(rows) : -1);
    std::string more;
    if (clk && (now.size() > rows || !later.empty())) {
        const size_t m = now.size() - rows;
        if (m)
            more = std::to_string(m) + (de ? " weitere jetzt da" : " more out now");
        if (!later.empty())
            more += (more.empty() ? "" : ", ") + std::to_string(later.size()) +
                    (de ? " später heute" : " later today");
    }
    o.T("mm.more", more);
    struct Set {
        std::string name;
        int got = 0;
        uint16_t miss = 0;
        std::vector<std::pair<std::string, bool>> parts;
    };
    std::vector<Set> sets;
    if (ok) {
        std::unordered_map<std::string, size_t> at;
        for (const uint16_t id : wings[3].items) {
            std::string set, part;
            FossilSplit(cat->ItemName(Lang::USen, id), set, part);
            if (part.empty())
                continue;
            auto [it, fresh] = at.try_emplace(set, sets.size());
            if (fresh)
                sets.push_back({set});
            Set& z = sets[it->second];
            const bool got = donated.contains(id);
            z.got += got;
            if (!got && !z.miss)
                z.miss = id;
            z.parts.emplace_back(part, got);
        }
        std::erase_if(sets, [](const Set& z) { return z.got == 0 || z.got == static_cast<int>(z.parts.size()); });
        std::stable_sort(sets.begin(), sets.end(), [](const Set& a, const Set& b) {
            return a.got * 100 / static_cast<int>(a.parts.size()) > b.got * 100 / static_cast<int>(b.parts.size());
        });
    }
    const size_t fos = std::min<size_t>(sets.size(), 4);
    for (size_t i = 0; i < 4; ++i) {
        const std::string p = "mm.fos." + std::to_string(i) + ".";
        if (i >= fos) {
            for (const char* f : {"name", "n", "need", "icon"})
                o.T(p + f, "");
            continue;
        }
        const Set& z = sets[i];
        o.T(p + "icon", z.miss ? std::string{Key} + "icon/item/" + std::to_string(z.miss) + "?s=72&trim=1" : std::string{});
        o.T(p + "name", Cap(z.name));
        o.T(p + "n", std::to_string(z.got) + " / " + std::to_string(z.parts.size()));
        std::string need;
        for (const auto& [part, got] : z.parts)
            if (!got)
                need += (need.empty() ? (de ? "Fehlt: " : "Need: ") : ", ") + part;
        o.T(p + "need", need);
    }
    o.I("mm.fos.n", ok ? static_cast<int64_t>(fos) : -1);
    o.T("mm.fos.more", sets.size() > fos ? (de ? "und " : "and ") + std::to_string(sets.size() - fos) +
                                               (de ? " weitere" : " more")
                                         : "");
    for (size_t i = 0; i < 3; ++i) {
        const std::string p = "mm.rare." + std::to_string(i) + ".";
        if (i >= rr) {
            for (const char* f : {"icon", "name", "sub"})
                o.T(p + f, "");
            continue;
        }
        const Row& r = rare[i];
        bool on = false;
        const std::string when = WhenText(r.hrs, s.h, de, &on);
        o.T(p + "icon", pic(r, 96, 58));
        o.T(p + "name", name(r.item));
        o.T(p + "sub", std::string{KindWord(r.k, de)} + ", " + when);
    }
    o.I("mm.rare.n", clk && xs.collect_ok ? static_cast<int64_t>(rr) : -1);
}

// WHY: a mystery island's layout, name, rocks, fruit, dig spots and bottles have no reader
void Publisher::BuildMystery(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    const bool force = Prop("debug.acnh.mystery");
    const bool on = force || s.stage_name.starts_with("MysteryTour");
    const bool clk = cat && lang >= 0 && s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12;
    if (on && !mz_was)
        ++mz_visit;
    mz_was = on;
    uint64_t key = Mix(0x3157, static_cast<uint64_t>(lang + 2));
    key = Mix(key, (uint64_t(on) << 1) | uint64_t(clk) | (uint64_t(mz_visit) << 2));
    key = Mix(key, clk ? (uint64_t(s.mo) << 16) | (uint64_t(s.h) << 8) | uint64_t(s.hemi + 1) : 0);
    key = Mix(key, xs.collect_ok ? MixBytes(1, xs.collect_bits.data(), xs.collect_bits.size()) : 0);
    const int slots = std::min<int>(s.pocket_slots, 40);
    key = Mix(key, s.pockets_ok ? 1 : 0);
    for (int i = 0; i < slots; ++i)
        key = Mix(key, s.pockets[i].Empty() ? 0 : s.pockets[i].id + 1);
    if (o_mz.key == key)
        return;
    o_mz.Clear();
    o_mz.key = key;
    Out& o = o_mz;
    o.I("mz.on", on ? 1 : 0);
    o.I("mz.visit", mz_visit);
    const bool de = lang == static_cast<int>(Lang::EUde);
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const bool ok = on && clk && xs.collect_ok;
    o.I("mz.ok", ok ? 1 : 0);
    struct Row {
        uint16_t uid, item;
        int64_t price;
    };
    std::vector<Row> kind_rows[3], kind_finds[3];
    for (int k = 0; k < 3; ++k) {
        std::vector<Row>& rows = kind_rows[k];
        std::vector<Row>& finds = kind_finds[k];
        if (ok)
            for (const auto& c : cat->Critters(k)) {
                if (xs.Collected(c.item) || !(CritterHours(*cat, k, c.item, s.mo, s.hemi) & (1u << s.h)))
                    continue;
                // WHY: the rod's junk is in the fish table, and the two dived ones are sea creatures
                if (k == 1) {
                    const std::string en = cat->ItemName(Lang::USen, c.item);
                    if (en == "boot" || en == "old tire" || en == "empty can" || en == "squid" || en == "sea butterfly")
                        continue;
                }
                const auto* it = cat->FindItem(c.item);
                // WHY: the dive table (SeafoodStatusParam) also holds the Pearl (UnitIconPearl) and the communicator part (UnitIconPirateQuest); ItemParam names the 40 creatures "FtrDiveFish.."
                if (k == 2 && it && !it->res_name.starts_with("FtrDiveFish")) {
                    finds.push_back({c.uid, c.item, 0});
                    continue;
                }
                rows.push_back({c.uid, c.item, it && it->price > 0 ? it->price / 4 : 0});
            }
        std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.price > b.price; });
    }
    // WHY: the column beside the map is 892 px from the first pill to 18 px above the card's bottom; rows fill it
    constexpr int PerRow = 2, MaxRows = 6, HeadH = 72, RowH = 80, RowGap = 18, BandGap = 35, EmptyH = 28, MoreGap = 18,
                  MoreH = 20, ColumnH = 892;
    std::vector<std::string> names_k[3];
    std::vector<int> extra_k[3], row_h[3], row_at[3];
    for (int k = 0; k < 3; ++k) {
        for (size_t i = 0; i < kind_rows[k].size() && i < 12; ++i) {
            int extra = 0;
            names_k[k].push_back(BreakName(widths, ItemTitle(s, kind_rows[k][i].item), 20, MzNameW, &extra, NameCuts::Syllables));
            extra_k[k].push_back(extra);
        }
        int at = 0;
        for (int r = 0; r < MaxRows; ++r) {
            int h = 52;
            for (size_t i = static_cast<size_t>(r * PerRow); i < static_cast<size_t>((r + 1) * PerRow) && i < extra_k[k].size(); ++i)
                h = std::max(h, 40 + NameLine * extra_k[k][i]);
            row_h[k].push_back(h);
            row_at[k].push_back(at);
            at += h + RowGap;
        }
    }
    int band_rows[3] = {};
    for (int k = 0; k < 3; ++k)
        band_rows[k] = kind_rows[k].empty() ? 0 : 1;
    auto has_more = [&](int k) { return static_cast<int>(kind_rows[k].size()) > band_rows[k] * PerRow; };
    auto last_top = [&](int k) { return row_at[k][band_rows[k] - 1]; };
    auto band_h = [&](int k) {
        return HeadH + (band_rows[k] ? last_top(k) + row_h[k][band_rows[k] - 1] : EmptyH) + (has_more(k) ? MoreGap + MoreH : 0);
    };
    auto total = [&] { return 2 * BandGap + band_h(0) + band_h(1) + band_h(2); };
    for (;;) {
        int best = -1, most = 0;
        for (int k = 0; k < 3; ++k) {
            const int hidden = static_cast<int>(kind_rows[k].size()) - band_rows[k] * PerRow;
            if (band_rows[k] == 0 || band_rows[k] >= MaxRows || hidden <= most)
                continue;
            ++band_rows[k];
            if (total() <= ColumnH)
                best = k, most = hidden;
            --band_rows[k];
        }
        if (best < 0)
            break;
        ++band_rows[best];
    }
    for (;;) {
        int most = 1, cut = -1;
        for (int k = 0; k < 3; ++k)
            if (band_rows[k] > most)
                most = band_rows[k], cut = k;
        if (total() <= ColumnH || cut < 0)
            break;
        --band_rows[cut];
    }
    int band_y = 0;
    for (int k = 0; k < 3; ++k) {
        const std::vector<Row>& rows = kind_rows[k];
        const std::vector<Row>& finds = kind_finds[k];
        const std::string p = "mz." + std::to_string(k) + ".";
        o.I(p + "y", band_y);
        const int top_y = band_y;
        o.I(p + "rows", band_rows[k]);
        o.I(p + "my", band_rows[k] > 0 ? top_y + last_top(k) + row_h[k][band_rows[k] - 1] + MoreGap - RowH : top_y);
        band_y += band_h(k) + BandGap;
        o.I(p + "n", ok ? static_cast<int64_t>(rows.size()) : -1);
        o.T(p + "none", ok && rows.empty() ? (de ? "Gerade nichts Neues" : "Nothing new out now") : "");
        static const char* const En[] = {"bugs", "fish", "sea creatures"};
        static const char* const De[] = {"Insekten", "Fische", "Meerestiere"};
        const int64_t top = rows.empty() ? 0 : rows.front().price;
        const std::string head = ok ? std::to_string(rows.size()) + " " + (de ? De : En)[k] +
                                          (top > 0 ? (de ? ", bis" : ", up to") : "")
                                    : "";
        o.T(p + "head", head);
        o.T(p + "top", ok && top > 0 ? Num(top) : "");
        o.I(p + "tp", ok && top > 0 ? 1 : 0);
        o.I(p + "hw", DrawnW(widths, head, 26));
        std::string tail;
        for (size_t i = 0; i < finds.size(); ++i)
            tail += (i ? ", " : (de ? (rows.empty() ? "Beim Tauchen: " : ". Beim Tauchen auch: ")
                                    : (rows.empty() ? "Diving finds: " : ". Diving also finds: "))) +
                    ItemTitle(s, finds[i].item);
        std::string names = tail;
        for (size_t n = rows.size(); n > 0; --n) {
            names.clear();
            for (size_t i = 0; i < n; ++i)
                names += (i ? ", " : "") + ItemTitle(s, rows[i].item);
            if (n < rows.size())
                names += (de ? " und " : " and ") + std::to_string(rows.size() - n) + (de ? " weitere" : " more");
            names += tail;
            if (DrawnW(widths, names, 20) <= 600) // WHY: about 10% of the room is kept for the runtime font
                break;
        }
        o.T(p + "names", names);
        const size_t pn = std::min<size_t>(rows.size(), static_cast<size_t>(band_rows[k] * PerRow));
        o.I(p + "pn", static_cast<int64_t>(pn));
        o.T(p + "more", rows.size() > pn ? (de ? "und " : "and ") + std::to_string(rows.size() - pn) +
                                               (de ? " weitere" : " more")
                                         : std::string{});
        for (size_t i = 0; i < 12; ++i) {
            const std::string q = p + std::to_string(i) + ".";
            o.T(q + "pic", i < pn ? std::string{Key} + "ui/crit/pic/" + std::to_string(k) + "/" +
                                        std::to_string(rows[i].uid) + "?w=72&h=72"
                                  : std::string{});
            const int at = top_y + (i / PerRow < MaxRows ? row_at[k][i / PerRow] : 0) - static_cast<int>(i / PerRow) * RowH;
            o.T(q + "name", i < pn ? names_k[k][i] : std::string{});
            o.I(q + "ny", at);
            o.I(q + "dy", at);
            o.I(q + "py", at + (i < pn ? extra_k[k][i] * NameLine : 0));
            const std::string price = i < pn && rows[i].price > 0 ? Num(rows[i].price) : std::string{};
            o.T(q + "price", price);
            o.I(q + "bx", price.empty() ? 0 : -DrawnW(widths, price, 26));
        }
        // WHY: trim=1 drops each menu icon texture's own margin, which differs between tools
        static const char* const Tool[] = {"Net", "Fishingrod", "ShellFishAsari"};
        o.T(p + "icon", ok ? std::string{Key} + "icon/menu/" + Tool[k] + "?s=58&trim=1" : std::string{});
    }
    o.T("mz.home.icon", std::string{Key} + "icon/npc/" + NpcLabel("Wilbur") + "?s=96");
    o.T("mz.home.name", Msg("String/Npc/STR_SNpcName", NpcLabel("Wilbur"), "Wilbur"));
    int free = 0;
    for (int i = 0; i < slots; ++i)
        free += s.pockets[i].Empty() ? 1 : 0;
    const bool pk = on && cat && s.pockets_ok;
    o.I("mz.pk", pk ? 1 : 0);
    std::string free_t = !pk ? "" : de ? std::to_string(free) + (free == 1 ? " freier Platz" : " freie Plätze")
                                       : std::to_string(free) + (free == 1 ? " free space" : " free spaces");
    struct Tool {
        const char* kind;
        const char* en;
        const char* de;
    };
    static const Tool kTools[] = {{"Net", "Net", "Kescher"},        {"FishingRod", "Fishing rod", "Angel"},
                                  {"Shovel", "Shovel", "Schaufel"}, {"Axe", "Axe", "Axt"},
                                  {"Ladder", "Ladder", "Leiter"},   {"Slingshot", "Slingshot", "Schleuder"}};
    int with = 0;
    for (int t = 0; t < 6; ++t) {
        const std::string q = "mz.t." + std::to_string(t) + ".";
        const uint32_t kind = Crc32(kTools[t].kind);
        uint16_t got = 0, any = 0;
        if (pk) {
            const ToolPick tp = PickTool(*cat, s, slots, kind, t == 3);
            got = tp.got;
            any = tp.any;
        }
        with += got ? 1 : 0;
        const uint16_t id = got ? got : any;
        o.T(q + "icon", id ? std::string{Key} + "icon/item/" + std::to_string(id) + "?s=64&trim=1" : std::string{});
        o.T(q + "name", !pk ? "" : got ? ItemTitle(s, got) : de ? kTools[t].de : kTools[t].en);
        o.T(q + "sub", !pk || got ? "" : (de ? "nicht dabei" : "not with you"));
        o.I(q + "dy", pk && got ? 17 : 0);
    }
    o.I("mz.t.with", with);
    if (pk) {
        const std::string w6 = std::to_string(with) + (de ? " von 6 " : " of 6 ");
        const std::string longer = free_t + "  ·  " + w6 + (de ? "Werkzeugen dabei" : "tools with you");
        free_t = DrawnW(widths, longer, 20) <= 330 ? longer : free_t + "  ·  " + w6 + (de ? "Werkzeuge" : "tools");
    }
    o.T("mz.pk.free", free_t);
    o.T("mz.pk.nf", pk ? std::to_string(free) : "");
    o.T("mz.pk.title", !pk ? "" : on ? (de ? "Deine Taschen" : "Your pockets") : (de ? "Für die Insel packen" : "Pack for the island"));
    o.T("mz.pk.nfw", !pk ? "" : de ? (free == 1 ? "Platz frei" : "Plätze frei") : (free == 1 ? "space free" : "spaces free"));
    o.T("mz.t.withw", !pk ? "" : de ? std::to_string(with) + " von 6 Werkzeugen dabei" : std::to_string(with) + " of 6 tools with you");
}

}
