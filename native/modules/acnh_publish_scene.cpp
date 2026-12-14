// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The talk card: one card per speaker, up for one talk (acnh_talk.h). What it shows depends on WHO speaks
// (BuildCard): the museum for Blathers, the fortune guide for Katrina, what the day adds (EventCard) for
// hosts and visitors, else the NPC's role or the resident's own facts. A Today chip opens the same card.
// Read-only. Redd is not shown (owner, Nov 30); Friendship shows now that the save gives it (C26, save11a); no filler.
#include "acnh_fortune.h"
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_msbt.h"
#include "acnh_romfs.h"
#include "acnh_tex.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {

namespace {
const char* const MonDeS[] = {"Jan.", "Feb.", "März", "Apr.", "Mai",  "Juni",
                              "Juli", "Aug.", "Sep.", "Okt.", "Nov.", "Dez."};
// talk card (tc.*): per special NPC its card kind (2 shop, 3 service), title-case kicker and
// up to two fact rows (icon 2 shop, 3 clock, 4 pin, 5 house, 6 speech; text EN / DE)
struct CardRole {
    const char* lab;
    int kind;
    const char *kick_en, *kick_de;
    int i0;
    const char *a0_en, *a0_de;
    int i1;
    const char *a1_en, *a1_de;
};
constexpr CardRole CardRoles[] = {
    {"rcm", 2, "Shopkeeper", "Ladeninhaber", 2, "Nook's Cranny", "Nooks Laden", 3, "8 AM - 10 PM",
     "8 - 22 Uhr"},
    {"rct", 2, "Shopkeeper", "Ladeninhaber", 2, "Nook's Cranny", "Nooks Laden", 3, "8 AM - 10 PM",
     "8 - 22 Uhr"},
    {"rco", 3, "Resident Services", "Bürgerservice", 5, "Home loans and island plans",
     "Hauskredite und Inselpläne", 0, "", ""},
    {"sza", 3, "Resident Services", "Bürgerservice", 24, "Rates your island",
     "Bewertet deine Insel", 6, "Changes the island flag and tune", "Ändert Inselflagge und Inselmelodie"},
    {"doc", 3, "Airport", "Flughafen", 22, "Flights and mail", "Flüge und Post", 0, "", ""},
    {"hgh", 2, "Able Sisters", "Schneiderei", 17, "Clothes and accessories",
     "Kleidung und Accessoires", 3, "9 AM - 9 PM", "9 - 21 Uhr"},
    {"hgs", 2, "Able Sisters", "Schneiderei", 19, "Custom designs", "Eigene Designs", 0, "", ""},
    {"hgc", 2, "Able Sisters", "Schneiderei", 9, "Fashion challenges", "Mode-Aufgaben", 0, "", ""},
    {"pge", 2, "The Roost", "Café", 23, "Coffee in the museum", "Kaffee im Museum", 0, "", ""},
    {"tkkA", 3, "Concert", "Konzert", 15, "Plays in the plaza", "Spielt auf dem Platz", 3,
     "Saturdays from 6 PM", "Samstags ab 18 Uhr"},
    {"kpp", 3, "Boat tours", "Bootstouren", 24, "Trips to mystery islands", "Fahrten zu Geheiminseln",
     0, "", ""},
    {"tap", 3, "Dreams", "Träume", 26, "Dream islands while you sleep", "Trauminseln im Schlaf", 0,
     "", ""},
    {"spn", 3, "Photopia", "Fotopia", 25, "Photo shoots on his island",
     "Fotoshootings auf seiner Insel", 0, "", ""},
    {"alp", 2, "Remakes", "Umgestalten", 20, "Customizes furniture", "Gestaltet Möbel um", 0, "", ""},
    {"alw", 2, "Remakes", "Umgestalten", 20, "Customizes furniture", "Gestaltet Möbel um", 0, "", ""},
};
// Label colours per kind (the pictures' palette is in acnh_ui_tcard.cpp): accent, ribbon text.
constexpr uint32_t CardRib[] = {0, 0xFFFBE8, 0x5C4928, 0x5C4928, 0xFFFBE8};
// the same accents as text on the cream card (4.5:1 and more)
constexpr uint32_t CardAccText[] = {0, 0x285C42, 0x826028, 0x826028, 0x2F568C};
constexpr uint32_t CardInk = 0x3D3022, CardNear = 0xA8401F, CardOff = 0x7A6C52;

// The talk card's animation pieces (Publisher::CardAnim), one row each. In: the alpha eases out over
// `adur` ms and the motion runs over `dur` ms, both `delay` ms after the start; `scale0` grows (or
// presses) the piece from that scale and `dy0` drops it from that many px off, back-out (`back` = its
// overshoot constant, 1.70158 = 10 % of the way). Out: CardOutMs, scrim and all pieces as one: they fade
// while they shrink to CardOutScale about the card's centre, both speeding up from rest. `px`, `py`: a picture's pivot (the widget's, in its canvas).
struct CardPiece {
    const char* name;
    int delay, dur, adur;
    float scale0, back;
    int dy0, px, py;
};
enum { PcScrim, PcBoard, PcPoster, PcPinL, PcPinR, PcRibbon, PcName, PcKick, PcFact0, PcCount = PcFact0 + 4 };
constexpr CardPiece CardPieces[] = {
    {"scrim", 0, 200, 200, 1.0f, 0.0f, 0, 0, 0},
    {"board", 0, 280, 50, 0.88f, 3.0f, 0, 550, 404},
    {"poster", 60, 280, 90, 1.0f, 2.0f, -44, 244, 308},
    {"pinl", 250, 150, 70, 1.6f, 1.7f, 0, 18, 20},
    {"pinr", 290, 150, 70, 1.6f, 1.7f, 0, 18, 20},
    {"ribbon", 150, 230, 50, 0.5f, 2.2f, 0, 266, 42},
    {"name", 190, 60, 60, 1.0f, 0.0f, 0, 0, 0}, // label: the ribbon's text, once the band is wide enough
    {"kick", 90, 140, 140, 1.0f, 0.0f, 0, 0, 0}, // label: the heading
    {"f0", 130, 220, 100, 1.0f, 2.6f, -30, 235, 110}, // a fact card and its labels
    {"f1", 200, 220, 100, 1.0f, 2.6f, -30, 235, 110},
    {"f2", 270, 220, 100, 1.0f, 2.6f, -30, 235, 110},
    {"f3", 340, 220, 100, 1.0f, 2.6f, -30, 235, 110},
};
static_assert(std::size(CardPieces) == PcCount && PcCount == Publisher::CardPieceCount);
constexpr int CardX = 620, CardY = 482; // the card's centre on the screen
constexpr int CardAlphaSteps = 64, CardOutMs = motion::CardOutMs, CardLeadMs = motion::CardLeadMs;
constexpr float CardOutScale = 0.92f;
constexpr int CardInMs = [] { // the last piece's delay + dur
    int ms = 0;
    for (const CardPiece& p : CardPieces)
        ms = std::max(ms, p.delay + std::max(p.dur, p.adur));
    return ms;
}();
static_assert(CardInMs == 560);
float BackOut(float p, float s) { // acnh_motion.h: the one easing family
    return static_cast<float>(motion::BackOut(p, s));
}
float EaseOut(float p) {
    return static_cast<float>(motion::EaseOut(p));
}
} // namespace

void Publisher::BuildScene(const live::LiveSnapshot& s, bool ready, Out& o) {
    const uint64_t now = live::NowMs();
    talk.Step({.player = s.player_ok ? std::string_view{s.player.name} : std::string_view{},
               .free = s.free,
               .away = !ready || s.loading || (s.phone_open && !PhoneDriveBusy()) || s.stage_name == "Title" || xs.online,
               .talker = s.talk_label,
               .near = s.talk_near,
               .now = now});
    BuildEvents(s);
    bool up = talk.Shown() && talk.who != "fox";
#if EDEN_ACNH_DIAGNOSTICS
    PollCardPreview(now);
    up = up || !pv.who.empty();
#endif
    // Inside a villager's house (stage NpcHouse<N>): NpcHouseList.HouseList[N].NpcList[0] (s8 at +0x1C4 of the
    // N-th 0x12E8 record) is the owner's resident slot; the slot's species + variant are the label
    house_who.clear();
    if (!up && s.stage_name.size() == 9 && s.stage_name.compare(0, 8, "NpcHouse") == 0 && s.stage_name[8] >= '0' &&
        s.stage_name[8] <= '9' && xs.houses_ok && xs.npc_houses.size() == 10 * 0x12E8) {
        const int8_t slot = static_cast<int8_t>(xs.npc_houses[size_t(s.stage_name[8] - '0') * 0x12E8 + 0x1C4]);
        const Bcsv* race = services.catalog ? services.catalog->Table("NmlNpcRaceParam") : nullptr;
        if (slot >= 0 && static_cast<size_t>(slot) < s.residents.size() && race) {
            const auto& rs = s.residents[static_cast<size_t>(slot)];
            if (rs.present && rs.species < race->Rows()) {
                char label[24];
                std::snprintf(label, sizeof label, "%s%02d", race->Str(rs.species, Bcsv::Key("Label", "string8")).c_str(), rs.variant);
                house_who = label;
            }
        }
    }
    if (house_who.empty())
        house_closed.clear();
    else if (house_who == house_closed)
        house_who.clear(); // closed: the page the player was on stays (house_closed holds until the house is left)
    conv_sheet = up ? 1 : 0;
    if (up)
        sheet_held = 1;
    o.I("scene.sheet", conv_sheet);
    o.I("scene.sheet_held", sheet_held);
    BuildCard(s, o, up || !house_who.empty());
#if EDEN_ACNH_DIAGNOSTICS
    uint64_t key = pub::MixStr(pub::MixStr(static_cast<uint64_t>(talk.phase) + 1, s.player.name), talk.who);
    key = pub::MixStr(pub::MixStr(key, s.talk_label), s.talk_near);
    key = pub::Mix(key, (talk.rises << 8) | (talk.dismissed << 4) | (s.free << 3) | (s.loading << 2) | (s.phone_open << 1) | (tc_on != 0));
    const int pk = static_cast<int>(std::count_if(s.pockets.begin(), s.pockets.end(), [](const auto& i) { return !i.Empty(); }));
    if (talk.who == "owl") // when a donation shows in the save: the list, the pockets, what is left to give
        key = pub::Mix(key, (s.donated.size() << 16) | (pk << 8) | mus_give.size());
    if (key != talk_trace_key) {
        talk_trace_key = key;
        char b[420];
        std::snprintf(b, sizeof b, "%llu ps=%s talk=%d who=%s host=%d free=%d load=%d phone=%d bag=%d cam=%s lab=%s near=%s rises=%u to_rise=%u dis=%d tc=%d don=%d pk=%d give=%d npcs=",
                      (unsigned long long)(now % 1000000), s.player.name.c_str(), static_cast<int>(talk.phase), talk.who.c_str(),
                      talk.by_host, s.free, s.loading, s.phone_open, s.bag_open, s.camera.name.c_str(), s.talk_label.c_str(),
                      s.talk_near.c_str(), static_cast<unsigned>(talk.rises), static_cast<unsigned>(talk.to_rise), talk.dismissed, tc_on,
                      s.donated_ok ? static_cast<int>(s.donated.size()) : -1, s.pockets_ok ? pk : -1, static_cast<int>(mus_give.size()));
        talk_trace += b + s.talk_probe.substr(0, 220) + "\n";
    }
#endif
}

// Talk card (tc.*, design D "pinned to an app board", owner's pick of Dec 2), centred on (620, 482). Pictures (acnh_ui_tcard.cpp): tc.board, tc.poster,
// tc.pin, tc.ribbon, tc.f0 .. f3. Labels, colour and alpha in the text's markup: tc.name, tc.kick
// (heading), tc.fK.a / .b, tc.cap (days capsule), tc.own0 / own1, each with its own .x / .y.
// Per piece of CardPieces: tc.a.<piece> (tint index), tc.s.<piece> (scale x1000), tc.x / tc.y.<piece>.
// Fact rows: one line (at least 104 high), two lines (140, a balanced break with no lone word; AM /
// PM / Uhr stay with their number), the resident's birthday (164) and the collected photo / poster
// (104). One gap under the heading's rule and between the rows, the last row ends with the art area:
// the rows share what is left over.
// Built as soon as someone is in reach (tc.on still 0), so the pictures are asked
// for before the clock starts; held through the close fade.
// Blathers: one tall paper with the five wings (tc.panel, tc.wK.n / .v) and the pockets' paper under it.
// Katrina: four papers, name and good / bad luck each (tc.wK.n, tc.s0 .. s7).
void Publisher::BuildCard(const live::LiveSnapshot& s, Out& o, bool up) {
    constexpr int CardTextW = 352; // 470 wide card, text from 100 to 18 px before its right edge
    const int game_lang = lang;
    int own = -1; // bit 0 photo, bit 1 poster collected, -1 not known
    if (!pv.who.empty()) { // diagnostics
        if (pv.lang >= 0)
            lang = pv.lang;
        own = pv.own;
    }
    // what to build: the card that is up, or before it the one of whoever stands in reach
    const bool at_home = !house_who.empty() && pv.who.empty() && !talk.Shown(); // up for the house, not for a talk
    tk_house = at_home;
    const std::string who = !pv.who.empty() ? pv.who : at_home ? house_who : up ? talk.who : cc.phase != 0 ? std::string{} : s.talk_near;
    card_who = who; // WhatToRead reads for it
    m2_who = up && !at_home ? who : std::string{}; // the home2set moments of a talk (acnh_publish_moments2.cpp)
    if (!who.empty()) {
        const int64_t gd = s.clock_ok ? pub::GameDay(s) : 0;
        int item[2] = {-1, -1}; // photo, poster
        if (Catalog* cat = services.catalog) {
            if (const auto* v = cat->FindVillager(who))
                item[0] = v->photo, item[1] = v->poster;
            else if (const auto* sp = cat->FindSpecialNpc(who))
                item[0] = sp->photo, item[1] = sp->poster;
        }
        if (own < 0 && xs.collect_ok) {
            own = 0;
            for (int k = 0; k < 2; ++k)
                if (item[k] >= 0 && xs.Collected(static_cast<uint16_t>(item[k])))
                    own |= 1 << k;
        }
        // visits14c offer: what came into the pockets during this talk is what the villager handed over (a gift, a
        // DIY card, a purchase); the pockets and the catalog bits when the talk rose are the "before"
        if (Catalog* cat = services.catalog) {
            const auto counts = [&] {
                std::vector<std::pair<uint32_t, int>> c;
                for (int i = 0; i < std::min<int>(s.pocket_slots, 40); ++i) {
                    const auto& it = s.pockets[i];
                    const auto* ci = it.Empty() ? nullptr : cat->FindItem(it.id);
                    if (!ci)
                        continue;
                    const bool card = ci->label == "DIYRecipe";
                    const uint32_t k = uint32_t(it.id) << 16 | (card ? it.free & 0xFFFF : 0);
                    auto f = std::find_if(c.begin(), c.end(), [k](const auto& p) { return p.first == k; });
                    (f == c.end() ? c.emplace_back(k, 0) : *f).second += card ? 1 : pub::StackCount(*cat, it);
                }
                return c;
            };
            const bool talking = up && !at_home;
            if (!talking || gift_rise != talk.rises) {
                gift_rise = talking ? talk.rises : ~0u;
                gift_ok = talking && s.pockets_ok;
                gift_id = 0xFFFE;
                gift_base = gift_ok ? counts() : decltype(gift_base){};
                gift_collect = xs.collect_ok ? xs.collect_bits : std::vector<uint8_t>{};
            } else if (gift_ok && s.pockets_ok && gift_id == 0xFFFE) {
                for (const auto& [k, n] : counts()) {
                    auto f = std::find_if(gift_base.begin(), gift_base.end(), [k = k](const auto& p) { return p.first == k; });
                    if (n > (f == gift_base.end() ? 0 : f->second)) {
                        gift_id = static_cast<uint16_t>(k >> 16), gift_free = k & 0xFFFF;
                        break;
                    }
                }
            }
        }
        std::string day_kick;
        std::vector<CardLine> day;
        const bool has_day = EventCard(s, who, day_kick, day);
        const bool owl = who == "owl" && !wings[4].items.empty(), kat = !ev.kat.empty() && who == ev.kat;
        std::string key = who + "/" + std::to_string(gd) + "/" + std::to_string(lang) + "/" + std::to_string(own) + "/" + day_kick;
        for (const CardLine& c : day)
            key += "/" + c.text;
        for (size_t k = 0; k < 10; ++k) // the save's memory facts (save11a)
            key += "/" + std::to_string(xs.friendship[k]) + "," + std::to_string(xs.talked[k]) + "," + std::to_string(xs.moving[k]) + "," + std::to_string(xs.gave[k]);
        key += "/g" + std::to_string(gift_id) + "." + std::to_string(gift_free);
        key += at_home ? "/h" : "/t"; // the talked-today row is the house's only
        if (s.pockets_ok) // the gift ideas follow the pockets
            for (const auto& it : s.pockets)
                key += "," + std::to_string(it.id);
        if (owl) { // a donation made during the talk counts up, one every 120 ms
            const uint64_t now = live::NowMs();
            if (!up || wing_rise != talk.rises || wing_known != mus_known) { // the first read is no donation
                wing_rise = talk.rises;
                wing_known = mus_known;
                for (int k = 0; k < 5; ++k)
                    wing_shown[k] = wing_from[k] = wings[k].got;
            }
            for (int k = 0; k < 5; ++k) {
                if (wing_shown[k] > wings[k].got)
                    wing_shown[k] = wing_from[k] = wings[k].got;
                else if (wing_shown[k] < wings[k].got && now - wing_ms >= 120)
                    ++wing_shown[k], wing_ms = now;
                key += "w" + std::to_string(wing_shown[k]) + "+" + std::to_string(wing_shown[k] - wing_from[k]);
            }
            for (const uint16_t id : mus_give)
                key += "g" + std::to_string(id);
            key += mus_known ? "" : "?";
        }
        if (key != tc_key) {
            tc_key = key;
            const bool de = lang == static_cast<int>(Lang::EUde);
            auto L = [de](const std::string& en, const std::string& ger) { return de ? ger : en; };
            int kind = 1;
            std::string name, kick;
            tk_mode = 0; // the v5 talk page (tk.*): 1 a villager's card, 2 talking with someone not named
            tk_staff = false;
            bool tk_res = false; // who lives here
            struct R {
                int icon = 0, type = 0; ///< 1 one line, 2 two lines, 3 date + days, 4 owned, 5 pockets, 6 luck, 7 museum
                std::string a, b, cap;
                bool warm = false;
                bool pair = false; ///< the second line is the first one's value: in the accent colour
            };
            std::vector<R> rows;
            auto text_row = [&](int icon, const std::string& t, bool pair = false) {
                if (t.empty())
                    return;
                R r;
                r.icon = icon;
                r.type = 1;
                r.a = t;
                // scale 6 in the fact card's text width (Measure is at scale 10)
                if (widths.Measure(t) * 6 > CardTextW * 10) {
                    std::vector<std::string> w; // words; AM / PM / Uhr glue to the one before
                    for (size_t i = 0; i < t.size();) {
                        const size_t j = std::min(t.find(' ', i), t.size());
                        std::string tok = t.substr(i, j - i);
                        if (!w.empty() && (tok == "AM" || tok == "PM" || tok == "Uhr"))
                            w.back() += " " + tok;
                        else if (!tok.empty())
                            w.push_back(tok);
                        i = j + 1;
                    }
                    auto join = [&](size_t a, size_t b) {
                        std::string out;
                        for (size_t k = a; k < b; ++k)
                            out += (k > a ? " " : "") + w[k];
                        return out;
                    };
                    size_t best = 0;
                    std::pair<int, int> best_score{};
                    for (size_t k = 1; k < w.size(); ++k) {
                        const int lone = (k == 1 ? 1 : 0) + (w.size() - k == 1 ? 1 : 0);
                        const int longer =
                            std::max(widths.Measure(join(0, k)), widths.Measure(join(k, w.size())));
                        const std::pair<int, int> sc{lone, longer};
                        if (best == 0 || sc < best_score)
                            best = k, best_score = sc;
                    }
                    if (best > 0) {
                        r.type = 2;
                        r.pair = pair;
                        r.a = join(0, best);
                        r.b = join(best, w.size());
                    }
                }
                rows.push_back(std::move(r));
            };
            if (owl) {
                kind = 3;
                name = Msg("String/Npc/STR_SNpcName", who);
                int total = 0;
                for (const int n : wing_shown)
                    total += n;
                kick = mus_known ? Num(total) + L(" donated", " gespendet") : std::string{"Museum"}; // unread: nothing is claimed
                R r;
                r.type = 7;
                rows.push_back(r);
                if (!mus_known) {
                } else if (mus_give.empty()) {
                    text_row(18, L("Nothing new in your pockets", "Nichts Neues in den Taschen"));
                } else {
                    r.type = 5;
                    r.a = L("In your pockets", "In deinen Taschen");
                    rows.push_back(std::move(r));
                }
            } else if (kat) {
                kind = 4;
                name = Msg("String/Npc/STR_SNpcName", who);
                kick = L("Fortune · 1,000 Bells", "1.000 Sternis");
                R r;
                r.type = 6;
                rows.assign(4, r);
            } else if (name = Msg("String/Npc/STR_SNpcName", who); !name.empty()) {
                const CardRole* role = nullptr;
                for (const auto& e : CardRoles)
                    if (who == e.lab)
                        role = &e;
                if (!role) // the same person under another label (Tom Nook by the campfire)
                    for (const auto& e : CardRoles)
                        if (name == Msg("String/Npc/STR_SNpcName", e.lab))
                            role = &e;
                kind = role ? role->kind : has_day && who != "dod" ? 4 : 3;
                // Isabelle has no moment of her own: her talk is the v5 talk page (TalkLive), not the standing ABD
                // page of the building she works in (owner's walk 12-07, states.log talk=sza claims=- pg=30)
                if (who == "sza") {
                    tk_mode = 1;
                    tk_staff = true;
                }
                kick = has_day ? day_kick : role ? L(role->kick_en, role->kick_de) : VisitWhat(who, de);
                if (kick.empty())
                    kick = L("Guest", "Gast");
                for (const CardLine& c : day)
                    text_row(c.icon, c.text, c.pair);
                if (!has_day && role) {
                    text_row(role->i0, L(role->a0_en, role->a0_de));
                    text_row(role->i1, L(role->a1_en, role->a1_de));
                }
            } else {
                Catalog* cat = services.catalog;
                if (cat)
                    name = cat->VillagerName(static_cast<Lang>(std::max(lang, 0)), who);
                tk_mode = name.empty() ? 2 : 1;
                if (name.empty())
                    name = L("Chatting", "Im Gespräch");
                // personality + species (save byte 2: NHSE VillagerPersonality order; the first
                // four are male, which picks the species text "<race>_M" / "_F")
                static const char* const PersEn[] = {"Lazy",   "Jock",  "Cranky", "Smug",
                                                     "Normal", "Peppy", "Snooty", "Sisterly"};
                static const char* const PersDe[] = {"faul",   "sportlich", "mürrisch",  "schnöselig",
                                                     "normal", "munter",    "hochnäsig", "schwesterlich"};
                const Bcsv* race = cat ? cat->Table("NmlNpcRaceParam") : nullptr;
                // the save's residents first, else (a villager of another island) the catalog
                int pers = -1, slot = -1;
                std::string rl;
                for (const auto& rs : s.residents) {
                    ++slot;
                    if (!rs.present || !race || rs.species >= race->Rows())
                        continue;
                    const std::string l = race->Str(rs.species, Bcsv::Key("Label", "string8"));
                    char label[24];
                    std::snprintf(label, sizeof label, "%s%02d", l.c_str(), rs.variant);
                    if (who == label) {
                        tk_res = true;
                        pers = rs.personality, rl = l;
                        break;
                    }
                }
                // the save's memory of this player (save11a): packed to move away, Friendship, talked to today
                const auto at = [&](const std::array<int, 10>& a) { return tk_res && slot < 10 ? a[size_t(slot)] : -1; };
                const int moving = at(xs.moving), friendship = at(xs.friendship), talked = at(xs.talked);
                const auto* v = cat ? cat->FindVillager(who) : nullptr;
                if (rl.empty() && v && who.size() > 2)
                    pers = v->personality, rl = who.substr(0, who.size() - 2);
                if (pers >= 0 && pers < 8) {
                    const bool male = pers < 4;
                    std::string sp = Msg("String/STR_Race", rl + (male ? "_M" : "_F"));
                    if (sp.empty())
                        sp = Msg("String/STR_Race", rl + (male ? "_F" : "_M"));
                    if (!sp.empty() && de) {
                        kick = std::string{PersDe[pers]} + " · " + sp;
                    } else if (!sp.empty()) {
                        for (char& c : sp)
                            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                        kick = std::string{PersEn[pers]} + " " + sp;
                    }
                }
                if (kick.empty())
                    kick = L("Resident", "Bewohner");
                // birthday and the days until it on the game day (the day turns at 5 AM)
                if (const auto* v = cat ? cat->FindVillager(who) : nullptr;
                    v && v->birth_month >= 1 && v->birth_month <= 12 && v->birth_day >= 1 && s.clock_ok) {
                    int64_t in = -1;
                    for (int y = s.y - 1; y <= s.y + 1; ++y) {
                        const int64_t d = pub::DaysFromCivil(y, v->birth_month, v->birth_day) - gd;
                        if (d >= 0 && (in < 0 || d < in))
                            in = d;
                    }
                    if (in >= 0) {
                        R r;
                        r.icon = 1;
                        r.type = 3;
                        r.a = de ? std::to_string(v->birth_day) + ". " + MonDeS[v->birth_month - 1]
                                 : std::string{pub::MonthShort[v->birth_month - 1]} + ". " +
                                       std::to_string(v->birth_day);
                        r.cap = in == 0   ? L("Today!", "Heute!")
                                : in == 1 ? L("Tomorrow", "Morgen")
                                          : (de ? "in " + std::to_string(in) + " Tagen"
                                                : "in " + std::to_string(in) + " days");
                        r.warm = in <= 30;
                        rows.push_back(std::move(r));
                    }
                }
                static const char* const HobbyEn[] = {"Nature", "Fitness",   "Play",
                                                      "Music",  "Education", "Fashion"};
                static const char* const HobbyDe[] = {"Natur", "Fitness", "Spielen",
                                                      "Musik", "Bildung", "Mode"};
                static const char* const StyleEn[] = {"Simple", "Gorgeous", "Cool",
                                                      "Cute",   "Active",   "Elegant"};
                static const char* const StyleDe[] = {"Schlicht", "Prä" "chtig", "Cool",
                                                      "Niedlich", "Aktiv",             "Elegant"};
                // visits14c offer: the item this talk put in the pockets, and whether it is new to the catalog (the
                // bits when the talk rose) or, for a DIY card, its recipe learned (recipe_collect); else the save's
                // GotRecipeorMaterial: a DIY or material from them today. Nothing read, no row.
                if (gift_id != 0xFFFE && cat) {
                    const Lang gl = static_cast<Lang>(std::max(lang, 0));
                    const std::string nm = cat->PocketItemName(gl, gift_id, gift_free);
                    const auto* gi = cat->FindItem(gift_id);
                    std::string st;
                    if (gi && gi->label == "DIYRecipe") {
                        if (s.save_ok && gift_free < 2048)
                            st = (s.recipe_collect[gift_free >> 3] >> (gift_free & 7)) & 1 ? L("Recipe already learned", "Rezept schon gelernt")
                                                                                         : L("New recipe", "Neues Rezept");
                    } else if ((gift_id >> 3) < gift_collect.size()) {
                        st = gift_collect[gift_id >> 3] >> (gift_id & 7) & 1 ? L("Already in your catalog", "Schon im Katalog")
                                                                             : L("New to your catalog", "Neu im Katalog");
                    }
                    if (!nm.empty() && !st.empty()) {
                        R r;
                        r.icon = 21;
                        r.type = 3;
                        r.a = L("Got ", "Bekommen: ") + nm;
                        r.cap = st;
                        rows.push_back(std::move(r));
                    } else if (!nm.empty()) {
                        text_row(21, L("Got ", "Bekommen: ") + nm);
                    }
                } else if (at(xs.gave) == 1) {
                    text_row(20, L("Gave you a DIY or material today", "Gab dir heute DIY oder Material"));
                }
                if (moving == 1)
                    text_row(5, L("Packed up to move away", "Packt für den Umzug"));
                // talked to today: news only at home (a talk in progress has always talked), so a talk drops it
                const std::string fr = friendship >= 0 ? L("Friendship ", "Freundschaft ") + std::to_string(friendship) : "",
                                  tt = talked < 0 || !at_home ? "" : talked ? L("Talked today", "Heute gesprochen")
                                                                : L("Not talked to today", "Heute nicht gesprochen");
                if (!fr.empty() && !tt.empty()) { // two lines, like the birthday: the value, then today's talk
                    R r;
                    r.icon = 6;
                    r.type = 3;
                    r.a = fr;
                    r.cap = tt;
                    rows.push_back(std::move(r));
                } else if (!fr.empty() || !tt.empty()) {
                    text_row(6, fr.empty() ? tt : fr);
                }
                // labelled, so a bare "Play" or "Simple" says what it is (c05/c07: hobby and style unnamed)
                std::string hb = v && v->hobby >= 1 && v->hobby <= 6 ? L("Hobby: ", "Hobby: ") + L(HobbyEn[v->hobby - 1], HobbyDe[v->hobby - 1]) : "";
                if (v) {
                    std::string st;
                    for (const int x : {int{v->style1}, v->style2 == v->style1 ? 0 : int{v->style2}})
                        if (x >= 1 && x <= 6)
                            st += (st.empty() ? "" : ", ") + L(StyleEn[x - 1], StyleDe[x - 1]);
                    if (!st.empty())
                        st = L("Style: ", "Stil: ") + st;
                    if (fr.empty() && moving != 1) { // no save facts: hobby and style keep a row each
                        text_row(11 + v->hobby, hb);
                        text_row(9, st);
                    } else if (!hb.empty() && !st.empty()) { // one row, two lines, so the save's facts fit the card's four
                        R r;
                        r.icon = 11 + v->hobby;
                        r.type = 3;
                        r.a = hb;
                        r.cap = st;
                        rows.push_back(std::move(r));
                    } else {
                        text_row(hb.empty() ? 9 : 11 + v->hobby, hb + st);
                    }
                }
                if (has_day)
                    kick = day_kick;
            }
            // the heading starts with a capital: ASCII or a two-byte Latin letter (U+00E0 .. U+00FE)
            if (!kick.empty() && kick[0] >= 'a' && kick[0] <= 'z')
                kick[0] = static_cast<char>(kick[0] - 0x20);
            else if (kick.size() > 1 && kick[0] == '\xC3' && static_cast<uint8_t>(kick[1]) >= 0xA0 &&
                     static_cast<uint8_t>(kick[1]) != 0xB7 && static_cast<uint8_t>(kick[1]) <= 0xBE)
                kick[1] = static_cast<char>(kick[1] - 0x20);
            if (tk_res && rows.size() < 4) { // gift ideas (at home or in a talk, where gifts are given): pockets' clothes in one of the owner's two styles
                Catalog* cat = services.catalog;
                const auto* v = cat ? cat->FindVillager(who) : nullptr;
                std::vector<std::string> gifts;
                if (v && s.pockets_ok)
                    for (const auto& it : s.pockets) {
                        const auto* ci = it.Empty() ? nullptr : cat->FindItem(it.id);
                        if (!ci || !ci->style1 || !v->style1)
                            continue;
                        const int vs[2] = {v->style1, v->style2};
                        if (ci->style1 != vs[0] && ci->style1 != vs[1] && ci->style2 != vs[0] && (ci->style2 == 0 || ci->style2 != vs[1]))
                            continue;
                        const std::string nm = cat->ItemName(static_cast<Lang>(std::max(lang, 0)), it.id);
                        if (!nm.empty() && std::find(gifts.begin(), gifts.end(), nm) == gifts.end())
                            gifts.push_back(nm);
                    }
                if (!gifts.empty()) {
                    std::string t1;
                    for (size_t g = 0; g < gifts.size(); ++g) {
                        const std::string nx = t1 + (g ? ", " : "") + gifts[g];
                        if (widths.Measure(nx + L(" and 99 more", " und 99 mehr")) * 6 > CardTextW * 10 && g) {
                            t1 += L(" and ", " und ") + std::to_string(gifts.size() - g) + L(" more", " mehr");
                            break;
                        }
                        t1 = nx;
                    }
                    text_row(18, t1);
                    if (rows.back().type == 2) // a name too long for one line: just how many
                        rows.back() = R{18, 1, std::to_string(gifts.size()) + L(" gift ideas in your pockets", " Geschenkideen in den Taschen")};
                }
            }
            if (rows.size() > 4)
                rows.resize(4);
            if (rows.size() < 4 && !owl && own >= 0 && (item[0] >= 0 || item[1] >= 0)) {
                R r;
                r.icon = 10;
                r.type = 4;
                rows.push_back(std::move(r));
            }

            // layout, canvas px: paper, art area, board; the rows fill the art area's height from the
            // heading's rule down, every gap the same
            const int n = static_cast<int>(rows.size());
            const bool big = n >= 4 || owl;
            const int pw = big ? 488 : n == 3 ? 400 : 320, ph = big ? 610 : n == 3 ? 500 : 400;
            constexpr int ColW = 470, RowsTop = 90, MinGap = 40, Gap = 44, MaxRow = 200, MaxArt = 748;
            std::array<int, 4> rh{};
            int sum = 0;
            for (int k = 0; k < n; ++k)
                sum += rh[k] = owl ? (k == 0 ? 420 : 150) : rows[k].type == 2 ? 140 : rows[k].type == 3 ? 164 : rows[k].type == 6 ? 124 : 104;
            const int aw = pw + 44;
            const int ah = std::clamp(RowsTop + sum + n * Gap, ph + 112, MaxArt);
            const int gap = n > 0 ? std::clamp((ah - RowsTop - sum) / n, MinGap, Gap) : 0;
            int spare = ah - RowsTop - sum - n * gap; // below 0: the tallest card, its rows shrink
            for (int k = 0; k < n && !owl; ++k) {
                const int part = spare / (n - k);
                spare -= part;
                rh[k] = std::min(rh[k] + part, MaxRow);
            }
            const int bw = 26 + aw + 20 + ColW + 40, bh = ah + 52;
            const int ax = CardX - bw / 2 + 26, ay = CardY - (bh + 8) / 2 + 26;
            const int px = ax + 22, py = ay + 30 + (ah - ph - 112) / 2, colx = ax + aw + 20;
            // the name plate fits the name, inside 96 % of the art area
            const int plate = std::clamp((widths.Measure(name) * 7 + 9) / 10 + 108, 220, std::max(220, std::min(508, aw * 96 / 100)));

            Out& t = tc_out;
            t.Clear();
            tc_labels.clear();
            const std::string pre = std::string{pub::Key} + "ui/";
            const std::string k_ = "?k=" + std::to_string(kind);
            const auto num = [](const char* p, int v) { return std::string{p} + std::to_string(v); };
            t.T("tc.board", pre + "tboard" + k_ + num("&w=", bw) + num("&h=", bh) + num("&aw=", aw) + (who == "owl" ? "&m=1" : ""));
            t.T("tc.poster", pre + "tposter" + k_ + num("&w=", pw) + num("&h=", ph) + "&who=" + who);
            t.T("tc.pin", pre + "tpin" + k_);
            t.T("tc.ribbon", pre + "tribbon" + k_ + num("&w=", plate));
            tc_base = {};
            tc_base[PcBoard] = {CardX - 550, CardY - 404}; // the board's fixed 1100 x 808 canvas
            tc_base[PcPoster] = {px, py};
            tc_base[PcPinL] = {px + 6, py - 10};
            tc_base[PcPinR] = {px + pw - 42, py - 10};
            const int ry = py + ph - 52, rx = px + pw / 2;
            tc_base[PcRibbon] = {rx - 266, ry};
            // a label's y is its capitals' top; they are 5 px high per scale step
            const auto label = [&](std::string bind, const std::string& text, uint32_t rgb, int piece,
                                   int x, int y, int scale = 0) { // scale: of a left-aligned one, below 0 of a right-aligned one
                tc_labels.push_back(
                    {std::move(bind), text, rgb, piece, x, y, widths.Measure(text) * scale / 20});
            };
            label("tc.name", name, CardRib[kind], PcName, rx, ry + 24);
            label("tc.kick", kick, CardAccText[kind], PcKick, colx + 80, ay + 21, 6);
            R cap_row;
            int cap_x = 0, cap_y = 0, cap_piece = PcFact0;
            std::array<std::string, 2> own_txt;
            std::array<int, 2> own_x{};
            int own_y = 0, own_piece = PcFact0;
            struct Small { // the museum's and Katrina's extra texts, every one sent every time
                std::string text;
                uint32_t rgb = 0;
                int piece = PcFact0, x = 0, y = 0;
            };
            std::array<Small, 5> wn, wv;
            std::array<Small, 8> luck;
            std::string panel;
            int y = ay + RowsTop + gap;
            for (int k = 0; k < 4; ++k) {
                const R r = k < n ? rows[k] : R{};
                const int piece = PcFact0 + k, h = rh[k], x = colx + 100;
                const std::string f = num("tc.f", k);
                std::string src;
                if (r.type != 0) {
                    src = pre + "tfact" + k_ + num("&h=", h) + num("&i=", r.icon) + num("&t=", r.type);
                    tc_base[piece] = {colx, y - 14}; // the picture starts at its pin's top
                }
                if (r.type == 3) {
                    const int cw = (widths.Measure(r.cap) * 6 + 9) / 10 + 40;
                    const int top = y + (h - 164) / 2;
                    src += num("&cw=", cw) + (r.warm ? "&warm=1" : "");
                    label(f + ".a", r.a, CardInk, piece, x, top + 25, 6);
                    cap_row = r, cap_x = colx + 96 + cw / 2, cap_y = top + 75 + 17, cap_piece = piece;
                } else if (r.type == 4) {
                    own_piece = piece;
                    own_y = y + h / 2 - 12;
                    for (int c = 0, cx = 96; c < 2; ++c) {
                        if (item[c] < 0)
                            continue;
                        const bool has = (own >> c & 1) != 0;
                        own_txt[c] = c == 0 ? L("Photo", "Foto") : std::string{"Poster"};
                        const int tw = (widths.Measure(own_txt[c]) * 5 + 9) / 10;
                        const int cw = tw + (has ? 64 : 40); // the check disc takes 42
                        own_x[c] = colx + cx + (has ? 16 : 20) + tw / 2;
                        src += num("&w", c) + num("=", cw) + num("&s", c) + (has ? "=2" : "=1");
                        cx += cw + 12;
                    }
                    label(f + ".a", "", CardInk, piece, x, y);
                } else if (r.type == 5) { // up to 5 icons; more: 4 and how many are left
                    const int more = mus_give.size() > 5 ? static_cast<int>(mus_give.size()) - 4 : 0;
                    for (size_t g = 0; g < std::min<size_t>(mus_give.size(), more ? 4 : 5); ++g)
                        src += num("&g", static_cast<int>(g)) + num("=", mus_give[g]);
                    if (more)
                        own_txt[0] = num("+", more), own_x[0] = colx + 402, own_y = y + 86, own_piece = piece;
                    label(f + ".a", r.a, CardInk, piece, colx + 20, y + 18, 6);
                } else if (r.type == 6) {
                    static const char* const menu[] = {"Axe", "MoneyBag010", "Pear", "Present"};
                    src += std::string{"&m="} + menu[k];
                    const auto word = [&](const char* part) {
                        for (const auto& w : fortune::Words)
                            if (w.key == num("kat.", k) + part)
                                return L(w.en, w.de);
                        return std::string{};
                    };
                    wn[k] = {word(".n"), CardInk, piece, x, y + h / 2 - 46};
                    luck[2 * k] = {word(".g"), CardAccText[1], piece, x, y + h / 2 - 7};
                    luck[2 * k + 1] = {word(".b"), CardNear, piece, x, y + h / 2 + 27};
                    label(f + ".a", "", CardInk, piece, x, y);
                } else if (r.type == 7) {
                    src.clear();
                    panel = pre + "tfact" + k_ + "&t=7" + num("&h=", h);
                    static const char* const en[] = {"Bugs", "Fish", "Sea creatures", "Fossils", "Art"};
                    static const char* const dt[] = {"Insekten", "Fische", "Meerestiere", "Fossilien", "Kunst"};
                    for (int w = 0; w < 5; ++w) {
                        const int all = static_cast<int>(wings[w].items.size()), got = wing_shown[w], plus = got - wing_from[w];
                        panel += num("&p", w) + num("=", all ? got * 100 / all : 0) + num("&u", w) + "=";
                        if (w < 3) {
                            const auto& crit = services.catalog->Critters(w);
                            const auto c = std::find_if(crit.begin(), crit.end(), [&](const auto& e) { return all && e.item == wings[w].items.front(); });
                            panel += c == crit.end() ? "" : std::to_string(c->uid);
                        } else
                            panel += all ? std::to_string(wings[w].items.front()) : "";
                        wn[w] = {L(en[w], dt[w]), CardInk, piece, colx + 92, y + 22 + 80 * w};
                        wv[w] = {!mus_known ? std::string{} : (plus > 0 ? num("+", plus) + "   " : std::string{}) + std::to_string(got) + " / " + std::to_string(all),
                                 CardAccText[kind], piece, colx + 452, y + 22 + 80 * w};
                    }
                    label(f + ".a", "", CardInk, piece, x, y);
                } else {
                    label(f + ".a", r.a, CardInk, piece, x, r.type == 2 ? y + h / 2 - 39 : y + h / 2 - 15,
                          6);
                }
                label(f + ".b", r.b, r.pair ? CardAccText[kind] : CardInk, piece, x, y + h / 2 + 9, 6);
                t.T(f, src);
                y += h + gap;
            }
            t.T("tc.panel", panel);
            for (int k = 0; k < 5; ++k) {
                label(num("tc.w", k) + ".n", wn[k].text, wn[k].rgb, wn[k].piece, wn[k].x, wn[k].y, 5);
                label(num("tc.w", k) + ".v", wv[k].text, wv[k].rgb, wv[k].piece, wv[k].x, wv[k].y, -5);
            }
            for (int k = 0; k < 8; ++k)
                label(num("tc.s", k), luck[k].text, luck[k].rgb, luck[k].piece, luck[k].x, luck[k].y, 4);
            label("tc.cap", cap_row.cap, cap_row.warm ? CardNear : CardAccText[kind], cap_piece, cap_x, cap_y);
            for (int c = 0; c < 2; ++c)
                label(num("tc.own", c), own_txt[c], (own >> c & 1) != 0 ? CardAccText[kind] : CardOff,
                      own_piece, own_x[c], own_y);
            TalkPage(s, t, who, name, kick, tk_res, [&] {
                std::vector<TalkRow> out;
                for (const R& r : rows) {
                    TalkRow e{r.icon};
                    if (r.type == 3) {
                        e.a = r.a, e.b = r.cap, e.warm = r.warm;
                        if (!e.b.empty() && e.b[0] >= 'a' && e.b[0] <= 'z')
                            e.b[0] = static_cast<char>(e.b[0] - 0x20);
                    } else if (r.type == 4) { // the photo and the poster: collected or not, in words
                        const bool ph = item[0] >= 0, po = item[1] >= 0, hp = (own & 1) != 0, hq = (own & 2) != 0;
                        // visits14 (r5 talk: "No photo or poster yet" beside his poster art read as a contradiction):
                        // the row names the items by their owner, as the game's item names do ("Jeremiah's poster")
                        const std::string pn = name + "'s ", dn = " von " + name;
                        const auto both = [&](const char* en, const char* de) { return L(pn + "photo and poster: " + en, "Foto und Poster" + dn + ": " + de); };
                        const auto one = [&](const char* it, const char* itd, const char* en, const char* de) {
                            return L(pn + it + ": " + en, std::string{itd} + dn + ": " + de);
                        };
                        e.one = ph && po ? (hp && hq   ? both("collected", "gesammelt")
                                            : hp       ? L(pn + "photo collected, poster not yet", "Foto" + dn + " gesammelt, Poster noch nicht")
                                            : hq       ? L(pn + "poster collected, photo not yet", "Poster" + dn + " gesammelt, Foto noch nicht")
                                                       : both("still to collect", "noch zu sammeln"))
                                : ph     ? one("photo", "Foto", hp ? "collected" : "still to collect", hp ? "gesammelt" : "noch zu sammeln")
                                         : one("poster", "Poster", hq ? "collected" : "still to collect", hq ? "gesammelt" : "noch zu sammeln");
                    } else if (r.type == 1 || r.type == 2) {
                        e.one = r.b.empty() ? r.a : r.a + " " + r.b;
                    } else {
                        continue;
                    }
                    out.push_back(std::move(e));
                }
                return out;
            }());
        }
    }
    // a talk or a card is a moment; the villager's house page is a standing one and yields (acnh_page_priority.h;
    // the claims are the last tick's: this card is built before they are)
    tk_live = up && !at_home && !who.empty() && tk_mode > 0;
    const bool house_up = at_home && !who.empty() && !page_priority::Yields(page_priority::Pg::TalkHouse, claims);
    o.I("tk.on", tk_live || house_up ? tk_mode : 0);
    lang = game_lang;
    CardAnim(o, up || at_home);
    for (const auto& [n, v] : tc_out.ints)
        o.I(n, v);
    for (const auto& [n, v] : tc_out.texts)
        o.T(n, v);
}

// The v5 talk page (context/mocks/p3/talk.png, h-talk/patch_v5talk.py; page "talk", ui.pg 22 while tk.on): the card
// laid out over the page, plain texts and pictures, built with tc_out (published every tick from there).
//   tk.sub  "A resident of <island>" / "Visiting <island>" / "Someone on <island>" (not named)
//   tk.name, tk.kick, tk.face (the kicker's NPC face), tk.poster, tk.rib (the name plate, as wide as the name)
//   tk.l1 .. tk.l4: 1 on the layout for that many rows; per row K: tk.rK.i (the disc with its glyph), tk.rK.one (a
//   one-line value) or tk.rK.a over tk.rK.b (the birthday and the days to it; in tk.rK.bw instead when within 30 days)
//   tk.card 1 on a villager's card; tk.chat 1 when not named: tk.cJ.face / tk.cJ.name, the island's residents (all of
//   them, up to the game's 10); tk.cJ.on3 on the 3-a-row grid (1 to 6 residents), tk.cJ.on5 on the 5-a-row one (7 to 10)
void Publisher::TalkPage(const live::LiveSnapshot& s, Out& t, const std::string& who, const std::string& name,
                         const std::string& kick, bool resident, const std::vector<TalkRow>& rows) {
    const std::string pre = std::string{pub::Key} + "ui/", island = Utf16ToUtf8(s.island_name);
    const bool de = lang == static_cast<int>(Lang::EUde);
    const bool chat = tk_mode == 2;
    t.T("tk.sub", island.empty() ? std::string{}
                  : chat         ? (de ? "Jemand auf " : "Someone on ") + island
                  : tk_house     ? (de ? "Wohnt auf " : "A resident of ") + island // the pill says "At home" (c05)
                  : tk_staff     ? (de ? "Arbeitet auf " : "Works on ") + island
                  : resident     ? (de ? "Wohnt auf " : "A resident of ") + island
                                 : (de ? "Zu Besuch auf " : "Visiting ") + island);
    t.T("tk.title", tk_house ? (de ? "Zu Hause" : "At home") : (de ? "Gespräch" : "Talking")); // the pill
    t.T("tk.name", tk_mode == 1 ? name : std::string{});
    t.T("tk.kick", tk_mode == 1 ? kick : std::string{});
    t.T("tk.face", tk_mode == 1 ? std::string{pub::Key} + "icon/npc/" + who + "?s=58" : std::string{});
    // visits14b (r5 talk: the head drawn twice, on the poster and beside the kicker): the kicker's disc carries what
    // the card is about instead, the resident badge (leaf) for a resident, the map pin for a visitor
    t.T("tk.kg.icon", tk_mode == 1 ? pre + "tglyph?k=1&d=68&i=" + std::to_string(resident || tk_house ? 12 : 4) : std::string{});
    t.T("tk.poster", tk_mode == 1 ? pre + "tposter?k=1&w=482&h=536&who=" + who : std::string{});
    const int plate = std::clamp((widths.Measure(name) * 7 + 9) / 10 + 120, 320, 490);
    t.T("tk.rib", tk_mode == 1 ? pre + "tribbon?k=1&w=" + std::to_string(plate) : std::string{});
    const int n = tk_mode == 1 ? static_cast<int>(std::min<size_t>(rows.size(), 4)) : 0;
    for (int l = 1; l <= 4; ++l)
        t.I("tk.l" + std::to_string(l), n == l ? 1 : 0);
    for (int k = 0; k < 4; ++k) {
        const std::string p = "tk.r" + std::to_string(k) + ".";
        const TalkRow r = k < n ? rows[k] : TalkRow{};
        t.T(p + "i", k < n ? pre + "tglyph?k=1&d=68&i=" + std::to_string(r.icon) : std::string{});
        t.T(p + "one", r.one);
        t.T(p + "a", r.a);
        t.T(p + "b", r.warm ? std::string{} : r.b);
        t.T(p + "bw", r.warm ? r.b : std::string{});
    }
    t.I("tk.chat", chat ? 1 : 0);
    t.I("tk.card", tk_mode == 1 ? 1 : 0);
    std::vector<std::string> res; // the island's residents' labels, save order
    const Bcsv* race = services.catalog ? services.catalog->Table("NmlNpcRaceParam") : nullptr;
    for (const auto& rs : s.residents) {
        if (!chat || !rs.present || !race || rs.species >= race->Rows() || res.size() >= 10)
            continue;
        char label[24];
        std::snprintf(label, sizeof label, "%s%02d", race->Str(rs.species, Bcsv::Key("Label", "string8")).c_str(), rs.variant);
        res.emplace_back(label);
    }
    // visits13: no resident read from the save, the villagers out on the island now (their live actors' labels)
    // fill the grid instead of an empty card; with neither, tk.chat.res keeps the section off (A85)
    if (chat && res.empty())
        for (const auto& v : s.villagers)
            if (v.label[0] && res.size() < 10)
                res.emplace_back(v.label);
    t.I("tk.chat.res", chat && !res.empty() ? 1 : 0);
    const bool five = res.size() > 6;
    for (int j = 0; j < 10; ++j) {
        const std::string p = "tk.c" + std::to_string(j) + ".";
        const bool on = j < static_cast<int>(res.size());
        // trim=1: the face icon's empty margin dropped, so the face fills 150 px as the mock's npc(lab, 150) does
        t.T(p + "face", on ? std::string{pub::Key} + "icon/npc/" + res[j] + "?s=150&trim=1" : std::string{});
        t.T(p + "name", on ? services.catalog->VillagerName(static_cast<Lang>(std::max(lang, 0)), res[j]) : std::string{});
        t.I(p + "on", on ? 1 : 0);
        t.I(p + "on3", on && !five ? 1 : 0);
        t.I(p + "on5", on && five ? 1 : 0);
        // visits14b (r5 talk-chatting: an empty sixth slot): a short last row of the 3-a-row grid sits centred,
        // half a tile step (369 + 24) for each tile it lacks
        const int nr = static_cast<int>(res.size()), last = nr % 3;
        t.I(p + "dx", on && !five && last && j >= nr - last ? (3 - last) * 393 / 2 : 0);
    }
}

// The card's clock (see CardPieces): in starts when a card is wanted, out when it is not; the
// binds stay held (tc_out) until the out ends, then tc.on drops and the widgets hide. A label takes
// no tint, so its alpha goes into its text's colour markup, in 16 steps so a settled card publishes
// the same string every tick.
void Publisher::CardAnim(Out& o, bool wanted) {
    const uint64_t now = live::NowMs();
#if EDEN_ACNH_DIAGNOSTICS
    static uint64_t last = 0, sum = 0, mx = 0;
    static int ticks = 0;
    const int was = cc.phase;
    if (last && (cc.phase == 1 || cc.phase == 3) && now - last < 1000) {
        ++ticks;
        sum += now - last;
        mx = std::max<uint64_t>(mx, now - last);
    }
    last = now;
#endif
    if (wanted && cc.phase != 1 && cc.phase != 2)
        cc.phase = 1, cc.t0 = now;
    else if (!wanted && (cc.phase == 1 || cc.phase == 2))
        cc.phase = 3, cc.t0 = now, cc.from = cc.at;
    else if (cc.phase == 1 && now - cc.t0 >= static_cast<uint64_t>(CardLeadMs + CardInMs))
        cc.phase = 2;
    else if (cc.phase == 3 && now - cc.t0 >= static_cast<uint64_t>(CardOutMs))
        cc.phase = 0;
#if EDEN_ACNH_DIAGNOSTICS
    if (cc.phase != was) {
        char b[160];
        std::snprintf(b, sizeof b, "%llu phase %d->%d ticks=%d mean_dt=%.1fms max_dt=%llums",
                      (unsigned long long)(now % 1000000), was, cc.phase, ticks,
                      ticks ? double(sum) / ticks : 0.0, (unsigned long long)mx);
        card_trace += std::string{b} + "\n";
        if (cc.phase == 1 || cc.phase == 3)
            ticks = 0, sum = 0, mx = 0;
    }
#endif
    // in: the pieces wait CardLeadMs, so their drop plays on the talk page (ui.pg 22), not under its fade's start
    const float t = static_cast<float>(now - cc.t0) - (cc.phase == 1 ? CardLeadMs : 0);
    // out: the whole card's scale about its centre, and its alpha
    float out_s = 1, out_a = 1;
    if (cc.phase == 3) {
        const float q = std::min(t / CardOutMs, 1.0f);
        out_s = 1 - (1 - CardOutScale) * q * q;
        out_a = 1 - q * q;
    }
    const auto toward = [out_s](int centre, int at) { // how far the shrinking moves the point `at`
        return static_cast<int>(std::lround((at - centre) * (out_s - 1)));
    };
    std::array<std::pair<float, int>, PcCount> now_at; // alpha, dy per piece
    for (size_t i = 0; i < PcCount; ++i) {
        const CardPiece& pc = CardPieces[i];
        float a = 1, sc = 1, dy = 0;
        if (cc.phase == 3) {
            a = cc.from[i].a * out_a;
            sc = cc.from[i].s * out_s;
            dy = cc.from[i].dy;
        } else if (cc.phase == 0) {
            a = 0;
        } else if (cc.phase == 1) {
            const float k = BackOut(std::clamp((t - pc.delay) / pc.dur, 0.0f, 1.0f), pc.back);
            a = EaseOut(std::clamp((t - pc.delay) / pc.adur, 0.0f, 1.0f));
            sc = pc.scale0 + (1 - pc.scale0) * k;
            dy = pc.dy0 * (1 - k);
        }
        cc.at[i] = {a, sc, dy};
        const int idy = static_cast<int>(dy >= 0 ? dy + 0.5f : dy - 0.5f);
        now_at[i] = {a, idy};
        const std::string n = pc.name;
        o.I("tc.a." + n, static_cast<int64_t>(a * (CardAlphaSteps - 1) + 0.5f));
        o.I("tc.s." + n, static_cast<int64_t>(sc * 1000 + 0.5f));
        const auto [x, y] = tc_base[i];
        o.I("tc.x." + n, x + toward(CardX, x + pc.px));
        o.I("tc.y." + n, y + idy + toward(CardY, y + pc.py));
        o.I("tc.dy." + n, idy); // the talk page's pieces: an offset from where they rest (h/patch_v5talkdrop.py)
    }
    // the talk page's labels take no tint: each shows once its piece is half in, and only on its layout
    // (tk.card, tk.l1 .. tk.l4 from TalkPage): tk.card.name / tk.card.kick, tk.lL.fK for row K of L
    const auto held = [this](std::string_view b) {
        for (const auto& [n, v] : tc_out.ints)
            if (n == b)
                return v != 0;
        return false;
    };
    const auto half = [&now_at](size_t i) { return now_at[i].first >= 0.5f; };
    const bool card = held("tk.card");
    o.I("tk.card.name", card && half(PcName));
    o.I("tk.card.kick", card && half(PcKick));
    for (int l = 1; l <= 4; ++l) {
        const bool on = held("tk.l" + std::to_string(l));
        for (int k = 0; k < l; ++k)
            o.I("tk.l" + std::to_string(l) + ".f" + std::to_string(k), on && half(PcFact0 + k));
    }
    for (const CardLabel& l : tc_labels) {
        const auto [a, dy] = now_at[l.piece];
        const int step = static_cast<int>(a * 15 + 0.5f);
        char c[16];
        std::snprintf(c, sizeof c, "{c:#%02X%06X}", step * 17, l.rgb);
        o.T(l.bind, l.text.empty() || step == 0 ? std::string{} : c + l.text + "{/c}");
        o.I(l.bind + ".x", l.x + toward(CardX, l.x + l.half));
        o.I(l.bind + ".y", l.y + dy + toward(CardY, l.y + 15));
    }
    tc_on = cc.phase != 0;
    o.I("tc.on", tc_on);
}

#if EDEN_ACNH_DIAGNOSTICS
// `adb shell setprop debug.acnh.card <label>[,de|en][,own=PQ]` shows that NPC's talk card
// with real data until the property is "" again (P / Q: 1 = photo / poster owned).
void Publisher::PollCardPreview(uint64_t now) {
    if (pv.polled && now - pv.polled < 250)
        return;
    pv.polled = now;
    std::string v;
#ifdef __ANDROID__
    char b[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.card", b) > 0)
        v = b;
#endif
    if (v == pv.raw)
        return;
    pv.raw = v;
    pv.who.clear();
    pv.lang = pv.own = -1;
    for (size_t i = 0, k = 0; i <= v.size(); ++k) {
        const size_t j = std::min(v.find(',', i), v.size());
        const std::string w = v.substr(i, j - i);
        if (k == 0)
            pv.who = w;
        else if (w == "de")
            pv.lang = static_cast<int>(Lang::EUde);
        else if (w == "en")
            pv.lang = static_cast<int>(Lang::USen);
        else if (w.starts_with("own=") && w.size() >= 6)
            pv.own = (w[4] == '1' ? 1 : 0) | (w[5] == '1' ? 2 : 0);
        i = j + 1;
    }
}
#endif

} // namespace acnh
