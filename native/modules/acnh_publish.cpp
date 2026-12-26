// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: joins from the game's own data: villager label = NmlNpcRaceParam row[species].Label + variant "%02d" (LEAD); item count = FreeParam low u16 + 1 for stackables; critter lists from Pack/StaticParam.pack Param/Item/PictureBook/Item{Insect,Fish,Seafood}BookData.byml (main 0x1959be0, cell i of kind k = list[i], 0x2e46668); resident order = valid villagers by slot, stable sort by Animal.BirthDate (0x255eba0); recipe category = ItemParam.ItemUICategory of the result (LEAD); a resident's house = StructureList uid 9 + slot (NHSE LEAD)

#include "acnh_fortune.h"
#include "acnh_publish.h"
#include "acnh_config.h"
#include "acnh_publish_detail.h"
#include "acnh_miles_pill.h"
#include "acnh_on_hand.h"
#include "acnh_stack_key.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <set>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_cover.h"
#include "acnh_critters.h"
#include "acnh_facts.h"
#include "acnh_held.h"
#include "acnh_lang.h"
#include "acnh_lang_grammar.h"
#include "acnh_map.h"
#include "acnh_msbt.h"
#include "acnh_romfs.h"
#include "acnh_help.h"
#include "acnh_todo.h"
#include "core/mods/modules/dsmod_module_sdk.h"

namespace acnh {
using namespace pub;
namespace {

struct TxtDef {
    const char* key;
    const char* path;
    const char* label;
    const char* english;
    bool width = false;
    bool sentence = false;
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
    {"diy.chip.0", "String/STR_CategoryName", "3101", "All", true}, // WHY: 3101 is すべて; 2001 means "everyone"
    {"diy.chip.1", "String/STR_CategoryName", "0902", "Craftable", true},
    {"diy.chip.2", "String/STR_CategoryName", "0903", "Favorites", true},
    {"diy.chip.3", "String/STR_CategoryName", "0904", "Not Crafted Yet", true},
    {"hemi.0", "LayoutMsg/DreamIslandName", "0030", "Northern Hemisphere"},
    {"hemi.1", "LayoutMsg/DreamIslandName", "0031", "Southern Hemisphere"},
    {"map.residents", "LayoutMsg/MenuMapFull", "0401", "Residents", true},
    // WHY: the game has no "Reset" word in its UI texts, so the map reset pill uses KeyGuide 0102 "Back"
    {"map.reset", "LayoutMsg/KeyGuide", "0102", "Back", true},
    {"tab.bag", "String/STR_Common", "958", "Pockets", true},
    {"tab.critters", "LayoutMsg/MenuDevice", "0005", "Critterpedia", true},
    {"tab.diy", "String/STR_Common", "999", "DIY", true},
    {"tab.map", "LayoutMsg/MenuDevice", "0006", "Map", true},
    {"tab.phone", "String/STR_Common", "900", "NookPhone", true},
    {"theme.title", "String/STR_CategoryName", "0021", "Wallpaper"},
    {"today.nmp", "LayoutMsg/MenuPointTopBar", "0001", "Nook Miles+", true},
    {"chk.boc", "String/Npc/STR_SNpcName", "boc", "Daisy Mae", true},
    {"chk.skk", "String/Npc/STR_SNpcName", "skk", "Kicks", true},
};

// WHY: the game has no known message label for these words in EN / DE; other languages take the game word at path/label when its width at 20 px is at most cap (the pipeline's patch_r1221fu11.py CAP), else the English word
struct OwnWord {
    const char* key;
    const char* en;
    const char* de;
    const char* path = nullptr;
    const char* label = nullptr;
    int cap = 0;
};

std::string HalfWidthAscii(const std::string& t) {
    std::string out;
    for (size_t i = 0; i < t.size(); ++i) {
        const auto b = [&](size_t k) { return static_cast<unsigned char>(t[k]); };
        if (b(i) == 0xEF && i + 2 < t.size()) {
            const uint32_t cp = 0xF000u | ((b(i + 1) & 0x3Fu) << 6) | (b(i + 2) & 0x3Fu);
            if (cp >= 0xFF01 && cp <= 0xFF5E) {
                out += static_cast<char>(cp - 0xFEE0);
                i += 2;
                continue;
            }
        }
        out += t[i];
    }
    return out;
}
// WHY: hand words for JA / FR sit in their own table: the pipeline (render.py load_txt, patch_v5chrome14 words_table) reads every {"key", "a", "b"} row as English and German
struct JaFrWord {
    const char* key;
    struct {
        const char* ja;
        const char* fr;
    } w;
};
const JaFrWord OwnJaFr[] = {
    {"chk.entry", {"やること", "Tâches"}},
    {"v5.pages", {"ページ", "Pages"}},
    {"chk.balloon", {"ふうせん", "Ballon"}},
    {"chk.bottle", {"ボトル", "Flacon"}},
    {"cal.title", {"カレンダー", "Calendrier"}},
    {"cal.island", {"島", "Île"}},
    {"cal.marks", {"マークの意味", "Légende"}},
    {"cal.once", {"一度だけ", "Une fois"}},
    {"cal.back", {"もどる", "Retour"}},
    {"cal.ok", {"追加", "Ajouter"}},
    {"cal.add", {"リマインダーを追加", "Ajouter un rappel"}},
    {"cal.when", {"いつ", "Quand"}},
    {"cal.week", {"まいしゅう", "Chaque semaine"}},
    {"cal.mon", {"まいつき", "Chaque mois"}},
    {"cal.yearly", {"まいとし", "Chaque année"}},
    {"cal.repeat", {"くりかえし", "Répéter"}},
    {"cal.full", {"16件すべて使用中", "Les 16 rappels sont utilisés"}},
    {"cal.out", {"16件すべて使用中です。\nもどって、消したいものを長おししてください。", "Les 16 rappels sont utilisés.\nReviens et maintiens-en un pour l'effacer."}},
    {"cal.list", {"リマインダー", "Rappels"}},
    {"cal.more", {"ほかにも追加", "En ajouter"}},
    {"cal.hold", {"リマインダーを長おしすると消えます", "Maintenir un rappel pour l'effacer"}},
    {"cal.all", {"くりかえしは、すべての日から消えます", "Un rappel répété s'efface de tous les jours"}},
    {"cal.none", {"この日のリマインダーはありません", "Aucun rappel ce jour-là"}},
    {"cal.gone", {"消しました", "Effacé"}},
    {"cal.undo", {"もどす", "Annuler"}},
    {"cal.day", {"日を長おしするとリマインダー", "Maintenir un jour pour ses rappels"}},
};

const OwnWord Own[] = {
    {"bag.wallet", "Bells", "Sternis"},
    {"bag.savings", "Savings", "Erspartes"},
    {"bag.sell", "Sell price", "Verkaufspreis"},
    {"bag.museum", "Museum", "Museum"},
    {"bag.choose", "Choose an item", "Wähle einen Gegenstand"},
    {"bag.recipe", "DIY recipe", "DIY-Anleitung"},
    {"bag.storage", "Storage", "Lager"},
    {"bag.turnip", "Turnips today", "Rüben heute"},
    {"today.new", "New", "Neu"},
    {"today.leaving", "Leaving", "Bald weg"},
    {"today.word", "Today", "Heute"},
    {"theme.panels", "Panels", "Felder"},
    {"theme.hint", "Hold a tab to change", "Tab halten zum Wechseln"},
    {"map.filters", "Show on the map", "Auf der Karte zeigen"},
    {"map.fres", "Outdoors", "Draußen"},
    {"map.fhome", "At home", "Zu Hause"},
    {"map.fvis", "Visitors", "Besucher"},
    {"chk.entry", "Checklist", "Checkliste"},
    {"chk.title", "Daily checklist", "Checkliste"},
    {"chk.resets", "New day at 5:00 AM", "Neuer Tag um 5 Uhr"},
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
    {"look.wp", "Wrapping paper", "Geschenkpapier"},
    {"flow.sp.0", "Roses", "Rosen"},
    {"flow.sp.1", "Tulips", "Tulpen"},
    {"flow.sp.2", "Pansies", "Stiefmütterchen"},
    {"flow.sp.3", "Cosmos", "Kosmeen"},
    {"flow.sp.4", "Lilies", "Lilien"},
    {"flow.sp.5", "Hyacinths", "Hyazinthen"},
    {"flow.sp.6", "Windflowers", "Anemonen"},
    {"flow.sp.7", "Mums", "Chrysanthemen"},
    {"flow.island", "On your island", "Auf deiner Insel"},
    {"flow.v5.t", "Flowers", "Blumen"},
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
    {"chk.todo", "Your to-dos", "Deine Aufgaben"},
    {"chk.done1", "All done for today!", "Alles erledigt!"},
    {"chk.done2", "See you at 5:00 AM.", "Bis morgen um 5:00 Uhr."},
    {"chk.none", "Nothing on your list yet", "Noch nichts auf der Liste"},
    {"chk.donelbl", "done", "erledigt"},
    {"chk.nores", "No residents yet", "Noch keine Bewohner"},
    {"chk.nodrop", "Nobody today", "Heute niemand"},
    {"chk.every2", "Every day - Hold to remove", "Jeden Tag - Halten zum Löschen"},
    {"chk.once2", "Once - Hold to remove", "Einmal - Halten zum Löschen"},
    {"catch.new", "New!", "Neu!"},
    {"mz.title", "Mystery tour", "Inselausflug"},
    {"chk.back", "Back", "Zurück"},
    {"v5.island", "Island", "Insel"},
    {"v5.pages", "Pages", "Seiten"},
    {"v5.daily", "Daily", "Täglich"},
    {"v5.around", "Around the island", "Auf der Insel"},
    {"v5.mrock", "Money rock", "Geldstein"},
    {"v5.tdrop", "Tree drops", "Von Bäumen"},
    {"v5.res", "Residents", "Bewohner"},
    {"v5.notes", "To-dos & notes", "Aufgaben & Notizen"},
    {"v5.cal", "Calendar", "Kalender"},
    {"v5.todo", "To-dos", "Aufgaben"},
    {"v5.turn", "Turnips", "Rüben"},
    {"v5.crit", "Critterpedia", "Tierlexikon"},
    {"v5.coll", "Art and Flowers", "Kunst und Blumen"},
    {"v5.diy", "DIY", "Heimwerken"},
    {"v5.diy.t", "DIY recipes", "Bastelanleitungen"},
    {"v5.bag", "Pockets", "Taschen"},
    {"v5.look", "Look", "Aussehen"},
    {"v5.ward", "Wardrobe", "Kleiderschrank"},
    {"v5.fwant", "Wanted now", "Gesucht"},
    {"v5.later", "Later today", "Heute noch"},
    {"v5.nwant", "Bugs out now", "Insekten jetzt"},
    {"v5.dwant", "Sea creatures", "Meerestiere"},
    {"v5.tdig", "Dig today", "Heute graben"},
    {"v5.trocks", "Hit rocks", "Steine schlagen"},
    {"v5.ttrees", "Shake trees", "Schütteln"},
    {"v5.twater", "Water flowers", "Blumen gießen"},
    {"v5.fnone", "Every fish out now is donated", "Alle Fische, die jetzt da sind, sind gespendet"},
    {"v5.fpk", "In pockets, not donated", "Ungespendet in der Tasche"},
    {"v5.fpk0", "Nothing to donate", "Nichts zu spenden"},
    {"v5.mom.also", "Also today", "Auch heute"},
    {"v5.mom.vfor", "For you today", "Heute für dich"},
    {"v5.mom.vnone", "No visitors today", "Heute kein Besuch"},
    {"v5.mom.mpk", "Donate now", "Jetzt spenden"},
    {"v5.mom.mout", "Out now, not donated", "Jetzt da, fehlt noch"},
    {"v5.mom.mfos", "Fossils to finish", "Offene Fossilien"},
    {"v5.mom.mrare", "Rare, not caught", "Selten, nicht gefangen"},
    {"v5.mom.mpk0", "Nothing in your pockets the museum lacks", "Nichts in der Tasche, das dem Museum fehlt"},
    {"v5.mom.mfos0", "No fossil half done", "Kein Fossil halb fertig"},
    {"v5.mom.mrare0", "Nothing rare out now", "Gerade nichts Seltenes da"},
    {"v5.mom.zworth", "Never caught, out now", "Nie gefangen, jetzt unterwegs"},
    {"v5.mom.zbug", "Bugs", "Insekten"},
    {"v5.mom.zfish", "Fish", "Fische"},
    {"v5.mom.zsea", "Sea creatures", "Meerestiere"},
    {"v5.mom.z0", "Nothing here you have not caught", "Hier nichts, was du nicht schon hast"},
    {"v5.mom.zlast", "Going home", "Heimreise"},
    {"v5.mom.zpk", "Your pockets", "Deine Taschen"},
    {"v5.mom.zhome", "Talk to him at the dock to go home", "Sprich am Steg mit ihm, um heimzukehren"},
    {"map.shops", "Shops", "Läden"},
    {"crit.todo", "Not Caught", "Nicht gefangen"},
    {"crit.v5.here", "Here now", "Gerade da"},
    {"crit.v5.later", "Coming up", "Demnächst"},
    {"diy.v5.recipe", "Recipe", "Rezept"},
    {"diy.v5.know", "In your recipe book", "In deinem Rezeptbuch"},
    {"diy.v5.mats", "Materials", "Material"},
    {"diy.v5.key", "The marks on the cards", "Die Zeichen auf den Karten"},
    {"diy.v5.k.can", "Can make now", "Jetzt machbar"},
    {"diy.v5.k.made", "Made before", "Schon gemacht"},
    {"diy.v5.k.custom", "Can customize", "Anpassbar"},
    {"diy.v5.k.pocket", "All in pockets", "Alles in Taschen"},
    {"diy.v5.k.stor", "Needs storage", "Braucht Lager"},
    {"diy.v5.k.fav", "Favorite", "Favorit"},
    {"art.v5.rf", "Real or fake", "Echt oder gefälscht"},
    {"art.v5.note", "in color: donated · gray: still missing", "farbig: gespendet · grau: fehlt noch"},
    {"art.v5.k.done", "Donated", "Gespendet"},
    {"art.v5.k.own", "You own", "Hast du"},
    {"art.v5.real", "Real", "Echt"},
    {"art.v5.fake", "Fake", "Fälschung"},
    {"chk.drop", "Drop by", "Besuchen"},
    {"chk.fos", "Fossils", "Fossilien"},
    {"chk.nest", "Wasp nests", "Wespennester"},
    {"chk.tree", "Bell tree", "Geldbaum"},
    {"chk.gyro", "Gyroid", "Gyroid"},
    {"chk.furn", "Furniture", "Möbel"},
    {"chk.react", "Reaction", "Reaktion", "String/STR_Common", "957", 130},
    {"chk.stop", "Nook Stop", "Nook Stop"},
    {"chk.bottle", "Bottle", "Flasche"},
    {"chk.rock", "Rocks", "Steine"},
    {"chk.money", "Money", "Geld"},
    {"chk.diy", "DIY", "Rezept", "String/STR_Common", "999", 101},
    {"chk.balloon", "Balloon", "Ballon"},
    {"chk.am", "AM", "Vorm."},
    {"chk.pm", "PM", "Nachm."},
    {"chk.pick", "Tap one to add it", "Zum Hinzufügen tippen"},
    {"chk.add", "Add a to-do", "Aufgabe hinzufügen"},
    {"chk.plus", "+ Add a to-do", "+ Neue Aufgabe"},
    {"chk.new", "Add a to-do", "Neue Aufgabe"},
    {"chk.ok", "Add", "Hinzufügen"},
    {"chk.icon", "Pick one", "Auswählen"},
    {"chk.repeat", "How often", "Wie oft"},
    {"chk.every", "Every day", "Jeden Tag"},
    {"chk.once", "Once", "Einmal"},
    {"cal.title", "Calendar", "Kalender"},
    {"cal.island", "Island", "Insel"},
    {"cal.marks", "Marks", "Symbole"},
    {"nd.title", "New day", "Neuer Tag"},
    {"cal.once", "Once", "Einmal"},
    {"cal.back", "Back", "Zurück"},
    {"cal.ok", "Add", "Hinzufügen"},
    {"cal.add", "Add a reminder", "Erinnerung hinzufügen"},
    {"cal.when", "When", "Wann"},
    {"cal.week", "Every week", "Jede Woche"},
    {"cal.mon", "Every month", "Jeden Monat"},
    {"cal.yearly", "Every year", "Jedes Jahr"},
    {"cal.repeat", "Repeat", "Wiederholen"},
    {"chk.week", "Every week", "Jede Woche"},
    {"cal.full", "All 16 reminders are in use", "Alle 16 Erinnerungen sind belegt"},
    {"cal.out", "All 16 reminders are in use.\nGo back and hold one to remove it.", "Alle 16 Erinnerungen sind belegt.\nGeh zurück und halte eine, um sie zu löschen."},
    {"cal.list", "Reminders", "Erinnerungen"},
    {"cal.more", "Add another", "Noch eine"},
    {"cal.hold", "Hold a reminder to remove it", "Erinnerung gedrückt halten zum Löschen"},
    {"cal.all", "Repeating reminders are removed from every day", "Wiederholte Erinnerungen verschwinden an jedem Tag"},
    {"cal.none", "No reminders left on this day", "Keine Erinnerungen an diesem Tag"},
    {"cal.gone", "Removed", "Gelöscht"},
    {"cal.undo", "Undo", "Rückgängig"},
    {"cal.day", "Hold a day\nfor its reminders", "Für Erinnerungen\nTag gedrückt halten"},
    {"chk.hold", "Hold a to-do to remove it", "Aufgabe gedrückt halten zum Löschen"},
    {"chk.full", "All 3 to-dos are in use.\nGo back and hold one to remove it.", "Alle 3 Aufgaben sind belegt.\nGeh zurück und halte eine, um sie zu löschen."},
    {"chk.td.1", "Breed flowers", "Blumenzucht"},
    {"chk.td.2", "Decorate", "Einrichten"},
    {"chk.td.3", "Buy a rug", "Teppich kaufen"},
    {"chk.td.4", "Shooting stars", "Sterne gucken"},
    {"chk.td.5", "Rare fish", "Seltene Fische"},
    {"chk.td.6", "Plant and dig", "Gartenarbeit"},
    {"chk.td.7", "Plant a tree", "Baum pflanzen"},
    {"chk.td.8", "Gold roses", "Goldrosen"},
    {"chk.td.9", "Island trip", "Inselausflug"},
    {"chk.td.10", "Buy tickets", "Tickets kaufen"},
    {"chk.td.11", "Send a gift", "Verschenken"},
    {"chk.td.12", "Craft a DIY", "DIY basteln"},
    {"td.today", "Today", "Heute"},
    {"td.plus", "+ Add a to-do", "+ Neue Aufgabe"},
    {"td.none", "No to-dos yet", "Noch keine Aufgaben"},
    {"td.notes", "Notes", "Notizen"},
    {"td.write", "tap to write", "Hier schreiben"},
    {"td.nonotes", "No notes yet", "Noch keine Notizen"},
    {"td.cancel", "Cancel", "Zurück"},
    {"td.save", "Save", "OK"},
};

struct HelpWord {
    const char* key;
    const char* en;
    const char* de;
};
constexpr HelpWord HelpWords[] = {
    {"leave", "The red date is the last day this critter is here. After that it stays away for some months. Tap the critter to see all its months.",
     "Das rote Datum ist der letzte Tag, an dem dieses Tier hier ist. Danach bleibt es einige Monate weg. Tippe das Tier an und du siehst alle seine Monate."},
    {"crit", "These are the critters you have never caught. \"Here now\" are out at this hour. \"Coming up\" says when the others come, the soonest first. Tap one to see where and when to find it.",
     "Das sind die Tiere, die du noch nie gefangen hast. „Gerade da“ sind jetzt unterwegs. „Demnächst“ sagt, wann die anderen kommen, das nächste zuerst. Tippe eins an, um zu sehen, wo und wann es da ist."},
    {"art", "Redd sells real works and fakes. The museum takes only real ones. Tap a work, then read \"Real\" and \"Fake\" to learn what to look for. Compare that with the work in Redd's shop before you buy it.",
     "Reiner verkauft echte Werke und Fälschungen. Das Museum nimmt nur echte. Tippe ein Werk an und lies bei „Echt“ und „Fälschung“, worauf du achten musst. Vergleiche das mit dem Werk in Reiners Laden, bevor du es kaufst."},
    {"flow", "Plant the two flowers side by side and water them. \"1 in 4\" beside a pair means: about one of four new flowers gets that color. This is for flowers from seed bags. Flowers that grew on your island can give other colors.",
     "Pflanze die beiden Blumen nebeneinander und gieße sie. „1 von 4“ neben einem Paar heißt: Etwa eine von vier neuen Blumen bekommt diese Farbe. Das gilt für Blumen aus der Samentüte. Blumen, die auf deiner Insel gewachsen sind, können andere Farben geben."},
    {"diy", "These are the recipes you know. Tap one to see what it needs. \"Can make now\" counts what you carry. When your storage counts too, the recipe says so.",
     "Das sind die Anleitungen, die du kennst. Tippe eine an, um zu sehen, was du dafür brauchst. „Jetzt machbar“ zählt, was du trägst. Wenn auch dein Lager zählt, steht das bei der Anleitung."},
};

const char* const MonthFull[] = {"January",   "February", "March",    "April",
                                 "May",       "June",     "July",     "August",
                                 "September", "October",  "November", "December"};

}

Publisher::Publisher(const Services& s) : services{s}, widths{s.romfs, s.fonts} {
    o_pin.over_page = o_npc.over_page = o_nx.over_page = o_sold.over_page = o_rv.over_page = true;
}
Publisher::~Publisher() = default;

live::Need Publisher::WhatToRead() const {
    return page_read::Wanted(craft_pg.Shown() ? 4 : page, Prewarming() || pg2_scr > 0 || HomeUnder());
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
    std::u16string run; // WHY: MSBT text between tags is converted whole: surrogate pairs
    char lab[8];
    for (size_t i = 0; i < raw->size();) {
        const char16_t c = (*raw)[i];
        if ((c == 0x0E && i + 3 < raw->size()) || c == 0x0F) {
            out += Utf16ToUtf8(run);
            run.clear();
        }
        if (c == 0x0E && i + 3 < raw->size()) {
            // WHY: MSBT tag: group, type, argument size in bytes, arguments (padded to whole units)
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
        if (c == 0x0F) { // WHY: MSBT closing tag 0x0F: group, type
            i += 3;
            continue;
        }
        run += c;
        ++i;
    }
    return out + Utf16ToUtf8(run);
}

std::string Publisher::Num(int64_t v) const {
    // WHY: the native pocket and Nook Miles screens group thousands with ',' in English, German writes 2.200; other languages' separators are a LEAD
    const char sep = lang >= 0 && LangFolder(static_cast<Lang>(lang)) == "EUde" ? '.' : ',';
    std::string d = std::to_string(v < 0 ? -v : v), out;
    for (size_t i = 0; i < d.size(); ++i) {
        if (i && (d.size() - i) % 3 == 0)
            out += sep;
        out += d[i];
    }
    return v < 0 ? "-" + out : out;
}

static std::string FirstUpper(std::string t) {
    if (!t.empty() && t[0] >= 'a' && t[0] <= 'z')
        t[0] = static_cast<char>(t[0] - 'a' + 'A');
    return t;
}

std::string Publisher::GameCase(const live::LiveSnapshot& s, std::string_view path,
                                std::string_view label, std::string text) {
    // WHY: text writer 0x1aa26d0: tag 50:3 arms a one-shot flag, the next character is binary-searched in the {lower, upper} table; in Dutch an "I" makes a following "j" upper case too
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
    return s.case_table ? t : FirstUpper(std::move(t));
}

int Publisher::FlagUid(std::string_view table, std::string_view name) {
    if (!services.catalog)
        return -1;
    const std::string k = std::string{table} + "/" + std::string{name};
    if (const auto it = flag_uid.find(k); it != flag_uid.end())
        return it->second;
    const Bcsv* t = services.catalog->Table(table);
    if (!t)
        return -1;
    int uid = -1;
    const uint32_t kkey = Bcsv::Key("Key", "string64"), kuid = Bcsv::Key("UniqueID", "u16");
    for (size_t r = 0; r < t->Rows() && uid < 0; ++r)
        if (t->Str(r, kkey) == name)
            uid = static_cast<int>(t->U(r, kuid));
    flag_uid.emplace(k, uid);
    return uid;
}

int Publisher::PlayerFlag(const live::LiveSnapshot& s, std::string_view name) {
    // WHY: Player.EventFlag value: u16 ValueArray[UniqueID] (FlagRead pin)
    if (!s.flags_ok)
        return -1;
    const int uid = FlagUid("EventFlagsPlayerParam", name);
    return uid >= 0 && uid <= 0x7ff ? s.event_flags[uid] : -1;
}

bool Publisher::StorageServes(const live::LiveSnapshot& s) {
    return PlayerFlag(s, "HasLookMyHouseExplain") > 0 && on_hand::StorageHere(s.stage_name, xs.home);
}

uint32_t Publisher::KeyOf(const live::Item& it) const {
    const auto* ci = services.catalog ? services.catalog->FindItem(it.id) : nullptr;
    return StackKey(it.id, it.free, ci ? std::string_view{ci->label} : std::string_view{});
}

const HomeStock& Publisher::Stored(const live::LiveSnapshot& s) {
    if (Catalog* cat = services.catalog)
        home_stock.Update(s.chest, Mix(s.chest_hash, cat->Items().size()), [&](const live::Item& it) {
            return std::pair{KeyOf(it), pub::StackCount(*cat, it)};
        });
    return home_stock;
}

int Publisher::StoredCount(const live::LiveSnapshot& s, uint32_t key) {
    return Stored(s).Of(key);
}

int64_t Publisher::Cash(const live::LiveSnapshot& s) const {
    Catalog* cat = services.catalog;
    return on_hand::Cash(s.wallet, s.pockets, cat && s.pockets_ok ? s.pocket_slots : 0, [&](uint16_t id) -> int64_t {
        const auto* ci = cat->FindItem(id);
        return ci && ci->kind == Crc32("Money") && ci->price > 0 ? ci->price : 0;
    });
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

std::vector<int> Publisher::WeatherDay() const {
    return weather_day;
}

uint64_t Publisher::WeatherKey() const {
    return weather_key;
}

void Publisher::ReadWeather(const live::LiveSnapshot& s) {
    weather_day.clear();
    weather_key = Mix(0x3ea7, static_cast<uint64_t>(s.weather_today + 2));
    // WHY: GetWeatherType 0x98d8a8: the game day's pattern (offline: the save's TodayWeatherPattern), its mWeatherType at the clock hour; on a snow day (SeasonCalendar Snow >= 1, 0x98ae20) rain -> snow, heavy rain -> heavy snow
    if (!services.catalog || !s.clock_ok || s.weather_today < 0)
        return;
    auto hours = services.catalog->WeatherHours(s.weather_today);
    if (hours.size() != 24)
        return;
    const bool snow = SeasonColumn(s, "Snow") >= 1;
    for (int& t : hours) {
        t = facts::Fallen(t, snow);
        weather_key = Mix(weather_key, static_cast<uint64_t>(t + 2));
    }
    weather_day = std::move(hours);
}

void Publisher::ReadWild(const live::LiveSnapshot& s) {
    wild = {};
    if (!stage::OnTour(s.stage_name))
        return;
    Catalog* cat = services.catalog;
    const auto table = [&](const char* name) { return cat ? cat->Table(name) : nullptr; };
    wild = tourwild::Arrive({table("MysteryTourParam"), table("MysteryTourFishParam"), table("MysteryTourInsectParam"), stage::BoatTour(s.stage_name)}, s.tour_id, s.tour_mo, s.tour_h,
                            stage::NookTour(s.stage_name) && s.clock_ok ? tourwild::Clock{s.mo, s.h} : tourwild::Clock{});
}

std::string Publisher::MonthName(int mo) {
    char lab[8];
    std::snprintf(lab, sizeof lab, "%03d", mo);
    return Msg("String/STR_Month", lab, MonthFull[mo - 1]);
}

std::string Publisher::MonthWord(int mo) {
    static const char* const MoEn[] = {"Jan.", "Feb.", "Mar.", "Apr.", "May", "June",
                                       "July", "Aug.", "Sept.", "Oct.", "Nov.", "Dec."};
    char lab[8];
    std::snprintf(lab, sizeof lab, "%04d", 200 + mo);
    return Msg("LayoutMsg/MenuBookDetail", lab, MoEn[mo - 1]);
}

std::string Publisher::SoonText(int kind, uint16_t item, const critday::Soon& c, const live::LiveSnapshot& s) {
    Catalog& cat = *services.catalog;
    const bool dated = s.personal_ok && s.reg_y && s.reg_m && s.reg_d;
    const int64_t player_days = dated ? std::max<int64_t>(cal::DayOf(s.y, s.mo, s.d) - cal::DayOf(s.reg_y, s.reg_m, s.reg_d), 0) : -1;
    const int ago = critday::LastOut(s.mo, s.d, [&](int mo) { return CritterHours(cat, kind, item, mo, s.hemi); }, [&](int mo) { return cal::MonthDays(mo > s.mo ? s.y - 1 : s.y, mo); });
    return critday::SoonWord(c, CritterMonths(cat, kind, item, s), CritterWeather(cat, kind, item), WeatherDay(), s.h, c.month ? MonthWord(c.month) : std::string{}, critday::HasBeen(ago, player_days),
                             lang == static_cast<int>(Lang::EUde));
}

uint64_t Publisher::WildKey() const {
    return Mix(Mix(Mix(0x3d1a, (wild.tour ? 2u : 0u) | (wild.ok ? 1u : 0u) | (wild.clock ? 4u : 0u) | (wild.open ? 8u : 0u)), static_cast<uint64_t>(wild.id + 1)), static_cast<uint64_t>(wild.mo * 32 + wild.h + 1));
}

// WHY: the weather of a tour island comes from a seed of its own that is not read
std::vector<int> Publisher::WildSky() const {
    return wild.tour ? std::vector<int>{} : WeatherDay();
}

critday::Months Publisher::WildMonths(int kind, uint16_t uid, uint16_t item, const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    if (!wild.tour)
        return CritterMonths(*cat, kind, item, s);
    const Bcsv* t = kind == 0 ? cat->Table("InsectStatusParam") : kind == 1 ? cat->Table("FishStatusParam") : nullptr;
    const int bit = !t ? -1 : kind == 0 ? tourwild::InsectBit(*t, uid) : tourwild::ShadowBit(*t, uid);
    critday::Months m = tourwild::Fixed(wild.ok && tourwild::Allowed(wild.rules, kind, bit) && ((CritterHours(*cat, kind, item, wild.mo, s.hemi) >> wild.h) & 1));
    m.any = kind == 0 && t && wild.ok && wild.rules.nest && tourwild::IsWasp(*t, uid);
    return m;
}

int Publisher::WeatherNow(const live::LiveSnapshot& s) {
    return facts::Read(WeatherDay(), s.h).now;
}

// WHY: gen_manifest's phone_pager anim is 250 ms ease_in_out, plus one runtime tick of publish latency
constexpr uint64_t PhoneSlideMs = 250 + 34;

bool Publisher::RowOn(const Bcsv& t, size_t row, int64_t day, int hemi) const {
    // WHY: the event manager's day test (0x775530): year rule column _805ce6d3 (only StopVer1_9 fails); date = per-year Day<YYYY>/Month<YYYY> when set, else Week<H>/Wday<H> (n-th weekday of Month<H>, -1 when it falls in the next month: 0x9831ac), else Month<H>/Day<H>; a Term event spans MainDays days
    if (t.U(row, 0x805ce6d3) == Crc32("StopVer1_9"))
        return false;
    const char* H = hemi == 1 ? "South" : "North";
    const auto u8 = [&](const std::string& c) {
        const uint32_t k = Bcsv::Key(c, "u8");
        return t.Has(k) ? static_cast<int>(t.U(row, k)) : 0;
    };
    const bool term = t.U(row, 0x70703269) == Crc32("Term");
    const int main_days = u8("MainDays");
    const auto start_of = [&](int y) -> int64_t {
        int m = u8("Month" + std::to_string(y)), d = u8("Day" + std::to_string(y));
        if (m >= 1 && m <= 12 && d >= 1)
            return DaysFromCivil(y, m, d);
        m = u8(std::string{"Month"} + H);
        const int wk = u8(std::string{"Week"} + H), wd = u8(std::string{"Wday"} + H);
        if (m >= 1 && m <= 12 && wk >= 1) {
            const int64_t first = DaysFromCivil(y, m, 1);
            const int wd1 =
                static_cast<int>(((first % 7) + 11) % 7); // WHY: 1970-01-01 was a Thursday (4)
            const int64_t at = first + (wd - wd1 + 7) % 7 + (wk - 1) * 7;
            return CivilFromDays(at).m == m ? at : -1;
        }
        d = u8(std::string{"Day"} + H);
        if (m >= 1 && m <= 12 && d >= 1)
            return DaysFromCivil(y, m, d);
        return -1;
    };
    const Ymd g = CivilFromDays(day);
    for (const int y : {g.y - 1, g.y}) { // WHY: a Term event may start the year before
        const int64_t st = start_of(y);
        if (st < 0)
            continue;
        if (term ? (day >= st && day < st + std::max(main_days, 1)) : day == st)
            return true;
    }
    return false;
}

bool Publisher::EventDay(std::string_view label, int64_t day, int hemi) const {
    const Bcsv* t = services.catalog ? services.catalog->Table("CalendarEventParam") : nullptr;
    if (!t)
        return false;
    const uint32_t klab = Bcsv::Key("LabelLong", "string64");
    for (size_t r = 0; r < t->Rows(); ++r)
        if (t->Str(r, klab) == label && RowOn(*t, r, day, hemi))
            return true;
    return false;
}

facts::Part Publisher::EventPart(std::string_view label, int h, int* until) {
    if (until)
        *until = 5;
    auto at = event_hours.find(std::string{label});
    if (at == event_hours.end()) {
        const Bcsv* t = services.catalog ? services.catalog->Table("CalendarEventParam") : nullptr;
        const uint32_t kb = Bcsv::Key("EventBegin", "u8"), ke = Bcsv::Key("EventEnd", "u8");
        if (!t || !t->Has(kb) || !t->Has(ke))
            return facts::Part::On;
        at = event_hours.emplace(label, std::pair{-1, -1}).first;
        const uint32_t klab = Bcsv::Key("LabelLong", "string64");
        for (size_t r = 0; r < t->Rows() && at->second.first < 0; ++r)
            if (t->Str(r, klab) == label)
                at->second = {static_cast<int>(t->U(r, kb)) % 24, static_cast<int>(t->U(r, ke)) % 24};
    }
    const auto [begin, end] = at->second;
    if (begin < 0)
        return facts::Part::On;
    if (until)
        *until = end;
    return facts::PartOf(begin, end, h);
}

bool Publisher::EventOn(const live::LiveSnapshot& s, std::string_view label, bool with_ready) {
    // WHY: Ready (0x77a8f0): the event day is 1..ReadyDays days after the game day
    if (!services.catalog || !s.clock_ok)
        return false;
    const Bcsv* t = services.catalog->Table("CalendarEventParam");
    if (!t)
        return false;
    const int64_t today = GameDay(s);
    if (EventDay(label, today, s.hemi))
        return true;
    if (!with_ready)
        return false;
    const uint32_t klab = Bcsv::Key("LabelLong", "string64"), kready = Bcsv::Key("ReadyDays", "u8");
    if (!t->Has(kready))
        return false;
    for (size_t r = 0; r < t->Rows(); ++r) {
        if (t->Str(r, klab) != label)
            continue;
        for (int k = 1; k <= static_cast<int>(t->U(r, kready)); ++k)
            if (RowOn(*t, r, today + k, s.hemi))
                return true;
    }
    return false;
}

int Publisher::NextKk(const live::LiveSnapshot& s) {
    if (!s.clock_ok)
        return -1;
    live::LiveSnapshot c = s;
    for (int k = facts::PartOf(5, 0, s.h) == facts::Part::Over ? 1 : 0; k < 14; ++k) {
        const Ymd d = CivilFromDays(GameDay(s) + k);
        c.y = d.y, c.mo = d.m, c.d = d.d, c.h = 12;
        const int kk = KkDay(c, xs);
        if (kk != 0)
            return kk > 0 ? k : -1;
    }
    return -1;
}

bool Publisher::CrannyShut(const live::LiveSnapshot& s) const {
    const auto shop = s.clock_ok ? shops::Now(0, Ordinance(), s.h, s.mi) : std::nullopt;
    return shop && shops::DayMinute(s.h, s.mi) >= shop->b;
}

int64_t Publisher::TurnipPrice(const live::LiveSnapshot& s) const {
    if (CrannyShut(s) && !ShopInside(s))
        return 0;
    const int half = s.clock_ok && s.kabu_ok ? facts::TurnipHalf(static_cast<int>(((GameDay(s) % 7) + 11) % 7), s.h) : -1; // WHY: 1970-01-01 was a Thursday
    const uint32_t v = half < 0 ? 0 : s.kabu[static_cast<size_t>(2 + half)];
    return v < 10000 ? v : 0;
}

int64_t Publisher::NookUnit(const live::LiveSnapshot& s, uint16_t item) const {
    if (field::Turnips(item) > 0)
        return TurnipPrice(s);
    const auto* it = services.catalog ? services.catalog->FindItem(item) : nullptr;
    // WHY: the shop pays a quarter of ItemParam Price, a twentieth for the island's own fruit
    return !it || it->price <= 0 ? 0 : item == s.fruit ? it->price / 20 : it->price / 4;
}

int64_t Publisher::NookPays(const live::LiveSnapshot& s, uint16_t item) const {
    return NookUnit(s, item) * std::max(field::Turnips(item), 1);
}

int Publisher::KkDay(const live::LiveSnapshot& s, const live::ExtraSnapshot& x) {
    // WHY: K.K. (0x27d4550): Land flag TkkFirstLive == 0 -> none, else 0x779dd0 for FirstLive (3), BirthdayLive (2), NormalLive (1); gate 0x779630: not online, scene bit 0x20 clear (not visible to the companion: normal play assumed), FlagLand1 != 0, LandTemp CalendarEventStop == 0; FirstLive 0x775bc4: scene (LEAD) && TkkFirstLiveReserved; BirthdayLive 0x774300: an island player with TotakekeLiveCount >= 1 whose BirthdayLiveDate is the game day; NormalLive 0x7732d0: D = the Saturday on or before the game day, up to 7 times the first gated Global event on D (0x773540) -> its TkkSkipNormal (0x773ad0): Skip none, Same D, After / Before D + 1; the game day turns at 5 AM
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
    const uint32_t kflag = 0xa75689ff; // WHY: FlagLand1 s32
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
        return 3; // WHY: the scene compare is not read (LEAD): the reserved flag stands for the first concert
    if (const size_t r = row_of("BirthdayLive"); r < t->Rows() && gate(r))
        for (const auto& p : x.kk_players)
            if (p.count >= 1 && p.m >= 1 && p.m <= 12 && p.d >= 1 && p.d <= 31 &&
                DaysFromCivil(p.y, p.m, p.d) == today)
                return 2;
    const size_t nr = row_of("NormalLive");
    if (nr == t->Rows() || !gate(nr))
        return 0;
    const auto wday = [](int64_t d) { return static_cast<int>(((d % 7) + 11) % 7); };
    int64_t day = today - (wday(today) - 6 + 7) % 7;
    static const uint32_t Global = Crc32("Global"), Skip = Crc32("Skip"), Same = Crc32("Same");
    for (int k = 0; k < 7; ++k) {
        // WHY: 0x773540: any Global row on D that passes the gate; 0x773ad0: the first Global row on D (no gate) gives the skip rule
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
        const uint32_t rule = t->U(ev, 0x8c2aec6a); // WHY: TkkSkipNormal
        if (rule == Skip)
            return 0;
        if (rule == Same)
            return day == today ? 1 : 0;
        ++day;
        if (day > today)
            return 0;
    }
    return 0;
}

bool Publisher::SeasonalRecipe(const live::LiveSnapshot& s, const Catalog::Recipe& r) {
    // WHY: IsSeasonal (0x2524e04): NoSelect -> no; SelectRecipeSeason -> CraftRecipeSeason's season is on today; SelectCalendarEvent -> the event manager (not all decoded, LEAD = off); season periods: SeasonCalendar's first row whose Month/Day is on or after today (0x98ae20), _N/_S by hemisphere; today is the game day
    static const uint32_t SelSeason = Crc32("SelectRecipeSeason");
    static const uint32_t SelEvent = Crc32("SelectCalendarEvent");
    if (!s.clock_ok || !services.catalog)
        return false;
    if (r.season_type == SelEvent) {
        // WHY: IsSeasonal's SelectCalendarEvent branch tests the labels in this order; any other label is never seasonal
        const std::string_view e = r.event;
        if (e == "Easter" || e == "HarvestFestival" || e == "Carnival")
            return EventOn(s, e,
                           true); // WHY: HarvestFestival's extra window 0x77cc70 is not decoded (LEAD)
        if (e == "XmasEve")       // WHY: 0x2533ad4: XmasEve, XmasReady1 or XmasReady2 day
            return EventOn(s, "XmasEve", false) || EventOn(s, "XmasReady1", false) ||
                   EventOn(s, "XmasReady2", false);
        if (e == "JuneBride") // WHY: 0x77c200: the Term event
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
    if (se == Crc32("Bamboo")) // WHY: the game's check 0x112a3cc
        return column("Season") == 0;
    if (se == Crc32("SakuraPetal")) { // WHY: the game's check 0x19190c0
        const int v = column("Sakura");
        return v >= 1 && v <= 3;
    }
    if (se == Crc32("Shell")) // WHY: the game's check 0x112a454
        return column("Season") == 1;
    if (se == Crc32("Nut")) // WHY: the game's check 0x112a1a8
        return column("Season") == 2 || column("Snow") == 1;
    if (se == Crc32("Mushroom")) // WHY: the game's check 0x1123640
        return m == (south ? 5 : 11);
    if (se == Crc32("Maple")) { // WHY: the game's check 0x98cd7c (its early-out branches are not decoded: LEAD)
        const int v = column("Sakura");
        return v == 4 || v == 5;
    }
    if (se == Crc32("XmasDeco")) // WHY: the game's check 0x112a318
        return (m == 12 && d >= 15) || (m == 1 && d <= 6);
    if (se == Crc32("SnowCrystal")) // WHY: the game's check 0x1919160
        return column("Snow") == 2;
    if (se == Crc32("Pumpkin")) // WHY: the game's check 0x252522c
        return m == 10;
    return false;
}

void Publisher::Send(const EdenDsmodHostApi& host, const Out& o) {
#if EDEN_ACNH_LAB
    LabOwn(host, o, nullptr);
#endif
    Give(host, o);
}

void Publisher::Give(const EdenDsmodHostApi& host, const Out& o) {
    if (host.publish_i64)
        for (const auto& [n, v] : o.ints) {
            host.publish_i64(host.userdata, n.c_str(), v);
            sl_watch.Note(n, v);
        }
    if (host.publish_f64)
        for (const auto& [n, v] : o.floats)
            host.publish_f64(host.userdata, n.c_str(), v);
    if (host.publish_text)
        for (const auto& [n, v] : o.texts)
            host.publish_text(host.userdata, n.c_str(), v.c_str());
}

#if EDEN_ACNH_LAB
void Publisher::LabOwn(const EdenDsmodHostApi& host, const Out& o, const PageOut* who) {
    if (!lab_xs || !host.log)
        return;
    const auto see = [&](const std::string& n) {
        const auto [at, first] = lab_own.try_emplace(n, who);
        if (!first && at->second != who)
            host.log(host.userdata, EDEN_DSMOD_LOG_ERROR, ("ACNH two groups send " + n).c_str());
    };
    for (const auto& [n, v] : o.ints)
        see(n);
    for (const auto& [n, v] : o.floats)
        see(n);
    for (const auto& [n, v] : o.texts)
        see(n);
}
#endif

void Publisher::PageOut::Leave(double now, bool off) {
    open = false;
    left = now;
    const auto turns = [&](const auto& e) { return ((!of || (over_page && of->open)) && e.first == gate) || std::ranges::find(never, e.first) != never.end(); };
    if (!off)
        std::erase_if(was.ints, turns);
    else
        for (auto& e : was.ints)
            if (turns(e))
                e.second = 0;
}

bool Publisher::Stands(PageOut& p, double now) const {
    if (p.left < 0)
        return false;
    if (page_before > p.left) {
        p.left = -1.0;
        return false;
    }
    const bool turned = page_turned >= p.left;
    const bool under = p.of && p.of->open;
    const bool stays = !turned && under && !p.over_page;
    const double end = page_id.empty() || (p.over_page && (!p.of || under)) ? motion::PageTailMs : motion::PageWaitMs;
    if (!stays && (turned ? now - page_turned < motion::PageTailMs : now - p.left < end))
        return true;
    p.left = -1.0;
    return false;
}

void Publisher::Emit(const EdenDsmodHostApi& host, PageOut& p) {
    const Out& o = p;
#if EDEN_ACNH_LAB
    LabOwn(host, o, &p);
#endif
    Give(host, o);
    if (p.sent == 0)
        pages_out.push_back(&p);
    p.sent = sends;
    if (p.gate.empty()) {
        p.left = -1.0;
        return;
    }
    if (std::ranges::any_of(o.ints, [&](const auto& e) { return e.first == p.gate && e.second != 0; })) {
        p.was = o;
        p.open = true;
        p.left = -1.0;
        return;
    }
    const double now = live::NowMsFine();
    if (p.open)
        p.Leave(now, false);
    if (!Stands(p, now))
        return;
    if (p.of && p.of->open)
        std::erase_if(p.was.ints, [&](const auto& e) { return e.first == p.gate; });
    Give(host, p.was);
}

void Publisher::EmitTop(const EdenDsmodHostApi& host, PageOut& p, const Out& top) {
#if EDEN_ACNH_LAB
    LabOwn(host, top, &p);
#endif
    p.top = &top;
    Give(host, top);
}

void Publisher::SendLeft(const EdenDsmodHostApi& host) {
    const double now = live::NowMsFine();
    for (PageOut* const p : pages_out) {
        if (p->sent == sends)
            continue;
        if (p->sent + 1 == sends) {
            const bool stands = Stands(*p, now);
            if (!p->open && !stands) {
                p->was = *p;
                if (p->top) {
                    p->was.ints.insert(p->was.ints.end(), p->top->ints.begin(), p->top->ints.end());
                    p->was.texts.insert(p->was.texts.end(), p->top->texts.begin(), p->top->texts.end());
                }
            }
            if (p->open || !stands)
                p->Leave(now, true);
        }
        if (Stands(*p, now))
            Give(host, p->was);
    }
}

uint32_t Publisher::HomeLeaves(const EdenDsmodHostApi& host) const {
    if (!host.get_i64)
        return 0;
    const auto at = [&](const char* n) { return host.get_i64(host.userdata, n, 0); };
    uint32_t out = 0;
    for (size_t g = 0; g < std::size(page_priority::HomeGates); ++g) {
        const page_priority::Gate& e = page_priority::HomeGates[g];
        const int64_t v = at(e.name);
        if ((v == 1 || (e.every_value && v > 1)) && !(e.unless_gate && at(e.unless_gate) == 1) && !(e.closed_flag && at(e.closed_flag) == at(e.visit)))
            out |= uint32_t{1} << g;
    }
    return out;
}

void Publisher::HoldHome(const EdenDsmodHostApi& host) {
    const double now = live::NowMsFine();
    const bool home = page_id.empty() || page_id == "main";
    const uint32_t gates = HomeLeaves(host);
    if (home && (gates & ~gates_was) && !o_home.was.ints.empty()) {
        home_left_by = gates;
        if (o_home.left < 0)
            o_home.left = now;
    }
    gates_was = gates;
    if (!(gates & home_left_by))
        o_home.left = -1.0;
    if (Stands(o_home, now)) {
        Give(host, o_home.was);
        return;
    }
    Out& was = o_home.was;
    was.Clear();
    if (!home)
        return;
    home_rows = ev_live_n;
    home_sig = ev_bar_new.n;
    for (const Out* const o : {static_cast<const Out*>(&o_npc), static_cast<const Out*>(&o_place), static_cast<const Out*>(&o_events), static_cast<const Out*>(&o_focus)}) {
        was.ints.insert(was.ints.end(), o->ints.begin(), o->ints.end());
        was.floats.insert(was.floats.end(), o->floats.begin(), o->floats.end());
        was.texts.insert(was.texts.end(), o->texts.begin(), o->texts.end());
    }
    const auto tile = [](const auto& all, auto& to) {
        std::copy_if(all.begin(), all.end(), std::back_inserter(to), [](const auto& v) { return std::string_view{v.first}.starts_with("chk.tile."); });
    };
    tile(o_today.ints, was.ints);
    tile(o_today.texts, was.texts);
    was.I("pg.first", first_in);
}

void Publisher::BuildStatic(const live::LiveSnapshot& s) {
    (void)s;
    const uint64_t key = Mix(0x51a7, static_cast<uint64_t>(lang + 1));
    if (o_static.key == key)
        return;
    o_static.Clear();
    o_static.key = key;
    for (const auto& t : Txt) {
        std::string v = t.path ? Msg(t.path, t.label, t.english) : t.english;
        if (t.sentence && (lang == static_cast<int>(Lang::USen) || lang == static_cast<int>(Lang::EUen)))
            for (size_t i = v.find(' '); i != std::string::npos && i + 1 < v.size(); i = v.find(' ', i + 1))
                if (v[i + 1] >= 'A' && v[i + 1] <= 'Z')
                    v[i + 1] = static_cast<char>(v[i + 1] - 'A' + 'a');
        // WHY: U+E0E0 is the game font's A-button disc; DESIGN.md rule 42 draws a wooden button's icon in its cream ink straight on the wood
        if (std::string_view{t.key} == "title.press")
            for (size_t i = v.find("\xEE\x83\xA0"); i != std::string::npos; i = v.find("\xEE\x83\xA0", i))
                v.replace(i, 3, "A");
        o_static.T(std::string{"txt."} + t.key, v);
        if (t.width)
            o_static.I(std::string{"txt."} + t.key + ".w", widths.Measure(v));
    }
    const bool de = lang == static_cast<int>(Lang::EUde);
    {
        const std::string wt = de ? "Warte auf das Spiel" : "Waiting for the game";
        // WHY: the plate is drawn as two halves of one 560 px card (h/patch_sweepsys.py), the runtime has no width bind
        const int pw = DrawnW(widths, wt, 34) + 130;
        o_static.T("txt.boot.wait", wt);
        o_static.I("boot.wait.dx", -std::min(pw, 560) / 2);
        o_static.I("boot.wait.rx", std::min(pw, 560) / 2);
    }
    o_static.I("flow.de", de ? 1 : 0);
    o_static.I("flow.en", de ? 0 : 1);
    o_static.I("flow.known", lang >= 0);
    o_static.I("flow.dy1", de ? 32 : 0);
    o_static.I("flow.dy2", de ? 16 : 0);
    o_static.I("flow.dy3", 0);
    const bool en = lang == static_cast<int>(Lang::USen) || lang == static_cast<int>(Lang::EUen);
    const bool ja = lang == static_cast<int>(Lang::JPja);
    const bool fr = lang == static_cast<int>(Lang::USfr) || lang == static_cast<int>(Lang::EUfr);
    const auto own = [&](const OwnWord& t) {
        if (ja || fr)
            for (const auto& h : OwnJaFr)
                if (std::string_view{h.key} == t.key)
                    return std::string{ja ? h.w.ja : h.w.fr};
        if (de || en || !t.path)
            return std::string{de ? t.de : t.en};
        // WHY: the game writes Latin letters full-width in JA / KO / ZH (ＤＩＹ); a one-word label draws them as NFKC half-width
        const std::string g = FirstUpper(HalfWidthAscii(Msg(t.path, t.label, t.en)));
        return DrawnW(widths, g, 20) * acnh::miles_pill::DeviceWide <= t.cap ? g : std::string{t.en};
    };
    for (const auto& t : Own) {
        const std::string v = own(t);
        o_static.T(std::string{"txt."} + t.key, v);
        o_static.I(std::string{"txt."} + t.key + ".w", widths.Measure(v));
        if (const std::string_view k = t.key; k.starts_with("chk.td."))
            todo_what[static_cast<size_t>(std::atoi(t.key + 7) - 1) % todo_what.size()] = v;
        else if (k == "chk.every" || k == "chk.once" || k == "chk.week")
            todo_often[k == "chk.every" ? 0 : k == "chk.once" ? 1 : 2] = v;
        else if (k == "chk.diy" || k == "chk.react")
            (k == "chk.diy" ? word_diy : word_react) = v;
    }
    for (const auto& t : HelpWords)
        help::Put(o_static, t.key, de ? t.de : t.en, [&](const std::string& v) { return DrawnW(widths, v, help::Px); });
    for (const auto& t : fortune::Words) {
        const std::string v = de ? t.de : t.en;
        o_static.T(std::string{"txt."} + t.key, v);
        o_static.I(std::string{"txt."} + t.key + ".w", widths.Measure(v));
    }
    const auto plate = [&](const char* name, const std::string& v, int extra, int h, const char* col) {
        const int w = static_cast<int>(widths.Measure(v)) / 2 + 40 + extra;
        o_static.T(std::string{"chk.plate."} + name,
                   std::string{Key} + "ui/day/plate?w=" + std::to_string(w) + "&cw=480&h=" + std::to_string(h) +
                       "&c=" + col);
    };
    for (const auto& t : Own) {
        const std::string k = t.key, v = own(t);
        struct PlateRoom {
            const char* n;
            int room, pad = 40, most = 480;
        };
        for (const auto& [n, room, pad, most] :
             {PlateRoom{"turn", 400}, PlateRoom{"trees", 220}, PlateRoom{"dig", 232, 40, 212},
              PlateRoom{"rocks", 232, 40, 212},
              PlateRoom{"talk", 450, 40, 348}, PlateRoom{"extra", 380}, PlateRoom{"todo", 370}, PlateRoom{"drop", 256, 40, 172}})
            if (k == std::string{"chk."} + n) {
                const int w = std::min({static_cast<int>(widths.Measure(v)) / 2 + pad, room, most});
                o_static.T(std::string{"chk.plate."} + n, std::string{Key} + "ui/sec/plate?k=" + n + "&w=" +
                                                              std::to_string(w) + "&cw=" + std::to_string(room) + "&h=36");
                o_static.I(std::string{"chk.plate."} + n + ".w", w);
            }
        if (k == "chk.title")
            plate("title", v, 44, 56, "2d8260");
        if (k == "turn.sell")
            o_static.T("turn.plate", std::string{Key} + "ui/turn/plate?w=" +
                                         std::to_string(std::min(static_cast<int>(widths.Measure(v)) / 2 + 40, 346)) +
                                         "&cw=346&h=36&c=dfe9d6");
        if (k == "flow.island")
            o_static.T("flow.plate", std::string{Key} + "ui/day/plate?w=" +
                                         std::to_string(static_cast<int>(widths.Measure(v)) / 2 + 40) +
                                         "&cw=366&h=36&c=e5edd5");
        if (k == "flow.v5.pairs" || k == "flow.v5.goal" || k == "art.v5.rf") {
            const int w = std::min(static_cast<int>(widths.Measure(v)) / 2 + 48, 394);
            o_static.T(k + ".plate", std::string{Key} + "ui/nameplate?w=" + std::to_string(w) + "&cw=394&h=56&c=2f7a5e");
            o_static.I(k + ".plate.w", w);
        }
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
        std::snprintf(lab, sizeof lab, "%03d", (d + 6) % 7 + 1); // WHY: STR_Week 001 = Monday
        const std::string w = Msg("String/STR_Week", lab, WeekEn[d]);
        o_static.T("txt.week." + std::to_string(d), w);
        if (d == 0)
            o_static.I("txt.week.0.w", widths.Measure(w));
        std::string s = w;
        while (!s.empty() && (s.back() == '.' || s.back() == ' ')) s.pop_back();
        o_static.T("txt.week.s." + std::to_string(d), s);
    }
}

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
    if (!s.clock_ok) {
        o_clock.I("clock.night", clock_night);
        return;
    }
    o_clock.I("clock.min", s.mi);
    // WHY: the game's night hours are 19:00 to 4:59
    clock_night = s.h >= 19 || s.h <= 4 ? 1 : 0;
    o_clock.I("clock.night", clock_night);
    // WHY: the game's day turns at 5 AM
    const Ymd g = CivilFromDays(GameDay(s));
    const int wd = s.h <= 4 ? (s.wday + 6) % 7 : s.wday;
    o_clock.I("clock.wday", wd);
    const int h12 = s.h % 12 ? s.h % 12 : 12;
    // WHY: HUD clock rules (LClock 0x2fc9880 / hour tag 0x1ab06d0, language tables 0x4083d0a / 0x4083d18 / 0x4077f91, LClock_RegionLanguageType frame = language index): AM/PM (MainScreen 0302 / 0303) only in JPja, KRko (before the hour), USen, EUen (after the minutes); others 24-hour; hours USen/EUen 1-12, JPja 0-11, KRko 0-12 two digits, others unpadded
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
                                      : 0);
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
    // WHY: HUD date (N_Date_00 per RegionLanguageType): month (0311) + T_MonthUnit (0307) + day + T_DayUnit (0308) in JPja/KRko/CNzh/TWzh; "day de month" (0309) in USes/EUes; "day. month" (0310) in EUde; "month day" in USen; "day month" elsewhere; weekday after the date in USen, USes and CJK, before it elsewhere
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
    o_clock.I("clock.time.w", widths.Measure(time));
    o_clock.T("clock.txt",
              (wk_after ? date_short + " " + wk : wk + " " + date_short) + "  " + time);
    o_clock.T("clock.date.txt", date);
    o_clock.T("clock.day.txt", cjk ? date_short + " " + wk : wk + " " + date_short);
    o_clock.T("clock.wday.txt", wk);
    o_clock.T("clock.month.txt", cjk ? mon_full + Msg("LayoutMsg/MainScreen", "0307") : mon_full);
    // WHY: the game has no word for "today", so the tab shows today's short date; the month chip uses MenuBookDetail 0201..0212
    o_clock.T("txt.tab.today", date_short);
    o_clock.T("txt.crit.chip.1", mon_short);
    o_clock.I("txt.tab.today.w", widths.Measure(date_short));
    o_clock.I("txt.crit.chip.1.w", widths.Measure(mon_short));
}

uint32_t Publisher::Claims(const live::LiveSnapshot& s) {
    using page_priority::Bit;
    using page_priority::Pg;
    const int m2 = Moment2Of(s);
    uint32_t c = 0;
    if (craft_pg.Shown())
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
    return c;
}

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

void Publisher::StepTabs(Out& o, int page, bool warm, bool under) {
    const double now = live::NowMsFine() + TabSyncMs;
    const int tab = page == 2 && under ? 5 : page;
    const int dm = tab == 1 ? 1 : 0, db = tab == 2 ? 1 : 0;
    if (tab == 1 || tab == 2 || tab == 5) {
        const bool changed = dm != tab_sim.map.target || db != tab_sim.bag.target;
        if (!tab_sim.init || warm || (changed && !tab_slide))
            tab_sim.Snap(dm, db);
        else
            tab_sim.Go(dm, db, now);
    } else if (!tab_sim.init || under)
        tab_sim.Snap(0, 0);
    tab_slide = false;
    const auto t = tab_sim.At(now);
    // WHY: the runtime's own clock ends a slide up to a few frames after tabs::Ms, so a page stays published until then
    if (t.em > 0)
        tab_seen[0] = now;
    if (t.eb > 0)
        tab_seen[1] = now;
    if (t.today)
        tab_seen[2] = now;
    const bool main = tab == 1 || tab == 2 || tab == 5;
    for (int k = 0; k < 3; ++k)
        tab_leaves[k] = main && !warm && tab != (k == 2 ? 5 : k + 1) && now - tab_seen[k] < TabTailMs;
    o.I("tab.map", t.map);
    o.I("tab.bag", t.bag);
    o.I("tab.t", t.today || tab_leaves[2]);
    today_on = t.today || tab_leaves[2];
    o.I("tab.mapr", t.map_rest);
    o.I("tab.bagr", t.bag_rest);
    for (int k = 0; k < 3; ++k) {
        const std::string ks = std::to_string(k);
        o.I("tab.s" + ks, t.sel == k);
        o.I("tab.u" + ks, t.sel != k);
        o.I("tab.d" + ks, std::llround((t.x - tabs::Slot[k]) * 10.0));
    }
}

void Publisher::Publish(const EdenDsmodHostApi& host, const live::LiveSnapshot& s_read,
                        const live::Now& read, int64_t sample_us) {
    const live::LiveSnapshot& s = SoldView(s_read);
    whole_read = !s.held && !xs.held;
    ++sends;
    {
        const char* const at = host.get_text ? host.get_text(host.userdata, "__page") : nullptr;
        if (page_id != (at ? at : "")) {
            page_id = at ? at : "";
            page_before = std::exchange(page_turned, live::NowMsFine());
        }
    }
    ReadWeather(s);
    ReadWild(s);
    LogState(host, s);
    AskAhead(host, s);
    ahead_in = false;
    if (ahead_to >= 0 && page_priority::TookOver(press_claims, Claims(s))) {
        press_run.clear();
        ahead_to = ahead::None;
        ahead_q.Turn(ahead::None);
    }
    if (press_ms && !press_run.empty() && live::NowMs() >= ahead::OpensAt(press_first, press_ms, AheadWaits())) {
        const std::string run = std::move(press_run);
        press_run.clear();
        ahead_in = services.image_activity_ms && ahead_q.Pressed() && AheadReady();
        ahead_first = ahead_to >= 0 && !ahead_q.Seen(ahead_to);
        if (services.ahead_own)
            services.ahead_own->At(ahead_to);
        ahead_q.Opened(std::exchange(ahead_to, ahead::None));
        const bool open = run == "note_open" ? note_open : run == "cal_open" ? cal_view.open : run == "coll_open" && coll_open != 0;
        const bool stamp = acnh::press::LandStamp(run, press_arg, page, open);
        if (Action(run.c_str(), press_arg) && stamp)
            land_ms = live::NowMs();
    }
    craft_pg.Step(craft.Step(s.player_ok && s.camera_ok, s.player.name, s.camera.name, s.phone_open,
                             live::NowMs()) == CraftGate::Craft,
                  !s.player_ok || s.player.name.starts_with("cFtrWorkbench"));
    const int page = craft_pg.Shown() ? 4 : this->page;
    if (s.lang_ok) {
        const Lang l = LangFromFolder(s.lang_folder, Lang::Count);
        lang = l == Lang::Count ? -1 : static_cast<int>(l);
    }
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    if (char v[PROP_VALUE_MAX] = {}; __system_property_get("debug.acnh.lang", v) > 0 &&
                                     std::string_view{v} == "de")
        lang = static_cast<int>(Lang::EUde);
#endif
    // WHY: save data exists during the title attract scene, so the stage is read from the game's SafeString
    const bool data_ready = s.save_ok && s.personal_ok;
    const bool raw_ready = data_ready && s.stage_ok &&
                           s.stage_name != "Title" && !s.loading;
    if (raw_ready == ready_shown) {
        ready_edge_ms = 0;
    } else {
        const uint64_t now = live::NowMs();
        if (!ready_edge_ms)
            ready_edge_ms = now;
        if (!data_ready || s.stage_name == "Title" ||
            now - ready_edge_ms >= (raw_ready ? ReadyUpMs : ReadyDownMs)) {
            ready_shown = raw_ready;
            ready_edge_ms = 0;
        }
    }
    const bool ready = ready_shown;
    bool warm = false;
    if (Prewarming()) {
        warm = true;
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
                cover_all = services.image_activity_ms->load();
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
    status.I("ui.from", live::NowMs() - ui_from_ms < motion::UiFromMs ? ui_from : 0);
    {
        int sc = 1000, down = 0;
        if (clock_press_ms) {
            const uint64_t t = live::NowMs() - clock_press_ms;
            sc = acnh::press::Dip(t);
            down = t < acnh::press::DownMs ? 1 : 0;
            if (t >= acnh::press::DownMs)
                clock_press_ms = 0;
        }
        status.I("v5.clock.press", sc);
        status.I("v5.clock.down", down);
    }
    if (press_ms) {
        const uint64_t t = live::NowMs() - press_ms;
        if (t < acnh::press::DownMs)
            status.I(press_key, acnh::press::Dip(t, press_name));
        if (t < static_cast<uint64_t>(motion::RingCurveMs)) {
            status.I(press_key + ".r", acnh::press::RingScale(t));
            status.I(press_key + ".a", acnh::press::RingAlpha(t, press_name));
        } else if (press_run.empty())
            press_ms = 0;
    }
    if (land_ms) {
        const auto land = acnh::pop::Land(static_cast<double>(live::NowMs() - land_ms));
        if (land.empty())
            land_ms = 0;
        for (const auto& [k, v] : land)
            status.I(k, v);
    }
    status.I("pg.land", land_ms ? 1 : 0);
    status.I("pr.go", press_go);
    if (press_go) {
        status.I("pr.v", press_v);
        press_go = 0;
    }
    CalStatus(host, status);
    NoteStatus(status);
    note.Tick(static_cast<int64_t>(live::NowMs()));
    status.I("nb.wp", note.WriteGroup());
    for (int j = 0; j < note::Group; ++j)
        status.I("nb.w." + std::to_string(j), note.WriteWord(j));
    CollStatus(status);
    status.I("kf.at", kept.Show());
    status.I("kf.done", kept.at == 0);
    status.I("fw.wait", !fw_loaded);
    status.I("fw.mem", fw_loaded ? fw.Save() : 0);
    status.I("chk.mem", chk_kept.Save());
    PublishRibbonPick(status);
    seen.See(s.save_ok && s.personal_ok);
    status.I("boot.kwait", !seen.loaded);
    status.I("boot.ever", seen.Ever() ? 1 : 0);
    status.I("sold.kv", sold_best.Ever());
    TurnipBook(s, status);
    {
        const int64_t ms = static_cast<int64_t>(live::NowMs() % 100000000ULL);
        status.I("chk.ms", ms);
        if (s.personal_ok && s.personal_slot >= 0)
            chk_who = s.personal_slot;
        status.I("chk.bit", s.clock_ok && GameDay(s) > 0 && chk_who >= 0 && chk_who < 8 ? 1 << chk_who : 0);
        const int shown = warm ? 0 : page;
        const int tab = page == 2 && coll_open ? 100 + coll_tab : 0;
        // WHY: a picture load can only evict another one, so "nothing loaded since" means "still there"
        const uint64_t act = services.image_activity_ms ? services.image_activity_ms->load() : 0;
        const bool busy = services.image_inflight && services.image_inflight->load() > 0;
        const int want = tab ? tab : shown;
        const bool changed = shown != page_at || (tab != tab_at && tab && tab_at);
        if (changed) {
            page_ms = ms, cover_act = act, cover_enter = shown != page_at;
            ahead_hit = ahead_in && want;
            if (ahead_hit)
                page_seen = want, cover_capped = false;
        }
        page_at = shown, tab_at = tab;
        status.I("ui.page.ms", page_ms);
        if (page_seen != want) {
            const auto w = cover_warm.find(want);
            const bool warm_page = !busy && act && ((w != cover_warm.end() && w->second == act) ||
                                                    (cover_all && cover_all == act));
            const bool quiet = !busy && ms - page_ms >= motion::CoverQuietMs &&
                               (act == cover_act || live::NowMs() - act >= motion::CoverQuietMs);
            if (cover::Lifts(ms - page_ms, warm_page, quiet, cover_enter))
                page_seen = want, cover_capped = !warm_page && !quiet;
        }
        if (page_seen == want && !busy && act && ms - page_ms >= PageCoverMs)
            cover_warm[want] = act;
        status.I("ui.page.seen", page_seen);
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
        if (!first_in) {
            if (warm || (shown != 1 && shown != 2 && shown != 5 && !HomeUnder()))
                first_ms = -1;
            else {
                if (first_ms < 0)
                    first_ms = ms, first_act = act;
                // WHY: the boot page draws a moment after it shows, so "nothing asked yet" is not "all in"
                const bool in = !busy && act != first_act && live::NowMs() - act >= 100;
                first_in = in || ms - first_ms >= motion::PicsMaxMs || ms < first_ms;
            }
        }
        status.I("pg.first", first_in);
        if (want != pics_at) {
            pics_at = want;
            pics_in = (want != 2 && want != 3 && want != 4) || (ahead_hit && (want == 2 || !ahead_first));
        }
        if (!pics_in && page_seen == want)
            pics_in = cover::Shows(ms - page_ms, cover_capped, ahead_hit, !busy && live::NowMs() - act >= motion::CoverQuietMs);
        status.I("pg.pics", pics_in);
        status.I("chk.stamp", acnh::pop::Stamp(ChecklistDay(s), ms));
        status.I("chk.unstamp", acnh::pop::Unstamp(ChecklistDay(s), ms));
        if (host.get_i64) {
            // WHY: the player's to-dos live in the package's kept flags, which the runtime answers live to get_i64 (runtime 22+)
            std::array<int64_t, todo::Slots> slot{}, tick{};
            for (int k = 0; k < todo::Slots; ++k) {
                const std::string flag = "@flag:td." + std::to_string(k);
                slot[k] = host.get_i64(host.userdata, flag.c_str(), 0);
                tick[k] = host.get_i64(host.userdata, (flag + ".ck").c_str(), 0);
            }
            int i = 0;
            for (const todo::Own& own : todo::List(slot, tick, ChecklistDay(s))) {
                const std::string p = "td.o." + std::to_string(i++) + ".";
                status.T(p + "t", todo_what[own.what - 1]);
                status.T(p + "s", todo_often[std::min(own.repeat, 2)]);
                status.T(p + "pic", std::string{Key} + todo::Icons[own.what - 1] + "?s=48&trim=1");
            }
        }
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
    status.I("equip.visible", ready && live::SceneStructure(s.stage_name) == 0);
    const uint64_t scene_now = live::NowMs();
    status.I("scene.title", g_title.Step(s.stage_name == "Title", scene_now));
    // WHY: the game shows "Press A" a fixed time after its title scene opens, when the villagers in it start to walk
    if (s.stage_name != "Title") {
        title_ms = title_open_ms = 0;
        title_at.clear();
    } else {
        if (!title_ms)
            title_ms = scene_now;
        for (const auto& v : s.villagers) { // WHY: a jump is the game placing them; only steps are a walk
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
    status.I("boot.been", been_ms && scene_now - been_ms > motion::PageTailMs);
    const int native_app = s.phone_ui.ok && s.phone_ui.cursor >= 0 &&
                                   s.phone_ui.cursor < static_cast<int>(s.phone_ui.ids.size())
                               ? s.phone_ui.ids[s.phone_ui.cursor] : -1;
    diy_app = s.phone_open && s.phone.name == "cExecContent" && (native_app == 3 || native_app == 4);
    status.I("scene.diy", diy_app);
    status.I("scene.recipes", craft_pg.Shown() || diy_app);
    const bool at_bench = craft.here;
    if (diy_pick.Bench(craft_pg.up || diy_app || (diy_pick.bench && at_bench)))
        bench_filter = 0;
    status.I("scene.ok", s.scene_ok);
    status.I("scene.free", s.free);
    status.I("scene.phone", g_phone.Step(s.phone_open, scene_now));
    status.I("scene.bag", s.bag_open);
    status.I("scene.bag.cursor", s.bag_cursor);
    status.I("scene.loading", g_load.Step(s.loading, scene_now));
#if EDEN_ACNH_DIAGNOSTICS
    {
        static std::string was;
        const std::string sig = "stage=" + s.stage_name + " id=" + std::to_string(s.scene_id) +
                                " tour=" + std::to_string(s.tour_id) + " load=" +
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
    status.I("diy.flt.on", diy_flt_ms && live::NowMs() - diy_flt_ms < motion::QuickMs ? 0 : 1);
    // WHY: the host has "@view_zoom:" only once the map was touched (runtime 22+), so a page must not read it
    status.I("map.zoomed",
             host.get_f64 && host.get_f64(host.userdata, "@view_zoom:acnh_map", 1.0) >= 1.5 ? 1 : 0);
    {
        static std::unordered_map<uint32_t, std::string> kind_label;
        static std::unordered_map<uint16_t, int> tool_of;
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
                    tool = held::Other;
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
    PublishHomeBar(host);
    PublishPin(host, s);
    PublishVillagers(host, s);
    Send(host, status);
#if EDEN_ACNH_DIAGNOSTICS
    BuildDiag(host, s, sample_us);
#else
    (void)sample_us;
#endif

    BuildStatic(s);
    Send(host, o_static);
    BuildClock(s);
    Send(host, o_clock);
    {
        Out drive;
        DrivePhone(read, data_ready, drive);
        Send(host, drive);
    }
    if (!data_ready) {
        const uint64_t now = live::NowMs();
        talk.Step({.away = true, .now = now});
        conv_sheet = 0;
        SendLeft(host);
        Out off;
        cc.phase = 0;
        tc_on = 0;
        tk_sent = 0;
        rs_up = false;
        card_who.clear();
        StepTabs(off, page, warm, false);
        Send(host, off);
        return;
    }
    {
        live::ExtraReader::Need xn;
        xn.book = xn.today = xn.map = xn.daily = true;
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
                                                 "HotelUnlockNormalRoomNumber",
                                                 "CommuneTtlDonation", "CommuneSkkDonation", "CommuneCmlDonation",
                                                 "CommuneAlpDonation", "CommuneFoxDonation", "CommuneSloDonation",
                                                 "CommuneExpanded"};
            static_assert(std::size(Places) == live::ExtraSnapshot::PlaceCount);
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
            if (extra.land_early_bird < 0)
                extra.land_early_bird = FlagUid("EventFlagsLandParam", "RegulationType2");
            if (extra.land_night_owl < 0)
                extra.land_night_owl = FlagUid("EventFlagsLandParam", "RegulationType3");
            static const char* const Rates[] = {"IslandEvaluationUnlock",
                                                "IslandEvaluationClearTkkLive",
                                                "SzaIslandEvaluationBeforeLife",
                                                "SzaIslandEvaluationBeforeNatural",
                                                "SzaIslandEvaluationBeforeDevelopment",
                                                "SzaIslandEvaluationTodayRankUpdate",
                                                "SzaIslandEvaluationImprovementLifeToday",
                                                "SzaIslandEvaluationImprovementNaturalToday",
                                                "SzaIslandEvaluationImprovementDevelopToday",
                                                "ReputaionMyIsland"};
            for (size_t k = 0; k < extra.land_rating.size(); ++k)
                if (extra.land_rating[k] < 0)
                    extra.land_rating[k] = FlagUid("EventFlagsLandParam", Rates[k]);
            if (extra.land_bridge_plus2 < 0)
                extra.land_bridge_plus2 = FlagUid("EventFlagsLandParam", "RcoUnlockBridgeSlopePlus2");
            if (extra.flag_kk_count < 0)
                extra.flag_kk_count = FlagUid("EventFlagsPlayerParam", "TotakekeLiveCount");
            xs_hold.Undo(xs);
            if (lab_xs) {
                xs = *lab_xs;
                xn.Leave(xs);
            } else if (!s.save_held) {
                const live::Guest g{host};
                extra.Sample(g, s, xn, xs);
            }
            xs_hold.Step(s, xs, live::NowMs());
            whole_read = !s.held && !xs.held;
        }
        if (fw_loaded && s.clock_ok && whole_read &&
            (lab_xs ? (std::exchange(lab_field_rev, xs.field_rev + 1) != xs.field_rev + 1 ? (lab_field_n = 1) : lab_field_n++ < 2)
                    : extra.SampleField(live::Guest{host}, s, 2000, xs))) {
            const bool ok = xs.field_ok;
            fw.Update(GameDay(s), DaysFromCivil(xs.field_y, xs.field_m, xs.field_d), xs.land_id, ok,
                      ok ? field_watch::Scan(xs.field.data(), xs.field.size()) : field_watch::Tiles{});
        }
        own_day = s.clock_ok ? GameDay(s) : 0;
        own_land = s.land_id;
        UpdateDaily(host, s);
    }
    BuildPlace(s);
    Emit(host, o_place);
    {
        o_scene.Clear();
        BuildScene(s, ready && !warm, o_scene);
        Emit(host, o_events);
        Emit(host, o_scene);
    }
    BuildShopMoment(s);
    Emit(host, o_shop);
    claims = Claims(s);
    BuildSold(s_read);
    Emit(host, o_sold);
    BuildTailor(s);
    Emit(host, o_tailor);
    BuildCatch(s);
    Emit(host, o_catch);
    BuildAbd(s);
    Emit(host, o_abd);
    {
        const int ck = CpediaKind(s);
        Out cp;
        cp.I("cpedia.on", ck > 0 ? 1 : 0);
        if (ck > 0) {
            if (crit_kind != ck - 1)
                CritKind(ck - 1);
            else if (!cpedia_up)
                ++crit_list;
            cpedia_up = true;
            BuildCritters(s);
            Emit(host, o_crit);
        }
        cpedia_up = ck > 0;
        Send(host, cp);
    }
    BuildFishWanted(s);
    Emit(host, o_fw);
    BuildToolWanted(s, 0, o_nw, "nw");
    Emit(host, o_nw);
    BuildToolWanted(s, 2, o_dw, "dw");
    Emit(host, o_dw);
    for (int k = 0; k < 4; ++k) {
        static const char* const Px[] = {"gd", "gr", "gt", "gw"};
        BuildToolDaily(s, k, o_td[k], Px[k]);
        Emit(host, o_td[k]);
    }
    BuildMuseumPage(s);
    Emit(host, o_mm);
    BuildMystery(s);
    Emit(host, o_mz);
    BuildTour(s);
    Emit(host, o_tour);
    BuildEvent3(s);
    Emit(host, o_ev3);
    BuildNewDay(s);
    Emit(host, o_nd);
    NewDayMotion();
    Emit(host, o_ndm);
    BuildMoments2(s);
    Emit(host, o_m2);
    BuildNew(s);
    Emit(host, o_nx);
    Send(host, o_nx_day);
    BuildShops2(s);
    Emit(host, o_s2);
    BuildProgress2(s);
    Emit(host, o_pg2);
    BuildPlacesRd(s);
    Emit(host, o_rp);
    Emit(host, o_rs);
    Emit(host, o_rv);
    {
        o_card.Clear();
        CardSend(o_card);
        Emit(host, o_card);
    }
    const bool panel_over_home = HomeUnder();
    {
        Out tabs;
        StepTabs(tabs, page, warm, panel_over_home);
        Send(host, tabs);
    }
    {
        o_names.Clear();
        o_names.T("island.name", Utf16ToUtf8(s.island_name));
        o_names.T("player.name", Utf16ToUtf8(s.player_name));
        o_names.I("chk.day", ChecklistDay(s));
        if (s.miles >= 0)
            o_names.T("miles.txt", Num(s.miles));
        Emit(host, o_names);
    }
    if (warm) {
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
        BuildPhone(s);
        Emit(host, o_phone);
    } else {
    // WHY: the runtime forgets every value not sent in a tick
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
    const bool home_under = page != 1 && page != 5 && panel_over_home;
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
        // WHY: a value not sent in a tick is gone for the runtime
        Emit(host, o_coll);
        Emit(host, o_art);
        Emit(host, o_artv5);
        Emit(host, o_flow);
        break;
    case 3:
        BuildCritters(s);
        Emit(host, o_crit);
        PublishCritSlide(host);
        BuildToday(s);
        Emit(host, o_today);
        break;
    case 4:
        BuildDiy(s);
        Emit(host, o_diy);
        break;
    case 5:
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
    if (home_under) {
        BuildMap(s);
        Emit(host, o_map);
        BuildShops(s);
        Emit(host, o_shops);
        PublishVillagerFocus(host, s);
        BuildToday(s);
        Emit(host, o_today);
    }
    }
    BuildWardrobe(s);
    Emit(host, o_ward);
    BuildPmo(s);
    Emit(host, o_pmo);
    {
        const uint64_t now = live::NowMs();
        const bool quiet = page != pops_page;
        pops_page = page;
        const auto on = [](const Out& o, std::string_view n) {
            for (const auto& [k, v] : o.ints)
                if (k == n)
                    return v != 0;
            return false;
        };
        pops.See("catch", on(o_catch, "catch.on"), now, quiet);
        Out pop;
        for (auto& [k, v] : pops.Values(now))
            pop.I(std::move(k), v);
        // WHY: h/patch_r1223fu29.py (td.show) chooses a page by it, so it ends with the Critterpedia, and crit.c.on stands while the page fades out
        pop.I("crit.c.in", o_crit.sent == sends && on(o_crit, "crit.c.on"));
        Send(host, pop);
    }
    SendLeft(host);
    HoldHome(host);
}

// WHY: kept flag slots, the same numbers as keptflags.py and the patches: 1 the day's island counts, 2-17 the calendar, 18-353 the notebook, 354 the ribbon, 355-362 the turnip book, 363 a save was ever read, 364 the best sale, 365 the places of the checklist the day's reports filled: it comes right after slot 1, whose counts it belongs to
int Publisher::KeptIn(int slot, int64_t v) {
    if (slot == sold_best::Slot)
        return sold_best.Load(v);
    if (slot == seen::Slot) {
        seen.Load(v);
        return sold_best::Slot;
    }
    if (slot == 1) {
        if (!fw_loaded)
            fw.Load(v);
        fw_loaded = true;
        return chk_pop::Kept::Slot;
    }
    if (slot == chk_pop::Kept::Slot) {
        chk_kept.Load(v);
        return 2;
    }
    if (slot <= cal::Slots + 1)
        CalAction("cal_load_" + std::to_string(slot - 2), v);
    if (slot == ribbon::Slot) {
        rib.Load(v);
        return turnips::Book::FirstSlot;
    }
    if (slot >= turnips::Book::FirstSlot) {
        const int next = book.Load(slot, v);
        return next == 0 ? seen::Slot : next;
    }
    int next = 0;
    if (slot > cal::Slots + 1)
        next = note.LoadIn(slot, v);
    else
        next = slot <= cal::Slots ? slot + 1 : note.Begin();
    return next == 0 ? ribbon::Slot : next;
}

void Publisher::PublishRibbonPick(Out& o) {
    const ribbon::Look look = ribbon::LookOf(services.romfs, rib.pick);
    ribbon::SetColour(look.sampled ? look.body : ribbon::NoColour, look.cream);
    o.I("rib.k", rib.pick);
    o.I("rib.open", rib.open ? 1 : 0);
    o.I("rib.seq", rib.seq);
    o.I("rib.wait", !rib.loaded);
    o.I("rib.mem", rib.loaded ? rib.pick : 0);
    const uint64_t now = live::NowMs();
    if (rib.open && !rib.seen_open)
        rib.open_ms = rib.dip_ms = now;
    if (!rib.open && rib.seen_open)
        rib.close_ms = now;
    if (rib.seq != rib.seen_seq)
        rib.dip_ms = now;
    rib.seen_open = rib.open;
    rib.seen_seq = rib.seq;
    const uint64_t age = rib.open ? now - rib.open_ms : 0;
    o.I("rib.show", rib.open && ribbon::SheetShown(age));
    const uint64_t out = rib.close_ms ? now - rib.close_ms : motion::CloseCurveMs;
    const acnh::pop::SnapFade sheet = acnh::pop::Gates(rib.open, static_cast<double>(age), static_cast<double>(out));
    o.I("rib.vis", sheet.shown);
    o.I("rib.fade", sheet.gate);
    o.I("rib.sc", rib.open                         ? ribbon::SheetScale(age)
                  : out < motion::CloseCurveMs ? acnh::pop::Close(static_cast<double>(out))
                                               : 1000);
    o.I("rib.dip", rib.dip_ms ? ribbon::Dip(now - rib.dip_ms) : 1000);
}

void Publisher::CritKind(int kind) {
    crit_kind = kind;
    crit_sel = 0;
    crit_card.NewList();
    ++crit_list;
}

bool Publisher::Action(const char* action, int64_t a) {
    const std::string_view n{action};
    int v = static_cast<int>(std::clamp<int64_t>(a, -1, 100000));
    if (n.substr(0, 4) == "cal_")
        return CalAction(n, a);
    if (n.substr(0, 5) == "coll_" || n.substr(0, 4) == "art_")
        return CollAction(n, v);
    if (n.substr(0, 3) == "nx_")
        return NewAction(n, a);
    if (n == "ward_open") {
        ward_chooser = true;
        ward_dismissed = false;
        ++ui_nav;
        return true;
    }
    if (n.substr(0, 5) == "note_")
        return NoteAction(n, v);
    if (n.substr(0, 4) == "rib_")
        return rib.Action(n, a);
    if (n.substr(0, 3) == "kf_")
        return kept.Action(n, a, [this](int slot, int64_t value) { return KeptIn(slot, value); });
    if (n == "shop_show") {
        map_shops = v == 1;
        return true;
    }
    if (n == "diag_tap" || n == "diag_off")
        return DiagAction(n);
    if (n == "ev_open_slot" && (o_home.left >= 0 || !home_bar.Taps(live::NowMs())))
        return false;
    if (n == "ev_open" || n == "ev_open_slot") {
        const auto it = std::find(ev_live_list.begin(), ev_live_list.end(), v);
        const int64_t i = n == "ev_open" ? it - ev_live_list.begin() : v;
        if (i < 0 || i >= static_cast<int64_t>(ev_live_who.size()) || ev_live_who[i].empty())
            return false;
        talk.Tap(ev_live_who[i], live::NowMs());
        return true;
    }
    if (n == "pr_f") {
        const acnh::press::Flag f = acnh::press::FlagArg(a);
        if (f.nav && ui_nav == 0)
            return false;
        press_go = f.group + 1;
        press_v = f.value;
        pops.Flip("f" + std::to_string(f.group), f.value != 0, live::NowMs());
        return true;
    }
    if (n == "v5_clock") {
        if (cal_today == 0)
            return false;
        bool ok = false;
        if (!PressQueue("cal_open", 0, ok))
            return false;
        press_key = acnh::press::Key(n, 0);
        press_name = n;
        clock_press_ms = press_ms;
        return ok;
    }
    if (n == "ev_bar_close")
        return home_bar.Close(live::NowMs());
    if (n == "ev_close") {
        talk.Dismiss();
        house_closed = house_stage;
        return true;
    }
    if (n == "ui_open" && talk.Shown()) {
        talk.Dismiss();
        house_closed = house_stage;
    }
    if (n == "ui_open" && pmo_shown) {
        pmo_dismissed = true;
        pmo_shown = false;
    }
    if (n == "ui_open")
        ward_chooser = false;
    if (n == "ui_open" && ward_shown) {
        ward_dismissed = true;
        ward_shown = false;
    }
    if (n == "ui_open") {
        const bool chooser = v >= 41 && v <= 46;
        if (chooser)
            v -= 40;
        const bool snap = chooser || (v >= 21 && v <= 26);
        if (v >= 21 && v <= 26)
            v -= 20;
        if (v < 1 || v > 6)
            return false;

        craft_pg.Pick(v);
        nx_scr = 0;
        tab_slide = !snap && coll_open == 0 && (page == 1 || page == 2 || page == 5) &&
                    (v == 1 || v == 2 || v == 5);
        ui_from = v != 5 || v == page ? 0 : (page == 3 || page == 4) ? page : page == 2 ? (coll_open ? coll_tab : 2) : 0;
        ui_from_ms = live::NowMs();
        ++ui_nav;
        ui_back = ui_from || chooser ? ui_nav : 0;
        cal_view.open = cal_view.closed = cal_view.sheet = cal_view.list = false;
        coll_open = 0;
        coll_home = false;
        coll_closed = false;
        if (note_open)
            note_page.Close(note);
        note_open = note_closed = false;
        if (v != page) {
            if (v == 2)
                bag_sel = -2;
            if (v == 3) {
                CritKind(0);
                crit_quiet = true;
                crit_filter = 0;
            }
            if (v == 4)
                diy_pick.Opened();
        }
        page = v;
        return true;
    }
    if (n ==
        "res_sel") // WHY: the package still declares res_sel; the resident pick is the runtime's @sel:res
        return true;
    if (n == "catch_close") {
        catch_k = -1;
        return true;
    }
    if (n == "cpedia_close") {
        cpedia_dismissed = true;
        return Action("ui_open", 25);
    }
    if (n == "abd_close") {
        abd_dismissed = true;
        o_abd.key = ~uint64_t{0};
        return Action("ui_open", 25);
    }
    if (n == "s2_close") {
        s2_closed.Close();
        o_s2.key = ~uint64_t{0};
        return Action("ui_open", 25);
    }
    if (n == "shop_close") {
        shop_dismissed = true;
        o_shop.key = ~uint64_t{0};
        return Action("ui_open", 25);
    }
    if (n == "sold_close") {
        sold_on = false;
        return true;
    }
    if (n == "tailor_close") {
        tailor_dismissed = true;
        return Action("ui_open", 25);
    }
    if (n == "pg2_close") {
        pg2_dismissed = true;
        o_pg2.key = ~uint64_t{0};
        return Action("ui_open", 25);
    }
    if (n == "rs_close") {
        rp_closed |= 1u << rp_was;
        o_rp.key = ~uint64_t{0};
        o_rs.never = {"rs.in"};
        return true;
    }
    if (n == "rp_close") {
        // WHY: the places page covers m2 / s2 / pg2 / abd, so its Island button puts the page under it away too
        rp_closed |= 1u << rp_was;
        m2_dismissed = pg2_dismissed = abd_dismissed = true;
        s2_closed.Close();
        o_rp.key = o_m2.key = o_s2.key = o_pg2.key = o_abd.key = ~uint64_t{0};
        return Action("ui_open", 25);
    }
    if (n == "m2_close") {
        m2_dismissed = true;
        o_m2.key = ~uint64_t{0};
        return Action("ui_open", 25);
    }
    if (n == "bag_sel") {
        bag_sel = v < 0 ? -1 : v;
        return true;
    }
    if (n == "crit_kind" || n == "crit_kind_step") {
        CritKind(n == "crit_kind" ? std::clamp(v, 0, 2) : (crit_kind + 3 + (v < 0 ? -1 : 1)) % 3);
        return true;
    }
    if (n == "crit_filter") {
        crit_filter = v == crit_filter ? 0 : std::clamp(v, 0, 2);
        crit_sel = 0;
        ++crit_list;
        return true;
    }
    if (n == "flow_sel") {
        flow_sp = std::clamp(v, 0, 7);
        return true;
    }
    if (n == "crit_card") {
        const int was = crit_card.at;
        crit_card.Open(v);
        if (crit_card.asked >= 0 || (crit_card.at >= 0 && crit_card.at != was)) {
            crit_pop_ms = live::NowMs();
            crit_hand_dx = 0;
            crit_hand_dy = -24;
        }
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
        diy_pick.now = {};
        ++diy_list;
        return true;
    }
    if (n == "diy_filter") {
        int& filter = diy_pick.bench ? bench_filter : diy_filter;
        if (std::clamp(v, 0, 3) != filter)
            diy_flt_ms = live::NowMs();
        filter = std::clamp(v, 0, 3);
        diy_pick.now = {};
        ++diy_list;
        return true;
    }
    if (n == "diy_sel") {
        diy_pick.tap = std::max(v, 0);
        return true;
    }
    if (n == "phone_pg") {
        const int pg = std::clamp(v, 0, 2);
        if (pg != phone_pg) {
            phone_pg = pg;
            phone_pg_ms = live::NowMs();
        }
        return true;
    }
    if (n == "phone_open") {
        if (phone_pg_ms && live::NowMs() - phone_pg_ms < PhoneSlideMs)
            return false;
        if (!phone_available || pdrv.Busy() || v < 0 || v >= static_cast<int>(apps.size()))
            return false;
        pdrv.Start(apps[v], live::NowMs());
        return true;
    }
    return false;
}

bool Publisher::AheadReady() const {
    return !services.image_activity_ms || ahead_to < 0 ||
           ahead_q.Ready(live::NowMs(), services.image_inflight && services.image_inflight->load() > 0, services.image_activity_ms->load());
}

bool Publisher::AheadWaits() const {
    return !AheadReady() && services.ahead_own && ahead_q.Soon(live::NowMs(), ahead::OpensAt(press_first, press_ms, true), *services.ahead_own);
}

void Publisher::AskAhead(const EdenDsmodHostApi& host, const live::LiveSnapshot& s) {
    if (!services.image_activity_ms || !services.ahead_own || !host.get_i64)
        return;
    const auto flag = [&](const char* k) { return host.get_i64(host.userdata, k, 0); };
    const int look = ahead::Look(flag("@flag:panel"), flag("@flag:theme"), clock_night != 0);
    const uint64_t now = live::NowMs();
    if (press_run.empty())
        services.ahead_own->At(ahead::Shown(page, coll_open ? coll_tab : 0, cal_view.open, note_open, ui_nav > 0 && flag("@flag:chk.open") == ui_nav,
                                            ui_nav > 0 && flag("@flag:turn.open") == ui_nav));
    if (!press_run.empty()) {
        if (ahead_to >= 0 && (!ahead_q.Pressed() || ahead_q.Stale(look))) {
            // WHY: the host takes four pictures a tick, first come first served (mod_module_services.cpp), so a list asked while the store is full stands before the page's own pictures and makes them later
            if (services.ahead_own->Full()) {
                ahead_q.Turn(ahead::None);
            } else {
                auto own = services.ahead_own->Of(ahead_to);
                if (ahead_to == ahead::Pockets && s.personal_ok)
                    for (const live::Item& it : s.pockets)
                        if (!it.Empty())
                            own.push_back("icon/item/" + std::to_string(it.id) + "?s=96&trim=1");
                ahead_q.Press(ahead_to, look, now, own, *services.ahead_own);
            }
        }
    } else {
        ahead_q.Idle(look, now, prewarm_done && ahead::Asks(page_id), services.image_inflight && services.image_inflight->load() > 0,
                     services.image_activity_ms->load(), *services.ahead_own);
    }
    if (const int say = look * 100 + ahead_q.Finished() * 2 + ahead_q.Full(); host.log && std::exchange(ahead_said, say) != say)
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                 ("acnh ahead: look " + std::to_string(look) + ", " + std::to_string(ahead_q.Finished()) + " of " + std::to_string(int{ahead::Pages}) + " pages asked" +
                  (ahead_q.Full() ? ", store full" : "")).c_str());
    Out o;
    o.I("ahead.n", static_cast<int64_t>(ahead_q.now.size()));
    for (size_t i = 0; i < ahead_q.now.size(); ++i)
        o.T("ahead." + std::to_string(i), std::string{Key} + ahead_q.now[i]);
    Send(host, o);
}

bool Publisher::PressQueue(std::string_view action, int64_t argument, bool& ok) {
    if (!acnh::press::PageChange(action, argument))
        return false;
    if (action == "pr_f" && acnh::press::FlagArg(argument).nav && ui_nav == 0) {
        ok = false;
        return true;
    }
    if (press_run != action || press_arg != argument)
        press_first = live::NowMs();
    press_run = std::string{action};
    ahead_to = ahead::Asks(page_id) ? ahead::Target(action, argument) : ahead::None;
    ahead_q.Turn(ahead_to);
    press_claims = claims;
    press_arg = argument;
    press_key = acnh::press::Key(action, argument);
    press_name = action;
    press_ms = live::NowMs();
    ok = true;
    return true;
}

void Publisher::PressStamp(std::string_view action, int64_t argument) {
    if (!press_run.empty())
        return;
    press_key = acnh::press::Key(action, argument);
    press_name = action;
    press_ms = live::NowMs();
}

}
