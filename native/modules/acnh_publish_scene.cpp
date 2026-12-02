// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// T10 overlay sheet (G/t10-spec.md): the selector scene.sheet (0 none, 1 Conversation, 2-9 the
// event screens of acnh_publish_events.cpp) and the Conversation v4 binds (conv.*).
//
// Read-only: everything comes from the live snapshot (state names, money, clock). Friendship and
// Redd are not shown (owner, Nov 30). The sheet rises only when TalkPartner() names the speaker
// (owner, 10:51 PM); the player's talk state is cDemoTalk (LIVE Dec 1).
// No filler (owner, 10:51 PM): no tab-repeat pills, no wallet / savings / Nook Miles / clock tiles,
// so conv.tl / conv.fl / conv.bl are 0 and the card is the nameplate plus two lines.
// Open / close is debounced by conv_gate (acnh_sheet_gate.h): one epoch per talk.
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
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
struct Row {
    std::string label, value, sub, icon; ///< icon: a route ending in its size key ("...&d=")
    int on = -1; ///< tile badge: 1 check, 0 empty ring, -1 none
};
struct Pill {
    std::string label, icon;
    int page = 0; ///< ui_open argument
};
constexpr int NameBuckets[] = {240, 300, 360, 420, 480, 540, 600, 660};
const char* const MonDeS[] = {"Jan.", "Feb.", "März", "Apr.", "Mai",  "Juni",
                              "Juli", "Aug.", "Sep.", "Okt.", "Nov.", "Dez."};
// special NPCs met in a talk (labels = String/Npc/STR_SNpcName): a role kicker and, where it helps,
// what they do and their hours. Visitors and event hosts get their own sheet (acnh_publish_events).
struct Role {
    const char *lab, *kick_en, *kick_de, *lead_en, *lead_de, *sub_en, *sub_de;
};
constexpr Role Roles[] = {
    {"rcm", "SHOPKEEPER", "LADENINHABER", "Nook's Cranny", "Nooks Laden", "Open 8 AM to 10 PM",
     "Geöffnet 8 bis 22 Uhr"},
    {"rct", "SHOPKEEPER", "LADENINHABER", "Nook's Cranny", "Nooks Laden", "Open 8 AM to 10 PM",
     "Geöffnet 8 bis 22 Uhr"},
    {"rco", "RESIDENT SERVICES", "BÜRGERSERVICE", "Home loans and island plans",
     "Hauskredite und Inselpläne", "", ""},
    {"sza", "RESIDENT SERVICES", "BÜRGERSERVICE", "Island rating and tune",
     "Inselbewertung und Inselmelodie", "", ""},
    {"doc", "AIRPORT", "FLUGHAFEN", "Flights and mail", "Flüge und Post", "", ""},
    {"hgh", "ABLE SISTERS", "SCHNEIDEREI", "Clothes and accessories", "Kleidung und Accessoires",
     "Open 9 AM to 9 PM", "Geöffnet 9 bis 21 Uhr"},
    {"hgs", "ABLE SISTERS", "SCHNEIDEREI", "Custom designs", "Eigene Designs", "", ""},
    {"hgc", "ABLE SISTERS", "SCHNEIDEREI", "Fashion challenges", "Mode-Aufgaben", "", ""},
    {"pge", "THE ROOST", "CAFÉ", "Coffee in the museum", "Kaffee im Museum", "", ""},
    {"kpp", "BOAT TOURS", "BOOTSTOUREN", "Trips to mystery islands", "Fahrten zu Geheiminseln", "",
     ""},
    {"tap", "DREAMS", "TRÄUME", "Dream islands while you sleep", "Trauminseln im Schlaf", "", ""},
    {"spn", "PHOTOPIA", "FOTOPIA", "Photo shoots on his island", "Fotoshootings auf seiner Insel",
     "", ""},
    {"alp", "REMAKES", "UMGESTALTEN", "Customizes furniture", "Gestaltet Möbel um", "", ""},
    {"alw", "REMAKES", "UMGESTALTEN", "Customizes furniture", "Gestaltet Möbel um", "", ""},
};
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
    {"sza", 3, "Resident Services", "Bürgerservice", 5, "Island rating and tune",
     "Inselbewertung und Inselmelodie", 0, "", ""},
    {"doc", 3, "Airport", "Flughafen", 4, "Flights and mail", "Flüge und Post", 0, "", ""},
    {"hgh", 2, "Able Sisters", "Schneiderei", 2, "Clothes and accessories",
     "Kleidung und Accessoires", 3, "9 AM - 9 PM", "9 - 21 Uhr"},
    {"hgs", 2, "Able Sisters", "Schneiderei", 2, "Custom designs", "Eigene Designs", 0, "", ""},
    {"hgc", 2, "Able Sisters", "Schneiderei", 2, "Fashion challenges", "Mode-Aufgaben", 0, "", ""},
    {"pge", 2, "The Roost", "Café", 4, "Coffee in the museum", "Kaffee im Museum", 0, "", ""},
    {"kpp", 3, "Boat tours", "Bootstouren", 4, "Trips to mystery islands", "Fahrten zu Geheiminseln",
     0, "", ""},
    {"tap", 3, "Dreams", "Träume", 6, "Dream islands while you sleep", "Trauminseln im Schlaf", 0,
     "", ""},
    {"spn", 3, "Photopia", "Fotopia", 4, "Photo shoots on his island",
     "Fotoshootings auf seiner Insel", 0, "", ""},
    {"alp", 2, "Remakes", "Umgestalten", 2, "Customizes furniture", "Gestaltet Möbel um", 0, "", ""},
    {"alw", 2, "Remakes", "Umgestalten", 2, "Customizes furniture", "Gestaltet Möbel um", 0, "", ""},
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
constexpr int CardAlphaSteps = 64, CardOutMs = 160;
constexpr float CardOutScale = 0.92f;
constexpr int CardInMs = [] { // the last piece's delay + dur
    int ms = 0;
    for (const CardPiece& p : CardPieces)
        ms = std::max(ms, p.delay + std::max(p.dur, p.adur));
    return ms;
}();
static_assert(CardInMs == 560);
float BackOut(float p, float s) {
    const float q = p - 1;
    return 1 + (s + 1) * q * q * q + s * q * q;
}
float EaseOut(float p) {
    const float q = 1 - p;
    return 1 - q * q * q;
}
} // namespace

void Publisher::BuildScene(const live::LiveSnapshot& s, bool ready, Out& o) {
    // ---- what is happening; conv_gate opens on 2 on samples, closes after 600 ms of off, and
    // keeps one epoch per talk (an off-on blip inside a talk never re-raises a closed sheet)
    const uint64_t now_ms = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
    int raw = 0;
    if (ready) {
        const std::string& ps = s.player_ok ? s.player.name : std::string{};
        if (s.loading)
            raw = 2;
        else if (s.phone_open && !PhoneDriveBusy())
            raw = 3;
        // the player's state while talking is cDemoTalk (LIVE Dec 1; door prompts use it too,
        // which TalkPartner leaves empty)
        else if (ps.find("Talk") != std::string::npos)
            raw = 1;
    }
    if (raw != conv_raw) {
        conv_raw = raw;
        conv_hold = 1;
    } else if (conv_hold < 2) {
        ++conv_hold;
    }
    conv_gate.Step(raw != 0, now_ms);
    if (!conv_gate.open)
        conv_kind = 0;
    else if (raw != 0 && (conv_hold >= 2 || conv_kind == 0))
        conv_kind = raw; // a stable kind; held through the close so the fade keeps its content
    // the partner is latched per epoch: the first name the reader gives in this talk stays until
    // the gate closes (TalkPartner), so an NPC leaving its talk state mid-dialogue keeps its card
    if (!conv_gate.open)
        talk_latch.clear();
    else if (!s.talk_label.empty() && (talk_latch.empty() || talk_latch_epoch != conv_gate.epoch))
        talk_latch = s.talk_label, talk_latch_epoch = conv_gate.epoch;
    BuildEvents(s);
    // speaker gate (owner, 10:51 PM): no sheet while the speaker is unknown (TalkPartner empty).
    // A talk to an event's NPC is that event's sheet only: Chatting never rises for it, also not in
    // the samples before ev_gate opens (it did, and the sheet fade crossfaded the two, t4) or after
    // a dismiss.
    const bool conv = conv_gate.Shown() && conv_kind != 0 && !TalkPartner(s).empty() && !ev_talk;
    const int ev = EventSheet(s);
    conv_sheet = ev ? ev : conv ? 1 : 0; // a talk to an event's NPC shows that event's sheet
#if EDEN_ACNH_DIAGNOSTICS
    PollCardPreview(now_ms);
    if (!pv.who.empty())
        conv_sheet = pv.visitor ? 2 : 1; // debug.acnh.card: the same gate, card and clock as a talk
#endif
    o.I("scene.sheet", conv_sheet);
    // the sheet widgets' hide_bind: the runtime never applies a hide on the group's own gate
    // point, so they read this copy, which keeps the closing sheet's id through its fade
    if (conv_sheet != 0)
        sheet_held = conv_sheet;
    o.I("scene.sheet_held", sheet_held);
    o.I("ui.sheet.dismissed", conv_gate.dismissed);
    o.I("conv.epoch", conv_gate.epoch);
    BuildCard(s, o, conv && !ev);
#if EDEN_ACNH_DIAGNOSTICS
    { // one line per change of what decides the card (BuildDiag logs it)
        const std::string& ps = s.player_ok ? s.player.name : std::string{};
        uint64_t k = pub::MixBytes(0x7a1c, ps.data(), ps.size());
        k = pub::MixBytes(k, s.talk_label.data(), s.talk_label.size());
        k = pub::MixBytes(k, talk_latch.data(), talk_latch.size());
        k = pub::Mix(k, (uint64_t(conv_gate.open) << 40) | (uint64_t(conv_gate.epoch) << 20) |
                       (uint64_t(conv_gate.dismissed & 0xfff) << 8) | (uint64_t(conv_sheet) << 4) |
                       (uint64_t(ev_talk) & 0xf));
        k = pub::Mix(k, uint64_t(raw) | (uint64_t(conv_kind) << 4) | (uint64_t(tc_on) << 8));
        if (k != talk_trace_key) {
            talk_trace_key = k;
            char buf[200];
            std::snprintf(buf, sizeof buf,
                          "%llu ps=%s raw=%d kind=%d gate=%d ep=%u dis=%u lab=%s latch=%s sheet=%d evt=%d tc=%d",
                          (unsigned long long)(now_ms % 1000000), ps.c_str(), raw, conv_kind,
                          conv_gate.open ? 1 : 0, conv_gate.epoch, conv_gate.dismissed,
                          s.talk_label.empty() ? "-" : s.talk_label.c_str(),
                          talk_latch.empty() ? "-" : talk_latch.c_str(), conv_sheet, ev_talk, tc_on);
            talk_trace += std::string{buf} + " npcs=" + s.talk_probe.substr(0, 220) + "\n";
        }
    }
#endif
    if (!conv || ev) {
        o.I("conv.kind", 0);
        o.I("conv.tl", 0);
        o.I("conv.fl", 0);
        o.I("conv.bl", 0);
        o.I("conv.name.wb", -1);
        conv_pill = {};
        return;
    }

    // ---- text (EN, German for EUde; other languages use the English words for now)
    const bool de = lang == static_cast<int>(Lang::EUde);
    auto L = [de](const char* en, const char* ger) { return std::string{de ? ger : en}; };
    std::string name, kicker, lead, sub, stamp, load, face;
    std::vector<Row> tiles, facts; // no filler: nothing goes here (stats are not about the talk)
    std::vector<Pill> pills;       // no pills: the tabs sit right below the sheet
    switch (conv_kind) {
    case 1: { // uchat: the speaker's name (a special NPC such as "owl", else a villager label)
        const std::string who = TalkPartner(s);
        face = std::string{pub::Key} + "icon/npc/" + who + "?s=200";
        name = Msg("String/Npc/STR_SNpcName", who);
        if (!name.empty()) { // a special NPC: its role and, where it helps, its hours
            const Role* r = nullptr;
            for (const auto& e : Roles)
                if (who == e.lab)
                    r = &e;
            kicker = r ? L(r->kick_en, r->kick_de) : L("CHATTING", "IM GESPRÄCH");
            if (r) {
                lead = L(r->lead_en, r->lead_de);
                sub = L(r->sub_en, r->sub_de);
            }
            break;
        }
        if (services.catalog)
            name = services.catalog->VillagerName(static_cast<Lang>(std::max(lang, 0)), who);
        if (name.empty()) {
            name = L("Chatting", "Im Gespräch");
            break;
        }
        kicker = L("RESIDENT", "BEWOHNER");
        // personality + species (save byte 2 of the villager: NHSE VillagerPersonality order;
        // the first four are male, which picks the species text "<race>_M" / "_F")
        static const char* const PersEn[] = {"Lazy",  "Jock",  "Cranky", "Smug",
                                             "Normal", "Peppy", "Snooty", "Sisterly"};
        static const char* const PersDe[] = {"faul",   "sportlich", "mürrisch",  "schnöselig",
                                             "normal", "munter",    "hochnäsig", "schwesterlich"};
        Catalog* cat = services.catalog;
        const Bcsv* race = cat ? cat->Table("NmlNpcRaceParam") : nullptr;
        for (const auto& rs : s.residents) {
            if (!rs.present || !race || rs.species >= race->Rows())
                continue;
            const std::string rl = race->Str(rs.species, Bcsv::Key("Label", "string8"));
            char label[24];
            std::snprintf(label, sizeof label, "%s%02d", rl.c_str(), rs.variant);
            if (who != label)
                continue;
            const bool male = rs.personality < 4;
            std::string sp = Msg("String/STR_Race", rl + (male ? "_M" : "_F"));
            if (sp.empty())
                sp = Msg("String/STR_Race", rl + (male ? "_F" : "_M"));
            if (rs.personality < 8 && !sp.empty())
                lead = de ? sp + ", " + PersDe[rs.personality]
                          : std::string{PersEn[rs.personality]} + " " + sp;
            break;
        }
        // birthday, with the days until it on the game day (the day turns at 5 AM)
        if (const auto* v = cat ? cat->FindVillager(who) : nullptr;
            v && v->birth_month >= 1 && v->birth_month <= 12 && v->birth_day >= 1 && s.clock_ok) {
            const int64_t gd = pub::GameDay(s);
            int64_t in = -1;
            for (int y = s.y - 1; y <= s.y + 1; ++y) {
                const int64_t d = pub::DaysFromCivil(y, v->birth_month, v->birth_day) - gd;
                if (d >= 0 && (in < 0 || d < in))
                    in = d;
            }
            const std::string day =
                de ? std::to_string(v->birth_day) + ". " + MonDeS[v->birth_month - 1]
                   : std::string{pub::MonthShort[v->birth_month - 1]} + ". " +
                         std::to_string(v->birth_day);
            if (in == 0)
                sub = L("Birthday today!", "Hat heute Geburtstag!");
            else if (in == 1)
                sub = (de ? "Geburtstag morgen, " : "Birthday tomorrow, ") + day;
            else if (in > 1)
                sub = de ? "Geburtstag " + day + ", in " + std::to_string(in) + " Tagen"
                         : "Birthday " + day + ", in " + std::to_string(in) + " days";
        }
        break;
    }
    case 2: // uload
        name = L("On the way", "Unterwegs");
        load = name;
        lead = L("On the way", "Unterwegs");
        sub = L("where shows when known", "wohin, steht hier, sobald bekannt");
        break;
    default: // 3: NookPhone in use
        name = "NookPhone";
        kicker = L("IN USE", "IN BENUTZUNG");
        lead = L("NookPhone open", "NookPhone offen");
        sub = L("this comes back when it closes", "kommt zurück, sobald es zu ist");
        stamp = L("IN USE", "AKTIV");
        break;
    }
    // hidden-slot close-up: a line without a value is dropped, the rest pack in order
    if (lead.empty())
        lead = std::move(sub), sub.clear();
    auto pack = [](std::vector<Row>& v) {
        std::erase_if(v, [](const Row& r) { return r.value.empty(); });
    };
    pack(tiles);
    pack(facts);
    if (tiles.size() > 4)
        tiles.resize(4);
    if (facts.size() > 2)
        facts.resize(2);
    if (pills.size() > 2)
        pills.resize(2);

    o.I("conv.kind", conv_kind);
    o.T("conv.name", name);
    // nameplate: text at scale 10 with 24 px each side (>= 12 px rule) on the narrowest bucket plate
    const int name_w = widths.Measure(name) + 48;
    int wb = static_cast<int>(std::size(NameBuckets)) - 1;
    for (int k = 0; k < static_cast<int>(std::size(NameBuckets)); ++k)
        if (name_w <= NameBuckets[k]) {
            wb = k;
            break;
        }
    o.I("conv.name.wb", wb);
    o.T("conv.face", face);
    o.T("conv.kicker", kicker);
    o.T("conv.lead", lead);
    o.T("conv.sub", sub);
    o.T("conv.stamp", stamp);
    o.I("conv.stamp.on", !stamp.empty());
    o.T("conv.load.text", load);
    o.I("conv.load.short", load.size() <= 10);
    o.I("conv.tl", static_cast<int>(tiles.size()));
    for (size_t k = 0; k < 4; ++k) {
        const Row r = k < tiles.size() ? tiles[k] : Row{};
        const std::string p = "conv.t" + std::to_string(k) + ".";
        o.T(p + "label", r.label);
        o.T(p + "value", r.value);
        o.T(p + "icon", r.icon.empty() ? "" : std::string{pub::Key} + r.icon + "72");
        o.I(p + "on", r.on);
    }
    o.I("conv.fl", static_cast<int>(facts.size()));
    for (size_t k = 0; k < 2; ++k) {
        const Row r = k < facts.size() ? facts[k] : Row{};
        const std::string p = "conv.f" + std::to_string(k) + ".";
        o.T(p + "label", r.label);
        o.T(p + "value", r.value);
        o.T(p + "sub", r.sub);
        o.I(p + "hs", !r.sub.empty());
        o.T(p + "icon", r.icon.empty() ? "" : std::string{pub::Key} + r.icon + "76");
    }
    o.I("conv.bl", static_cast<int>(pills.size()));
    for (size_t k = 0; k < 2; ++k) {
        const Pill b = k < pills.size() ? pills[k] : Pill{};
        const std::string p = "conv.b" + std::to_string(k) + ".";
        o.T(p + "label", b.label);
        o.T(p + "icon", b.icon.empty() ? "" : std::string{pub::Key} + b.icon + "60");
        conv_pill[k] = b.page;
    }
}

// Talk card (tc.*, design D "pinned to an app board", owner's pick of Dec 2): the talk sheet (1) and
// the visitor sheet (2), centred on (620, 482). Pictures (acnh_ui_tcard.cpp): tc.board, tc.poster,
// tc.pin, tc.ribbon, tc.f0 .. f3. Labels, colour and alpha in the text's markup: tc.name, tc.kick
// (heading), tc.fK.a / .b, tc.cap (days capsule), tc.own0 / own1, each with its own .x / .y.
// Per piece of CardPieces: tc.a.<piece> (tint index), tc.s.<piece> (scale x1000), tc.x / tc.y.<piece>.
// Fact rows: one line (at least 104 high), two lines (140, a balanced break with no lone word; AM /
// PM / Uhr stay with their number), the resident's birthday (164) and the collected photo / poster
// (104). One gap under the heading's rule and between the rows, the last row ends with the art area:
// the rows share what is left over.
// Built as soon as the partner or the visitor is known (tc.on still 0), so the pictures are asked
// for before the clock starts; held through the close fade; tc.on 0 on sheets 3-9.
void Publisher::BuildCard(const live::LiveSnapshot& s, Out& o, bool talk) {
    constexpr int CardTextW = 352; // 470 wide card, text from 100 to 18 px before its right edge
    int want = conv_sheet == 1 && talk && conv_kind == 1 ? 1
               : conv_sheet == 2 && !ev_vis_lab.empty() ? 2
               : conv_sheet != 0                         ? -1
                                                         : 0;
    const int game_lang = lang;
    int own = -1; // bit 0 photo, bit 1 poster collected, -1 not known
    std::string vis_what = ev_vis_what, vis_where = ev_vis_where, vis_gone = ev_vis_gone;
    std::string forced;
#if EDEN_ACNH_DIAGNOSTICS
    if (!pv.who.empty()) {
        want = pv.visitor ? 2 : 1;
        forced = pv.who;
        if (pv.lang >= 0)
            lang = pv.lang;
        own = pv.own;
        if (pv.visitor && (forced != ev_vis_lab || lang != game_lang)) { // stand-in visitor texts
            const bool g = lang == static_cast<int>(Lang::EUde);
            vis_what = g ? "Verkauft Kleidung" : "Selling clothes";
            vis_where = g ? "An ihrem Stand auf dem Platz" : "At her stall in the plaza";
            vis_gone = g ? "Morgen um 5 Uhr weg" : "Gone by 5 AM tomorrow";
        }
    }
#endif
    if (want < 0)
        cc.phase = 0; // another sheet owns the screen: no out
    // what to build: the wanted card, or before that the one that may come next
    const int what = want != 0 ? want
                     : cc.phase != 0 ? 0
                     : conv_gate.open && !TalkPartner(s).empty() ? 1
                     : !ev_vis_lab.empty() ? 2
                                           : 0;
    if (what > 0) {
        const std::string who = !forced.empty() ? forced : what == 1 ? TalkPartner(s) : ev_vis_lab;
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
        const std::string key = std::to_string(what) + "/" + who + "/" + std::to_string(gd) + "/" +
                                std::to_string(lang) + "/" + std::to_string(own) + "/" + vis_what +
                                vis_where + vis_gone;
        if (key != tc_key) {
            tc_key = key;
            const bool de = lang == static_cast<int>(Lang::EUde);
            auto L = [de](const char* en, const char* ger) { return std::string{de ? ger : en}; };
            int kind = 1;
            std::string name, kick;
            struct R {
                int icon = 0, type = 0; ///< type 1 one line, 2 two lines, 3 date + days, 4 owned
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
            if (what == 2) {
                kind = 4;
                name = Msg("String/Npc/STR_SNpcName", who);
                kick = vis_what.empty() ? L("Visiting today", "Heute zu Besuch") : vis_what;
                text_row(4, vis_where);
                text_row(3, vis_gone, true);
            } else if (name = Msg("String/Npc/STR_SNpcName", who); !name.empty()) {
                kind = 3;
                kick = L("Chatting", "Im Gespräch");
                for (const auto& e : CardRoles)
                    if (who == e.lab) {
                        kind = e.kind;
                        kick = L(e.kick_en, e.kick_de);
                        if (e.i0)
                            text_row(e.i0, L(e.a0_en, e.a0_de));
                        if (e.i1)
                            text_row(e.i1, L(e.a1_en, e.a1_de));
                    }
            } else {
                Catalog* cat = services.catalog;
                if (cat)
                    name = cat->VillagerName(static_cast<Lang>(std::max(lang, 0)), who);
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
                int pers = -1;
                std::string rl;
                for (const auto& rs : s.residents) {
                    if (!rs.present || !race || rs.species >= race->Rows())
                        continue;
                    const std::string l = race->Str(rs.species, Bcsv::Key("Label", "string8"));
                    char label[24];
                    std::snprintf(label, sizeof label, "%s%02d", l.c_str(), rs.variant);
                    if (who == label) {
                        pers = rs.personality, rl = l;
                        break;
                    }
                }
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
                if (v && v->hobby >= 1 && v->hobby <= 6)
                    text_row(11 + v->hobby, L(HobbyEn[v->hobby - 1], HobbyDe[v->hobby - 1]));
                if (v) {
                    std::string st;
                    for (const int x : {int{v->style1}, v->style2 == v->style1 ? 0 : int{v->style2}})
                        if (x >= 1 && x <= 6)
                            st += (st.empty() ? "" : ", ") + L(StyleEn[x - 1], StyleDe[x - 1]);
                    text_row(9, st);
                }
            }
            // the heading starts with a capital: ASCII or a two-byte Latin letter (U+00E0 .. U+00FE)
            if (!kick.empty() && kick[0] >= 'a' && kick[0] <= 'z')
                kick[0] = static_cast<char>(kick[0] - 0x20);
            else if (kick.size() > 1 && kick[0] == '\xC3' && static_cast<uint8_t>(kick[1]) >= 0xA0 &&
                     static_cast<uint8_t>(kick[1]) != 0xB7 && static_cast<uint8_t>(kick[1]) <= 0xBE)
                kick[1] = static_cast<char>(kick[1] - 0x20);
            if (rows.size() > 3)
                rows.resize(3);
            if (own >= 0 && (item[0] >= 0 || item[1] >= 0)) {
                R r;
                r.icon = 10;
                r.type = 4;
                rows.push_back(std::move(r));
            }

            // layout, canvas px: paper, art area, board; the rows fill the art area's height from the
            // heading's rule down, every gap the same
            const int n = static_cast<int>(rows.size());
            const int pw = n >= 4 ? 488 : n == 3 ? 400 : 320, ph = n >= 4 ? 610 : n == 3 ? 500 : 400;
            constexpr int ColW = 470, RowsTop = 90, MinGap = 40, Gap = 44, MaxRow = 200, MaxArt = 748;
            std::array<int, 4> rh{};
            int sum = 0;
            for (int k = 0; k < n; ++k)
                sum += rh[k] = rows[k].type == 2 ? 140 : rows[k].type == 3 ? 164 : 104;
            const int aw = pw + 44;
            const int ah = std::clamp(RowsTop + sum + n * Gap, ph + 112, MaxArt);
            const int gap = n > 0 ? std::clamp((ah - RowsTop - sum) / n, MinGap, Gap) : 0;
            int spare = ah - RowsTop - sum - n * gap; // below 0: the tallest card, its rows shrink
            for (int k = 0; k < n; ++k) {
                const int part = spare / (n - k);
                spare -= part;
                rh[k] = std::min(rh[k] + part, MaxRow);
            }
            const int bw = 26 + aw + 20 + ColW + 40, bh = ah + 52;
            const int ax = CardX - bw / 2 + 26, ay = CardY - (bh + 8) / 2 + 26;
            const int px = ax + 22, py = ay + 30 + (ah - ph - 112) / 2, colx = ax + aw + 20;
            // the ribbon with its tails: 96 % of the art area; a long name takes from the tails
            const int span = (aw * 96 + 50) / 100;
            const int tail = std::clamp((span - (widths.Measure(name) * 7 + 9) / 10 - 56) / 2, 14, 54);
            const int band = span - 2 * tail;

            Out& t = tc_out;
            t.Clear();
            tc_labels.clear();
            const std::string pre = std::string{pub::Key} + "ui/";
            const std::string k_ = "?k=" + std::to_string(kind);
            const auto num = [](const char* p, int v) { return std::string{p} + std::to_string(v); };
            t.T("tc.board", pre + "tboard" + k_ + num("&w=", bw) + num("&h=", bh) + num("&aw=", aw));
            t.T("tc.poster", pre + "tposter" + k_ + num("&w=", pw) + num("&h=", ph) + "&who=" + who);
            t.T("tc.pin", pre + "tpin" + k_);
            t.T("tc.ribbon", pre + "tribbon" + k_ + num("&w=", band) + num("&t=", tail));
            tc_base = {};
            tc_base[PcBoard] = {CardX - 550, CardY - 404}; // the board's fixed 1100 x 808 canvas
            tc_base[PcPoster] = {px, py};
            tc_base[PcPinL] = {px + 6, py - 10};
            tc_base[PcPinR] = {px + pw - 42, py - 10};
            const int ry = py + ph - 52, rx = px + pw / 2;
            tc_base[PcRibbon] = {rx - 266, ry};
            // a label's y is its capitals' top; they are 5 px high per scale step
            const auto label = [&](std::string bind, const std::string& text, uint32_t rgb, int piece,
                                   int x, int y, int scale = 0) { // scale: of a left-aligned one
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
                } else {
                    label(f + ".a", r.a, CardInk, piece, x, r.type == 2 ? y + h / 2 - 39 : y + h / 2 - 15,
                          6);
                }
                label(f + ".b", r.b, r.pair ? CardAccText[kind] : CardInk, piece, x, y + h / 2 + 9, 6);
                t.T(f, src);
                y += h + gap;
            }
            label("tc.cap", cap_row.cap, cap_row.warm ? CardNear : CardAccText[kind], cap_piece, cap_x, cap_y);
            for (int c = 0; c < 2; ++c)
                label(num("tc.own", c), own_txt[c], (own >> c & 1) != 0 ? CardAccText[kind] : CardOff,
                      own_piece, own_x[c], own_y);
        }
    }
    lang = game_lang;
    CardAnim(o, want > 0);
    for (const auto& [n, v] : tc_out.ints)
        o.I(n, v);
    for (const auto& [n, v] : tc_out.texts)
        o.T(n, v);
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
    else if (cc.phase == 1 && now - cc.t0 >= static_cast<uint64_t>(CardInMs))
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
    const float t = static_cast<float>(now - cc.t0);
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
// `adb shell setprop debug.acnh.card <label>[,de|en][,visitor][,own=PQ]` shows that NPC's talk card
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
    pv.visitor = false;
    for (size_t i = 0, k = 0; i <= v.size(); ++k) {
        const size_t j = std::min(v.find(',', i), v.size());
        const std::string w = v.substr(i, j - i);
        if (k == 0)
            pv.who = w;
        else if (w == "de")
            pv.lang = static_cast<int>(Lang::EUde);
        else if (w == "en")
            pv.lang = static_cast<int>(Lang::USen);
        else if (w == "visitor")
            pv.visitor = true;
        else if (w.starts_with("own=") && w.size() >= 6)
            pv.own = (w[4] == '1' ? 1 : 0) | (w[5] == '1' ? 2 : 0);
        i = j + 1;
    }
}
#endif

// Talk partner (owner, 10:30 PM): the NPC the player is talking to, as its label ("dod" Orville,
// "owl" Blathers, a villager label such as "cat07"), or empty for none / unknown. The reader fills
// it while the player's state is a talk: the nearest visible NpcActor within reach
// (live::Reader::FindTalkPartner, LIVE Dec 1).
std::string Publisher::TalkPartner(const live::LiveSnapshot& s) const {
    if (conv_gate.open && talk_latch_epoch == conv_gate.epoch && !talk_latch.empty())
        return talk_latch; // named earlier in this talk (BuildScene)
    return s.talk_label;
}

} // namespace acnh
