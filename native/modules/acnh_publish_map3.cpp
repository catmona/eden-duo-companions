// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <numeric>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_crit_sky.h"
#include "acnh_critters.h"
#include "acnh_lang.h"
#include "acnh_tour_list.h"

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
// WHY: the last words the game's German ItemName lists use in 2 or more compounds, then those of its German and its Dutch creatures; without one a name is cut at a plain syllable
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
    "schwanz", "schrecke", "anbeterin", "mantis", "larvenhaut", "jungfer", "grille", "käfer", "hirschkäfer", "wanze",
    "skarabäus", "schneeflocke", "fragment", "feder", "schildkröte", "krabbe", "schmerle", "barsch", "fisch", "hecht",
    "kopf", "flosser", "schnapper", "makrele", "alge", "muschel", "wurm", "strudelwurm", "schreckenkrebs", "schwamm",
    "tintenfisch",
    "vlinder", "sprinkhaan", "kever", "schelp", "garnaal", "kreeft", "inktvis", "pissebed", "anemoon", "komkommer",
    "makreel", "goudvis", "schildpad", "beestje", "mandje",
    "page", "rijder", "waterwants", "schildwants", "hertkever", "blaadje", "bloesemblaadje", "veer", "ooggoudvis", "kruiper", "grondel",
    "kopvis", "doopvontschelp",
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
std::string BreakName(TextWidth& w, const std::string& t, int px, int wrap, int* extra, NameCuts cuts, bool words_first) {
    *extra = 0;
    const int fit = NameFits(wrap);
    std::vector<std::string> lines;
    const bool unspaced = WithoutSpaces(t);
    bool done = false;
    const auto attempt = [&](int n, NameCuts how) {
        if (done || (how > cuts && !(unspaced && how == NameCuts::Seams)) || (n > 2 && cuts == NameCuts::None))
            return;
        lines.clear();
        done = Lines(w, t, px, fit, n, how, unspaced, &lines);
    };
    if (words_first)
        for (const int n : {2, 3})
            attempt(n, NameCuts::None);
    for (const int n : {2, 3})
        for (const NameCuts how : {NameCuts::None, NameCuts::Seams, NameCuts::Syllables})
            attempt(n, how);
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
// WHY: patch_r1223fu30.py _museum_tiles draws the names this wide, "horned beetle" needs it
constexpr int MusNameW = 208;
constexpr int NoGiveUp = 106;
constexpr int NameLine = 22, NameRise = 28;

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

std::string WhenText(const critday::Stay& stay, int need, int h, bool de) {
    if (stay.any)
        return de ? "jeden Tag" : "any day";
    if (stay.from != h)
        return (de ? "ab " : "from ") + critday::ClockWord(stay.from % 24, de);
    return stay.all_day  ? (de ? "ganztags" : "all day")
           : stay.by_sky ? critday::WhileText(need, de)
                         : (de ? "bis " : "until ") + critday::ClockWord(stay.to % 24, de);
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
    const bool ok = cat && lang >= 0 && mus_known && s.donated_ok && !wings[0].items.empty();
    const bool clk = ok && s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12 &&
                     CritterHoursRead(*cat, 0) && CritterHoursRead(*cat, 1) && CritterHoursRead(*cat, 2);
    const bool here = force || s.stage_name.starts_with("IdrMuseum");
    if (here && !mm_was)
        mm_visit = (mm_visit + 1) % 900;
    mm_was = here;
    uint64_t key = Mix(0x3a43, static_cast<uint64_t>(lang + 2));
    key = Mix(key, (uint64_t(ok) << 1) | uint64_t(clk) | (uint64_t(force) << 2) | (uint64_t(here) << 3) |
                       (uint64_t(mm_visit) << 4) | (uint64_t(s.clock_ok) << 32));
    key = Mix(key, clk ? (uint64_t(s.mo) << 24) | (uint64_t(s.d) << 16) | (uint64_t(s.h) << 8) | uint64_t(s.hemi + 1) : 0);
    key = Mix(key, (static_cast<uint64_t>(s.y) << 16) | (static_cast<uint64_t>(s.hemi + 1) << 8) | (s.case_table ? 1 : 0));
    key = Mix(key, WeatherKey());
    key = Mix(key, mus_key);
    key = Mix(key, (uint64_t(s.reg_y) << 16) | (uint64_t(s.reg_m) << 8) | s.reg_d);
    key = Mix(key, xs.collect_ok ? MixBytes(1, xs.collect_bits.data(), xs.collect_bits.size()) : 0);
    if (o_mm.key == key)
        return;
    o_mm.Clear();
    o_mm.key = key;
    Out& o = o_mm;
    o.I("mm.force", force ? 1 : 0);
    o.I("mm.ok", ok ? 1 : 0);
    o.I("mm.here", here ? 1 : 0);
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
                            ? (de ? "und " + std::to_string(mus_give.size() - 4) + (mus_give.size() == 5 ? " weiteres" : " weitere")
                                  : "and " + std::to_string(mus_give.size() - 4) + " more")
                            : "");
    struct Row {
        int k;
        uint16_t uid, item;
        int64_t price;
        critday::Stay stay;
        int need;
    };
    std::vector<Row> now, later, rare, missing;
    int unsure = 0, open = 0, open_bugs = 0;
    const std::vector<int> sky = WeatherDay();
    if (clk)
        for (int k = 0; k < 3; ++k)
            for (const auto& c : cat->Book(k)) {
                const critday::Months m = CritterMonths(*cat, k, c.item, s);
                const int need = CritterWeather(*cat, k, c.item);
                const bool maybe = !donated.contains(c.item) && critday::At(m, need, sky, s.h, s.h) == facts::May::Unknown;
                open += maybe;
                open_bugs += k != 1 && maybe;
                unsure += sky.size() == 24 && maybe;
                const critday::Stay stay = critday::Next(m, need, sky, s.h, s.h, 24);
                const auto* it = cat->FindItem(c.item);
                const Row r{k, c.uid, c.item, it && it->price > 0 ? it->price / 4 : 0, stay, need};
                if (!donated.contains(c.item) && std::find(mus_give.begin(), mus_give.end(), c.item) == mus_give.end())
                    missing.push_back(r);
                if (!stay)
                    continue;
                if (!donated.contains(c.item))
                    (stay.from == s.h ? now : later).push_back(r);
                if (xs.collect_ok && !xs.Collected(c.item))
                    rare.push_back(r);
            }
    const auto by_price = [](const Row& a, const Row& b) { return a.stay.any != b.stay.any ? b.stay.any : a.price > b.price; };
    std::stable_sort(now.begin(), now.end(), by_price);
    std::stable_sort(rare.begin(), rare.end(), by_price);
    std::vector<critday::Soon> soon;
    if (now.empty() && !missing.empty()) {
        std::vector<int> todo(missing.size());
        std::iota(todo.begin(), todo.end(), 0);
        const auto of = [&](int i) -> const Row& { return missing[static_cast<size_t>(i)]; };
        soon = critday::Sort(todo, s.mo, s.h, sky, [&](int i) { return CritterMonths(*cat, of(i).k, of(i).item, s); }, [&](int i) { return of(i).need; },
                             [&](int i, int mo) { return CritterHours(*cat, of(i).k, of(i).item, mo, s.hemi); }).soon;
    }
    std::vector<Row> shown = now;
    for (const critday::Soon& c : soon)
        shown.push_back(missing[static_cast<size_t>(c.i)]);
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
        } else if (clk && open_bugs && sky.size() != 24) {
            t = de ? "Museum: Was da ist, hängt vom Wetter ab" : "Museum: what is out depends on the weather";
        } else if (clk && open_bugs) {
            t = de ? "Museum: bei Schnee unsicher, was da ist" : "Museum: not sure what is out in the snow";
        } else if (clk) {
            t = de ? "Museum: alle Insekten und Meerestiere von jetzt gespendet"
               : "Museum: all bugs and sea creatures out now donated";
        }
        o.T("mm.bar", t);
        o.I("mm.bar.ok", t.empty() ? 0 : 1);
    }
    const size_t rr = xs.collect_ok ? std::min<size_t>(rare.size(), 3) : 0;
    const int up = ok && !give ? -NoGiveUp : 0;
    size_t rows = std::min<size_t>(shown.size(), 5);
    std::string out_name[5];
    int more_lines[5] = {}, row_lines[3] = {}, row_dy[3] = {};
    const auto break_names = [&] {
        for (size_t i = 0; i < rows; ++i)
            out_name[i] = BreakName(widths, name(shown[i].item), 26, MusNameW, &more_lines[i], NameCuts::Syllables, true);
        return std::count_if(more_lines, more_lines + rows, [](int n) { return n > 0; });
    };
    const auto broken = break_names();
    // WHY: a name grows upward: the third row has room for one line more, else two taller rows fill the card
    const int* two = std::find(more_lines, more_lines + 5, 1);
    if (rows == 5 && broken == 1 && two != more_lines + 5 && soon.empty()) {
        const auto at = shown.begin() + (two - more_lines);
        std::rotate(at, at + 1, shown.begin() + 5);
        break_names();
        row_dy[2] = NameRise / 2;
    } else {
        rows = broken ? std::min<size_t>(rows, 4) : rows;
        for (size_t i = 0; i < rows; ++i)
            row_lines[i / 2] = std::max(row_lines[i / 2], more_lines[i]);
        row_dy[0] = row_lines[0] ? row_lines[0] * NameRise - 8 : 0;
        row_dy[1] = row_dy[0] + row_lines[1] * NameRise;
    }
    for (size_t i = 0; i < 5; ++i) {
        const std::string p = "mm.out." + std::to_string(i) + ".";
        if (i >= rows) {
            for (const char* f : {"icon", "name", "sub", "price"})
                o.T(p + f, "");
            o.I(p + "bx", 0);
            o.I(p + "ny", 0);
            o.I(p + "dy", 0);
            o.I(p + "iy", 0);
            continue;
        }
        const Row& r = shown[i];
        const CritterInfo info = FindCritterInfo(*cat, r.k, r.item);
        std::string place = r.k == 2 ? (de ? "Tauchen" : "Diving") : info.place[de ? 1 : 0];
        const std::string when = soon.empty() ? WhenText(r.stay, r.need, s.h, de)
                                 : soon[i].when == critday::When::Today ? (de ? "Ab " : "From ") + critday::ClockWord(soon[i].at, de)
                                                                        : SoonText(r.k, r.item, soon[i], s);
        const auto join = [&] { return soon.empty() && !place.empty() ? place + ", " + when : when; };
        // WHY: the line under the name is one line (pipeline patch_rdmap1.py MUS_W) so the price row stays level across the row
        if (DrawnW(widths, join(), 20) > NameFits(MusNameW))
            place = info.near[de ? 1 : 0];
        std::string sub = DrawnW(widths, join(), 20) > NameFits(MusNameW) ? when : join();
        o.T(p + "icon", pic(r, 96, 58));
        o.T(p + "name", out_name[i]);
        o.I(p + "ny", up + row_dy[i / 2] - more_lines[i] * NameRise);
        o.I(p + "dy", up + row_dy[i / 2]);
        o.I(p + "iy", up + row_dy[i / 2] - more_lines[i] * NameRise / 2);
        o.T(p + "sub", sub);
        o.T(p + "price", r.price ? Num(r.price) : "");
        o.I(p + "bx", r.price ? -DrawnW(widths, Num(r.price), 26) : 0);
    }
    o.I("mm.out.n", lang < 0 ? -1 : static_cast<int64_t>(rows));
    o.T("mm.lost", ok || lang < 0 ? "" : de ? "Die Museumsliste ist gerade nicht lesbar\nSie erscheint, sobald deine Insel geladen ist" : "The museum's list can't be read right now\nIt shows up once your island is loaded");
    o.I("mm.up", up);
    o.T("mm.out.t", soon.empty() ? (de ? "Jetzt da, fehlt noch" : "Out now, not donated") : de ? "Demnächst" : "Coming up");
    o.T("mm.none", rows || !ok ? "" : !clk ? CrittersUnread(s, de) : got == all ? (de ? "Das Museum hat alle Tiere" : "The museum has every critter") : de ? "Sonst fehlt nichts" : "Nothing else is missing");
    std::string more;
    if (!soon.empty()) {
        more = unsure ? (de ? "Bei Schnee unsicher, was da ist" : "Not sure what is out in the snow")
               : open ? (de ? "Was da ist, hängt vom Wetter ab" : "What is out depends on the weather")
               : de   ? "Alles, was jetzt da ist, ist gespendet"
                      : "Everything out now is donated";
        if (soon.size() > rows)
            more += ", " + std::to_string(soon.size() - rows) + (de ? " weitere später" : " more to come");
    } else if (clk && (now.size() > rows || !later.empty())) {
        const size_t m = now.size() - rows;
        if (m)
            more = std::to_string(m) + (de ? MoreDe(static_cast<int>(m), now[rows].k) : " more") + (de ? " jetzt da" : " out now");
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
                                               (de ? (sets.size() == fos + 1 ? " weiteres" : " weitere") : " more")
                                         : "");
    for (size_t i = 0; i < 3; ++i) {
        const std::string p = "mm.rare." + std::to_string(i) + ".";
        if (i >= rr) {
            for (const char* f : {"icon", "name", "sub"})
                o.T(p + f, "");
            continue;
        }
        const Row& r = rare[i];
        const std::string when = WhenText(r.stay, r.need, s.h, de);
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
    const bool on = force || stage::NookTour(s.stage_name);
    const bool clk = cat && lang >= 0 && s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12 &&
                     CritterHoursRead(*cat, 0) && CritterHoursRead(*cat, 1) && CritterHoursRead(*cat, 2) && wild.ok;
    if (on && !mz_was)
        ++mz_visit;
    mz_was = on;
    const bool bare = on && FindTourPreset(cat, stage::OnTour(s.stage_name) ? s.tour_id : -1, stage::BoatTour(s.stage_name)).field < 0;
    uint64_t key = Mix(0x3157, static_cast<uint64_t>(lang + 2));
    key = Mix(key, bare);
    key = Mix(key, (uint64_t(on) << 1) | uint64_t(clk) | (uint64_t(mz_visit) << 2));
    key = Mix(key, s.case_table != nullptr);
    key = Mix(key, WildKey());
    key = Mix(key, clk ? (uint64_t(s.mo) << 24) | (uint64_t(s.d) << 16) | (uint64_t(s.h) << 8) : 0);
    key = Mix(key, (uint64_t(s.clock_ok) << 32) | uint64_t(s.hemi + 1));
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
    std::string why;
    if (on && lang >= 0 && !ok)
        why = cat && !clk ? CrittersUnread(s, de)
              : de        ? "Was du schon gefangen hast, ist nicht bekannt\nEs erscheint, sobald deine Insel geladen ist"
                          : "What you've caught so far isn't known\nIt shows up once your island is loaded";
    o.T("mz.why", why);
    std::string stays;
    if (ok && wild.tour && wild.mo != s.mo)
        stays = MonthName(wild.mo) + ", " + critday::ClockWord(wild.h, de);
    else if (ok && wild.tour && !tourwild::SameSlot(wild.h, s.h))
        stays = critday::ClockWord(wild.h, de);
    // WHY: MysteryTourParam gives some islands fewer kinds of insects and fish, and the island that is not read can be one of them
    const std::string as_at = stays.empty() ? stays : (de ? (wild.mo != s.mo ? "Wie im " : "Wie um ") : wild.mo != s.mo ? "As in " : "As at ") + stays;
    o.T("mz.when", !ok                     ? std::string{}
                   : wild.open && !stays.empty() ? as_at + (de ? ", evtl. weniger Tiere" : ", maybe fewer critters")
                   : wild.clock && wild.open ? (de ? "Nach deiner Uhr, vielleicht weniger Tiere" : "By your clock, maybe fewer critters")
                   : wild.clock              ? (de ? "Nach deiner eigenen Uhr" : "Shown by your own clock")
                   : !stays.empty()          ? (de ? "Für die Tiere ist es " : "For critters it's ") + stays
                   : wild.open               ? (de ? "Manche Inseln haben weniger Tiere" : "Some islands have fewer critters")
                                             : std::string{});
    struct Row {
        uint16_t uid, item;
        int64_t price;
    };
    std::vector<Row> kind_rows[3], kind_finds[3];
    int wet[3] = {}, dry[3] = {};
    const auto in_book = [&](int k, uint16_t item) {
        const auto& book = cat->Book(k);
        return std::any_of(book.begin(), book.end(), [&](const auto& c) { return c.item == item; });
    };
    for (int k = 0; k < 3; ++k) {
        std::vector<Row>& rows = kind_rows[k];
        std::vector<Row>& finds = kind_finds[k];
        if (ok)
            for (const auto& c : cat->Critters(k)) {
                if (xs.Collected(c.item))
                    continue;
                if (!WildMonths(k, c.uid, c.item, s).Out(s.h))
                    continue;
                // WHY: the tour island's own weather is not read, so what needs rain is not promised there
                if (k < 2 && (!in_book(k, c.item) || CritterWeather(*cat, k, c.item) == 4)) {
                    wet[k] += in_book(k, c.item);
                    continue;
                }
                const auto* it = cat->FindItem(c.item);
                // WHY: the dive table (SeafoodStatusParam) also holds the Pearl (UnitIconPearl) and the communicator part (UnitIconPirateQuest); ItemParam names the 40 creatures "FtrDiveFish.."
                if (k == 2 && it && !it->res_name.starts_with("FtrDiveFish")) {
                    finds.push_back({c.uid, c.item, 0});
                    continue;
                }
                dry[k] += k < 2 && CritterWeather(*cat, k, c.item) == 3;
                rows.push_back({c.uid, c.item, it && it->price > 0 ? it->price / 4 : 0});
            }
        std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.price > b.price; });
    }
    // WHY: patch_r1223fu30.py: the column beside the map is 881 px from the first pill, 18 px under the card's frame, to 18 px above it, 416 px wide from x 786;
    // without a map the card runs from x 20 to x 1226 and the kinds stand side by side in it
    constexpr int ListX = 786, ListW = 416, WideX = 44, WideW = 1158, ColGap = 24, Icon = 56, ColumnH = 881, CardFoot = 47, CardH = ColumnH + CardFoot, CardBox = 934,
                  SeaH = 42, NoneH = 24, MoreGap = 18, MoreH = 20, Pool = 36, Disc = 48, Free = -1, Taken = -2;
    const int kinds = static_cast<int>(!kind_rows[0].empty()) + static_cast<int>(!kind_rows[1].empty()) + static_cast<int>(!kind_rows[2].empty());
    const int block_w = bare && kinds ? (WideW - ColGap * (kinds - 1)) / kinds : ListW;
    tourlist::Sizes sizes;
    sizes.per = !bare ? 2 : kinds == 3 ? 1 : kinds == 2 ? 2 : 4;
    sizes.room = ColumnH - (bare ? SeaH : 0);
    sizes.pool = Pool;
    sizes.side = bare;
    static_assert(ListW / 2 - Icon == MzNameW);
    const int per = sizes.per, cell_w = block_w / per, name_w = cell_w - Icon;
    std::vector<std::string> names_k[3];
    std::vector<int> extra_k[3], slot_k[3];
    tourlist::Kind lists[3];
    for (int k = 0; k < 3; ++k) {
        lists[k].all = static_cast<int>(kind_rows[k].size());
        // WHY: a name with a word that has no seam and is longer than its part of the row takes the whole row; a place left open before it stays open, because the rows go down by price
        for (size_t i = 0; i < kind_rows[k].size(); ++i) {
            const std::string title = ItemTitle(s, kind_rows[k][i].item);
            int extra = 0;
            std::string name = BreakName(widths, title, 20, name_w, &extra, NameCuts::Seams);
            bool wide = false;
            for (size_t a = 0, e = 0; e != std::string::npos; a = e + 1) {
                e = name.find('\n', a);
                wide |= DrawnW(widths, name.substr(a, e - a), 20) > NameFits(name_w);
            }
            wide = wide && per > 1;
            if (wide) {
                name = BreakName(widths, title, 20, block_w - Icon, &extra, NameCuts::None);
                slot_k[k].resize((slot_k[k].size() + static_cast<size_t>(per) - 1) / static_cast<size_t>(per) * static_cast<size_t>(per), Free);
            }
            slot_k[k].push_back(static_cast<int>(i));
            names_k[k].resize(slot_k[k].size()), extra_k[k].resize(slot_k[k].size());
            names_k[k].back() = name, extra_k[k].back() = extra;
            if (wide)
                slot_k[k].resize(slot_k[k].size() + static_cast<size_t>(per) - 1, Taken);
        }
        for (size_t at = 0; at < slot_k[k].size(); at += static_cast<size_t>(per)) {
            int more = 0, n = 0;
            for (size_t i = at; i < std::min(at + static_cast<size_t>(per), slot_k[k].size()); ++i)
                if (slot_k[k][i] >= 0)
                    more = std::max(more, extra_k[k][i]), ++n;
            lists[k].height.push_back(std::max(52, 40 + NameLine * more));
            lists[k].names.push_back(n);
        }
    }
    bool none_k[3], wet_k[3];
    for (int k = 0; k < 3; ++k)
        none_k[k] = ok && kind_rows[k].empty(), wet_k[k] = none_k[k] && wet[k] > 0;
    const std::string none = tourwild::NoneLine(none_k, wet_k, de);
    const bool solo = !none.empty() && kinds == 0;
    // WHY: patch_r1223fu30.py wraps this line at MzMoreW, and beside its picture at ListW - Icon, on up to three lines
    const int none_fit = NameFits(solo ? ListW - Icon : MzMoreW);
    int none_lines = none.empty() ? 0 : 1;
    for (size_t a = 0, end = 0; end < none.size();) {
        const size_t next = std::min(none.find(' ', end + 1), none.size());
        if (DrawnW(widths, none.substr(a, next - a), 20) > none_fit && end > a)
            ++none_lines, a = end + 1;
        end = next;
    }
    const int none_text = NoneH * std::min(none_lines, 3);
    const int none_h = solo ? std::max(none_text, Disc) : none_text;
    sizes.below = none_h;
    // WHY: patch_r1223fu30.py gives this line two rows: how many stand in no row above it, and how many of all of them the rain keeps away
    const int more_w = NameFits(std::min(MzMoreW, block_w));
    const auto more_of = [&](int k, int rows) {
        const int all = lists[k].all, pn = tourlist::NamesIn(lists[k], rows), left = all - pn;
        std::string more = left ? (de ? "und " : "and ") + std::to_string(left) + (de ? MoreDe(left, k) : " more") : std::string{};
        if (pn && wet[k])
            more += (more.empty() ? "" : ", ") + (de ? "bei Regen noch " + std::to_string(wet[k]) : std::to_string(wet[k]) + " more if it rains");
        if (!pn || !dry[k])
            return more;
        const std::string of = std::to_string(dry[k]) + (de ? " von " : " of ") + std::to_string(all);
        const std::string need = of + (de ? " nur ohne Regen" : dry[k] == 1 ? " hides from rain" : " hide from rain");
        if (more.empty())
            return need;
        return DrawnW(widths, more + ", " + need, 20) <= more_w ? more + ", " + need : more + "\n" + need;
    };
    const auto under = [&](int k, int rows) {
        const std::string more = more_of(k, rows);
        return more.empty() ? 0 : MoreGap + MoreH + (more.find('\n') != std::string::npos ? NoneH : 0);
    };
    const tourlist::Fill fill = tourlist::Fit(lists, sizes, under);
    const int tall = fill.tall + (bare ? SeaH : 0);
    const int card_h = !ok || (!bare && fill.tall > ColumnH - sizes.slack) ? CardH : tall + CardFoot;
    o.I("mz.wide", ok && bare ? 1 : 0);
    o.T("mz.card", std::string{Key} + "ui/card?w=" + (bare ? "1206" : "464") + "&h=" + std::to_string(card_h) + "&r=26&c=fffbe8&e=e2d3a6&t=2&sd=6&box=" + std::to_string(CardBox));
    o.T("mz.sea", !ok || !bare ? "" : de ? "Die Karte dieser Insel ist nicht bekannt" : "This island's map isn't known");
    o.I("mz.sea.y", fill.tall + MoreGap);
    int band_y = 0, block = 0, at_slot = 0;
    for (int k = 0; k < 3; ++k) {
        const std::vector<Row>& rows = kind_rows[k];
        const std::vector<Row>& finds = kind_finds[k];
        const std::string p = "mz." + std::to_string(k) + ".";
        const int top_y = band_y, rows_k = fill.rows[k], rows_h = tourlist::RowsH(lists[k], rows_k, fill.gap);
        const int x = bare && rows_k ? WideX + block * (block_w + ColGap) - ListX : 0;
        block += rows_k ? 1 : 0;
        o.I(p + "x", x);
        o.I(p + "y", top_y);
        o.I(p + "rows", rows_k);
        o.I(p + "dash", rows_k && top_y ? 1 : 0);
        o.I(p + "my", top_y + rows_h + MoreGap);
        if (!bare && rows_k)
            band_y += sizes.head + rows_h + under(k, rows_k) + sizes.band;
        o.I(p + "n", ok ? static_cast<int64_t>(rows.size()) : -1);
        static const char* const En[] = {"bugs", "fish", "sea creatures"};
        static const char* const De[] = {"Insekten", "Fische", "Meerestiere"};
        const int64_t top = rows.empty() ? 0 : rows.front().price;
        static const char* const OneEn[] = {"bug", "fish", "sea creature"};
        static const char* const OneDe[] = {"Insekt", "Fisch", "Meerestier"};
        const std::string head = ok ? std::to_string(rows.size()) + " " + (rows.size() == 1 ? (de ? OneDe : OneEn) : (de ? De : En))[k] +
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
                names += (de ? " und " : " and ") + std::to_string(rows.size() - n) + (de ? MoreDe(static_cast<int>(rows.size() - n), k) : " more");
            names += tail;
            if (DrawnW(widths, names, 20) <= 600) // WHY: about 10% of the room is kept for the runtime font
                break;
        }
        o.T(p + "names", names);
        o.I(p + "pn", tourlist::NamesIn(lists[k], rows_k));
        o.T(p + "more", more_of(k, rows_k));
        const int cells = rows_k * per;
        o.I(p + "at", at_slot);
        o.I(p + "cells", cells);
        int row_y = top_y;
        for (int i = 0; i < cells; ++i) {
            if (i && i % per == 0)
                row_y += lists[k].height[static_cast<size_t>(i / per - 1)] + fill.gap;
            const std::string q = "mz.s." + std::to_string(at_slot + i) + ".";
            const size_t c = static_cast<size_t>(i);
            const Row* it = c < slot_k[k].size() && slot_k[k][c] >= 0 ? &rows[static_cast<size_t>(slot_k[k][c])] : nullptr;
            o.I(q + "on", it ? 1 : 0);
            o.T(q + "pic", it ? std::string{Key} + "ui/crit/pic/" + std::to_string(k) + "/" + std::to_string(it->uid) + "?w=72&h=72" : std::string{});
            o.T(q + "name", it ? names_k[k][c] : std::string{});
            o.I(q + "x", x + i % per * cell_w);
            o.I(q + "dy", row_y);
            o.I(q + "py", row_y + (it ? extra_k[k][c] * NameLine : 0));
            o.I(q + "paid", it && it->price > 0 ? 1 : 0);
            o.T(q + "price", it && it->price > 0 ? Num(it->price) : std::string{});
        }
        at_slot += cells;
    }
    for (int i = at_slot; i < Pool; ++i)
        for (const char* f : {".on", ".paid"})
            o.I("mz.s." + std::to_string(i) + f, 0);
    o.T("mz.none", none);
    o.I("mz.none.on", none.empty() ? 0 : 1);
    o.I("mz.none.x", bare ? WideX - ListX : 0);
    o.I("mz.none.y", (bare ? fill.tall - none_h : band_y) + (none_h - none_text) / 2);
    o.I("mz.none.solo", solo ? 1 : 0);
    o.I("mz.none.dy", (none_h - Disc) / 2);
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
