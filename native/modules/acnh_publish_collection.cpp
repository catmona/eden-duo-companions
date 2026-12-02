// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing: the Collection (opened from Pockets) and its art guide (acnh_collection.h).

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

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
        if (page != 2)
            return false;
        coll_open = 1;
        coll_by_tab = false;
        art_page.Open(ms + 180); // when the page has grown
        ++ui_nav;
        return true;
    }
    if (n == "coll_close") {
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
    if (n == "art_filter")
        return art_page.Filter(v == 1, ms);
    return false;
}

/// Have it = the museum has it, or the genuine one is in the pockets. An unread museum keeps the last values.
void Publisher::BuildCollection(const EdenDsmodHostApi& host, const live::LiveSnapshot& s) {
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
        Emit(host, o_coll);
    }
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
    o_art.T("art.name", GameCase(s, "LayoutMsg/MenuRecipe", "0201", services.catalog->ItemName(static_cast<Lang>(lang), a.id)));
    o_art.T("art.title", t[0]);
    o_art.T("art.title2", t[1]);
    o_art.T("art.artist", t[2]);
    o_art.T("art.real", hint[0]);
    o_art.T("art.fake", hint[1]);
    o_art.I("art.long", !t[1].empty());
    Emit(host, o_art);
}

} // namespace acnh
