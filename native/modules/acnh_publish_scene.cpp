// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_event_card.h"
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
#include <bit>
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
    {"rcm", 2, "Shopkeeper", "Ladeninhaber", 2, "Nook's Cranny", "Nooks Laden", 0, "", ""},
    {"rct", 2, "Shopkeeper", "Ladeninhaber", 2, "Nook's Cranny", "Nooks Laden", 0, "", ""},
    {"rco", 3, "Resident Services", "Bürgerservice", 5, "Home loans and island plans",
     "Hauskredite und Inselpläne", 0, "", ""},
    {"doc", 3, "Airport", "Flughafen", 22, "Flights and mail", "Flüge und Post", 0, "", ""},
    {"hgh", 2, "Able Sisters", "Schneiderei", 17, "Clothes and accessories",
     "Kleidung und Accessoires", 0, "", ""},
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
// WHY: the talk page's two boards (h/patch_v5talkr2.py BOARDS): the poster's width and the column's shift right
constexpr uint32_t CardRib[] = {0, 0xFFFBE8, 0x5C4928, 0x5C4928, 0xFFFBE8};
// WHY: 4.5:1 contrast or more on the cream card
constexpr uint32_t CardAccText[] = {0, 0x285C42, 0x826028, 0x826028, 0x2F568C};
constexpr uint32_t CardInk = 0x3D3022, CardNear = 0xA8401F, CardOff = 0x7A6C52;

/// The talk card's animation pieces (Publisher::CardAnim), one row each. In: the alpha eases out over
/// `adur` ms and the motion runs over `dur` ms, both `delay` ms after the start; `scale0` grows (or
/// presses) the piece from that scale and `dy0` drops it from that many px off, back-out (`back` = its
/// overshoot constant, 1.70158 = 10 % of the way). Out: the game's close (motion::CloseCurve, CmnDialog_Out), scrim
/// and all pieces as one: they hold, then fade while they grow to 1.04 about the card's centre. `px`, `py`: a picture's pivot (the widget's, in its canvas).
struct CardPiece {
    const char* name;
    int delay, dur, adur;
    float scale0, back;
    int dy0, px, py;
};
// WHY: the photo and poster's picture heights in 4 px steps; h/patch_tta.py draws one slot set per step
constexpr int TalkKeepSizes = 39, TalkKeepMin = 160, TalkKeepStep = 4;
constexpr int TalkKeepHAt(int i) { return TalkKeepMin + TalkKeepStep * i; }
enum { PcScrim, PcBoard, PcPoster, PcPinL, PcPinR, PcRibbon, PcName, PcKick, PcFact0, PcClose = PcFact0 + 4, PcCount };
constexpr CardPiece CardPieces[] = {
    {"scrim", 0, 200, 200, 1.0f, 0.0f, 0, 0, 0},
    {"board", 0, 280, 50, 0.88f, 3.0f, 0, 550, evcard::BoardImgH / 2},
    {"poster", 60, 280, 90, 1.0f, 2.0f, -44, 244, 308},
    {"pinl", 250, 150, 70, 1.6f, 1.7f, 0, 18, 20},
    {"pinr", 290, 150, 70, 1.6f, 1.7f, 0, 18, 20},
    {"ribbon", 150, 230, 50, 0.5f, 2.2f, 0, 266, 42},
    {"name", 190, 60, 60, 1.0f, 0.0f, 0, 0, 0},
    {"kick", 90, 140, 140, 1.0f, 0.0f, 0, 0, 0},
    {"f0", 130, 220, 100, 1.0f, 2.6f, -30, 235, 110},
    {"f1", 200, 220, 100, 1.0f, 2.6f, -30, 235, 110},
    {"f2", 270, 220, 100, 1.0f, 2.6f, -30, 235, 110},
    {"f3", 340, 220, 100, 1.0f, 2.6f, -30, 235, 110},
    {"close", 90, 140, 140, 1.0f, 0.0f, 0, 33, 33},
};
static_assert(std::size(CardPieces) == PcCount && PcCount == Publisher::CardPieceCount);
constexpr int CardX = 620, CardY = 540;
const char* const StyleEn[] = {"Simple", "Gorgeous", "Cool", "Cute", "Active", "Elegant"};
const char* const StyleDe[] = {"Schlicht", "Prä" "chtig", "Cool", "Niedlich", "Aktiv", "Elegant"};
constexpr int CardAlphaSteps = 64, CardOutMs = motion::CloseCurveMs, CardLeadMs = motion::CardLeadMs;
constexpr int CardInMs = [] {
    int ms = 0;
    for (const CardPiece& p : CardPieces)
        ms = std::max(ms, p.delay + std::max(p.dur, p.adur));
    return ms;
}();
static_assert(CardInMs == 560);
float BackOut(float p, float s) {
    return static_cast<float>(motion::BackOut(p, s));
}
float EaseOut(float p) {
    return static_cast<float>(motion::EaseOut(p));
}
}

void Publisher::BuildScene(const live::LiveSnapshot& s, bool ready, Out& o) {
    const uint64_t now = live::NowMs();
    talk.Step({.player = s.player_ok ? std::string_view{s.player.name} : std::string_view{},
               .free = s.free,
               .away = !ready || s.loading || (s.phone_open && !PhoneDriveBusy()) || s.stage_name == "Title" || xs.online,
               .talker = s.talk_label,
               .near = s.talk_near,
               .scene = s.stage_name,
               .now = now});
    BuildEvents(s);
    talk.Keep(std::find(ev_live_who.begin(), ev_live_who.end(), talk.who) != ev_live_who.end());
    bool up = talk.Shown() && talk.who != "fox" && talk.who != "sza";
#if EDEN_ACNH_DIAGNOSTICS
    PollCardPreview(now);
    up = up || (!pv.who.empty() && pv.who != "sza");
#endif
    // WHY: inside NpcHouse<N>, NpcHouseList.HouseList[N].NpcList[0] (s8 at +0x1C4 of the N-th 0x12E8 record) is the owner's resident slot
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
        house_who.clear();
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
    if (talk.who == "owl")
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

void Publisher::BuildCard(const live::LiveSnapshot& s, Out& o, bool up) {
    constexpr int CardTextW = 352;
    const int game_lang = lang;
    int own = -1;
    if (!pv.who.empty()) {
        if (pv.lang >= 0)
            lang = pv.lang;
        own = pv.own;
    }
    const bool at_home = !house_who.empty() && pv.who.empty() && !talk.Shown();
    tk_house = at_home;
    const std::string who = !pv.who.empty() ? pv.who : at_home ? house_who : up ? talk.who : cc.phase != 0 ? std::string{} : s.talk_near;
    card_who = who;
    m2_who = up && !at_home && evcard::KeepsMoment(talk.phase == TalkSession::Phase::Tap) ? who : std::string{};
    if (!who.empty()) {
        const int64_t gd = s.clock_ok ? pub::GameDay(s) : 0;
        int item[2] = {-1, -1};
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
        key += evcard::LinesKey(day) + evcard::PanelKey(has_day && talk.phase == TalkSession::Phase::Tap);
        for (size_t k = 0; k < 10; ++k)
            key += "/" + std::to_string(xs.talked[k]) + "," + std::to_string(xs.moving[k]) + "," + std::to_string(xs.gave[k]) + "," +
                   std::to_string(xs.friendship[k]);
        key += "/g" + std::to_string(gift_id) + "." + std::to_string(gift_free);
        key += at_home ? "/h" : "/t";
        key += "/o" + std::to_string(static_cast<int>(Ordinance()));
        key += s.save_ok ? "/s" : "";
        key += "/r" + std::to_string(gift_free < 2048 ? (s.recipe_collect[gift_free >> 3] >> (gift_free & 7)) & 1 : 0);
        if (s.pockets_ok)
            for (const auto& it : s.pockets)
                key += "," + std::to_string(it.id);
        if (owl) {
            const uint64_t now = live::NowMs();
            if (!up || wing_rise != talk.rises || wing_known != mus_known) {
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
            tk_mode = 0;
            tk_facts = {};
            TalkFacts& tf = tk_facts;
            bool tk_res = false;
            struct R {
                int icon = 0, type = 0;
                std::string a, b, cap;
                bool warm = false;
                bool pair = false;
                int got = 0, all = 0;
            };
            std::vector<R> rows;
            const bool panel_tap = has_day && talk.phase == TalkSession::Phase::Tap;
            int badge = 0;
            if (panel_tap) {
                const std::string b3 = who.substr(0, 3);
                badge = who == ev.bday                                       ? 1
                        : ev.season && who == ev.host                        ? (ev.season == 1 ? 21 : 29)
                        : b3 == "gul" || b3 == "kpp"                         ? 24
                        : b3 == "hgh" || b3 == "skk" || b3 == "hgc"          ? 17
                        : b3 == "slo"                                        ? 12
                        : b3 == "cml" || b3 == "boc"                         ? 23
                        : b3 == "gst"                                        ? 27
                        : b3 == "dod" || b3 == "doc"                         ? 22
                        : b3 == "bey" || b3 == "chy" || b3 == "ows" || b3 == "tkk" ? 29
                                                                             : 0;
            }
            auto text_row = [&](int icon, const std::string& t, bool pair = false) {
                if (t.empty())
                    return;
                R r;
                r.icon = icon;
                r.type = 1;
                r.a = t;
                if (panel_tap ? widths.Measure(t) * evcard::PanelTextScale > evcard::PanelTextW * 10
                              : widths.Measure(t) * 6 > CardTextW * 10) {
                    std::vector<std::string> w;
                    for (size_t i = 0; i < t.size();) {
                        const size_t j = std::min(t.find(' ', i), t.size());
                        std::string tok = t.substr(i, j - i);
                        if (!w.empty() && (tok == "AM" || tok == "PM" || tok == "Uhr" || tok == "\xC2\xB7" ||
                                           w.back().ends_with("\xC2\xB7")))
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
            auto day_rows = [&]() {
                for (const CardLine& c : day) {
                    if (c.form == 1 || c.form == 3) {
                        R r;
                        r.type = c.form == 3 ? 10 : 8, r.a = c.text, r.b = c.sub, r.got = c.got, r.all = c.all;
                        rows.push_back(std::move(r));
                    } else if (c.form == 2) {
                        R r;
                        r.icon = c.icon, r.type = 9, r.a = c.text, r.got = c.got, r.all = c.all;
                        rows.push_back(std::move(r));
                    } else {
                        text_row(c.icon, c.text, c.pair);
                    }
                }
            };
            if (owl) {
                kind = 3;
                name = Msg("String/Npc/STR_SNpcName", who);
                int total = 0;
                for (const int n : wing_shown)
                    total += n;
                kick = mus_known ? Num(total) + L(" donated", " gespendet") : std::string{"Museum"};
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
            } else if (panel_tap && who == ev.bday && services.catalog) {
                kind = 4;
                name = services.catalog->VillagerName(static_cast<Lang>(std::max(lang, 0)), who);
                kick = day_kick;
                day_rows();
                if (const auto* v = services.catalog->FindVillager(who)) {
                    std::string st;
                    for (const int x : {int{v->style1}, v->style2 == v->style1 ? 0 : int{v->style2}})
                        if (x >= 1 && x <= 6)
                            st += (st.empty() ? "" : ", ") + L(StyleEn[x - 1], StyleDe[x - 1]);
                    if (!st.empty())
                    {
                        for (char& ch : st)
                            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                        text_row(17, L("Likes clothes: ", "Mag Kleidung: ") + st);
                    }
                }
            } else if (name = Msg("String/Npc/STR_SNpcName", who); !name.empty()) {
                const CardRole* role = nullptr;
                for (const auto& e : CardRoles)
                    if (who == e.lab)
                        role = &e;
                if (!role)
                    for (const auto& e : CardRoles)
                        if (name == Msg("String/Npc/STR_SNpcName", e.lab))
                            role = &e;
                kind = role ? role->kind : has_day && who != "dod" ? 4 : 3;
                kick = has_day ? day_kick : role ? L(role->kick_en, role->kick_de) : VisitWhat(who, de);
                if (kick.empty())
                    kick = L("Guest", "Gast");
                day_rows();
                if (!has_day && role) {
                    text_row(role->i0, L(role->a0_en, role->a0_de));
                    text_row(role->i1, L(role->a1_en, role->a1_de));
                    const std::string_view r = role->lab;
                    if (const int shop = r == "rcm" || r == "rct" ? 0 : r == "hgh" ? 1 : -1;
                        shop >= 0 && Ordinance() != shops::Ordinance::Unknown) {
                        const shops::Hours w = shops::HoursOf(shop, Ordinance());
                        const auto pm = [](int h) { return std::to_string(h > 12 ? h - 12 : h) + (h < 12 ? " AM" : " PM"); };
                        text_row(3, de ? std::to_string(w.open) + " - " + std::to_string(w.close) + " Uhr"
                                       : pm(w.open) + " - " + pm(w.close));
                    }
                }
            } else {
                Catalog* cat = services.catalog;
                if (cat)
                    name = cat->VillagerName(static_cast<Lang>(std::max(lang, 0)), who);
                tk_mode = name.empty() ? 2 : 1;
                if (name.empty())
                    name = L("Chatting", "Im Gespräch");
                // WHY: save byte 2 is in NHSE VillagerPersonality order; the first four are male, which picks the species text "<race>_M" / "_F"
                static const char* const PersEn[] = {"Lazy",   "Jock",  "Cranky", "Smug",
                                                     "Normal", "Peppy", "Snooty", "Sisterly"};
                static const char* const PersDe[] = {"faul",   "sportlich", "mürrisch",  "schnöselig",
                                                     "normal", "munter",    "hochnäsig", "schwesterlich"};
                const Bcsv* race = cat ? cat->Table("NmlNpcRaceParam") : nullptr;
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
                const auto at = [&](const std::array<int, 10>& a) { return tk_res && slot < 10 ? a[size_t(slot)] : -1; };
                const int moving = at(xs.moving), talked = at(xs.talked);
                const auto* v = cat ? cat->FindVillager(who) : nullptr;
                if (rl.empty() && v && who.size() > 2)
                    pers = v->personality, rl = who.substr(0, who.size() - 2);
                if (pers >= 0 && pers < 8) {
                    const bool male = pers < 4;
                    std::string sp = Msg("String/STR_Race", rl + (male ? "_M" : "_F"));
                    if (sp.empty())
                        sp = Msg("String/STR_Race", rl + (male ? "_F" : "_M"));
                    // WHY: the species name's grammar tag {50:0:g,i,d} (String/STR_Race, EUde): g 1 masculine, 2 feminine, 3 neuter; an adjective before it takes -er / -e / -es
                    int g = 0;
                    if (const auto ms = de && cat ? cat->Message(static_cast<Lang>(lang), "String/STR_Race") : nullptr) {
                        const std::u16string* raw = ms->Raw(rl + (male ? "_M" : "_F"));
                        if (!raw)
                            raw = ms->Raw(rl + (male ? "_F" : "_M"));
                        for (size_t i = 0; raw && i + 4 < raw->size(); ++i)
                            if ((*raw)[i] == 0x0E && (*raw)[i + 1] == 50 && (*raw)[i + 2] == 0 && (*raw)[i + 3] >= 2) {
                                g = (*raw)[i + 4] & 0xFF;
                                break;
                            }
                    }
                    if (!sp.empty() && de && g >= 1 && g <= 3) {
                        static const char* const End[] = {"er", "e", "es"};
                        kick = std::string{PersDe[pers]} + End[g - 1] + " " + sp;
                    } else if (!sp.empty() && de) {
                        kick = std::string{PersDe[pers]} + " · " + sp;
                    } else if (!sp.empty()) {
                        for (char& c : sp)
                            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                        kick = std::string{PersEn[pers]} + " " + sp;
                    }
                }
                if (kick.empty())
                    kick = L("Resident", "Bewohner");
                // WHY: the game day turns at 5 AM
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
                const std::string tt = talked < 0 || !at_home ? "" : talked ? L("Talked today", "Heute gesprochen")
                                                                 : L("Not talked to today", "Heute nicht gesprochen");
                if (!tt.empty())
                    text_row(6, tt);
                std::string hb = v && v->hobby >= 1 && v->hobby <= 6 ? L("Hobby: ", "Hobby: ") + L(HobbyEn[v->hobby - 1], HobbyDe[v->hobby - 1]) : "";
                if (v) {
                    std::string st;
                    for (const int x : {int{v->style1}, v->style2 == v->style1 ? 0 : int{v->style2}})
                        if (x >= 1 && x <= 6)
                            st += (st.empty() ? "" : ", ") + L(StyleEn[x - 1], StyleDe[x - 1]);
                    if (!st.empty())
                        st = L("Style: ", "Stil: ") + st;
                    if (!hb.empty() && !st.empty()) {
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
                if (v) {
                    std::string st;
                    for (const int x : {int{v->style1}, v->style2 == v->style1 ? 0 : int{v->style2}})
                        if (x >= 1 && x <= 6) {
                            std::string w = L(StyleEn[x - 1], StyleDe[x - 1]);
                            if (!de)
                                w[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(w[0])));
                            st += (st.empty() ? "" : L(" and ", " und ")) + w;
                        }
                    std::string hb;
                    if (v->hobby >= 1 && v->hobby <= 6) {
                        hb = L(HobbyEn[v->hobby - 1], HobbyDe[v->hobby - 1]);
                        if (!de)
                            hb[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(hb[0])));
                    }
                    tf.likes = hb.empty() ? std::string{} : L("Hobby: ", "Hobby: ") + hb;
                    tf.hobby = hb.empty() ? 0 : v->hobby;
                    tf.hobby_t = tf.likes;
                    tf.style_t = st.empty() ? std::string{} : L("Style: ", "Stil: ") + st;
                    if (!st.empty())
                        tf.likes += (tf.likes.empty() ? "" : "  \xC2\xB7  ") + L("Style: ", "Stil: ") + st;
                }
                if (const auto* b = cat ? cat->FindVillager(who) : nullptr;
                    b && b->birth_month >= 1 && b->birth_month <= 12 && b->birth_day >= 1 && s.clock_ok) {
                    int64_t in = -1;
                    for (int y = s.y - 1; y <= s.y + 1; ++y) {
                        const int64_t d = pub::DaysFromCivil(y, b->birth_month, b->birth_day) - gd;
                        if (d >= 0 && (in < 0 || d < in))
                            in = d;
                    }
                    if (in >= 0) {
                        tf.bday = std::to_string(b->birth_day);
                        tf.bday_m = de ? std::string{MonDeS[b->birth_month - 1]} : std::string{pub::MonthShort[b->birth_month - 1]} + ".";
                        tf.bday_in = in == 0   ? L("Birthday today!", "Geburtstag heute!")
                                     : in == 1 ? L("Birthday tomorrow", "Geburtstag morgen")
                                               : (de ? "Geburtstag in " + std::to_string(in) + " Tagen"
                                                     : "Birthday in " + std::to_string(in) + " days");
                        tf.bday_n = in == 0   ? L("today!", "heute!")
                                    : in == 1 ? L("tomorrow", "morgen")
                                              : (de ? "in " + std::to_string(in) + " Tagen" : "in " + std::to_string(in) + " days");
                        tf.bday_warm = in <= 7;
                        static const char* const WdEn[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
                        static const char* const WdDe[] = {"Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag"};
                        const int wd = static_cast<int>(((gd + in) % 7 + 11) % 7);
                        tf.bday_wd = in <= 1 ? std::string{} : de ? std::string{"F\xC3\xA4llt auf einen "} + WdDe[wd] : std::string{"Falls on a "} + WdEn[wd];
                    }
                }
                // WHY: friendship levels 1-6 start at 0/30/60/100/150/200 points (shared note acnh-friendship-levels); Katrina's reading gives 5 and 6 one line, so they are one tier here
                if (const int f = at(xs.friendship); f >= 0)
                    tf.tier = f >= 150 ? 3 : f >= 100 ? 2 : f >= 30 ? 1 : 0;
                tf.talked = at_home ? talked : -1;
                if (moving == 1) {
                    tf.notice = 1;
                    tf.notice_text = L("Moving out", "Zieht aus");
                    tf.notice_icon = std::string{pub::Key} + "ui/icon/box?s=48";
                } else if (gift_id != 0xFFFE && cat) {
                    const std::string nm = cat->PocketItemName(static_cast<Lang>(std::max(lang, 0)), gift_id, gift_free);
                    const auto* gi = cat->FindItem(gift_id);
                    std::string st;
                    if (gi && gi->label == "DIYRecipe") {
                        if (s.save_ok && gift_free < 2048)
                            st = (s.recipe_collect[gift_free >> 3] >> (gift_free & 7)) & 1 ? L("already learned", "schon gelernt")
                                                                                         : L("a new recipe", "neues Rezept");
                    } else if ((gift_id >> 3) < gift_collect.size()) {
                        st = gift_collect[gift_id >> 3] >> (gift_id & 7) & 1 ? L("already in your catalog", "schon im Katalog")
                                                                             : L("new to your catalog", "neu im Katalog");
                    }
                    if (!nm.empty()) {
                        tf.notice = 2;
                        tf.notice_text = nm + (st.empty() ? "" : ": " + st);
                        tf.notice_icon = std::string{pub::Key} + "icon/item/" + std::to_string(gift_id) + "?s=48&trim=1";
                    }
                }
                if (tf.notice == 0 && at_home && talked == 0) {
                    tf.notice = 3;
                    tf.notice_text = L("Not talked to yet today", "Heute noch nicht gesprochen");
                    tf.notice_icon = std::string{pub::Key} + "icon/npc/" + who + "?s=48";
                }
                tf.keep = (item[0] >= 0 ? 1 : 0) | (item[1] >= 0 ? 2 : 0);
                tf.own = own;
                if (has_day)
                    kick = day_kick;
            }
            // WHY: a two-byte Latin letter is U+00E0 .. U+00FE
            if (!kick.empty() && kick[0] >= 'a' && kick[0] <= 'z')
                kick[0] = static_cast<char>(kick[0] - 0x20);
            else if (kick.size() > 1 && kick[0] == '\xC3' && static_cast<uint8_t>(kick[1]) >= 0xA0 &&
                     static_cast<uint8_t>(kick[1]) != 0xB7 && static_cast<uint8_t>(kick[1]) <= 0xBE)
                kick[1] = static_cast<char>(kick[1] - 0x20);
            if (tk_res && rows.size() < 4) {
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
                    if (rows.back().type == 2)
                        rows.back() = R{18, 1, std::to_string(gifts.size()) + L(" gift ideas in your pockets", " Geschenkideen in den Taschen")};
                }
            }
            if (rows.size() > 4)
                rows.resize(4);
            if (rows.size() < 4 && !owl && !panel_tap && own >= 0 && (item[0] >= 0 || item[1] >= 0)) {
                R r;
                r.icon = 10;
                r.type = 4;
                rows.push_back(std::move(r));
            }

            const int n = static_cast<int>(rows.size());
            const bool big = n >= 4 || owl;
            int pw = big || n == 3 ? 488 : 400, ph = big || n == 3 ? 610 : 500;
            constexpr int ColW = 470, RowsTop = 90, MinGap = 40, Gap = 44, MaxRow = 200, MaxArt = 748;
            std::array<int, 4> rh{};
            int sum = 0;
            for (int k = 0; k < n; ++k)
                sum += rh[k] = owl ? (k == 0 ? 420 : 150) : evcard::RowHeight(rows[k].type, panel_tap);
            const int Inset = panel_tap ? evcard::PanelInset : 38;
            const int aw = 488 + 44;
            const int foot = 112;
            const int need = evcard::PanelTop + sum + std::max(n - 1, 0) * evcard::PanelGap + evcard::PanelFoot;
            if (panel_tap)
                pw = 488, ph = 610;
            const int ah = panel_tap ? std::min(std::max(need, ph + foot), evcard::BoardImgH - 8 - 2 * Inset)
                                     : std::clamp(RowsTop + sum + n * Gap, ph + foot, MaxArt - 2 * (Inset - 26));
            const int gap = panel_tap ? (n > 1 ? std::min(evcard::PanelGap, (ah - evcard::PanelTop - evcard::PanelFoot - sum) / (n - 1)) : 0)
                                      : n > 0 ? std::clamp((ah - RowsTop - sum) / n, MinGap, Gap) : 0;
            int spare = panel_tap ? 0 : ah - RowsTop - sum - n * gap;
            for (int k = 0; k < n && !owl && !panel_tap; ++k) {
                const int part = spare / (n - k);
                spare -= part;
                rh[k] = std::min(rh[k] + part, MaxRow);
            }
            const int bw = Inset + aw + 20 + ColW + (panel_tap ? evcard::PanelRight : 40), bh = ah + 2 * Inset;
            const int ax = CardX - bw / 2 + Inset, ay = CardY - (bh + 8) / 2 + Inset;
            const int px = ax + (aw - pw) / 2, colx = ax + aw + 20;
            const int py = ay + 30 + (ah - ph - foot) / 2;
            const int plate = std::clamp((widths.Measure(name) * 7 + 9) / 10 + 108, 220, std::max(220, std::min(508, aw * 96 / 100)));

            Out& t = tc_out;
            t.Clear();
            tc_labels.clear();
            const std::string pre = std::string{pub::Key} + "ui/";
            const std::string k_ = "?k=" + std::to_string(kind);
            const auto num = [](const char* p, int v) { return std::string{p} + std::to_string(v); };
            t.T("tc.board", pre + "tboard" + k_ + num("&w=", bw) + num("&h=", bh) + num("&aw=", aw) + (who == "owl" ? "&m=1" : "") +
                                (panel_tap ? "&plain=1" : "") +
                                (badge > 0 ? num("&b=", badge) : std::string{}));
            t.T("tc.poster", pre + "tposter" + k_ + num("&w=", pw) + num("&h=", ph) + "&who=" + who + (panel_tap ? "&ph=1" : ""));
            t.T("tc.pin", pre + "tpin" + k_);
            t.T("tc.ribbon", pre + "tribbon" + k_ + num("&w=", plate));
            tc_base = {};
            tc_base[PcBoard] = {CardX - 550, CardY - evcard::BoardImgH / 2};
            tc_base[PcPoster] = {px, py};
            tc_base[PcPinL] = {px + 6, py - 10};
            tc_base[PcPinR] = {px + pw - 42, py - 10};
            const int ry = py + ph - 52, rx = px + pw / 2;
            tc_base[PcRibbon] = {rx - 266, ry};
            tc_base[PcClose] = {colx + evcard::PanelCloseX, ay + evcard::PanelCloseY};
            t.I("tc.close", panel_tap ? 1 : 0);
            // WHY: a label's capitals are 5 px high per scale step
            const auto label = [&](std::string bind, const std::string& text, uint32_t rgb, int piece,
                                   int x, int y, int scale = 0) {
                tc_labels.push_back(
                    {std::move(bind), text, rgb, piece, x, y, widths.Measure(text) * scale / 20});
            };
            label("tc.name", name, CardRib[kind], PcName, rx, ry + 24);
            label("tc.kick", panel_tap ? std::string{} : kick, CardAccText[kind], PcKick, colx + 80, ay + 21, 6);
            label("tc.kick2", panel_tap ? kick : std::string{}, CardAccText[kind], PcKick, colx + 80, ay + 21, 6);
            R cap_row;
            int cap_x = 0, cap_y = 0, cap_piece = PcFact0;
            std::array<std::string, 2> own_txt;
            std::array<int, 2> own_x{};
            int own_y = 0, own_piece = PcFact0;
            struct Small {
                std::string text;
                uint32_t rgb = 0;
                int piece = PcFact0, x = 0, y = 0;
            };
            std::array<Small, 5> wn, wv;
            std::array<Small, 8> luck;
            std::string panel;
            int y = panel_tap ? ay + evcard::PanelTop + std::max(0, (ah - need) / 2) : ay + RowsTop + gap;
            for (int k = 0; k < 4; ++k) {
                const R r = k < n ? rows[k] : R{};
                const int piece = PcFact0 + k, h = rh[k], x = colx + 100;
                const std::string f = num("tc.f", k);
                std::string src;
                if (r.type != 0) {
                    src = pre + "tfact" + k_ + num("&h=", h) + num("&i=", r.icon) + num("&t=", r.type);
                    tc_base[piece] = {colx, y - 14};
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
                        const int cw = tw + (has ? 64 : 40);
                        own_x[c] = colx + cx + (has ? 16 : 20) + tw / 2;
                        src += num("&w", c) + num("=", cw) + num("&s", c) + (has ? "=2" : "=1");
                        cx += cw + 12;
                    }
                    label(f + ".a", "", CardInk, piece, x, y);
                } else if (r.type == 5) {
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
                    const int lift = 5;
                    wn[k] = {word(".n"), CardInk, piece, x, y + h / 2 - 46 - lift};
                    luck[2 * k] = {word(".g"), CardAccText[1], piece, x, y + h / 2 - 7 - lift};
                    luck[2 * k + 1] = {word(".b"), CardNear, piece, x, y + h / 2 + 27 - lift};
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
                } else if (r.type == 8 || r.type == 10) {
                    src += r.type == 8 ? num("&mo=", r.got) + num("&dd=", r.all) : num("&hr=", r.got);
                    src += de ? "&de=1" : "";
                    label(f + ".a", r.a, CardInk, piece, x, r.b.empty() ? y + h / 2 - (panel_tap && r.type == 10 ? 17 : 15) : y + h / 2 - 41, 6);
                } else if (r.type == 9) {
                    src += num("&g=", r.got) + num("&n=", r.all) + (r.icon < 0 ? num("&it=", -r.icon) : std::string{});
                    label(f + ".a", r.a, CardInk, piece, x, y + h / 2 - 39, 6);
                } else {
                    label(f + ".a", r.a, CardInk, piece, x, r.type == 2 ? y + h / 2 - 41 : y + h / 2 - (panel_tap ? 17 : 15),
                          6);
                }
                label(f + ".b", r.type == 9 ? std::string{} : r.b, r.pair ? CardAccText[kind] : CardInk, piece,
                      x, r.type == 2 || r.type == 8 || r.type == 10 ? y + h / 2 + 7 : y + h / 2 + 9, 6);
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
            TalkPage(s, t, who, name, kick, tk_res);
        }
    }
    tk_live = up && !at_home && !who.empty() && tk_mode > 0;
    const bool house_up = at_home && !who.empty() && !page_priority::Yields(page_priority::Pg::TalkHouse, claims);
    const bool card_wanted = ((up && tk_mode != 2) || at_home) && !rs_up;
    const bool card_closing = cc.phase == 3 || (!card_wanted && (cc.phase == 1 || cc.phase == 2));
    if (tk_live || house_up)
        tk_on_last = tk_mode;
    o.I("tk.on", tk_live || house_up ? tk_mode : card_closing ? tk_on_last : 0);
    lang = game_lang;
    CardAnim(o, card_wanted);
    for (const auto& [n, v] : tc_out.ints)
        o.I(n, v);
    for (const auto& [n, v] : tc_out.texts)
        o.T(n, v);
}

// WHY: the game's island has up to 10 residents
void Publisher::TalkPage(const live::LiveSnapshot& s, Out& t, const std::string& who, const std::string& name,
                         const std::string& kick, bool resident) {
    const std::string pre = std::string{pub::Key} + "ui/", island = Utf16ToUtf8(s.island_name);
    const bool de = lang == static_cast<int>(Lang::EUde);
    const bool chat = tk_mode == 2, card = tk_mode == 1;
    const TalkFacts& f = tk_facts;
    t.T("tk.sub", island.empty() || chat || tk_house || resident ? std::string{} : (de ? "Zu Besuch auf " : "Visiting ") + island);
    t.I("tk.sub.on", !chat && !island.empty() && !resident && !tk_house ? 1 : 0);
    t.T("tk.title", tk_house ? (de ? "Zu Hause" : "At home") : (de ? "Gespräch" : "Talking"));
    t.T("tk.name", card ? name : std::string{});
    t.T("tk.kick", card ? kick : std::string{});
    t.T("tk.face", card ? std::string{pub::Key} + "icon/npc/" + who + "?s=58" : std::string{});
    t.T("tk.kg.icon", card ? pre + "tglyph?k=1&d=68&i=" + std::to_string(resident || tk_house ? 8 : 4) : std::string{});

    // WHY: the column's places (h/patch_tta.py): ColTop .. Foot; each fact has a long and a short form, the column takes the longest
    // forms that fit with Pad above and below each 4 px rule, and the photo and poster take what is left (A118)
    constexpr int ColTop = 310, Foot = 990, Pad = 18, Rule = 4, LabelH = 36, Lift = 36, PadGrow = 18;
    constexpr int LongH[TalkSections] = {68, 176, 150, 0, 96};
    constexpr int ShortH[TalkSections] = {68, 48, 80, 0, 0};
    const int keep = f.keep;
    bool on[TalkSections] = {card && f.notice > 0, card && f.tier >= 0, card && !f.bday.empty(), card && keep != 0, card && !f.hobby_t.empty()};
    int form[TalkSections] = {1, 1, 1, 1, 1};
    const auto height = [&](int k) { return k == 3 ? LabelH : form[k] ? LongH[k] : ShortH[k]; };
    const auto room = [&] {
        int used = 0, n = 0;
        for (int k = 0; k < TalkSections; ++k)
            if (on[k] && (k != 4 || form[4]))
                used += height(k), ++n;
        return Foot - (ColTop - (on[4] && form[4] ? Lift : 0)) - Pad - used - std::max(0, n - 1) * (2 * Pad + Rule);
    };
    for (const int k : {2, 4, 1})
        if (room() < (on[3] ? TalkKeepMin : 0))
            form[k] = 0;
    tk_keep_sz = on[3] ? std::clamp((room() - TalkKeepMin) / TalkKeepStep, 0, TalkKeepSizes - 1) : 0;
    on[4] = on[4] && form[4];
    // WHY: no empty band at the card's foot (Rule 20): what the photo and poster's largest step leaves goes to the pads around the rules
    int shown = 0;
    for (const bool v : on)
        shown += v ? 1 : 0;
    const int gaps = 2 * shown - 1, spare = on[3] ? room() - TalkKeepHAt(tk_keep_sz) : 0;
    const int grow = gaps > 0 ? std::min(PadGrow, spare / gaps) : 0, pad = Pad + grow;
    tk_pad = pad;
    t.T("tk.lk", card && !on[4] ? f.likes : std::string{});
    t.I("tk.kr.dy", on[4] ? -Lift : 0);
    const int col = ColTop - (on[4] ? Lift : 0);
    t.T("tk.hb.i", on[4] ? pre + "tglyph?k=1&d=96&i=" + std::to_string(11 + f.hobby) : std::string{});
    t.T("tk.hb.t", on[4] ? f.hobby_t : std::string{});
    t.T("tk.hb.s", on[4] ? f.style_t : std::string{});
    tk_variant = card ? 0 : -1;
    t.I("tk.cv0", card ? 1 : 0);
    t.T("tk.poster", card ? pre + "tposter?k=1&w=482&h=658&who=" + who + (tk_house && f.talked == 1 ? de ? "&td=1&de=1" : "&td=1" : "") : std::string{});
    const int plate = std::clamp((widths.Measure(name) * 7 + 9) / 10 + 120, 320, 490);
    t.T("tk.rib", card ? pre + "tribbon?k=1&w=" + std::to_string(plate) : std::string{});
    int y = col + pad + (grow < PadGrow && gaps > 0 ? spare % gaps : 0);
    bool first = true;
    for (const int k : {0, 4, 1, 2, 3}) {
        tk_sec_piece[k] = on[k] ? (k == 4 ? 1 : k) : -1;
        tk_form[k] = on[k] ? form[k] : 0;
        if (on[k])
            tk_sec_y[k] = y - ColTop;
        tk_sec_rule[k] = on[k] && !first ? y - pad - Rule - ColTop : -1;
        const std::string p = "tk.s" + std::to_string(k);
        t.I(p + ".on", on[k] ? 1 : 0);
        t.I(p + ".L", on[k] && form[k] ? 1 : 0);
        t.I(p + ".S", on[k] && !form[k] ? 1 : 0);
        t.I(p + ".rl", tk_sec_rule[k] >= 0 ? 1 : 0);
        if (on[k])
            y += (k == 3 ? TalkKeepHAt(tk_keep_sz) + LabelH : height(k)) + 2 * pad + Rule, first = false;
    }
    t.T("tk.nt.t", on[0] ? f.notice_text : std::string{});
    t.T("tk.nt.i", on[0] ? f.notice_icon : std::string{});
    static const char* const TierEn[] = {"New friends", "Friends", "Good friends", "Best friends"};
    static const char* const TierDe[] = {"Neue Freunde", "Befreundet", "Gut befreundet", "Beste Freunde"};
    static const char* const StepEn[] = {"Gifts", "Catchphrase", "Greeting"};
    static const char* const StepDe[] = {"Geschenke", "Spruch", "Gru\xC3\x9F"};
    static constexpr int StepMark[] = {21, 6, 31};
    t.T("tk.fr.t", on[1] ? std::string{de ? TierDe[f.tier] : TierEn[f.tier]} : std::string{});
    for (int k = 0; k < 3; ++k) {
        const std::string p = "tk.fr." + std::to_string(k);
        t.T(p + ".i", on[1] ? pre + "tglyph?k=1&d=96&i=" + std::to_string(StepMark[k]) + (f.tier > k ? "" : "&o=1") : std::string{});
        t.T(p + ".l", on[1] ? std::string{de ? StepDe[k] : StepEn[k]} : std::string{});
    }
    const bool bd = on[2];
    t.T("tk.bd.m", bd ? f.bday_m : std::string{});
    t.T("tk.bd.d", bd ? f.bday : std::string{});
    t.T("tk.r0.a", bd && !f.bday_warm ? f.bday_in : std::string{});
    t.T("tk.r0.bw", bd && f.bday_warm ? f.bday_in : std::string{});
    t.T("tk.bd.wd", bd ? f.bday_wd : std::string{});
    t.T("tk.bd.h", bd ? std::string{de ? "Geburtstag" : "Birthday"} : std::string{});
    t.T("tk.bd.n", bd && !f.bday_warm ? f.bday_n : std::string{});
    t.T("tk.bd.nw", bd && f.bday_warm ? f.bday_n : std::string{});
    for (int k = 0, slot = 0; k < 2; ++k) {
        if (!on[3] || !(keep >> k & 1))
            continue;
        const std::string p = "tk.kp." + std::to_string(slot++);
        const bool have = f.own >= 0 && (f.own >> k & 1), missing = f.own >= 0 && !have;
        t.T(p, pre + "tkeep?k=1&w=272&h=" + std::to_string(TalkKeepHAt(tk_keep_sz)) + "&t=" + std::to_string(k) + "&s=" + (have ? "2" : "1") + "&who=" + who);
        t.T(p + ".l", k == 0 ? std::string{missing ? de ? "Noch kein Foto" : "No photo yet" : de ? "Foto" : "Photo"}
                             : std::string{missing ? de ? "Noch kein Poster" : "No poster yet" : "Poster"});
    }
    for (int slot = on[3] ? std::popcount(static_cast<unsigned>(keep & 3)) : 0; slot < 2; ++slot) {
        t.T("tk.kp." + std::to_string(slot), std::string{});
        t.T("tk.kp." + std::to_string(slot) + ".l", std::string{});
    }
    t.I("tk.chat", chat ? 1 : 0);
    t.I("tk.card", tk_mode == 1 ? 1 : 0);
    std::vector<std::string> res;
    const Bcsv* race = services.catalog ? services.catalog->Table("NmlNpcRaceParam") : nullptr;
    for (const auto& rs : s.residents) {
        if (!chat || !rs.present || !race || rs.species >= race->Rows() || res.size() >= 10)
            continue;
        char label[24];
        std::snprintf(label, sizeof label, "%s%02d", race->Str(rs.species, Bcsv::Key("Label", "string8")).c_str(), rs.variant);
        res.emplace_back(label);
    }
    if (chat && res.empty())
        for (const auto& v : s.villagers)
            if (v.label[0] && res.size() < 10)
                res.emplace_back(v.label);
    t.I("tk.chat.res", chat && !res.empty() ? 1 : 0);
    const bool five = res.size() > 6;
    for (int j = 0; j < 10; ++j) {
        const std::string p = "tk.c" + std::to_string(j) + ".";
        const bool on = j < static_cast<int>(res.size());
        // WHY: trim=1 drops the face icon's empty margin
        t.T(p + "face", on ? std::string{pub::Key} + "icon/npc/" + res[j] + "?s=150&trim=1" : std::string{});
        t.T(p + "name", on ? services.catalog->VillagerName(static_cast<Lang>(std::max(lang, 0)), res[j]) : std::string{});
        t.I(p + "on", on ? 1 : 0);
        t.I(p + "on3", on && !five ? 1 : 0);
        t.I(p + "on5", on && five ? 1 : 0);
        const int nr = static_cast<int>(res.size()), last = nr % 3;
        t.I(p + "dx", on && !five && last && j >= nr - last ? (3 - last) * 393 / 2 : 0);
    }
}

// WHY: a label takes no tint, so its alpha goes into its text's colour markup, in 16 steps so a settled card publishes the same string every tick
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
    const float t = static_cast<float>(now - cc.t0) - (cc.phase == 1 ? CardLeadMs : 0);
    float out_s = 1, out_a = 1;
    if (cc.phase == 3) {
        out_s = static_cast<float>(acnh::pop::Close(t)) / 1000.0f;
        out_a = static_cast<float>(motion::Curve(motion::CloseAlphaCurve, t)) / 1000.0f;
    }
    const auto toward = [out_s](int centre, int at) {
        return static_cast<int>(std::lround((at - centre) * (out_s - 1)));
    };
    std::array<std::pair<float, int>, PcCount> now_at;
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
        o.I("tc.dy." + n, idy);
    }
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
    o.I("tk.card.kick0", card && half(PcKick));
    o.I("tk.cv0.name", card && now_at[PcRibbon].first >= 0.25f);
    const bool settled = cc.phase == 2;
    for (int k = 0; k < TalkSections; ++k) {
        const std::string p = "tk.s" + std::to_string(k);
        const int pc = tk_sec_piece[k];
        auto [a, dy] = pc >= 0 && card ? now_at[size_t(PcFact0 + pc)] : std::pair<float, int>{0.0f, 0};
        // WHY: a section drops in with its rule; a drop deeper than the pad above its rule runs the rule through the row above (talkr2-in-500)
        dy = static_cast<int>(std::lround(dy * std::min(1.0f, std::max(0, tk_pad - 4) / static_cast<float>(-CardPieces[PcFact0].dy0))));
        TalkMove& mv = tk_move[k];
        const float to = static_cast<float>(tk_sec_y[k]);
        if (!settled || mv.t0 == 0)
            mv = {to, to, to, now - motion::SectionMs, now - motion::RevealMs, pc >= 0};
        if (to != mv.to)
            mv.from = mv.at, mv.to = to, mv.t0 = now;
        if ((pc >= 0) != mv.on)
            mv.on = pc >= 0, mv.fade0 = pc >= 0 ? now + motion::SectionMs : now;
        const float q = std::min(1.0f, static_cast<float>(now - mv.t0) / motion::SectionMs);
        mv.at = mv.from + (mv.to - mv.from) * EaseOut(q);
        const float fade = std::clamp(static_cast<float>(static_cast<int64_t>(now) - static_cast<int64_t>(mv.fade0)) / motion::RevealMs, 0.0f, 1.0f);
        if (settled)
            a = pc >= 0 ? EaseOut(fade) : 0.0f;
        const int y = static_cast<int>(std::lround(mv.at)) + dy;
        o.I(p + ".a", static_cast<int64_t>(a * (CardAlphaSteps - 1) + 0.5f));
        o.I(p + ".y", y);
        o.I(p + ".ry", y + std::max(0, tk_sec_rule[k]) - tk_sec_y[k]);
        const bool vis = pc >= 0 && card && a >= 0.25f;
        o.I(p + ".v", vis ? 1 : 0);
        o.I(p + ".vL", vis && tk_form[k] ? 1 : 0);
        o.I(p + ".vS", vis && !tk_form[k] ? 1 : 0);
        if (k == 3)
            o.I(p + ".ly", y + TalkKeepHAt(tk_keep_sz));
        if (k == 3)
            for (int i = 0; i < TalkKeepSizes; ++i)
                o.I(p + ".v" + std::to_string(i), vis && tk_keep_sz == i ? 1 : 0);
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

}
