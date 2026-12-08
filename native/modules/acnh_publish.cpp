// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing (acnh_publish.h). Joins (all from the game's own data):
//   villager label  NmlNpcRaceParam row[species].Label + variant "%02d" (an empty slot has no
//                   NmlNpcParam row; species-as-row-index is the catalog's join, LEAD)
//   item count      FreeParam low u16 + 1 for stackables (ItemKind.MultiHoldMaxNum > 1), as the
//                   native pocket shows (LIVE-checked)
//   critter list    the Critterpedia's own lists, in its order: romfs Pack/StaticParam.pack
//                   Param/Item/PictureBook/Item{Insect,Fish,Seafood}BookData.byml (item ids; main
//                   0x1959be0 loads them as InsectBook/FishBook/SeafoodBook, cell i of kind k =
//                   list[i], 0x2e46668; LIVE-equal to the game's lists 80/80/40)
//   resident order  the Map app's: valid villagers in slot order, stable sort by Animal.BirthDate
//                   (main 0x255eba0, LIVE-checked), laid out by the app after the player
//   recipe category ItemParam.ItemUICategory of the result item (acnh_mock.py RECIPE_CATS, LEAD)
//   house of a resident  StructureList uid 9 + slot (NHSE LEAD, also used by the map lane)

#include "acnh_fortune.h"
#include "acnh_publish.h"
#include "acnh_config.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_held.h"
#include "acnh_lang.h"
#include "acnh_lang_grammar.h"
#include "acnh_map.h"
#include "acnh_msbt.h"
#include "acnh_romfs.h"
#include "core/mods/modules/dsmod_module_sdk.h"

namespace acnh {
using namespace pub;
namespace {

// ---- calendar -----------------------------------------------------------------------------------
// Ymd, CivilFromDays and GameDate live in acnh_publish_detail.h (one home for the game date).
// ---- static texts: txt.<key> = (message path, label) or our own English word ----------------
struct TxtDef {
    const char* key;
    const char* path; ///< nullptr = own word
    const char* label;
    const char* english;
    bool width = false; ///< also txt.<key>.w (only where the package sizes a chip / pill by it)
    bool sentence = false; ///< English: only the first word capitalised ("Sea Creatures" -> "Sea creatures", the designs' tabs)
};
const TxtDef Txt[] = {
    {"title.press", "LayoutMsg/Title", "0002", "Press A"},
    {"ampm.0", "LayoutMsg/MenuDevice", "0501", "AM"},
    {"ampm.1", "LayoutMsg/MenuDevice", "0502", "PM"},
    {"bag.miles", "LayoutMsg/MenuDevice", "0012", "Nook Miles"},
    {"crit.cat.0", "String/STR_CategoryName", "1001", "Insects", true},
    {"crit.cat.1", "String/STR_CategoryName", "1002", "Fish", true},
    {"crit.cat.2", "String/STR_CategoryName", "1003", "Sea Creatures", true, true},
    {"crit.chip.0", "String/STR_CategoryName", "3101", "All", true},
    {"crit.hr.0", "LayoutMsg/MenuBookDetail", "0307", "12"},
    {"crit.hr.6", "LayoutMsg/MenuBookDetail", "0308", "6"},
    {"crit.hr.12", "LayoutMsg/MenuBookDetail", "0309", "12"},
    {"crit.hr.18", "LayoutMsg/MenuBookDetail", "0310", "6"},
    {"crit.hr.ap0", "LayoutMsg/MenuBookDetail", "0315", "AM"},
    {"crit.hr.ap12", "LayoutMsg/MenuBookDetail", "0316", "PM"},
    {"diy.chip.0", "String/STR_CategoryName", "3101", "All", true}, // すべて (2001 = "everyone")
    {"diy.chip.1", "String/STR_CategoryName", "0902", "Craftable", true},
    {"diy.chip.2", "String/STR_CategoryName", "0903", "Favorites", true},
    {"diy.chip.3", "String/STR_CategoryName", "0904", "Not Crafted Yet", true},
    {"hemi.0", "LayoutMsg/DreamIslandName", "0030", "Northern Hemisphere"},
    {"hemi.1", "LayoutMsg/DreamIslandName", "0031", "Southern Hemisphere"},
    {"map.residents", "LayoutMsg/MenuMapFull", "0401", "Residents", true},
    // the map view reset pill (mapzoom lane): the game has no "Reset" word in its UI texts; the
    // key-guide "Back" (KeyGuide 0102, every language) = back to the whole island
    {"map.reset", "LayoutMsg/KeyGuide", "0102", "Back", true},
    {"tab.bag", "String/STR_Common", "958", "Pockets", true},
    {"tab.critters", "LayoutMsg/MenuDevice", "0005", "Critterpedia", true},
    {"tab.diy", "String/STR_Common", "999", "DIY", true},
    {"tab.map", "LayoutMsg/MenuDevice", "0006", "Map", true},
    {"tab.phone", "String/STR_Common", "900", "NookPhone", true},
    {"theme.title", "String/STR_CategoryName", "0021", "Wallpaper"},
    {"today.nmp", "LayoutMsg/MenuPointTopBar", "0001", "Nook Miles+", true},
    // daily checklist (piece 2): NPC names from the game's own name table (DE included)
    {"chk.boc", "String/Npc/STR_SNpcName", "boc", "Daisy Mae", true},
    {"chk.skk", "String/Npc/STR_SNpcName", "skk", "Kicks", true},
};

// T9d: words the game has no known message label for (companion-side, EN / DE; other languages
// take the English word). Game msbt first wherever a label is known (Txt above), this table second.
struct OwnWord {
    const char* key;
    const char* en;
    const char* de;
};
const OwnWord Own[] = {
    {"bag.wallet", "Bells", "Sternis"},
    {"bag.savings", "Savings", "Erspartes"}, // the bank app's "Savings Balance" is too long
    {"bag.sell", "Sell price", "Verkaufspreis"},
    {"bag.museum", "Museum", "Museum"},
    {"bag.choose", "Choose an item", "Wähle einen Gegenstand"}, // the card with nothing selected
    {"bag.recipe", "DIY recipe", "DIY-Anleitung"},
    {"bag.storage", "Storage", "Lager"},
    {"bag.turnip", "Turnips today", "Rüben heute"},
    {"today.new", "New", "Neu"},
    {"today.leaving", "Leaving", "Bald weg"},
    {"today.word", "Today", "Heute"},
    {"theme.panels", "Panels", "Felder"},
    {"theme.hint", "Hold a tab to change", "Tab halten zum Wechseln"},
    // Map hold sheet: which badges the map shows (flags map.f.res / home / vis)
    {"map.filters", "Show on the map", "Auf der Karte zeigen"},
    {"map.fres", "Outdoors", "Draußen"},
    {"map.fhome", "At home", "Zu Hause"},
    {"map.fvis", "Visitors", "Besucher"},
    {"chk.entry", "Checklist", "Checkliste"},
    {"chk.title", "Daily checklist", "Tages-Checkliste"},
    {"chk.resets", "New day at 5:00 AM", "Neuer Tag um 5:00 Uhr"},
    {"chk.left", "left", "offen"},
    {"chk.turn", "Turnips", "Rüben"},
    {"turn.buy", "Bought at", "Gekauft für"},
    {"turn.nobuy", "No price yet", "Noch kein Preis"},
    {"turn.later", "Still to come", "Kommt noch"},
    {"turn.true", "True prices", "Echte Preise"},
    {"turn.p0", "Large spike", "Große Spitze"},
    {"turn.p1", "Small spike", "Kleine Spitze"},
    {"turn.p2", "Fluctuating", "Schwankend"},
    {"turn.p3", "Decreasing", "Fallend"},
    {"turn.sell", "If you sell now", "Bei Verkauf jetzt"},
    {"turn.profit", "Profit", "Gewinn"},
    {"turn.say1", "Sell from Monday on", "Verkauf ab Montag"},
    {"turn.say2", "No price yet", "Noch kein Preis"},
    {"turn.say3", "No turnips with you", "Keine Rüben dabei"},
    {"look.wp", "Wrapping paper", "Geschenkpapier"}, // ans3 (owner 20): the Home look hint, short form
    {"flow.sp.0", "Roses", "Rosen"},
    {"flow.sp.1", "Tulips", "Tulpen"},
    {"flow.sp.2", "Pansies", "Stiefmütterchen"},
    {"flow.sp.3", "Cosmos", "Kosmeen"},
    {"flow.sp.4", "Lilies", "Lilien"},
    {"flow.sp.5", "Hyacinths", "Hyazinthen"},
    {"flow.sp.6", "Windflowers", "Anemonen"},
    {"flow.sp.7", "Mums", "Chrysanthemen"},
    {"flow.island", "On your island", "Auf deiner Insel"},
    {"flow.v5.t", "Flowers", "Blumen"}, // v5 Flowers page
    {"flow.v5.colors", "Colors", "Farben"},
    {"flow.v5.colnote", "in color: grown · faded: not grown yet", "farbig: gezüchtet · blass: noch nicht"},
    {"flow.v5.pairs", "Pairs to try", "Paare zum Probieren"},
    {"flow.v5.odds", "odds from your flowers", "Chancen aus deinen Blumen"},
    {"flow.v5.water", "Water them", "Gießen"},
    {"flow.v5.w1", "Water the pairs every day", "Gieße die Paare jeden Tag"},
    {"flow.v5.w2", "visitors watering raise the odds", "gießende Besucher erhöhen die Chance"},
    {"flow.v5.goal", "Next goal", "Nächstes Ziel"},
    {"flow.v5.g2", "leave an empty tile beside each pair", "lass neben jedem Paar ein Feld frei"},
    {"chk.trees", "Trees", "Bäume"},
    {"chk.dig", "Dig spots", "Grabstellen"},
    {"chk.rocks", "Hit rocks", "Steine"},
    {"chk.talk", "Talk to residents", "Mit Bewohnern reden"},
    {"chk.extra", "Around the island", "Rund um die Insel"},
    {"chk.todo", "My to-dos", "Meine Aufgaben"},
    {"chk.done1", "All done for today!", "Alles erledigt!"},
    {"chk.done2", "See you at 5:00 AM.", "Bis morgen um 5:00 Uhr."},
    {"chk.none", "Nothing on your list yet", "Noch nichts auf der Liste"},
    {"chk.donelbl", "done", "erledigt"},
    {"chk.nores", "No residents yet", "Noch keine Bewohner"},
    {"chk.nodrop", "Nobody today", "Heute niemand"},
    {"chk.every2", "Every day - Hold to remove", "Jeden Tag - Halten zum Löschen"},
    {"chk.once2", "Once - Hold to remove", "Einmal - Halten zum Löschen"},
    {"chk.back", "Back", "Zurück"},
    {"v5.island", "Island", "Insel"}, // v5 page frame: the button back to Home
    {"v5.pages", "Pages", "Seiten"},  // v5 Home: the Pages button and chooser
    {"v5.daily", "Daily", "Täglich"},
    {"v5.around", "Around the island", "Auf der Insel"},
    {"v5.mrock", "Money rock", "Geldstein"},
    {"v5.tdrop", "Tree drops", "Von Bäumen"},
    {"v5.gul", "Gulliver", "Gulliver"},
    {"v5.res", "Residents", "Bewohner"},
    {"v5.notes", "To-dos & notes", "Aufgaben & Notizen"},
    {"v5.cal", "Calendar", "Kalender"},
    {"v5.todo", "To-dos", "Aufgaben"},
    {"v5.turn", "Turnips", "Rüben"},
    {"v5.crit", "Critterpedia", "Tierlexikon"},
    {"v5.coll", "Art and Flowers", "Kunst und Blumen"},
    {"v5.diy", "DIY", "Heimwerken"},
    {"v5.diy.t", "DIY recipes", "Bastelanleitungen"}, // the DIY page title (p3/diy.png)
    {"v5.bag", "Pockets", "Taschen"},
    {"v5.look", "Look", "Aussehen"},
    {"v5.ward", "Wardrobe", "Kleiderschrank"}, // the Pages chooser's Wardrobe tile
    {"v5.fwant", "Wanted now", "Gesucht"}, // map-fishing (patch_v5map.py)
    {"v5.later", "Later today", "Heute noch"}, // map-net, map-dive (patch_v5tools.py)
    {"v5.nwant", "Bugs out now", "Insekten jetzt"},
    {"v5.dwant", "Sea creatures", "Meerestiere"}, // map13b (judge c09: "Dive for now" read oddly)
    {"v5.tdig", "Dig today", "Heute graben"},
    {"v5.trocks", "Hit rocks", "Steine schlagen"}, // map14: "Rocks left / all done today" said both
    {"v5.ttrees", "Shake trees", "Schütteln"}, // map13b: the count is nests and furniture trees, not trees left
    {"v5.twater", "Water flowers", "Blumen gießen"}, // map14: "Not watered" and "none watered yet"
    {"v5.fnone", "Every fish out now is donated", "Alle Fische, die jetzt da sind, sind gespendet"},
    {"v5.fpk", "In pockets, not donated", "Ungespendet in der Tasche"},
    {"v5.fpk0", "Nothing to donate", "Nichts zu spenden"},
    {"v5.mom.also", "Also today", "Auch heute"},
    {"v5.mom.vfor", "For you today", "Heute für dich"},
    {"v5.mom.vnone", "No visitors today", "Heute kein Besuch"},
    {"v5.mom.mpk", "Donate now, from your pockets", "Jetzt spenden, aus der Tasche"},
    {"v5.mom.mout", "Out now, not donated", "Jetzt da, nicht gespendet"},
    {"v5.mom.mfos", "Fossils to finish", "Offene Fossilien"},
    {"v5.mom.mrare", "Rare, not caught", "Selten, nicht gefangen"},
    {"v5.mom.mpk0", "Nothing in your pockets the museum lacks", "Nichts in der Tasche, das dem Museum fehlt"},
    {"v5.mom.mout0", "Everything out now is donated", "Alles, was jetzt da ist, ist gespendet"},
    {"v5.mom.mfos0", "No fossil half done", "Kein Fossil halb fertig"},
    {"v5.mom.mrare0", "Nothing rare out now", "Gerade nichts Seltenes da"},
    {"v5.mom.zworth", "Never caught, out now", "Nie gefangen, jetzt unterwegs"},
    {"v5.mom.zbug", "Bugs to catch", "Insekten zu fangen"},
    {"v5.mom.zfish", "Fish, with a rod", "Fische, mit der Angel"},
    {"v5.mom.zsea", "Sea creatures, diving", "Meerestiere, tauchend"},
    {"v5.mom.z0", "Nothing here you have not caught", "Hier nichts, was du nicht schon hast"},
    {"v5.mom.zlast", "Going home", "Heimreise"},
    {"v5.mom.zpk", "Your pockets", "Deine Taschen"},
    {"v5.mom.zhome", "Talk to him at the dock to go home", "Sprich am Steg mit ihm, um heimzukehren"},
    {"map.shops", "Shops", "Läden"},
    {"crit.todo", "Not Caught", "Nicht gefangen"}, // Critters: the third filter chip
    {"crit.v5.here", "Here now", "Gerade da"},       // v5 Critterpedia sections
    {"crit.v5.later", "Later today", "Später heute"},
    {"diy.v5.recipe", "Recipe", "Rezept"},
    {"diy.v5.know", "In your recipe book", "In deinem Rezeptbuch"},             // v5 DIY page
    {"diy.v5.mats", "Materials", "Material"},
    {"diy.v5.key", "The marks on the cards", "Die Zeichen auf den Karten"},
    {"diy.v5.k.can", "Can make now", "Jetzt machbar"},
    {"diy.v5.k.made", "Made before", "Schon gemacht"},
    {"diy.v5.k.custom", "Can customize", "Anpassbar"},
    {"diy.v5.k.pocket", "All in pockets", "Alles in Taschen"},
    {"diy.v5.k.stor", "Needs storage", "Braucht Lager"},
    {"diy.v5.k.fav", "Favorite", "Favorit"}, // the orange star on a card (FIX-pages2-r4 DIY 3)
    {"art.v5.rf", "Real or fake", "Echt oder gefälscht"},
    {"art.v5.note", "in color: donated · gray: still missing", "farbig: gespendet · grau: fehlt noch"},
    {"art.v5.k.done", "Donated", "Gespendet"},
    {"art.v5.k.own", "You own", "Hast du"},
    {"art.v5.real", "Real", "Echt"},
    {"art.v5.fake", "Fake", "Fälschung"},
    // badge captions (design checklist-R v2: every item is named under its badge)
    {"chk.drop", "Drop by", "Besuchen"},
    {"chk.fos", "Fossils", "Fossilien"},
    {"chk.nest", "Wasp nests", "Wespennester"},
    {"chk.tree", "Bell tree", "Geldbaum"},
    {"chk.gyro", "Gyroid", "Gyroid"},
    {"chk.furn", "Furniture", "Möbel"},
    {"chk.react", "Reaction", "Reaktion"},
    {"chk.stop", "Nook Stop", "Nook Stop"},
    {"chk.bottle", "Bottle", "Flasche"},
    {"chk.rock", "Rocks", "Steine"},
    {"chk.money", "Money", "Geld"},
    {"chk.diy", "DIY", "Rezept"},
    {"chk.balloon", "Balloon", "Ballon"},
    {"chk.am", "AM", "Vorm."},
    {"chk.pm", "PM", "Nachm."},
    {"chk.pick", "Tap one to add it", "Zum Hinzufügen tippen"},
    // to-dos (companion-side only): the add sheet and the 12 preset to-dos
    {"chk.add", "Add a to-do", "Aufgabe hinzufügen"},
    {"chk.ok", "Add", "Hinzufügen"},
    {"chk.icon", "Pick one", "Auswählen"},
    {"chk.repeat", "How often", "Wie oft"},
    {"chk.every", "Every day", "Jeden Tag"},
    {"chk.once", "Once", "Einmal"},
    {"cal.add", "Add a reminder", "Erinnerung hinzufügen"},
    {"cal.when", "When", "Wann"},
    {"cal.week", "Every week", "Jede Woche"},
    {"cal.mon", "Every month", "Jeden Monat"},
    {"cal.yearly", "Every year", "Jedes Jahr"},
    {"cal.repeat", "Repeat", "Wiederholen"},
    {"chk.week", "Every week", "Jede Woche"},
    {"cal.full", "All 16 reminders are in use", "Alle 16 Erinnerungen sind belegt"},
    {"chk.hold", "Hold a to-do to remove it", "Aufgabe gedrückt halten zum Löschen"},
    {"chk.full", "Up to 3 to-dos. Hold to remove.", "Höchstens 3. Halten zum Löschen."},
    {"chk.td.1", "Breed flowers", "Blumen züchten"},
    {"chk.td.2", "Decorate", "Einrichten"}, // pages13: Trees and Water flowers are automatic rows
    {"chk.td.3", "Buy a rug", "Teppich kaufen"},
    {"chk.td.4", "Shooting stars", "Sterne beobachten"},
    {"chk.td.5", "Rare fish", "Seltene Fische"},
    {"chk.td.6", "Plant and dig", "Pflanzen & graben"},
    {"chk.td.7", "Plant a tree", "Baum pflanzen"},
    {"chk.td.8", "Gold roses", "Goldrosen"},
    {"chk.td.9", "Island trip", "Inselausflug"},
    {"chk.td.10", "Buy tickets", "Tickets kaufen"},
    {"chk.td.11", "Send a gift", "Geschenk senden"},
    {"chk.td.12", "Craft a DIY", "Anleitung basteln"},
};

const char* const MonthFull[] = {"January",   "February", "March",    "April",
                                 "May",       "June",     "July",     "August",
                                 "September", "October",  "November", "December"};

} // namespace

// ---- construction / page plan ----------------------------------------------------------------
Publisher::Publisher(const Services& s) : services{s}, widths{s.romfs, s.fonts} {}
Publisher::~Publisher() = default;

live::Need Publisher::WhatToRead() const {
    live::Need n;
    if (Prewarming()) { // every page's values (r9 pop): all of it is read once
        n.pockets = n.money = n.critters = n.recipes = n.chest = n.today = n.profile = true;
        n.island = n.residents = n.scene = n.phone = n.villagers = true;
        return n;
    }
    const int page = craft_pg ? 4 : this->page; // the workbench craft list reads what the DIY page reads
    n.pockets = page == 2 || page == 4 || page == 5; // 5: the turnips in them
    n.money = page == 2 || page == 5;
    // T9d Pockets (page 2): the details / stats rows read what the other pages already read: the
    // museum (critter donations), recipes + flags (DIY craftable count), storage, turnip prices and
    // the profile's native fruit (sell price)
    n.critters = true; // the catch moment watches the caught lists on every page (a few hundred bytes)
    n.recipes = page == 4 || page == 2;
    n.chest = page == 4 || page == 2; // craftable counts storage too (throttled 2 s in the reader)
    n.today = page == 5 || page == 1 || page == 2; // EV: visitor (e-1) on map / pockets
    n.kabu = page == 2;
    n.profile = page == 5 || page == 1 || page == 2;
    n.island = page == 1 || page == 5; // v5: Home (page 5) draws the map too
    n.villagers = page == 1 || page == 5;
    n.residents = page == 1 || page == 5 || page == 2; // EV: birthdays (e-8) on pockets
    n.scene = true;
    // phone_was_open: the phone's app (cExecContent) is told by the home grid's cursor, so the grid is read on
    // every page while the phone is up (fix5: on Home it was not, and the Critterpedia moment never opened)
    n.phone = page == 4 || page == 6 || pdrv_target >= 0 || phone_was_open;
    n.recipes = n.recipes || n.phone;
    // nostale (owner A85): what lives in the save is read on every page, every tick, so no page ever
    // draws a copy from its last visit. The island, the field villagers and the phone stay per page: they
    // are bound to a scene (the screen claims them only there) or cost a field walk.
    n.pockets = n.money = n.recipes = n.chest = n.today = n.kabu = n.profile = true;
    n.residents = n.museum = n.wish = true;
    // (every flag the moments below used to turn on is already on; only the per-scene reads stay conditional)
    if (pg2_scr > 0) // a progress2 screen: the flags, the island's structures
        n.phone = n.island = true;
    if (tailor_in) // Able Sisters: the field villagers
        n.villagers = true;
    return n;
}

std::string Publisher::Msg(std::string_view path, std::string_view label, std::string_view fb) {
    if (!services.catalog || lang < 0)
        return std::string{fb};
    std::string t = services.catalog->Text(static_cast<Lang>(lang), path, label);
    return t.empty() ? std::string{fb} : t;
}

std::string Publisher::DateMsg(std::string_view path, std::string_view label, int y, int m, int d) {
    if (!services.catalog || lang < 0)
        return {};
    const auto msbt = services.catalog->Message(static_cast<Lang>(lang), path);
    const std::u16string* raw = msbt ? msbt->Raw(label) : nullptr;
    if (!raw)
        return {};
    std::string out;
    std::u16string run; // plain text between tags (converted whole: surrogate pairs)
    char lab[8];
    for (size_t i = 0; i < raw->size();) {
        const char16_t c = (*raw)[i];
        if ((c == 0x0E && i + 3 < raw->size()) || c == 0x0F) {
            out += Utf16ToUtf8(run);
            run.clear();
        }
        if (c == 0x0E && i + 3 < raw->size()) {
            // tag: group, type, argument size in bytes, arguments (padded to whole units)
            const int group = (*raw)[i + 1], type = (*raw)[i + 2];
            const size_t argn = (size_t{(*raw)[i + 3]} + 1) / 2;
            if (group == 90 && type == 34)
                out += std::to_string(y);
            else if (group == 90 && type == 35 && m >= 1 && m <= 12) {
                std::snprintf(lab, sizeof lab, "%03d", m);
                out += Msg("String/STR_Month", lab);
            } else if (group == 90 && type == 36 && d >= 1 && d <= 31) {
                std::snprintf(lab, sizeof lab, "%03d", d);
                out += Msg("String/STR_Day", lab, std::to_string(d));
            }
            i += 4 + argn;
            continue;
        }
        if (c == 0x0F) { // closing tag: group, type
            i += 3;
            continue;
        }
        run += c;
        ++i;
    }
    return out + Utf16ToUtf8(run);
}

std::string Publisher::Num(int64_t v) const {
    // Thousands grouping with ','; the native pocket / Nook Miles screens group the same way in
    // English; German writes 2.200 (other languages' separators: LEAD, not read from the game yet).
    const char sep = lang >= 0 && LangFolder(static_cast<Lang>(lang)) == "EUde" ? '.' : ',';
    std::string d = std::to_string(v < 0 ? -v : v), out;
    for (size_t i = 0; i < d.size(); ++i) {
        if (i && (d.size() - i) % 3 == 0)
            out += sep;
        out += d[i];
    }
    return v < 0 ? "-" + out : out;
}

std::string Publisher::GameCase(const live::LiveSnapshot& s, std::string_view path,
                                std::string_view label, std::string text) {
    // text writer 0x1aa26d0 (CaseTable pin): tag 50:3 arms a one-shot flag; the next character
    // written is binary-searched in the {lower, upper} table; then, in Dutch only, an "I" makes a
    // following "j" upper case too
    if (text.empty() || !s.case_table || !services.catalog || lang < 0)
        return text;
    const auto msbt = services.catalog->Message(static_cast<Lang>(lang), path);
    const std::u16string* raw = msbt ? msbt->Raw(label) : nullptr;
    if (!raw || raw->size() < 4 || (*raw)[0] != 0x0E || (*raw)[1] != 50 || (*raw)[2] != 3)
        return text;
    size_t n = 0;
    const char32_t c = NextCodepoint(text, n);
    const auto& t = *s.case_table;
    char32_t up = c;
    for (size_t i = 0; i + 1 < t.size(); i += 2)
        if (t[i] == c) {
            up = t[i + 1];
            break;
        }
    std::string out;
    AppendUtf8(out, up);
    std::string rest = text.substr(n);
    if (up == U'I' && static_cast<Lang>(lang) == Lang::EUnl && !rest.empty() && rest[0] == 'j')
        rest[0] = 'J';
    return out + rest;
}

std::string Publisher::ItemTitle(const live::LiveSnapshot& s, uint16_t id, uint32_t contents, bool plural) {
    if (!services.catalog)
        return {};
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    std::string t = GameCase(s, "LayoutMsg/MainScreen", "0101",
                             services.catalog->PocketItemName(l, id, contents, plural));
    if (!s.case_table && !t.empty() && t[0] >= 'a' && t[0] <= 'z')
        t[0] = static_cast<char>(t[0] - 'a' + 'A');
    return t;
}

int Publisher::FlagUid(std::string_view table, std::string_view name) {
    if (!services.catalog)
        return -1;
    const std::string k = std::string{table} + "/" + std::string{name};
    if (const auto it = flag_uid.find(k); it != flag_uid.end())
        return it->second;
    const Bcsv* t = services.catalog->Table(table);
    if (!t)
        return -1; // romfs not readable yet: not remembered
    int uid = -1;
    const uint32_t kkey = Bcsv::Key("Key", "string64"), kuid = Bcsv::Key("UniqueID", "u16");
    for (size_t r = 0; r < t->Rows() && uid < 0; ++r)
        if (t->Str(r, kkey) == name)
            uid = static_cast<int>(t->U(r, kuid));
    flag_uid.emplace(k, uid);
    return uid;
}

int Publisher::PlayerFlag(const live::LiveSnapshot& s, std::string_view name) {
    // Player.EventFlag value of an EventFlagsPlayerParam key (FlagRead pin: u16
    // ValueArray[UniqueID])
    if (!s.flags_ok)
        return -1;
    const int uid = FlagUid("EventFlagsPlayerParam", name);
    return uid >= 0 && uid <= 0x7ff ? s.event_flags[uid] : -1;
}

int Publisher::SeasonColumn(const live::LiveSnapshot& s, const char* name) {
    if (!s.clock_ok || !services.catalog)
        return -1;
    const Ymd g = CivilFromDays(GameDay(s));
    const Bcsv* t = services.catalog->Table("SeasonCalendar");
    if (!t)
        return -1;
    const uint32_t km = Bcsv::Key("Month", "u8"), kd = Bcsv::Key("Day", "u8");
    const uint32_t kc = Bcsv::Key(std::string{name} + (s.hemi == 1 ? "_S" : "_N"), "u8");
    if (!t->Has(kc))
        return -1;
    for (size_t row = 0; row < t->Rows(); ++row) {
        const int rm = static_cast<int>(t->U(row, km)), rd = static_cast<int>(t->U(row, kd));
        if (rm > g.m || (rm == g.m && rd >= g.d))
            return static_cast<int>(t->U(row, kc));
    }
    return -1;
}

int Publisher::WeatherNow(const live::LiveSnapshot& s) {
    // GetWeatherType 0x98d8a8: the game day's pattern (offline: the save's TodayWeatherPattern),
    // its mWeatherType at the clock hour; on a snow day (SeasonCalendar Snow >= 1, the game day,
    // hemisphere columns: 0x98ae20) rain -> snow, heavy rain -> heavy snow.
    if (!services.catalog || !s.clock_ok || s.weather_today < 0)
        return -1;
    const auto hours = services.catalog->WeatherHours(s.weather_today);
    if (hours.size() != 24 || s.h < 0 || s.h > 23)
        return -1;
    int t = hours[s.h];
    if ((t == 4 || t == 5) && SeasonColumn(s, "Snow") >= 1)
        t = t == 4 ? 6 : 7;
    return t;
}

/// The NookPhone pager's slide (gen_manifest phone_pager: anim 250 ms, ease_in_out) + one
/// runtime tick of publish latency (the anim starts on the tick after the action's).
constexpr uint64_t PhoneSlideMs = 250 + 34;

bool Publisher::RowOn(const Bcsv& t, size_t row, int64_t day, int hemi) const {
    // The event manager's day test (0x775530) on one CalendarEventParam row: year rule column
    // _805ce6d3 (runtime enum ordinals; only StopVer1_9 fails, the 2020 / 2021 compares are not
    // reached: 0x7756e0 csel); the date = per-year Day<YYYY>/Month<YYYY> when set, else Week<H>/
    // Wday<H> (n-th weekday of Month<H>: 0x9831ac returns -1 when that day falls in the next month,
    // csinv 0x983268), else Month<H>/Day<H> (H = North / South by hemisphere); a Term event spans
    // MainDays days from that date.
    if (t.U(row, 0x805ce6d3) == Crc32("StopVer1_9"))
        return false;
    const char* H = hemi == 1 ? "South" : "North";
    const auto u8 = [&](const std::string& c) {
        const uint32_t k = Bcsv::Key(c, "u8");
        return t.Has(k) ? static_cast<int>(t.U(row, k)) : 0;
    };
    const bool term = t.U(row, 0x70703269) == Crc32("Term");
    const int main_days = u8("MainDays");
    const auto start_of = [&](int y) -> int64_t { // event (start) day in year y, -1 none
        int m = u8("Month" + std::to_string(y)), d = u8("Day" + std::to_string(y));
        if (m >= 1 && m <= 12 && d >= 1)
            return DaysFromCivil(y, m, d);
        m = u8(std::string{"Month"} + H);
        const int wk = u8(std::string{"Week"} + H), wd = u8(std::string{"Wday"} + H);
        if (m >= 1 && m <= 12 && wk >= 1) {
            const int64_t first = DaysFromCivil(y, m, 1);
            const int wd1 =
                static_cast<int>(((first % 7) + 11) % 7); // 1970-01-01 was a Thursday (4)
            const int64_t at = first + (wd - wd1 + 7) % 7 + (wk - 1) * 7;
            return CivilFromDays(at).m == m ? at : -1;
        }
        d = u8(std::string{"Day"} + H);
        if (m >= 1 && m <= 12 && d >= 1)
            return DaysFromCivil(y, m, d);
        return -1;
    };
    const Ymd g = CivilFromDays(day);
    for (const int y : {g.y - 1, g.y}) { // a Term event may start the year before
        const int64_t st = start_of(y);
        if (st < 0)
            continue;
        if (term ? (day >= st && day < st + std::max(main_days, 1)) : day == st)
            return true;
    }
    return false;
}

bool Publisher::EventOn(const live::LiveSnapshot& s, std::string_view label, bool with_ready) {
    // first row whose LabelLong is `label` (RowOn); Ready (0x77a8f0): the event day is
    // 1..ReadyDays days after the game day.
    if (!services.catalog || !s.clock_ok)
        return false;
    const Bcsv* t = services.catalog->Table("CalendarEventParam");
    if (!t)
        return false;
    const uint32_t klab = Bcsv::Key("LabelLong", "string64");
    size_t row = t->Rows();
    for (size_t r = 0; r < t->Rows(); ++r)
        if (t->Str(r, klab) == label) {
            row = r;
            break;
        }
    if (row == t->Rows())
        return false;
    const int64_t today = GameDay(s);
    if (RowOn(*t, row, today, s.hemi))
        return true;
    const uint32_t kready = Bcsv::Key("ReadyDays", "u8");
    const int ready = with_ready && t->Has(kready) ? static_cast<int>(t->U(row, kready)) : 0;
    for (int k = 1; k <= ready; ++k)
        if (RowOn(*t, row, today + k, s.hemi))
            return true;
    return false;
}

int Publisher::KkDay(const live::LiveSnapshot& s, const live::ExtraSnapshot& x) {
    // 0x27d4550(_, &gameday): Land flag TkkFirstLive == 0 -> none; else the event manager 0x779dd0
    // for "FirstLive" (3), "BirthdayLive" (2), "NormalLive" (1) in that order. 0x779dd0's gate
    // 0x779630: not online, scene bit 0x20 clear (the companion cannot see it: normal play
    // assumed), the row's FlagLand1 Land flag != 0 (37 GlobalEventAvailable for all three) and
    // LandTemp CalendarEventStop == 0. Then 0x775530 dispatches by label (all date columns 0):
    //   FirstLive    0x775bc4: [[0x4ac3a80]+0x38] == 0x2a789248 (scene, LEAD) && Land flag
    //                TkkFirstLiveReserved != 0
    //   BirthdayLive 0x774300: some island player (AccountUid != 0) with TotakekeLiveCount >= 1
    //                whose Player.BirthdayLiveDate is the game day (no Saturday rule)
    //   NormalLive   0x7732d0: D = the Saturday on or before the game day (GetDayOfWeek 6); up to
    //                7 times: the first gated Global event on D (0x773540, rows in table order,
    //                each with its own FlagLand1) -> none: K.K. plays D; its TkkSkipNormal
    //                (0x773ad0): Skip -> no K.K. this week, Same -> D, After / Before -> D + 1.
    // The game day = the clock date, hours 0-4 = the day before (no hour window: EventBegin is
    // the stage time, LEAD).
    if (!x.kk_ok || !services.catalog || !s.clock_ok || x.online)
        return x.online ? 0 : -1;
    const Bcsv* t = services.catalog->Table("CalendarEventParam");
    if (!t)
        return -1;
    const auto land = [&](int uid) -> int {
        return uid >= 0 && uid < static_cast<int>(x.kk_land.size()) ? x.kk_land[uid] : -1;
    };
    const int first_live = FlagUid("EventFlagsLandParam", "TkkFirstLive");
    const int reserved = FlagUid("EventFlagsLandParam", "TkkFirstLiveReserved");
    const int stop = FlagUid("EventFlagsLandTempParam", "CalendarEventStop");
    if (first_live < 0 || reserved < 0 || stop < 0 || stop >= static_cast<int>(x.kk_temp.size()))
        return -1;
    if (land(first_live) == 0)
        return 0;
    const uint32_t klab = Bcsv::Key("LabelLong", "string64");
    const uint32_t kflag = 0xa75689ff; // FlagLand1 s32
    const auto gate = [&](size_t r) {
        const int f = t->S(r, kflag);
        return (f < 0 || land(f) != 0) && x.kk_temp[stop] == 0;
    };
    const auto row_of = [&](std::string_view label) {
        for (size_t r = 0; r < t->Rows(); ++r)
            if (t->Str(r, klab) == label)
                return r;
        return t->Rows();
    };
    const int64_t today = GameDay(s);
    if (const size_t r = row_of("FirstLive"); r < t->Rows() && gate(r) && land(reserved) != 0)
        return 3; // the scene compare is not read (LEAD): the reserved flag is the first concert
                  // day
    if (const size_t r = row_of("BirthdayLive"); r < t->Rows() && gate(r))
        for (const auto& p : x.kk_players)
            if (p.count >= 1 && p.m >= 1 && p.m <= 12 && p.d >= 1 && p.d <= 31 &&
                DaysFromCivil(p.y, p.m, p.d) == today)
                return 2;
    const size_t nr = row_of("NormalLive");
    if (nr == t->Rows() || !gate(nr))
        return 0;
    const auto wday = [](int64_t d) { return static_cast<int>(((d % 7) + 11) % 7); }; // 0 = Sunday
    int64_t day = today - (wday(today) - 6 + 7) % 7; // the Saturday on or before the game day
    static const uint32_t Global = Crc32("Global"), Skip = Crc32("Skip"), Same = Crc32("Same");
    for (int k = 0; k < 7; ++k) {
        // 0x773540: any Global row on D that passes the gate; 0x773ad0: the label of the first
        // Global row on D (no gate) gives the skip rule
        bool any = false;
        size_t ev = t->Rows();
        for (size_t r = 0; r < t->Rows(); ++r) {
            if (t->U(r, 0x70703269) != Global || !RowOn(*t, r, day, s.hemi))
                continue;
            if (ev == t->Rows())
                ev = r;
            any = any || gate(r);
        }
        if (!any)
            return day == today ? 1 : 0;
        const uint32_t rule = t->U(ev, 0x8c2aec6a); // TkkSkipNormal
        if (rule == Skip)
            return 0;
        if (rule == Same)
            return day == today ? 1 : 0;
        ++day; // After / Before
        if (day > today)
            return 0;
    }
    return 0;
}

bool Publisher::SeasonalRecipe(const live::LiveSnapshot& s, const Catalog::Recipe& r) {
    // IsSeasonal (0x2524e04): CraftRecipeSelectSeasonType NoSelect -> no; SelectRecipeSeason ->
    // the season of CraftRecipeSeason is on today; SelectCalendarEvent -> the event manager
    // (Easter, HarvestFestival, XmasEve, Carnival, JuneBride: not decoded, LEAD = off). "Today" is
    // the game day (hours 0-4 belong to the previous day). Season periods: romfs SeasonCalendar,
    // the first row whose Month/Day (period end) is on or after today (0x98ae20), _N/_S by the
    // island's hemisphere.
    static const uint32_t SelSeason = Crc32("SelectRecipeSeason");
    static const uint32_t SelEvent = Crc32("SelectCalendarEvent");
    if (!s.clock_ok || !services.catalog)
        return false;
    if (r.season_type == SelEvent) {
        // IsSeasonal's SelectCalendarEvent branch (0x2524e04, labels tested in this order; any
        // other label, e.g. RegionShamrockDay, is never seasonal)
        const std::string_view e = r.event;
        if (e == "Easter" || e == "HarvestFestival" || e == "Carnival") // EventDay || Ready
            return EventOn(s, e,
                           true); // HarvestFestival's extra window 0x77cc70: not decoded (LEAD)
        if (e == "XmasEve")       // 0x2533ad4: XmasEve, XmasReady1 or XmasReady2 day
            return EventOn(s, "XmasEve", false) || EventOn(s, "XmasReady1", false) ||
                   EventOn(s, "XmasReady2", false);
        if (e == "JuneBride") // 0x77c200: the Term event
            return EventOn(s, "JuneBride", false);
        return false;
    }
    if (r.season_type != SelSeason)
        return false;
    const Ymd g = CivilFromDays(GameDay(s));
    const int m = g.m, d = g.d;
    const bool south = s.hemi == 1;
    const auto column = [&](const char* name) { return SeasonColumn(s, name); };
    const uint32_t se = r.season;
    if (se == Crc32("Bamboo")) // 0x112a3cc
        return column("Season") == 0;
    if (se == Crc32("SakuraPetal")) { // 0x19190c0
        const int v = column("Sakura");
        return v >= 1 && v <= 3;
    }
    if (se == Crc32("Shell")) // 0x112a454
        return column("Season") == 1;
    if (se == Crc32("Nut")) // 0x112a1a8
        return column("Season") == 2 || column("Snow") == 1;
    if (se == Crc32("Mushroom")) // 0x1123640
        return m == (south ? 5 : 11);
    if (se == Crc32("Maple")) { // 0x98cd7c (its early-out branches are not decoded: LEAD)
        const int v = column("Sakura");
        return v == 4 || v == 5;
    }
    if (se == Crc32("XmasDeco")) // 0x112a318
        return (m == 12 && d >= 15) || (m == 1 && d <= 6);
    if (se == Crc32("SnowCrystal")) // 0x1919160
        return column("Snow") == 2;
    if (se == Crc32("Pumpkin")) // 0x252522c
        return m == 10;
    return false;
}

void Publisher::Emit(const EdenDsmodHostApi& host, const Out& o) {
    if (host.publish_i64)
        for (const auto& [n, v] : o.ints) {
            host.publish_i64(host.userdata, n.c_str(), v);
            sl_watch.Note(n, v);
        }
    if (host.publish_text)
        for (const auto& [n, v] : o.texts)
            host.publish_text(host.userdata, n.c_str(), v.c_str());
}

// ---- static texts ------------------------------------------------------------------------------
void Publisher::BuildStatic(const live::LiveSnapshot& s) {
    (void)s;
    const uint64_t key = Mix(0x51a7, static_cast<uint64_t>(lang + 1));
    if (o_static.key == key)
        return;
    o_static.Clear();
    o_static.key = key;
    // the chip / pill labels also with their runtime width at text_scale 10 (<name>.w): the
    // generator sizes those around the language's text (width buckets) instead of the English
    // length
    for (const auto& t : Txt) {
        std::string v = t.path ? Msg(t.path, t.label, t.english) : t.english;
        if (t.sentence && (lang == static_cast<int>(Lang::USen) || lang == static_cast<int>(Lang::EUen)))
            for (size_t i = v.find(' '); i != std::string::npos && i + 1 < v.size(); i = v.find(' ', i + 1))
                if (v[i + 1] >= 'A' && v[i + 1] <= 'Z')
                    v[i + 1] = static_cast<char>(v[i + 1] - 'A' + 'a');
        o_static.T(std::string{"txt."} + t.key, v);
        if (t.width)
            o_static.I(std::string{"txt."} + t.key + ".w", widths.Measure(v));
    }
    const bool de = lang == static_cast<int>(Lang::EUde);
    // ans3 (owner 19): the Flowers chips come in two static layouts (one row / wrapped to two); the package carries
    // the species names in English and German only, so the layout follows the language the same way
    o_static.I("flow.de", de ? 1 : 0);
    o_static.I("flow.en", de ? 0 : 1);
    // Flowers, ans3: two rows of chips add 48 px; the three gaps below give up 16 each (patch_v5pagesC.py)
    o_static.I("flow.dy1", de ? 32 : 0);
    o_static.I("flow.dy2", de ? 16 : 0);
    o_static.I("flow.dy3", 0);
    for (const auto& t : Own) {
        const std::string v = de ? t.de : t.en;
        o_static.T(std::string{"txt."} + t.key, v);
        o_static.I(std::string{"txt."} + t.key + ".w", widths.Measure(v));
    }
    for (const auto& t : fortune::Words) { // Katrina
        const std::string v = de ? t.de : t.en;
        o_static.T(std::string{"txt."} + t.key, v);
        o_static.I(std::string{"txt."} + t.key + ".w", widths.Measure(v));
    }
    // checklist: a card's header plate follows its text (text_scale 5) + 20 px a side; the page
    // title's plate (56 high): + its icon
    const auto plate = [&](const char* name, const std::string& v, int extra, int h, const char* col) {
        const int w = static_cast<int>(widths.Measure(v)) / 2 + 40 + extra;
        o_static.T(std::string{"chk.plate."} + name,
                   std::string{Key} + "ui/day/plate?w=" + std::to_string(w) + "&cw=480&h=" + std::to_string(h) +
                       "&c=" + col);
    };
    for (const auto& t : Own) {
        const std::string k = t.key, v = de ? t.de : t.en;
        // a section's plate, in a canvas as wide as its panel has room for
        for (const auto& [n, room] : {std::pair{"turn", 400}, std::pair{"trees", 220}, std::pair{"dig", 232},
                                      std::pair{"rocks", 232}, std::pair{"talk", 450}, std::pair{"extra", 380},
                                      std::pair{"todo", 370}, std::pair{"drop", 234}})
            if (k == std::string{"chk."} + n)
                o_static.T(std::string{"chk.plate."} + n,
                           std::string{Key} + "ui/sec/plate?k=" + n + "&w=" +
                               std::to_string(std::min(static_cast<int>(widths.Measure(v)) / 2 + 40, room)) +
                               "&cw=" + std::to_string(room) + "&h=36");
        if (k == "chk.title")
            plate("title", v, 44, 56, "2d8260");
        if (k == "turn.sell") // the turnips page
            o_static.T("turn.plate", std::string{Key} + "ui/turn/plate?w=" +
                                         std::to_string(std::min(static_cast<int>(widths.Measure(v)) / 2 + 40, 346)) +
                                         "&cw=346&h=36&c=dfe9d6");
        if (k == "flow.island") // the flowers page
            o_static.T("flow.plate", std::string{Key} + "ui/day/plate?w=" +
                                         std::to_string(static_cast<int>(widths.Measure(v)) / 2 + 40) +
                                         "&cw=366&h=36&c=e5edd5");
        if (k == "flow.v5.pairs" || k == "flow.v5.goal") // Flowers: "Pairs to try" / "Next goal" hug their words (+ 24 px a side), covers3
            o_static.T(k + ".plate", std::string{Key} + "ui/nameplate?w=" +
                                         std::to_string(std::min(static_cast<int>(widths.Measure(v)) / 2 + 48, 394)) +
                                         "&cw=394&h=56&c=2f7a5e");
        if (k == "art.v5.rf") // Art's "Real or fake" pill hugs its words (text_scale 5) + 24 px a side (FIX-pages2-r4 Art 5)
            o_static.T("art.v5.rf.plate", std::string{Key} + "ui/nameplate?w=" +
                                              std::to_string(std::min(static_cast<int>(widths.Measure(v)) / 2 + 48, 394)) +
                                              "&cw=394&h=56&c=2f7a5e");
    }
    const std::string nmp = Msg("LayoutMsg/MenuPointTopBar", "0001", "Nook Miles+");
    plate("nmp", nmp, 0, 44, "e4edd2");
    o_static.I("chk.nmp.w", widths.Measure(nmp));
    for (int k = 0; k < 7; ++k) {
        char lab[8];
        std::snprintf(lab, sizeof lab, "%04d", 501 + k);
        o_static.T("txt.map.col." + std::to_string(k),
                   Msg("LayoutMsg/MenuMapFull", lab, std::to_string(k + 1)));
    }
    for (int k = 0; k < 6; ++k) {
        char lab[8];
        std::snprintf(lab, sizeof lab, "%04d", 511 + k);
        o_static.T("txt.map.row." + std::to_string(k),
                   Msg("LayoutMsg/MenuMapFull", lab, std::string(1, static_cast<char>('A' + k))));
    }
    static const char* const WeekEn[] = {"Sun.", "Mon.", "Tue.", "Wed.", "Thu.", "Fri.", "Sat."};
    for (int d = 0; d < 7; ++d) {
        char lab[8];
        std::snprintf(lab, sizeof lab, "%03d", (d + 6) % 7 + 1); // STR_Week 001 = Monday
        const std::string w = Msg("String/STR_Week", lab, WeekEn[d]);
        o_static.T("txt.week." + std::to_string(d), w);
        std::string s = w; // the calendar's weekday heads: the same word without its full stop (FIX-cal 5)
        while (!s.empty() && (s.back() == '.' || s.back() == ' ')) s.pop_back();
        o_static.T("txt.week.s." + std::to_string(d), s);
    }
}

// ---- clock / status --------------------------------------------------------------------------
void Publisher::BuildClock(const live::LiveSnapshot& s) {
    uint64_t key = Mix(Mix(Mix(0xc10c, static_cast<uint64_t>(lang + 1)), s.clock_ok),
                       (uint64_t(s.y) << 40) | (uint64_t(s.mo) << 32) | (uint64_t(s.d) << 24) |
                           (uint64_t(s.h) << 16) | (uint64_t(s.mi) << 8));
    key = Mix(key, static_cast<uint64_t>(s.hemi + 2));
    if (o_clock.key == key)
        return;
    o_clock.Clear();
    o_clock.key = key;
    o_clock.I("hemi", s.hemi);
    if (!s.clock_ok) // nostale: no clock read, no time shown (never the last one, never dimmed)
        return;
    o_clock.I("clock.min", s.mi);
    // C2 (owner pick A63): the light theme takes its night look in the game's night hours, 19:00 to 4:59
    o_clock.I("clock.night", s.h >= 19 || s.h <= 4 ? 1 : 0);
    // the date follows the game's day (it turns at 5 AM, as the calendar and the checklist do); the time is the clock's own
    const Ymd g = CivilFromDays(GameDay(s));
    const int wd = s.h <= 4 ? (s.wday + 6) % 7 : s.wday;
    o_clock.I("clock.wday", wd);
    const int h12 = s.h % 12 ? s.h % 12 : 12;
    // The HUD clock's per-language rules (LClock code 0x2fc9880 / hour tag 0x1ab06d0, language
    // switch tables 0x4083d0a / 0x4083d18 / 0x4077f91; pane positions from
    // LClock_RegionLanguageType whose frame = the game's language index): AM/PM (MainScreen 0302
    // before noon, else 0303) only in JPja, KRko (T_AmpmHead_00, before the hour), USen, EUen
    // (T_AmpmEnd_00, after the minutes); every other language is a 24-hour clock 0-23 without
    // AM/PM. Hours: USen/EUen 1-12, JPja 0-11, KRko 0-12 with two digits (minutes' format: LEAD),
    // others unpadded.
    const std::string folder =
        lang >= 0 ? std::string{LangFolder(static_cast<Lang>(lang))} : "USen";
    const bool head = folder == "JPja" || folder == "KRko";
    const bool end = folder == "USen" || folder == "EUen";
    const int hd = end                ? h12
                   : folder == "JPja" ? s.h % 12
                   : folder == "KRko" ? (s.h <= 12 ? s.h : s.h - 12)
                                      : s.h;
    const bool hpad = folder == "KRko";
    char mm[8], hh[8], lab[8];
    std::snprintf(mm, sizeof mm, "%02d", s.mi);
    std::snprintf(hh, sizeof hh, hpad ? "%02d" : "%d", hd);
    const std::string ampm = head || end ? Msg("LayoutMsg/MainScreen", s.h >= 12 ? "0303" : "0302",
                                               s.h >= 12 ? "PM" : "AM")
                                         : "";
    const std::string colon = Msg("LayoutMsg/MainScreen", "0501", ":");
    const std::string hm = std::string{hh} + (colon.empty() ? ":" : colon) + mm;
    const std::string time = head ? ampm + " " + hm : end ? hm + " " + ampm : hm;
    o_clock.I("clock.hd", hd);
    o_clock.I("clock.hpad", hpad ? 1 : 0);
    o_clock.I("clock.h24", head || end ? 0 : 1);
    // the hours scale of the Critters page: the book's own labels, with AM / PM on a 12 hour clock
    for (int i = 0; i < 4; ++i) {
        static const char* const Hr[] = {"txt.crit.hr.0", "txt.crit.hr.6", "txt.crit.hr.12", "txt.crit.hr.18"};
        static const char* const Id[] = {"0307", "0308", "0309", "0310"};
        static const char* const Fall[] = {"12", "6", "12", "6"};
        std::string t = Msg("LayoutMsg/MenuBookDetail", Id[i], Fall[i]);
        const std::string ap =
            Msg("LayoutMsg/MenuBookDetail", i < 2 ? "0315" : "0316", i < 2 ? "AM" : "PM");
        if (head || end)
            t = head ? ap + ' ' + t : t + ' ' + ap;
        o_clock.T(std::string{Hr[i]} + ".ap", t);
    }
    o_clock.I("clock.ampm.pos", head  ? 2
                                : end ? 1
                                      : 0); // 0 none, 1 after the minutes, 2 before the hour
    o_clock.T("clock.ampm.txt", ampm);
    std::snprintf(lab, sizeof lab, "%03d", (wd + 6) % 7 + 1);
    static const char* const WeekEn[] = {"Sun.", "Mon.", "Tue.", "Wed.", "Thu.", "Fri.", "Sat."};
    const std::string wk = Msg("String/STR_Week", lab, WeekEn[wd]);
    std::snprintf(lab, sizeof lab, "%04d", 200 + g.m);
    const std::string mon_short =
        Msg("LayoutMsg/MenuBookDetail", lab, std::string{MonthShort[g.m - 1]} + ".");
    std::snprintf(lab, sizeof lab, "%03d", g.m);
    std::string mon_full = DateMsg("LayoutMsg/MainScreen", "0311", g.y, g.m, g.d);
    if (mon_full.empty())
        mon_full = Msg("String/STR_Month", lab, MonthFull[g.m - 1]);
    // The HUD date (N_Date_00 panes per language, RegionLanguageType): month (0311) + T_MonthUnit
    // (0307) + day + T_DayUnit (0308) in JPja/KRko/CNzh/TWzh; "day de month" (0309) in USes/EUes;
    // "day. month" (0310) in EUde; "month day" in USen; "day month" elsewhere. Weekday after the
    // date in USen, USes and the CJK languages, before it elsewhere.
    const std::string day = std::to_string(g.d);
    const bool cjk = folder == "JPja" || folder == "KRko" || folder == "CNzh" || folder == "TWzh";
    std::string date, date_short;
    if (cjk) {
        date = mon_full + Msg("LayoutMsg/MainScreen", "0307") + day +
               Msg("LayoutMsg/MainScreen", "0308");
        date_short = date;
    } else if (folder == "USen") {
        date = mon_full + " " + day;
        date_short = mon_short + " " + day;
    } else if (folder == "USes" || folder == "EUes") {
        date = day + " " + Msg("LayoutMsg/MainScreen", "0309", "de") + " " + mon_full;
        date_short = day + " " + mon_short;
    } else if (folder == "EUde") {
        date = day + Msg("LayoutMsg/MainScreen", "0310", ".") + " " + mon_full;
        date_short = day + Msg("LayoutMsg/MainScreen", "0310", ".") + " " + mon_short;
    } else {
        date = day + " " + mon_full;
        date_short = day + " " + mon_short;
    }
    const bool wk_after = cjk || folder == "USen" || folder == "USes";
    o_clock.T("clock.time.txt", time);
    o_clock.T("clock.txt",
              (wk_after ? date_short + " " + wk : wk + " " + date_short) + "  " + time);
    o_clock.T("clock.date.txt", date);
    // v5 Home's Clock button (r3-r2-map.py clock_button4 "Sun. Dec. 6"): weekday and the short date fit its 124 px at
    // 20 (the full "December 7" did not)
    o_clock.T("clock.day.txt", cjk ? date_short + " " + wk : wk + " " + date_short);
    o_clock.T("clock.wday.txt", wk);
    o_clock.T("clock.month.txt", cjk ? mon_full + Msg("LayoutMsg/MainScreen", "0307") : mon_full);
    // game text only (owner 2026-10-02): the "Today" tab is today's short date (the game has no
    // word for "today"; a lone weekday reads oddly, e.g. JP 金); the Critterpedia "available this
    // month" chip is the month's short name as its own detail page writes it (MenuBookDetail
    // 0201..0212)
    o_clock.T("txt.tab.today", date_short);
    o_clock.T("txt.crit.chip.1", mon_short);
    o_clock.I("txt.tab.today.w", widths.Measure(date_short));
    o_clock.I("txt.crit.chip.1.w", widths.Measure(mon_short));
}

// ---- publish ---------------------------------------------------------------------------------
// The pages that want the screen this tick (acnh_page_priority.h). Only moments are claims: the standing pages ask
// Yields() and nothing yields to them. Wardrobe, shop talk and the house talk page are the last tick's (their builders
// run later); everything else is read now.
void Publisher::UpdateClaims(const live::LiveSnapshot& s) {
    using page_priority::Bit;
    using page_priority::Pg;
    const int m2 = Moment2Of(s);
    uint32_t c = 0;
    if (craft_pg)
        c |= Bit(Pg::Craft);
    if (m2 >= 1 && m2 <= 4)
        c |= Bit(Pg::MenuMoment);
    if (shop_in)
        c |= Bit(Pg::ShopIn);
    if (s.bag_open && !pmo_dismissed && s.pocket_slots > 0)
        c |= Bit(Pg::Pockets);
    if (nookstop_in)
        c |= Bit(Pg::NookStop);
    if (s2_in && !nookstop_in)
        c |= Bit(Pg::ShopTalk);
    if (m2 >= 5)
        c |= Bit(Pg::TalkMoment);
    if (CpediaKind(s) > 0)
        c |= Bit(Pg::Cpedia);
    if (ward_shown)
        c |= Bit(Pg::Wardrobe);
    if (tk_live)
        c |= Bit(Pg::TalkLive);
    claims = c;
}

// One "ACNH state" line when the page the module asks for, the game's scene / state names or the boot values changed
// (acnh_statelog.h). It reads the last tick's published values: the line is a tick behind, never per tick.
void Publisher::LogState(const EdenDsmodHostApi& host, const live::LiveSnapshot& s) {
    if (!host.log)
        return;
    statelog::Scene sc{s.stage_name, s.player_ok ? s.player.name : "", s.camera_ok ? s.camera.name : "",
                       s.phone_ok ? s.phone.name : "", s.talk_label, ""};
    static constexpr const char* names[] = {"Craft",  "MenuMoment", "NookStop", "Pockets",  "ShopIn",
                                            "ShopTalk", "TalkMoment", "Cpedia", "Wardrobe", "TalkLive"};
    for (unsigned i = 0; i < 10; ++i)
        if (claims & (uint32_t{1} << i))
            sc.claims += (sc.claims.empty() ? "" : "+") + std::string{names[i]};
    std::string line;
    if (sl_log.Step(sl_watch.in, sc, live::NowMs(), line))
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
}

void Publisher::Publish(const EdenDsmodHostApi& host, const live::LiveSnapshot& s_read,
                        int64_t sample_us) {
    // pop12 (A85, judge r3 sold): under the debug sale's sheet every page reads the island after that sale
    const live::LiveSnapshot& s = SoldView(s_read);
    LogState(host, s);
    if (press_ms && !press_run.empty() && live::NowMs() - press_ms >= acnh::press::DownMs) {
        // motion12a: the page change a tap queued runs after its dip, before this publish reads the page
        const std::string run = std::move(press_run);
        press_run.clear();
        Action(run.c_str(), press_arg);
    }
    { // the workbench craft list (cFtrWorkbenchThinking + cTalkFtrAction held, or making): the DIY page, as the phone's DIY app
        const bool was = craft_pg;
        craft_pg = craft.Step(s.player_ok && s.camera_ok, s.player.name, s.camera.name, s.phone_open,
                              live::NowMs()) == CraftGate::Craft;
        if (craft_pg && !was)
            diy_sel = 0; // opens on its first recipe, as the page does when it is entered
    }
    const int page = craft_pg ? 4 : this->page; // every page rule below sees the DIY page while the craft list is up
    if (s.lang_ok) {
        const Lang l = LangFromFolder(s.lang_folder, Lang::Count);
        lang = l == Lang::Count ? -1 : static_cast<int>(l);
    }
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    // `adb shell setprop debug.acnh.lang de` shows every page in German ("" = the game's language)
    if (char v[PROP_VALUE_MAX] = {}; __system_property_get("debug.acnh.lang", v) > 0 &&
                                     std::string_view{v} == "de")
        lang = static_cast<int>(Lang::EUde);
#endif
    // Save data exists during the title attract scene. The current stage is read from the
    // game's SafeString, not inferred from save availability or the position of a title actor.
    const bool data_ready = s.save_ok && s.personal_ok;
    const bool raw_ready = data_ready && !s.stage_name.empty() &&
                           s.stage_name != "Title" && !s.loading;
    if (raw_ready == ready_shown) {
        ready_edge_ms = 0;
    } else {
        const uint64_t now = live::NowMs();
        if (!ready_edge_ms)
            ready_edge_ms = now;
        // the title goes straight through (ui.pg takes scene.title first anyway)
        if (s.stage_name == "Title" ||
            now - ready_edge_ms >= (raw_ready ? ReadyUpMs : ReadyDownMs)) {
            ready_shown = raw_ready;
            ready_edge_ms = 0;
        }
    }
    const bool ready = ready_shown;
    // r9 pop: the picture prewarm window (Prewarming, acnh_publish.h)
    bool warm = false;
    if (Prewarming()) {
        warm = true;
        // the window runs only while the waiting page is up with the island read: the save is in at the
        // title already, and a prewarm run out there (ui.pg 9) asked for none of the waiting page's copies
        if (!ready || s.stage_name == "Title")
            prewarm_start_ms = 0;
        else {
            const uint64_t now = live::NowMs();
            if (!prewarm_start_ms)
                prewarm_start_ms = now;
            const uint64_t last = std::max(services.image_activity_ms->load(), prewarm_start_ms);
            const bool busy = services.image_inflight && services.image_inflight->load() > 0;
            if ((now - prewarm_start_ms >= PrewarmMinMs && !busy && now - last >= PrewarmIdleMs) ||
                now - prewarm_start_ms >= PrewarmMaxMs) {
                prewarm_done = true;
                warm = false;
                cover_all = services.image_activity_ms->load(); // every page's pictures are in
            }
        }
    }
    Out status;
    phone_available = raw_ready && PlayerFlag(s, "PlayerMainUImenuEnable") > 0;
    status.I("phone.available", phone_available);
    status.I("phone.locked", !phone_available);
    status.I("acnh.ready", ready ? 1 : 0);
    status.I("ui.page", warm ? 0 : page);
    status.I("ui.prewarm", warm ? 1 : 0);
    status.I("ui.nav", ui_nav);
    status.I("ui.back", ui_back);
    // the page a return to Home left, held only long enough for the page bind to pick its shrink: a later
    // ui.pg change (a talk ending) must not shrink it again
    status.I("ui.from", live::NowMs() - ui_from_ms < motion::UiFromMs ? ui_from : 0);
    { // v5 Home: the Clock's press (MOTION-SPEC LCmnDecideBtnPlus_Decide: scale 1, 0.9, 0.962, 1 at f0..3 of
      // 33 ms), the face down on its lip while it runs, then the Calendar opens as the tap's own action did
        int sc = 1000, down = 0;
        if (clock_press_ms) {
            const uint64_t t = live::NowMs() - clock_press_ms;
            static constexpr int dip[] = {1000, 900, 962, 1000};
            const double f = static_cast<double>(t) / 33.333;
            if (f < 3) {
                const int i = static_cast<int>(f);
                sc = static_cast<int>(std::lround(dip[i] + (dip[i + 1] - dip[i]) * (f - i)));
            }
            down = t < 133 ? 1 : 0;
            if (t >= 133 || t > 5000) {
                clock_press_ms = 0;
                CalAction("cal_open", 0);
            }
        }
        status.I("v5.clock.press", sc);
        status.I("v5.clock.down", down);
    }
    if (press_ms) { // motion12a: the tapped button's dip (its plate's scale_bind), nothing once it is over
        const uint64_t t = live::NowMs() - press_ms;
        if (t < acnh::press::DownMs)
            status.I(press_key, acnh::press::Dip(t));
        else if (press_run.empty())
            press_ms = 0;
    }
    status.I("pr.go", press_go); // in enf.gate: a pr_f flag tap's enforce rule (enabled_bind pr.e<group>: pr.go == group + 1) runs on this publish only
    if (press_go) {
        status.I("pr.v", press_v);
        press_go = 0;
    }
    { // sliding tabs: the gates and the piece's x, in the same publish (tenths of px for x_bind scale 0.1)
        const double now = std::chrono::duration<double, std::milli>(
                               std::chrono::steady_clock::now().time_since_epoch()).count() + TabSyncMs;
        const int dm = page == 1 ? 1 : 0, db = page == 2 ? 1 : 0;
        if (page == 1 || page == 2 || page == 5) {
            // a slide starts on the tick of its tap and runs on: only a change of layer without a slide snaps
            const bool changed = dm != tab_sim.map.target || db != tab_sim.bag.target;
            if (!tab_sim.init || warm || (changed && !tab_slide))
                tab_sim.Snap(dm, db);
            else
                tab_sim.Go(dm, db, now);
        } else if (!tab_sim.init)
            tab_sim.Snap(0, 0);
        tab_slide = false;
        const auto t = tab_sim.At(now);
        // a page stays published while any of it can still be on the screen: its layer (or Today under
        // the layers) moves out for tabs::Ms, the runtime's own clock ends up to a few frames later
        if (t.em > 0)
            tab_seen[0] = now;
        if (t.eb > 0)
            tab_seen[1] = now;
        if (t.today)
            tab_seen[2] = now;
        const bool main = page == 1 || page == 2 || page == 5;
        for (int k = 0; k < 3; ++k)
            tab_leaves[k] = main && !warm && page != (k == 2 ? 5 : k + 1) && now - tab_seen[k] < TabTailMs;
        status.I("tab.map", t.map);
        status.I("tab.bag", t.bag);
        status.I("tab.t", t.today || tab_leaves[2]);
        today_on = t.today || tab_leaves[2];
        status.I("tab.mapr", t.map_rest);
        status.I("tab.bagr", t.bag_rest);
        for (int k = 0; k < 3; ++k) {
            const std::string ks = std::to_string(k);
            status.I("tab.s" + ks, t.sel == k);
            status.I("tab.u" + ks, t.sel != k);
            status.I("tab.d" + ks, std::llround((t.x - tabs::Slot[k]) * 10.0));
        }
    }
    CalStatus(status);
    NoteStatus(status);
    note.Tick(static_cast<int64_t>(live::NowMs())); // the notebook's keeping: group to write and the 16 words
    status.I("nb.wp", note.WriteGroup());
    for (int j = 0; j < note::Group; ++j)
        status.I("nb.w." + std::to_string(j), note.WriteWord(j));
    CollStatus(status);
    status.I("kf.at", kept.Show());
    status.I("kf.done", kept.at == 0);
    status.I("fw.wait", !fw_loaded);
    status.I("fw.mem", fw_loaded ? fw.Save() : 0);
    PublishRibbonPick(status);
    seen.See(s.save_ok && s.personal_ok);
    status.I("boot.kwait", !seen.loaded); // the first-boot page waits for the kept number
    status.I("boot.ever", seen.Ever() ? 1 : 0);
    status.I("sold.kv", sold_best.Ever()); // the best sale to keep (patch_v5pop12 sold.save)
    TurnipBook(s, status);
    // checklist pops: a 60 Hz ms clock (mod 1e8, about 27.7 h) and the tick stamp a manual tick stores
    {
        const int64_t ms = static_cast<int64_t>(live::NowMs() % 100000000ULL);
        status.I("chk.ms", ms);
        // a tab was changed: the new page lies under its paper until it is named here (manifest
        // pg.cover.<page>), so it never shows before its pictures do; pg.pop runs from page_ms
        const int shown = warm ? 0 : page;
        const int tab = page == 2 && coll_open ? 100 + coll_tab : 0;
        // The cover lifts as soon as the page's pictures are known to be in: on the change itself
        // when no picture has loaded since this page was last on screen quiet (or since the prewarm
        // loaded them all), after CoverQuietMs when the change asked for none, else at PageCoverMs.
        // A picture load can only evict another one, so "nothing loaded since" means "still there".
        const uint64_t act = services.image_activity_ms ? services.image_activity_ms->load() : 0;
        const bool busy = services.image_inflight && services.image_inflight->load() > 0;
        const int want = tab ? tab : shown;
        const bool changed = shown != page_at || (tab != tab_at && tab && tab_at);
        if (changed)
            page_ms = ms, cover_act = act;
        page_at = shown, tab_at = tab;
        status.I("ui.page.ms", page_ms);
        if (page_seen != want) {
            const auto w = cover_warm.find(want);
            const bool warm_page = !busy && act && ((w != cover_warm.end() && w->second == act) ||
                                                    (cover_all && cover_all == act));
            // quiet: nothing asked since the change, or whatever it asked has landed and none since
            const bool quiet = !busy && ms - page_ms >= motion::CoverQuietMs &&
                               (act == cover_act || live::NowMs() - act >= motion::CoverQuietMs);
            if (warm_page || quiet || ms - page_ms >= motion::CoverHoldMs || ms < page_ms)
                page_seen = want, cover_capped = !warm_page && !quiet;
        }
        if (page_seen == want && !busy && act && ms - page_ms >= PageCoverMs)
            cover_warm[want] = act; // on screen, nothing loading: all its pictures are in
        status.I("ui.page.seen", page_seen);
        // Today's pictures (manifest group td_pics) on the first open after boot: hidden until the open
        // has nothing loading (the pictures are in), CoverHoldMs at most, then they fade in; once in, open
        if (!td_pics) {
            if (!today_on || warm)
                td_ms = -1;
            else {
                if (td_ms < 0)
                    td_ms = ms;
                const bool in = !busy && (!act || live::NowMs() - act >= motion::CoverQuietMs);
                td_pics = in || ms - td_ms >= motion::CoverHoldMs || ms < td_ms;
            }
        }
        status.I("td.pics", td_pics);
        // the first main page after boot, whichever it is (the game boots into Map): its paper (manifest
        // widget group first_veil, last on main) lies over it until nothing is loading, CoverHoldMs at
        // most, then lifts with the fade of acnh_motion.h; once lifted it stays lifted
        if (!first_in) {
            if (warm || (shown != 1 && shown != 2 && shown != 5))
                first_ms = -1;
            else {
                if (first_ms < 0)
                    first_ms = ms, first_act = act;
                // something was asked and has landed, nothing loading and none new for 100 ms (the boot page
                // draws a moment after it shows, so "nothing asked yet" is not "all in"); PicsMaxMs at most
                const bool in = !busy && act != first_act && live::NowMs() - act >= 100;
                first_in = in || ms - first_ms >= motion::PicsMaxMs || ms < first_ms;
            }
        }
        status.I("pg.first", first_in);
        // DIY's and Critterpedia's pictures (manifest group pg_pics; invisible copies ask for them): when the
        // cover lifted at CoverHoldMs with pictures still loading, they wait hidden until nothing loads,
        // PicsMaxMs at most, then fade in together; when it lifted on its own they are in, open at once
        if (want != pics_at) {
            pics_at = want;
            pics_in = want != 2 && want != 3 && want != 4; // 2: Pockets (motion12e, pg.cover.pockets)
        }
        if (!pics_in && page_seen == want)
            pics_in = !cover_capped || (!busy && live::NowMs() - act >= motion::CoverQuietMs) ||
                      ms - page_ms >= motion::PicsMaxMs || ms < page_ms;
        status.I("pg.pics", pics_in);
        status.I("chk.stamp", chk_day > 0 ? chk_day * 100000000LL + ms : 0);
    }
    status.T("acnh.lang", s.lang_ok ? s.lang_folder : "");
    status.T("acnh.err", s.diag);
#if EDEN_ACNH_DIAGNOSTICS
    status.I("live.us", sample_us);
#endif
    status.I("live.code", s.code_ok);
    status.I("live.save", s.save_ok);
    status.I("live.personal", s.personal_ok);
    status.I("live.player_no", s.player_no);
    status.I("live.slot", s.personal_slot);
    // scene
    status.I("equip.visible", ready && live::SceneStructure(s.stage_name) == 0);
    const uint64_t scene_now = live::NowMs();
    status.I("scene.title", g_title.Step(s.stage_name == "Title", scene_now));
    // the start screen: the game shows its "Press A" a fixed time after its title scene opens, which
    // is when the villagers in it start to walk (boot.a); once the first page has come up (boot.been)
    // the waiting page is the small card of a load inside the game again
    if (s.stage_name != "Title") {
        title_ms = title_open_ms = 0;
        title_at.clear();
    } else {
        if (!title_ms)
            title_ms = scene_now;
        for (const auto& v : s.villagers) { // a jump is the game placing them, only steps are a walk
            const auto [it, first] = title_at.try_emplace(v.label, TitleWalk{v.x, v.z, 0});
            TitleWalk& w = it->second;
            const float step = std::hypot(v.x - w.x, v.z - w.z);
            w = {v.x, v.z, step < 2 ? w.walked + step : 0};
            if (w.walked > 1 && !title_open_ms)
                title_open_ms = scene_now;
        }
    }
    status.I("boot.a", (title_open_ms && scene_now - title_open_ms >= TitleIntroMs) ||
                           (title_ms && scene_now - title_ms >= TitleMaxMs));
    if (ready && !warm && !been_ms)
        been_ms = scene_now;
    status.I("boot.been", been_ms && scene_now - been_ms > 1000);
    const int native_app = s.phone_ui.ok && s.phone_ui.cursor >= 0 &&
                                   s.phone_ui.cursor < static_cast<int>(s.phone_ui.ids.size())
                               ? s.phone_ui.ids[s.phone_ui.cursor] : -1;
    phone_was_open = s.phone_open;
    status.I("scene.diy", s.phone_open && s.phone.name == "cExecContent" &&
                              (native_app == 3 || native_app == 4));
    status.I("scene.ok", s.scene_ok);
    status.I("scene.free", s.free);
    status.I("scene.phone", g_phone.Step(s.phone_open, scene_now));
    status.I("scene.bag", s.bag_open);
    status.I("scene.bag.cursor", s.bag_cursor);
    status.I("scene.loading", g_load.Step(s.loading, scene_now));
#if EDEN_ACNH_DIAGNOSTICS
    { // the start-up, one line per change
        static std::string was;
        const std::string sig = "stage=" + s.stage_name + " id=" + std::to_string(s.scene_id) + " load=" +
                                std::to_string(s.loading) + " save=" + std::to_string(s.save_ok) +
                                std::to_string(s.personal_ok) + " warm=" + std::to_string(warm) + " ready=" +
                                std::to_string(ready) + " player=" + s.player.name + " cam=" + s.camera.name +
                                " phone=" + s.phone.name + " near=" + std::to_string(s.villagers.size()) +
                                " open=" + std::to_string(title_open_ms != 0) +
                                " a=" + std::to_string(title_open_ms && scene_now - title_open_ms >= TitleIntroMs);
        if (s.stage_name != "MainField" && sig != std::exchange(was, sig))
            card_trace += "boot " + std::to_string(scene_now % 10000000) + " " + sig + "\n";
    }
#endif
    status.I("scene.id", s.scene_id);
    status.T("scene.name", s.stage_name);
    status.T("scene.phone.state", s.phone_ok ? s.phone.name : "");
    status.T("scene.player.state", s.player_ok ? s.player.name : "");
    status.T("scene.camera.state", s.camera_ok ? s.camera.name : "");
    status.I("ui.phone.pg", phone_pg);
    // motion12c (G14): 0 for QuickMs after another DIY filter, the card's content group fades out and back in
    status.I("diy.flt.on", diy_flt_ms && live::NowMs() - diy_flt_ms < motion::QuickMs ? 0 : 1);
    // the map pin (world units: the map widget's player marker, x = X, y = Z; indoors the
    // building's icon: acnh_publish_map.cpp)
    // 1: the map is zoomed in far enough for the large pins. The host has "@view_zoom:" only once the
    // map was touched (runtime 22+), so a page must not read it: every pin waits for this value.
    status.I("map.zoomed",
             host.get_f64 && host.get_f64(host.userdata, "@view_zoom:acnh_map", 1.0) >= 1.5 ? 1 : 0);
    // the held tool (acnh_held.h): the personal save's ToolPack item, classed by its ItemParam.ItemKind label
    // in the game's own ItemKind table. hold.tool 0 none, 1 rod, 2 net, 3 shovel, 4 axe, 5 can, 6 other.
    // `setprop debug.acnh.tool N` (diagnostic builds) forces hold.tool N for the screens.
    {
        static std::unordered_map<uint32_t, std::string> kind_label; // CRC32 of the label -> label
        static std::unordered_map<uint16_t, int> tool_of;            // item id -> class (the table is fixed)
        int tool = held::None;
        const uint16_t hid = s.tool_ok ? (s.tool_id == 0xFFFE ? uint16_t{0} : s.tool_id) : uint16_t{0};
        if (hid) {
            if (const auto f = tool_of.find(hid); f != tool_of.end())
                tool = f->second;
            else if (services.catalog) {
                if (kind_label.empty())
                    if (const Bcsv* ik = services.catalog->Table("ItemKind"))
                        for (size_t r = 0; r < ik->Rows(); ++r) {
                            std::string l = ik->Str(r, Bcsv::Key("Label", "string32"));
                            kind_label.emplace(Crc32(l), std::move(l));
                        }
                if (const auto* ci = services.catalog->FindItem(hid); ci && !kind_label.empty()) {
                    const auto k = kind_label.find(ci->kind);
                    tool = held::ToolClass(hid, [&](uint16_t) -> std::string_view {
                        return k == kind_label.end() ? std::string_view{} : std::string_view{k->second};
                    });
                    tool_of.emplace(hid, tool);
                } else
                    tool = held::Other; // held, class not known yet (table unread): try again next tick
            } else
                tool = held::Other;
        }
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
        if (char v[PROP_VALUE_MAX] = {}; __system_property_get("debug.acnh.tool", v) > 0 && v[0] >= '0' && v[0] <= '6')
            tool = v[0] - '0';
#endif
        status.I("hold.item", hid);
        status.I("hold.tool", tool);
        hold_tool = tool;
    }
    PublishPin(host, s);
    PublishVillagers(host, s);
    Emit(host, status);
#if EDEN_ACNH_DIAGNOSTICS
    BuildDiag(host, s, sample_us);
#else
    (void)sample_us;
#endif

    BuildStatic(s);
    Emit(host, o_static);
    BuildClock(s);
    Emit(host, o_clock);
    if (!data_ready) { // A6: no data, no sheet: close it (fade) rather than keep stale binds
        const uint64_t now = live::NowMs();
        talk.Step({.away = true, .now = now});
        conv_sheet = 0;
        Out off;
        off.I("scene.sheet", 0);
        cc.phase = 0; // the card clock has no tick here: its binds go off at once
        tc_on = 0;
        card_who.clear();
        off.I("tc.on", 0);
        Emit(host, off);
        return;
    }
    {
        live::ExtraReader::Need xn;
        const bool card = !card_who.empty(); // a talk card: its owned row, today's visitors (WhatToRead)
        xn.book = page == 3 || warm || card || pg2_scr == 5; // pg2 hotel: the catalog bits
        xn.today = page == 5 || page == 1 || page == 2 || warm || card; // EV: sheets on map / pockets
        xn.map = page == 1 || page == 5 || warm || s.stage_name.rfind("NpcHouse", 0) == 0; // v5 Home holds the map; a villager's house reads the owner
        xn.daily = true; // the gyroid and the recipe are told from a change, so on every page
        if (xn.daily) {
            static const char* const Today[] = {"GetEmoticonTodayFlag", "RcoGotLoginBonusToday",
                                                "IsGetMessageBottle",   "SkkTalkTodayFlag",
                                                "SkkPurchaseToday",     "BalloonShootCountToday",
                                                "UsedCoinStone",        "RcoMachineDailyLoginDays"};
            for (size_t k = 0; k < extra.flag_daily.size(); ++k)
                if (extra.flag_daily[k] < 0)
                    extra.flag_daily[k] = FlagUid("EventFlagsPlayerParam", Today[k]);
            static const char* const Places[] = {"MuseumCafeConstruction_4_Opened", "KppTourStart",
                                                 "CommuneBptDonation", "TailorBuilt",
                                                 "JohnnyRequirePartsNum",
                                                 "HotelUnlockNormalRoomNumber"};
            for (size_t k = 0; k < extra.land_place.size(); ++k)
                if (extra.land_place[k] < 0)
                    extra.land_place[k] = FlagUid("EventFlagsLandParam", Places[k]);
            if (extra.land_hotel_built < 0)
                extra.land_hotel_built = FlagUid("EventFlagsLandParam", "HotelBuilt");
            if (extra.land_hotel_work < 0)
                extra.land_hotel_work = FlagUid("EventFlagsLandParam", "HotelConstruction");
            if (extra.flag_five_quest < 0)
                extra.flag_five_quest =
                    FlagUid("EventFlagsPlayerParam", "DailyQuestFivePointQuest");
            if (extra.land_spn_visit < 0)
                extra.land_spn_visit = FlagUid("EventFlagsLandParam", "SpnVisitMainField");
            if (extra.land_global_event < 0)
                extra.land_global_event = FlagUid("EventFlagsLandParam", "TodayGlobalEventId");
            if (extra.land_office_c1 < 0)
                extra.land_office_c1 = FlagUid("EventFlagsLandParam", "OfficeConstruction1");
            if (extra.land_market_c2 < 0)
                extra.land_market_c2 = FlagUid("EventFlagsLandParam", "MarketConstruction2");
            for (int k = 0; k < 3; ++k)
                if (extra.land_museum_c[k] < 0)
                    extra.land_museum_c[k] = FlagUid("EventFlagsLandParam",
                                                     "MuseumConstruction" + std::to_string(k + 1));
            static const char* const Gates[] = {"CountMarket1AfterBuild", "CountTailorBuild", "EnableTailorBuild",
                                                "HghPeddlerPurchaceToday"};
            for (int k = 0; k < 4; ++k)
                if (extra.land_shop_gate[k] < 0)
                    extra.land_shop_gate[k] = FlagUid("EventFlagsLandParam", Gates[k]);
            if (extra.flag_kk_count < 0)
                extra.flag_kk_count = FlagUid("EventFlagsPlayerParam", "TotakekeLiveCount");
            if (lab_xs) {
                xs = *lab_xs;
            } else {
                const live::Guest g{host};
                extra.Sample(g, s, xn, xs);
            }
        }
        // the island's items: every 2 s on every page (nostale): a planted flower, a dug fossil or a hit
        // rock shows on whichever page is up, never the count from the last Home visit
        if (fw_loaded && s.clock_ok &&
            (lab_xs ? (std::exchange(lab_field_rev, xs.field_rev + 1) != xs.field_rev + 1 ? (lab_field_n = 1) : lab_field_n++ < 2)
                    : extra.SampleField(live::Guest{host}, s, 2000, xs))) {
            const bool ok = xs.field_ok;
            fw.Update(GameDay(s), DaysFromCivil(xs.field_y, xs.field_m, xs.field_d), xs.land_id, ok,
                      ok ? field_watch::Scan(xs.field.data(), xs.field.size()) : field_watch::Tiles{});
        }
        UpdateDaily(s);
    }
    BuildPlace(s); // where the player is (the bar's first line in BuildEvents reads it)
    Emit(host, o_place);
    { // T10 overlay sheet (acnh_publish_scene.cpp): scene.sheet + conv.*, and BuildEvents' ev.*;
      // after the extras, which the event sheets read
        Out sc;
        BuildScene(s, ready && !warm, sc);
        Emit(host, o_events); // before scene.sheet: a sheet never opens on the content before it
        Emit(host, sc);
    }
    BuildShopMoment(s); // every tick: it opens on its own inside the shop
    Emit(host, o_shop);
    UpdateClaims(s); // which pages want the screen now: the pickers below ask acnh_page_priority.h
    BuildSold(s_read); // the sale sheet over the shop page (it sells the pockets read on paper itself)
    Emit(host, o_sold);
    BuildTailor(s); // Able Sisters
    Emit(host, o_tailor);
    BuildCatch(s); // every tick: a first catch comes up over Home
    Emit(host, o_catch);
    BuildAbd(s); // every tick: it opens on its own in Resident Services
    Emit(host, o_abd);
    { // the cpedia moment: the Critterpedia's rows of one kind on their own page (CpediaKind)
        const int ck = CpediaKind(s);
        Out cp;
        cp.I("cpedia.on", ck > 0 ? 1 : 0);
        if (ck > 0) {
            crit_kind = ck - 1;
            BuildCritters(s);
            Emit(host, o_crit);
        }
        Emit(host, cp);
    }
    BuildFishWanted(s); // every tick: map-fishing over Home
    Emit(host, o_fw);
    BuildToolWanted(s, 0, o_nw, "nw"); // every tick: map-net and map-dive over Home
    Emit(host, o_nw);
    BuildToolWanted(s, 2, o_dw, "dw");
    Emit(host, o_dw);
    for (int k = 0; k < 4; ++k) {
        static const char* const Px[] = {"gd", "gr", "gt", "gw"};
        BuildToolDaily(s, k, o_td[k], Px[k]);
        Emit(host, o_td[k]);
    }
    BuildMuseumPage(s); // every tick: map-museum, map-visitors, map-mystery (v5 map3)
    Emit(host, o_mm);
    BuildVisitorsToday(s);
    Emit(host, o_vt);
    BuildMystery(s);
    Emit(host, o_mz);
    BuildEvent3(s); // talk3: the event page (ev3.*) and the 5 AM new-day card (nd.*)
    Emit(host, o_ev3);
    BuildNewDay(s);
    Emit(host, o_nd);
    NewDayMotion(); // the card's scale-in, nd.s / nd.ds
    Emit(host, o_ndm);
    BuildMoments2(s); // every tick: the home2set moments (a talk with Orville, Tom Nook, K.K., Gulliver)
    Emit(host, o_m2);
    BuildShops2(s); // every tick: it opens while the player talks to one who sells
    Emit(host, o_s2);
    BuildProgress2(s); // every tick: the progress2 screens (own house, hotel; the rest by diagnostics)
    Emit(host, o_pg2);
    if (warm) { // every page, so the waiting page's hidden copies request every page's pictures
        BuildMap(s);
        Emit(host, o_map);
        BuildShops(s);
        Emit(host, o_shops);
        PublishVillagerFocus(host, s);
        BuildBag(s);
        Emit(host, o_bag);
        BuildCritters(s);
        Emit(host, o_crit);
        PublishCritSlide(host);
        BuildDiy(s);
        Emit(host, o_diy);
        BuildToday(s);
        Emit(host, o_today);
        BuildCalendar(s);
        Emit(host, o_cal);
        BuildTurnips(s);
        Emit(host, o_turn);
        BuildNotebook(host);
        if (host.publish_text) {
            host.publish_text(host.userdata, "island.name", Utf16ToUtf8(s.island_name).c_str());
            host.publish_text(host.userdata, "player.name", Utf16ToUtf8(s.player_name).c_str());
        }
        BuildPhone(s);
        Emit(host, o_phone);
    } else {
    // the tab that moves out, as it stood last: the runtime forgets every value not sent in a tick,
    // and nothing on it is read any more. The page that came in is sent after it and wins.
    if (tab_leaves[0]) {
        Emit(host, o_map);
        Emit(host, o_shops);
        PublishVillagerFocus(host, s);
    }
    if (tab_leaves[1])
        Emit(host, o_bag);
    if (tab_leaves[2]) {
        Emit(host, o_today);
        Emit(host, o_cal);
        Emit(host, o_turn);
        Emit(host, o_note);
    }
    if ((tab_leaves[2] || page == 5) && host.publish_text) { // the passport card names the island and the player too
        host.publish_text(host.userdata, "island.name", Utf16ToUtf8(s.island_name).c_str());
        host.publish_text(host.userdata, "player.name", Utf16ToUtf8(s.player_name).c_str());
    }
    switch (page) {
    case 1:
        BuildMap(s);
        Emit(host, o_map);
        BuildShops(s);
        Emit(host, o_shops);
        PublishVillagerFocus(host, s);
        break;
    case 2:
        BuildBag(s);
        Emit(host, o_bag);
        if (coll_open && coll_tab == 14)
            BuildCollection(s);
        if (coll_open && coll_tab == 15)
            BuildFlowers();
        // also while the page closes; a value not sent in a tick is gone for the runtime
        Emit(host, o_coll);
        Emit(host, o_art);
        Emit(host, o_artv5);
        Emit(host, o_flow);
        break;
    case 3:
        BuildCritters(s);
        Emit(host, o_crit);
        PublishCritSlide(host);
        break;
    case 4:
        BuildDiy(s);
        Emit(host, o_diy);
        break;
    case 5:
        // v5 Home: the map column (its picture key, ribbon, pins) is on this page, tab.map never set
        BuildMap(s);
        Emit(host, o_map);
        BuildShops(s);
        Emit(host, o_shops);
        PublishVillagerFocus(host, s);
        BuildToday(s);
        Emit(host, o_today);
        BuildCalendar(s);
        Emit(host, o_cal);
        BuildTurnips(s);
        Emit(host, o_turn);
        BuildNotebook(host);
        break;
    case 6:
        BuildPhone(s);
        Emit(host, o_phone);
        break;
    default:
        break;
    }
    }
    BuildWardrobe(s);
    Emit(host, o_ward);
    BuildPmo(s); // after the shop and the Wardrobe: either one wins over it
    Emit(host, o_pmo);
    Out drive;
    DrivePhone(s, drive);
    Emit(host, drive);
}

/// One kept flag came in. Slots: 1 the day's island counts, 2 to 17 the calendar, 18-353 the notebook, 354 the ribbon,
/// 355-362 the turnip book, 363 "a save was ever read", 364 the best sale (the same numbers as in keptflags.py and the
/// patches).
int Publisher::KeptIn(int slot, int64_t v) {
    if (slot == sold_best::Slot) // the last one: the best sale ever (pop12)
        return sold_best.Load(v);
    if (slot == seen::Slot) { // a save was ever read, then the best sale
        seen.Load(v);
        return sold_best::Slot;
    }
    if (slot == 1) {
        if (!fw_loaded)
            fw.Load(v);
        fw_loaded = true;
    } else if (slot <= cal::Slots + 1) {
        CalAction("cal_load_" + std::to_string(slot - 2), v);
    }
    if (slot == ribbon::Slot) { // the ribbon's colour, then the turnip book
        rib.Load(v);
        return turnips::Book::FirstSlot;
    }
    if (slot >= turnips::Book::FirstSlot) { // the turnip book (355-362), then "a save was ever read" (363)
        const int next = book.Load(slot, v);
        return next == 0 ? seen::Slot : next;
    }
    int next = 0;
    if (slot > cal::Slots + 1) // the notebook: 18 and on (keptflags.py NB)
        next = note.LoadIn(slot, v);
    else
        next = slot <= cal::Slots ? slot + 1 : note.Begin();
    return next == 0 ? ribbon::Slot : next;
}

/// The ribbon: its picture for the pick and the island name, the name's ink, the sheet, and the number to keep.
void Publisher::PublishRibbonPick(Out& o) {
    // the colour Home's ribbon (PublishRibbon, published with the map) is drawn in
    const ribbon::Look look = ribbon::LookOf(services.romfs, rib.pick);
    ribbon::SetColour(look.sampled ? look.body : ribbon::NoColour, look.cream);
    o.I("rib.k", rib.pick);
    o.I("rib.open", rib.open ? 1 : 0);
    o.I("rib.seq", rib.seq);
    o.I("rib.wait", !rib.loaded);
    o.I("rib.mem", rib.loaded ? rib.pick : 0);
    // motion: the sheet's CmnDialog_In and the press dip, driven from here (the manifest has no keyframes)
    const uint64_t now = live::NowMs();
    if (rib.open && !rib.seen_open)
        rib.open_ms = rib.dip_ms = now;
    if (rib.seq != rib.seen_seq)
        rib.dip_ms = now;
    rib.seen_open = rib.open;
    rib.seen_seq = rib.seq;
    const uint64_t age = rib.open ? now - rib.open_ms : 0;
    o.I("rib.show", rib.open && ribbon::SheetShown(age));
    o.I("rib.sc", rib.open ? ribbon::SheetScale(age) : 1000);
    o.I("rib.dip", rib.dip_ms ? ribbon::Dip(now - rib.dip_ms) : 1000);
}

bool Publisher::Action(const char* action, int64_t a) {
    const std::string_view n{action};
    int v = static_cast<int>(std::clamp<int64_t>(a, -1, 100000));
    if (n.substr(0, 4) == "cal_")
        return CalAction(n, a);
    if (n.substr(0, 5) == "coll_" || n.substr(0, 4) == "art_")
        return CollAction(n, v);
    if (n == "ward_open") { // the Pages chooser's Wardrobe tile: the page opens without the game's wardrobe
        ward_chooser = true;
        ward_dismissed = false;
        ++ui_nav; // closes the chooser, as every page change
        return true;
    }
    if (n.substr(0, 5) == "note_")
        return NoteAction(n, v);
    if (n.substr(0, 4) == "rib_") // the ribbon's colour sheet
        return rib.Action(n, a);
    if (n.substr(0, 3) == "kf_") // the kept flags, once after the start
        return kept.Action(n, a, [this](int slot, int64_t value) { return KeptIn(slot, value); });
    if (n == "shop_show") { // Map: the board beside it turns, 0 residents, 1 shops
        map_shops = v == 1;
        return true;
    }
    if (n == "diag_tap" || n == "diag_off")
        return DiagAction(n);
    if (n == "ev_open" || n == "ev_open_slot") { // a Today chip opens its speaker's card, by event or by place
        const auto it = std::find(ev_live_list.begin(), ev_live_list.end(), v);
        const int64_t i = n == "ev_open" ? it - ev_live_list.begin() : v;
        if (i < 0 || i >= static_cast<int64_t>(ev_live_who.size()) || ev_live_who[i].empty())
            return false;
        talk.Tap(ev_live_who[i], live::NowMs());
        return true;
    }
    if (n == "pr_f") { // motion12a: a flag tap through the press stamp; the package's enforce rule writes it
        const acnh::press::Flag f = acnh::press::FlagArg(a);
        if (f.nav && ui_nav == 0)
            return false; // the flag action's enabled_bind ui.nav
        press_go = f.group + 1;
        press_v = f.value;
        return true;
    }
    if (n == "v5_clock") { // v5 Home's Clock: its press first (the publish opens the Calendar after the dip)
        if (cal_today == 0)
            return false;
        clock_press_ms = live::NowMs();
        return true;
    }
    if (n == "ev_close") { // a tap beside the card: closed until the next talk
        talk.Dismiss();
        if (!house_who.empty())
            house_closed = house_who; // the house card's Island button: away until the house is left
        return true;
    }
    if (n == "ui_open" && talk.Shown())
        talk.Dismiss(); // so does a tab
    if (n == "ui_open" && pmo_shown) {
        pmo_dismissed = true; // the Pockets moment's Island button: Home until the pockets close
        pmo_shown = false;
    }
    if (n == "ui_open")
        ward_chooser = false; // any page change ends a Wardrobe opened from the Pages chooser
    if (n == "ui_open" && ward_shown) {
        ward_dismissed = true; // the Wardrobe's Island button: Home until the pockets close
        ward_shown = false;
    }
    if (n == "ui_open") {
        const bool snap = v >= 21 && v <= 26; // 21 + page: from a sub page's tab row, no slide
        if (snap)
            v -= 20;
        if (v < 1 || v > 6)
            return false;
        tab_slide = !snap && coll_open == 0 && (page == 1 || page == 2 || page == 5) &&
                    (v == 1 || v == 2 || v == 5);
        // motion12 S2: the page left on a return to Home, so ui.pg can shrink it into its tile (Critterpedia,
        // DIY, Pockets, Art, Flowers) as the game's menus close into what opened them
        ui_from = v != 5 || v == page ? 0 : (page == 3 || page == 4) ? page : page == 2 ? (coll_open ? coll_tab : 2) : 0;
        ui_from_ms = live::NowMs();
        ++ui_nav;
        ui_back = ui_from ? ui_nav : 0; // every such return, one rule (manifest v5.pg)
        cal_view.open = cal_view.closed = cal_view.sheet = false;
        coll_open = 0;
        coll_home = false;
        coll_closed = false;
        if (note_open)
            note_page.Close(note);
        note_open = note_closed = false;
        if (v != page) { // a page opens on its first entry, as the game's menus do
            if (v == 2)
                bag_sel = -2; // owner 11:00 PM Nov 30: Pockets opens on its first item (-2 = pick at publish)
            if (v == 3) { // A4: kind and filter reset too, as the game's Critterpedia opens
                crit_kind = 0;
                crit_quiet = true; // the page fade is the only motion
                crit_filter = 0;
                crit_sel = 0;
                ++crit_list;
            }
            if (v == 4)
                diy_sel = 0;
        }
        page = v;
        return true;
    }
    if (n ==
        "res_sel") // still declared by the package; the resident pick is the runtime's @sel:res
        return true;
    if (n == "catch_close") { // the catch card's close (and a tap beside it)
        catch_k = -1;
        return true;
    }
    if (n == "cpedia_close") { // the cpedia moment's Island button: closed until the prop is cleared
        cpedia_dismissed = true;
        return Action("ui_open", 25);
    }
    if (n == "abd_close") { // the ABD moment's Island button: closed until the player leaves
        abd_dismissed = true;
        o_abd.key = ~uint64_t{0};
        return Action("ui_open", 25);
    }
    if (n == "s2_close") { // the shops 2 Island button: closed until the talk ends
        s2_dismissed = true;
        o_s2.key = ~uint64_t{0};
        return Action("ui_open", 25);
    }
    if (n == "shop_close") { // the moment's Island button: closed until the player leaves the shop
        shop_dismissed = true;
        o_shop.key = ~uint64_t{0};
        return Action("ui_open", 25); // and Home, as every page's Island button (v5.home)
    }
    if (n == "sold_close") { // the sale sheet's close disc: the shop page again
        sold_on = false;
        return true;
    }
    if (n == "tailor_close") { // the Able Sisters Island button: closed until the player leaves
        tailor_dismissed = true;
        return Action("ui_open", 25);
    }
    if (n == "pg2_close") { // a progress2 screen's Island button: closed until the screen changes
        pg2_dismissed = true;
        o_pg2.key = ~uint64_t{0};
        return Action("ui_open", 25);
    }
    if (n == "m2_close") { // a home2set moment's Island button: closed until the moment changes
        m2_dismissed = true;
        o_m2.key = ~uint64_t{0};
        return Action("ui_open", 25);
    }
    if (n == "bag_sel") { // r9 (owner): an item tap selects it; -1 (a tap on anything else) = none
        bag_sel = v < 0 ? -1 : v;
        return true;
    }
    if (n == "crit_kind" || n == "crit_kind_step") {
        crit_kind = n == "crit_kind" ? std::clamp(v, 0, 2) : (crit_kind + 3 + (v < 0 ? -1 : 1)) % 3;
        crit_sel = 0;
        crit_card = -1;
        ++crit_list;
        return true;
    }
    if (n == "crit_filter") {
        // a tap on the filter that is on turns it off
        crit_filter = v == crit_filter ? 0 : std::clamp(v, 0, 2);
        crit_sel = 0;
        ++crit_list;
        return true;
    }
    if (n == "flow_sel") {
        flow_sp = std::clamp(v, 0, 7);
        return true;
    }
    if (n == "crit_card") { // v5 critter card (mocks/p3/critter-card.png): a row's card, -1 shuts it
        // another card: the picture and its shadow's tile spring up, the picture drops 24 into place
        // (PublishCritSlide's crit.pop / crit.pop.tile / crit.hand.y, read by the card)
        const int card = std::clamp(v, -1, 6);
        if (card >= 0 && card != crit_card) {
            crit_pop_ms = live::NowMs();
            crit_hand_dx = 0;
            crit_hand_dy = -24;
        }
        crit_card = card;
        return true;
    }
    if (n == "crit_sel") {
        crit_sel = std::max(v, 0);
        return true;
    }
    if (n == "diy_cat" || n == "diy_cat_step") {
        const int count = std::max<int>(1, static_cast<int>(diy_cats.size()));
        diy_cat = n == "diy_cat" ? std::clamp(v, 0, count - 1)
                                 : (diy_cat + count + (v < 0 ? -1 : 1)) % count;
        diy_sel = 0;
        ++diy_list;
        return true;
    }
    if (n == "diy_filter") {
        if (std::clamp(v, 0, 3) != diy_filter)
            diy_flt_ms = live::NowMs(); // motion12c: the recipe card's content dips and fades back (diy.flt.on)
        diy_filter = std::clamp(v, 0, 3);
        diy_sel = 0;
        ++diy_list;
        return true;
    }
    if (n == "diy_sel") {
        diy_sel = std::max(v, 0);
        return true;
    }
    if (n == "phone_pg") { // the pager: 0 companion apps / 1-2 game apps, the slide window starts now
        const int pg = std::clamp(v, 0, 2);
        if (pg != phone_pg) {
            phone_pg = pg;
            phone_pg_ms = live::NowMs();
        }
        return true;
    }
    if (n == "phone_open") {
        // a tap on the page sliding in, during its slide: not taken (the button is still moving)
        if (phone_pg_ms && live::NowMs() - phone_pg_ms < PhoneSlideMs)
            return false;
        if (!phone_available || pdrv_target >= 0 || v < 0 || v >= static_cast<int>(apps.size()))
            return false;
        pdrv_target = apps[v];
        pdrv_pressed_a = false;
        pdrv_settle = pdrv_waiting = pdrv_steps = 0;
        pdrv_home_ms = pdrv_press_ms = 0;
        pdrv_last_dpad = false;
        pdrv_seen.clear();
        pdrv_start_ms = live::NowMs();
        return true;
    }
    return false;
}

bool Publisher::PressQueue(std::string_view action, int64_t argument, bool& ok) {
    if (!acnh::press::PageChange(action, argument))
        return false;
    if (action == "pr_f" && acnh::press::FlagArg(argument).nav && ui_nav == 0) {
        ok = false; // refused now, as the flag action would be
        return true;
    }
    press_run = std::string{action};
    press_arg = argument;
    press_key = acnh::press::Key(action, argument);
    press_ms = live::NowMs();
    ok = true;
    return true;
}

void Publisher::PressStamp(std::string_view action, int64_t argument) {
    if (!press_run.empty())
        return; // a page change is waiting for its dip: it keeps the stamp
    press_key = acnh::press::Key(action, argument);
    press_ms = live::NowMs();
}

} // namespace acnh
