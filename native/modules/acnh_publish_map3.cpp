// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <string>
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
constexpr int MusTextW = 198, MzNameW = 128;
// WHY: the runtime wraps a name past NameFits on its own and the lab does not, so the break is made here and both
// draw the same lines; the pipeline grows a two-line name upward by the line pitch this returns 1 for
std::string BreakName(TextWidth& w, const std::string& t, int px, int wrap, int* two) {
    *two = 0;
    if (DrawnW(w, t, px) <= NameFits(wrap))
        return t;
    for (size_t sp = t.rfind(' '); sp != std::string::npos && sp > 0; sp = t.rfind(' ', sp - 1)) {
        if (DrawnW(w, t.substr(0, sp), px) <= NameFits(wrap)) {
            *two = 1;
            return t.substr(0, sp) + "\n" + t.substr(sp + 1);
        }
    }
    *two = 1;
    return t;
}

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

std::string ForYou(const std::string& v, bool de) {
    struct F {
        const char *lab, *en, *dt;
    };
    static const F Fs[] = {
        {"hgh", "Buy clothes she has today", "Kauf ihre Kleidung von heute"},
        {"skk", "Buy shoes, bags and hats", "Kauf Schuhe, Taschen und Hüte"},
        {"slo", "Buy shrub starts to plant", "Kauf Strauchsetzlinge zum Pflanzen"},
        {"cml", "Buy a mystery rug or wall", "Kauf einen Wunderteppich oder eine Tapete"},
        {"cmlB", "Buy a mystery rug or wall", "Kauf einen Wunderteppich oder eine Tapete"},
        {"hgc", "Dress to her theme for a gift", "Zieh dich nach ihrem Thema an, für ein Geschenk"},
        {"bey", "Sell him fish for 1.5 times the price", "Verkauf ihm Fische zum 1,5-fachen Preis"},
        {"chy", "Sell him bugs for 1.5 times the price", "Verkauf ihm Insekten zum 1,5-fachen Preis"},
        {"boc", "Buy turnips to sell this week", "Kauf Rüben für diese Woche"},
        {"gul", "Dig up his 5 lost parts", "Grab seine 5 verlorenen Teile aus"},
        {"gulB", "Dig up his 5 lost parts", "Grab seine 5 verlorenen Teile aus"},
        {"gstA", "Catch his 5 pieces for a gift", "Fang seine 5 Teile, für ein Geschenk"},
        {"gstB", "Catch his 5 pieces for a gift", "Fang seine 5 Teile, für ein Geschenk"},
    };
    for (const auto& f : Fs)
        if (v == f.lab)
            return de ? f.dt : f.en;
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
        const std::string nm = BreakName(widths, name(r.item), 26, MusTextW, &two);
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

void Publisher::BuildVisitorsToday(const live::LiveSnapshot& s) {
    const bool de = lang == static_cast<int>(Lang::EUde);
    uint64_t key = Mix(0x7157, static_cast<uint64_t>(lang + 2));
    for (const auto& v : vis_today)
        key = MixBytes(key, v.data(), v.size());
    key = Mix(key, (uint64_t(s.kabu_sun) << 32) ^ uint64_t(s.wallet + 1));
    key = Mix(key, s.clock_ok ? uint64_t(s.h) + 1 : 0);
    if (o_vt.key == key)
        return;
    o_vt.Clear();
    o_vt.key = key;
    Out& o = o_vt;
    const size_t n = std::min<size_t>(vis_today.size(), 4);
    o.I("vt.n", static_cast<int64_t>(n));
    for (size_t i = 0; i < 4; ++i) {
        const std::string p = "vt." + std::to_string(i) + ".";
        if (i >= n) {
            for (const char* f : {"icon", "name", "what", "where", "for"})
                o.T(p + f, "");
            continue;
        }
        const std::string& v = vis_today[i];
        o.T(p + "icon", std::string{Key} + "icon/npc/" + v + "?s=96");
        o.T(p + "name", Msg("String/Npc/STR_SNpcName", v, v));
        std::string what = VisitWhat(v, de), where = VisitWhere(v, de), mine = ForYou(v, de);
        if (v == "boc" && s.kabu_sun > 0) {
            what = std::to_string(s.kabu_sun) + (de ? " Sternis pro Rübe" : " Bells a turnip");
            if (s.wallet >= 0) {
                const int64_t buy = s.wallet / (int64_t(s.kabu_sun) * 10) * 10;
                mine = de ? "Dein Geld reicht für " + Num(buy) + " Rüben" : "Your Bells buy " + Num(buy) + " turnips";
            }
        }
        o.T(p + "what", what);
        o.T(p + "where", where);
        o.T(p + "for", mine);
    }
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
    // WHY: the column beside the island's map holds seven rows of two critters; each kind gets one row (or none),
    // then each further row goes to the kind with the most critters still hidden; a kind shows at most twelve
    constexpr int PerRow = 2, AllRows = 7, MaxRows = 6, HeadH = 66, RowH = 88, BandGap = 30, EmptyH = 40;
    int band_rows[3] = {};
    int left = AllRows;
    for (int k = 0; k < 3; ++k)
        band_rows[k] = kind_rows[k].empty() ? 0 : 1, left -= band_rows[k];
    while (left > 0) {
        int best = -1, most = 0;
        for (int k = 0; k < 3; ++k)
            if (const int hidden = static_cast<int>(kind_rows[k].size()) - band_rows[k] * PerRow;
                band_rows[k] > 0 && band_rows[k] < MaxRows && hidden > most)
                best = k, most = hidden;
        if (best < 0)
            break;
        ++band_rows[best], --left;
    }
    int band_y = 0;
    for (int k = 0; k < 3; ++k) {
        const std::vector<Row>& rows = kind_rows[k];
        const std::vector<Row>& finds = kind_finds[k];
        const std::string p = "mz." + std::to_string(k) + ".";
        o.I(p + "y", band_y);
        const int top_y = band_y;
        o.I(p + "rows", band_rows[k]);
        band_y += HeadH + (band_rows[k] ? band_rows[k] * RowH : EmptyH) + BandGap;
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
            int two = 0;
            const std::string nm = i < pn ? BreakName(widths, ItemTitle(s, rows[i].item), 20, MzNameW, &two) : std::string{};
            o.T(q + "name", nm);
            // WHY: a two-line name grows upward so the price rows stay level across the row, and its disc rises by half a
            // line so the block stays centred on it (pipeline MZ_NAME_W)
            o.I(q + "ny", top_y - (two ? 22 : 0));
            o.I(q + "dy", top_y - (two ? 11 : 0));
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
