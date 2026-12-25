// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_goods.h"
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>

#include "acnh_catalog.h"
#include "acnh_close_mark.h"
#include "acnh_lang.h"

namespace acnh {

using namespace pub;

namespace {
constexpr size_t Langs = static_cast<size_t>(Lang::Count);
struct Words {
    const char* name;
    std::array<const char*, Langs> by;
};
constexpr Words OwnWords[] = {
    {"txt.coll.art", {"Art", "Arte", "Art", "Art", "Kunst", "Arte", "Art", "Arte", "Kunst", "Искусство", "美術品", "미술품", "艺术品", "藝術品"}},
    {"txt.coll.flowers", {"Flowers", "Flores", "Fleurs", "Flowers", "Blumen", "Flores", "Fleurs", "Fiori", "Bloemen", "Цветы", "花", "꽃", "花", "花"}},
    {"txt.coll.all", {"All", "Todo", "Tout", "All", "Alle", "Todo", "Tout", "Tutto", "Alles", "Все", "すべて", "전체", "全部", "全部"}},
    {"txt.coll.miss", {"Missing", "Faltan", "Manquantes", "Missing", "Fehlende", "Faltan", "Manquantes", "Mancanti", "Ontbreekt", "Недостающие", "未入手", "미수집", "未获得", "未獲得"}},
};
}

void Publisher::CollStatus(Out& o) {
    o.I("ui.coll", page != 2 ? 0 : coll_open ? (coll_by_tab ? coll::Closed : 0) + coll_tab : close_mark::Leaving(coll_closed, live::NowMs(), coll_close_ms) ? coll::Closed : 0);
    const size_t l = lang >= 0 && lang < static_cast<int>(Langs) ? static_cast<size_t>(lang) : 0;
    for (const Words& w : OwnWords)
        o.T(w.name, w.by[l]);
}

bool Publisher::CollAction(std::string_view n, int64_t v) {
    const int64_t ms = static_cast<int64_t>(live::NowMs());
    if (n == "coll_open") {
        const bool home = page != 2;
        if (home && !Action("ui_open", 22))
            return false;
        coll_home = home;
        if (v != 0 && std::find(coll::Tabs.begin(), coll::Tabs.end(), v) != coll::Tabs.end())
            coll_tab = static_cast<int>(v);
        coll_open = 1;
        coll_by_tab = false;
        art_page.Open(ms + 180);
        ++ui_nav;
        if (home)
            ui_back = ui_nav;
        return true;
    }
    if (n == "coll_close") {
        if (coll_open && coll_home) {
            coll_home = false;
            return Action("ui_open", 25);
        }
        if (coll_open) {
            coll_open = 0;
            coll_closed = true;
            coll_close_ms = live::NowMs();
            ++ui_nav;
        }
        return true;
    }
    if (n == "coll_tab") {
        if (!coll_open || std::find(coll::Tabs.begin(), coll::Tabs.end(), v) == coll::Tabs.end())
            return false;
        if (v != coll_tab) {
            coll_tab = static_cast<int>(v);
            coll_by_tab = true;
            art_page.Open(ms + 80);
            ++ui_nav;
        }
        return true;
    }
    if (n == "art_sel")
        return art_page.Pick(v, ms);
    if (n == "art_pick") {
        art_page.Filter(false, ms);
        return art_page.Pick(v, ms);
    }
    if (n == "art_filter")
        return art_page.Filter(v == 1, ms);
    return false;
}

void Publisher::BuildCollection(const live::LiveSnapshot& s) {
    constexpr int N = coll::ArtPage::N;
    const int64_t ms = static_cast<int64_t>(live::NowMs());
    if (s.stage_name == "Title") {
        art_page.Set({}, {}, false, ms);
    } else if (s.donated_ok && s.pockets_ok) {
        std::array<bool, N> have{}, bad{};
        const size_t slots = std::min(s.pockets.size(), static_cast<size_t>(std::max<int>(s.pocket_slots, 0)));
        const auto held = [&](uint16_t id) {
            for (size_t i = 0; id && i < slots; ++i)
                if (!s.pockets[i].Empty() && s.pockets[i].id == id)
                    return true;
            return false;
        };
        for (int a = 0; a < N; ++a) {
            const coll::Artwork& w = coll::Artworks[a];
            have[a] = std::find(s.donated.begin(), s.donated.end(), w.id) != s.donated.end() || held(w.id);
            bad[a] = held(w.fake);
        }
        art_page.Set(have, bad, true, ms);
    }
    if (art_page.Facts(ms)) {
        o_coll.ints = art_page.ints;
        o_coll.texts = art_page.texts;
    }
    BuildArtV5(s);
    const coll::Artwork& a = art_page.Sel();
    const uint64_t key = Mix(Mix(a.id, static_cast<uint64_t>(lang)), static_cast<bool>(s.case_table));
    if (key == o_art.key || lang < 0 || !services.catalog)
        return;
    o_art.Clear();
    o_art.key = key;
    char label[16];
    std::snprintf(label, sizeof label, "art_%05d", a.id);
    auto t = coll::Plaque(Msg("TalkSys/SYS_Museum_Art", label));
    if (t[0].empty())
        t = {a.title, "", a.artist};
    const auto& hint = a.hint[std::clamp<int>(lang, 0, 13)];
    // WHY: patch_r1223fu31.art_card: a name wider than its line takes a second one, 30 px high, and the lines under it move down
    constexpr int NameW = 264, NameLine = 30;
    const std::string title = pub::FitName(widths, ItemTitle(s, a.id), 26, NameW, 2, true);
    o_art.T("art.name", title);
    o_art.I("art.ndy", title.find('\n') != std::string::npos ? NameLine : 0);
    o_art.T("art.title", t[0]);
    o_art.T("art.title2", t[1]);
    o_art.T("art.artist", t[2]);
    o_art.T("art.real", hint[0]);
    o_art.T("art.fake", hint[1]);
    o_art.I("art.long", !t[1].empty());
}

void Publisher::BuildArtV5(const live::LiveSnapshot& s) {
    if (lang < 0 || !services.catalog || !s.donated_ok || !s.pockets_ok)
        return;
    constexpr int N = coll::ArtPage::N;
    const coll::Artwork& sel = art_page.Sel();
    const int at = static_cast<int>(&sel - coll::Artworks.data());
    const size_t slots = std::min(s.pockets.size(), static_cast<size_t>(std::max<int>(s.pocket_slots, 0)));
    const auto held = [&](uint16_t id) {
        for (size_t i = 0; id && i < slots; ++i)
            if (!s.pockets[i].Empty() && s.pockets[i].id == id)
                return true;
        for (const auto& it : s.chest)
            if (id && !it.Empty() && it.id == id)
                return true;
        return false;
    };
    uint64_t key = Mix(Mix(Mix(static_cast<uint64_t>(lang), static_cast<uint64_t>(at)), s.chest_hash), s.visitor_ok);
    key = Mix(key, s.case_table != nullptr);
    key = MixStr(key, s.visitor_label);
    for (const auto d : s.donated)
        key = Mix(key, d);
    for (size_t i = 0; i < slots; ++i)
        key = Mix(key, s.pockets[i].Empty() ? 0 : s.pockets[i].id);
    if (key == o_artv5.key)
        return;
    o_artv5.Clear();
    o_artv5.key = key;
    const bool de = lang == static_cast<int>(Lang::EUde);
    const auto num = [](int64_t v) { return std::to_string(v); };
    const auto name = [&](uint16_t id) {
        return ItemTitle(s, id);
    };
    // WHY: a list wider than its line ends in "+2", not in half a name
    const auto join = [&](const std::string& head, const std::vector<std::string>& v, int room) {
        std::string o = head;
        for (size_t i = 0; i < v.size(); ++i) {
            const std::string t = o + (i ? ", " : "") + v[i];
            const size_t rest = v.size() - i - 1;
            if (i > 0 && DrawnW(widths, t + (rest ? " +" + num(static_cast<int64_t>(rest)) : ""), 20) > NameFits(room))
                return o + " +" + num(static_cast<int64_t>(rest + 1));
            o = t;
        }
        return o;
    };
    constexpr int HeldLineW = 258, HeldUp = 16;
    // WHY: these works' fakes change at night
    constexpr std::array<uint16_t, 5> Haunted{1337, 6, 12535, 66, 28};
    const auto first = [](const std::string& n) { return n.substr(0, n.find(' ')); };
    int done = 0, mine = 0;
    std::vector<std::string> own, fakes, haunt;
    for (int a = 0; a < N; ++a) {
        const coll::Artwork& w = coll::Artworks[a];
        const bool d = std::find(s.donated.begin(), s.donated.end(), w.id) != s.donated.end();
        const bool h = held(w.id);
        done += d;
        mine += h && !d;
        if (h)
            own.push_back(first(name(w.id)));
        if (held(w.fake))
            fakes.push_back(first(name(w.id)));
        if (std::find(Haunted.begin(), Haunted.end(), w.id) != Haunted.end())
            haunt.push_back(first(name(w.id)));
        const std::string p = "art.v5." + num(a) + ".";
        o_artv5.I(p + "st", d ? 1 : h ? 2 : 0);
        o_artv5.T(p + "pic", "module:acnh/ui/coll/icon?id=" + num(w.id) + "&w=104&h=76" + (d ? "" : "&off=1"));
    }
    o_artv5.I("art.v5.n", N);
    // WHY: patch_r1223fu31.art_title: the title pill is 100 px wider where the page's own word does not fit
    constexpr int TitleW = 115, TitleMore = 100;
    const std::string word = OwnWords[0].by[static_cast<size_t>(std::clamp<int>(lang, 0, static_cast<int>(Langs) - 1))];
    const bool wide = DrawnW(widths, word, 34) > NameFits(TitleW);
    o_artv5.I("art.v5.hw", wide ? 1 : 0);
    o_artv5.I("art.v5.hx", wide ? TitleMore : 0);
    o_artv5.I("art.v5.sel", at);
    o_artv5.I("art.v5.sel.x", at % 9 * 129);
    o_artv5.I("art.v5.sel.y", at / 9 * 92);
    o_artv5.T("art.v5.sub", de ? num(done) + " von " + num(N) + " gespendet" : num(done) + " of " + num(N) + " donated");
    o_artv5.T("art.v5.h", de ? "Alle Werke" : "All works");
    const bool d = std::find(s.donated.begin(), s.donated.end(), sel.id) != s.donated.end();
    o_artv5.T("art.v5.pic", "module:acnh/ui/coll/pic?id=" + num(sel.id) + "&w=164&h=236&top=1");
    o_artv5.T("art.v5.state", d ? (de ? "Im Museum" : "In the museum")
                              : held(sel.id) ? (de ? "Du hast ein echtes" : "You have a real one")
                                             : (de ? "Noch nicht gespendet" : "Not donated yet"));
    o_artv5.I("art.v5.two", sel.fake != 0);
    o_artv5.T("art.v5.nofake", de ? "Davon gibt es keine Fälschung" : "There is no fake of this one");
    o_artv5.T("art.v5.f0", own.empty() && fakes.empty() ? (de ? "Du hast keine" : "You hold none")
                           : de ? "Du hast " + num(static_cast<int64_t>(own.size() + fakes.size())) + " Werke"
                                : "You hold " + num(static_cast<int64_t>(own.size() + fakes.size())) + " works");
    std::string f0b = own.empty() && fakes.empty() ? (de ? "in Taschen oder Lager" : "in pockets or storage") : "";
    const std::string real_w = de ? "Echt: " : "Real: ", fake_w = de ? "Fälschung: " : "Fake: ";
    // WHY: patch_r1223fu31.art_card: the names take a second line, broken after a name, and both lines of the card move up for it
    const auto lines = [&](const std::string& head, const std::vector<std::string>& v, int rows) {
        std::vector<std::string> out{head};
        for (size_t i = 0; i < v.size(); ++i) {
            const size_t rest = v.size() - i - 1;
            const std::string more = rest ? " +" + num(static_cast<int64_t>(rest)) : std::string{}, t = v[i] + (rest ? "," : "");
            const std::string on = out.back() + (i && !out.back().empty() ? " " : "") + t;
            const bool last = static_cast<int>(out.size()) == rows;
            if (i == 0 || DrawnW(widths, on + (last ? more : std::string{}), 20) <= NameFits(HeldLineW))
                out.back() = on;
            else if (!last && DrawnW(widths, t + (rows == static_cast<int>(out.size()) + 1 ? more : std::string{}), 20) <= NameFits(HeldLineW))
                out.push_back(t);
            else {
                if (out.back().ends_with(','))
                    out.back().pop_back();
                out.back() += " +" + num(static_cast<int64_t>(rest + 1));
                break;
            }
        }
        std::string s;
        for (const std::string& l : out)
            s += (s.empty() ? "" : "\n") + l;
        return s;
    };
    if (!own.empty() && !fakes.empty())
        f0b = lines(real_w, own, 1) + "\n" + lines(fake_w, fakes, 1);
    else if (!own.empty() || !fakes.empty())
        f0b = lines(own.empty() ? fake_w : real_w, own.empty() ? fakes : own, 2);
    o_artv5.T("art.v5.f0b", f0b);
    o_artv5.I("art.v5.fy0", f0b.find('\n') != std::string::npos ? -HeldUp : 0);
    o_artv5.T("art.v5.f1", de ? num(static_cast<int64_t>(haunt.size())) + " Fälschungen ändern sich nachts"
                              : num(static_cast<int64_t>(haunt.size())) + " fakes change at night");
    // WHY: patch_r1223fu31.art_card: a list wider than its line takes a second one, and both lines of the card move up for it
    constexpr int HauntW = 658, HauntUp = 16;
    std::string all_haunt;
    for (const auto& n : haunt)
        all_haunt += (all_haunt.empty() ? "" : ", ") + n;
    const bool two = DrawnW(widths, all_haunt, 20) > NameFits(HauntW);
    o_artv5.T("art.v5.f1b", two ? join("", haunt, HauntW * 9 / 5) : all_haunt);
    o_artv5.I("art.v5.fy", two ? -HauntUp : 0);
    const bool here = s.visitor_ok && s.visitor_label == "fox";
    o_artv5.I("art.v5.redd", here);
    const std::string left = de ? num(N - done - mine) + " Werke fehlen noch" : num(N - done - mine) + " works still to find";
    const std::string f2 = here ? (de ? "Reiner ist heute da" : "Redd is here today")
                           : s.visitor_ok ? (de ? "Reiner ist heute weg" : "Redd isn't here today")
                                          : left;
    o_artv5.T("art.v5.f2", f2);
    o_artv5.T("art.v5.f2b", s.visitor_ok ? left : "");
    o_artv5.T("art.v5.f3", "");
    o_artv5.T("art.v5.f3b", "");
}

}
