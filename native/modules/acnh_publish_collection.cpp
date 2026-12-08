// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing: the Collection (opened from Pockets) and its art guide (acnh_collection.h).

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>

#include "acnh_catalog.h"
#include "acnh_lang.h"

namespace acnh {

using namespace pub;

namespace {
constexpr size_t Langs = static_cast<size_t>(Lang::Count);
struct Words {
    const char* name;
    std::array<const char*, Langs> by; // in the order of Lang
};
constexpr Words OwnWords[] = {
    {"txt.coll.art", {"Art", "Arte", "Art", "Art", "Kunst", "Arte", "Art", "Arte", "Kunst", "Искусство", "美術品", "미술품", "艺术品", "藝術品"}},
    {"txt.coll.flowers", {"Flowers", "Flores", "Fleurs", "Flowers", "Blumen", "Flores", "Fleurs", "Fiori", "Bloemen", "Цветы", "花", "꽃", "花", "花"}},
    {"txt.coll.all", {"All", "Todo", "Tout", "All", "Alle", "Todo", "Tout", "Tutto", "Alles", "Все", "すべて", "전체", "全部", "全部"}},
    {"txt.coll.miss", {"Missing", "Faltan", "Manquantes", "Missing", "Fehlende", "Faltan", "Manquantes", "Mancanti", "Ontbreekt", "Недостающие", "未入手", "미수집", "未获得", "未獲得"}},
};
} // namespace

void Publisher::CollStatus(Out& o) {
    o.I("ui.coll", page != 2 ? 0 : coll_open ? (coll_by_tab ? coll::Closed : 0) + coll_tab : coll_closed ? coll::Closed : 0);
    const size_t l = lang >= 0 && lang < static_cast<int>(Langs) ? static_cast<size_t>(lang) : 0;
    for (const Words& w : OwnWords)
        o.T(w.name, w.by[l]);
}

bool Publisher::CollAction(std::string_view n, int64_t v) {
    const int64_t ms = static_cast<int64_t>(live::NowMs());
    if (n == "coll_open") {
        const bool home = page != 2; // v5: Home's Pages chooser opens it too (over Pockets, as the game's)
        if (home && !Action("ui_open", 22))
            return false;
        coll_home = home;
        if (v != 0 && std::find(coll::Tabs.begin(), coll::Tabs.end(), v) != coll::Tabs.end())
            coll_tab = static_cast<int>(v); // the Pages chooser's Art and Flowers tiles name their tab
        coll_open = 1;
        coll_by_tab = false;
        art_page.Open(ms + 180); // when the page has grown
        ++ui_nav;
        return true;
    }
    if (n == "coll_close") {
        if (coll_open && coll_home) { // opened from Home: back to Home
            coll_home = false;
            return Action("ui_open", 25);
        }
        if (coll_open) {
            coll_open = 0;
            coll_closed = true;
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
    if (n == "art_pick") { // v5 grid: every work in the game's order, never filtered
        art_page.Filter(false, ms);
        return art_page.Pick(v, ms);
    }
    if (n == "art_filter")
        return art_page.Filter(v == 1, ms);
    return false;
}

/// Have it = the museum has it, or the genuine one is in the pockets. An unread museum keeps the last values.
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
    o_art.T("art.name", ItemTitle(s, a.id));
    o_art.T("art.title", t[0]);
    o_art.T("art.title2", t[1]);
    o_art.T("art.artist", t[2]);
    o_art.T("art.real", hint[0]);
    o_art.T("art.fake", hint[1]);
    o_art.I("art.long", !t[1].empty());
}

/// The v5 Art page (context/mocks/p3/art.png): the 43 works in the game's order, donated in colour and the ones in your
/// pockets or storage marked, the chosen work's real and fake signs in words, and facts counted from the save.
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
    const auto join = [](const std::vector<std::string>& v) {
        std::string o;
        for (const auto& x : v)
            o += (o.empty() ? "" : ", ") + x;
        return o;
    };
    // the works whose fake changes at night (research/acnh-collection/art.json "haunted"; p3/art.png row 3), by real id
    constexpr std::array<uint16_t, 5> Haunted{1337, 6, 12535, 66, 28};
    // a list names each work by its first word, as the design does ("Real: Gallant, Familiar"), so a line never cuts
    const auto first = [](const std::string& n) { return n.substr(0, n.find(' ')); };
    int done = 0, nofake = 0, mine = 0; // mine: real ones you hold that are not donated yet (not "to find")
    std::vector<std::string> own, fakes, haunt;
    for (int a = 0; a < N; ++a) {
        const coll::Artwork& w = coll::Artworks[a];
        const bool d = std::find(s.donated.begin(), s.donated.end(), w.id) != s.donated.end();
        const bool h = held(w.id);
        done += d;
        mine += h && !d;
        nofake += w.fake == 0;
        if (h)
            own.push_back(first(name(w.id)));
        if (held(w.fake))
            fakes.push_back(first(name(w.id)));
        if (std::find(Haunted.begin(), Haunted.end(), w.id) != Haunted.end())
            haunt.push_back(first(name(w.id)));
        const std::string p = "art.v5." + num(a) + ".";
        o_artv5.I(p + "st", d ? 1 : h ? 2 : 0); // 0 still missing, 1 donated, 2 yours but not donated
        o_artv5.T(p + "pic", "module:acnh/ui/coll/icon?id=" + num(w.id) + "&w=104&h=76" + (d ? "" : "&off=1"));
    }
    o_artv5.I("art.v5.n", N);
    o_artv5.I("art.v5.sel", at);
    o_artv5.I("art.v5.sel.x", at % 9 * 129);
    o_artv5.I("art.v5.sel.y", at / 9 * 92);
    o_artv5.T("art.v5.sub", de ? num(done) + " von " + num(N) + " gespendet" : num(done) + " of " + num(N) + " donated");
    o_artv5.T("art.v5.h", de ? "Alle Werke" : "All works"); // the count is in the subtitle (PAGESA6 A4)
    // the chosen work
    const bool d = std::find(s.donated.begin(), s.donated.end(), sel.id) != s.donated.end();
    o_artv5.T("art.v5.pic", "module:acnh/ui/coll/pic?id=" + num(sel.id) + "&w=164&h=236&top=1");
    o_artv5.T("art.v5.state", d ? (de ? "Im Museum" : "In the museum")
                              : held(sel.id) ? (de ? "Du hast ein echtes" : "You have a real one")
                                             : (de ? "Noch nicht gespendet" : "Not donated yet")); // whole in the column (FIX-pages2-r4 Art 6)
    o_artv5.I("art.v5.two", sel.fake != 0);
    o_artv5.T("art.v5.nofake", de ? "Davon gibt es keine Fälschung" : "There is no fake of this one");
    // facts
    // one fact, said once: what you hold, or (none held) what Blathers takes (PAGESA6 A3)
    o_artv5.T("art.v5.f0", own.empty() && fakes.empty() ? (de ? "Du hast gerade keine Werke" : "You hold no works now")
                           : de ? "Du hast " + num(static_cast<int64_t>(own.size() + fakes.size())) + " Werke"
                                : "You hold " + num(static_cast<int64_t>(own.size() + fakes.size())) + " works");
    std::string f0b = own.empty() && fakes.empty() ? (de ? "Eule Eugen nimmt nur echte an" : "Blathers takes real ones only") : "";
    if (!own.empty())
        f0b = (de ? "Echt: " : "Real: ") + join(own);
    if (!fakes.empty())
        f0b += (f0b.empty() ? "" : " · ") + std::string{de ? "Fälschung: " : "Fake: "} + join(fakes);
    o_artv5.T("art.v5.f0b", f0b);
    o_artv5.T("art.v5.f1", de ? num(nofake) + " Werke haben keine Fälschung" : num(nofake) + " works have no fake");
    o_artv5.T("art.v5.f1b", de ? "Reiner verkauft sie immer echt" : "Redd always sells these real");
    // row 3 (p3/art.png): the fakes that change at night, not the works still to donate (FIX-art 2)
    o_artv5.T("art.v5.f2", de ? num(static_cast<int64_t>(haunt.size())) + " Fälschungen ändern sich nachts"
                              : num(static_cast<int64_t>(haunt.size())) + " fakes change at night");
    o_artv5.T("art.v5.f2b", join(haunt));
    const bool here = s.visitor_ok && s.visitor_label == "fox";
    o_artv5.I("art.v5.redd", here);
    // Redd: what is true today, never "not read yet" (PAGESA6 A2); away, the line says what is left to find and where
    // he will dock, not the boat that is not there (wave 10, b05 art 4)
    o_artv5.T("art.v5.f3", here ? (de ? "Reiner ist heute am Strand" : "Redd is on the beach today")
                           : s.visitor_ok ? (de ? "Reiner ist heute nicht da" : "Redd is not here today")
                                          : (de ? "Reiners Boot: am geheimen Strand" : "Redd's boat docks at the secret beach"));
    o_artv5.T("art.v5.f3b", here ? (de ? "Vergleiche jedes Werk mit seinen echten Zeichen" : "Check each work against its real signs")
                                 : s.visitor_ok ? (de ? num(N - done - mine) + " Werke fehlen noch; sein Boot liegt am geheimen Strand"
                                                      : num(N - done - mine) + " works still to find; he docks at the secret beach")
                                                : (de ? num(N - done - mine) + " Werke fehlen dem Museum noch"
                                                      : num(N - done - mine) + " works still to find for the museum"));
}

} // namespace acnh
