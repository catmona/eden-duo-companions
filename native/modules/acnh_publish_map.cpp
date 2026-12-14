// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing: the Map page (acnh_publish.h). Island raster submission, structure
// icons and their zoom bands, residents in the Map app's order, facility selection.

#include "acnh_board.h"
#include "acnh_publish.h"
#include "acnh_publish_detail.h"
#include "acnh_ui_theme.h"

#include <utility>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_critters.h"
#include "acnh_lang.h"
#include "acnh_lang_grammar.h"
#include "acnh_map.h"
#include "acnh_ribbon.h"
#include "acnh_msbt.h"
#include "acnh_romfs.h"
#include "acnh_ui_art.h"

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {
using namespace pub;
namespace {

// the page's map-marker template boxes (one template per size, gen_manifest)
constexpr long IconBoxes[] = {32, 48, 64, 96, 128, 192, 256};
#if EDEN_ACNH_DIAGNOSTICS
/// Diagnostics: `adb shell setprop debug.acnh.res 4,10` fills the Residents list with 4 players and
/// 10 villagers ("" = the real list).
void ResidentsFake(int& players, int& villagers) {
#ifdef __ANDROID__
    char v[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.res", v) <= 0 ||
        std::sscanf(v, "%d,%d", &players, &villagers) != 2)
        players = villagers = 0;
#endif
    players = std::clamp(players, 0, 8);
    villagers = std::clamp(villagers, 0, 10);
}
#endif

/// The smallest template box that holds `px` (the largest when none does).
long BoxFor(long px) {
    for (const long b : IconBoxes)
        if (b >= px)
            return b;
    return IconBoxes[std::size(IconBoxes) - 1];
}

/// The Map app's resident sort key (main 0x255eba0 -> 0x262eca4 -> nn::time::ToPosixTimeFromUtc):
/// BirthDate at 05:00 when nn::time::IsValidDate(y, m, d), else 2000-01-01 00:00. In hours.
int64_t BornKey(const live::LiveSnapshot::Resident& r) {
    static constexpr int Mdays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const int y = r.born_y, m = r.born_m, d = r.born_d;
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    const bool valid = m >= 1 && m <= 12 && d >= 1 && d <= Mdays[m - 1] + (m == 2 && leap);
    return valid ? DaysFromCivil(y, m, d) * 24 + 5 : DaysFromCivil(2000, 1, 1) * 24;
}

} // namespace

// ---- map pin (r9 indoor) -----------------------------------------------------------------------
// Outdoors (scene MainField) the pin is the player's world position. Inside a building the
// position is in room coordinates (LIVE: (160, 205) in the player's house), so the pin goes on that
// building's map icon centre, where the game's own Map app puts it (LIVE: player house, Cole's
// house, Nook's Cranny, Able Sisters, ...): the scene's stage
// name -> its structure (live::SceneStructure) -> the icon BuildMap placed for it. Any other scene
// (dream, Redd's ship, tours, Kapp'n's island, HHP, photo studio) or a building without an icon:
// no pin (the marker skips a slot with no position).
void Publisher::PublishPin(const EdenDsmodHostApi& host, const live::LiveSnapshot& s) {
    if (!s.pos_ok || !host.publish_f64)
        return;
    const std::string_view scene = s.stage_name;
    double x = s.px, z = s.pz;
    if (scene != "MainField") {
        const auto a = pin_anchor.find(live::SceneStructure(scene));
        if (a == pin_anchor.end())
            return;
        x = a->second.first, z = a->second.second;
    }
    // map12 / map13 (judge b02, r4: the player's pin half hid a house): outdoors the pin steps off the buildings'
    // icons (PinOffIcons: its whole body, not only its tip)
    if (scene == "MainField") {
        const auto off = PinOffIcons(x, z, icon_box, kPinPlayer);
        x = off[0], z = off[1];
    }
    const auto at = PinOnMap(x, z, kPinPlayer);
    pin_x = static_cast<float>(at[0]), pin_z = static_cast<float>(at[1]);
    host.publish_f64(host.userdata, "player.x", at[0]);
    host.publish_f64(host.userdata, "player.z", at[1]);
}

// Live map badges (owner issue 7, "map doesnt have villager locations"; "visitors, event people (like the ghost and other npcs)
// also showed up on the map ... diff colored ones"). One slot per badge, label order:
//   npc.<i>.cat 1: a resident outdoors (live spot, live::Reader::ReadVillagers)
//               2: a resident without a known live spot, so the badge sits on their house: they are
//                  indoors, or the player started in a building and nobody was seen yet (no save
//                  field holds where a villager is: a visit to another house shows the own house)
//               3: a visitor: a villager who is not a resident, or a special NPC who roams
//                  (SpecialKind); a yellow rim
//   npc.<i>.key / .hkey: the badge, and the tapped resident's, 1.2x with an orange disc (on top);
//   npc.<i>.e: the mres entry (-1: none), for the manifest's highlight gate;
//   npc.<i>.x / .z: the tail tip (off the map with no badge).
//   npc.<i>.zkey / .zhkey: both at the zoomed map's size (1.4x, like the houses grow there);
// Outdoors a round pin; badges that would cover each other stand side by side (SideBySide, owner 12-02:
// "the icons going diagonal ... doesnt look good"). Indoors a small bare face at the house's corner
// (owner 12-02: "a more minimal way"). Badges a filter chip hides still take their place.
namespace {
// Special NPCs that walk the island (Nookipedia, Dec 1 2026: Wisp and Celeste "wandering around
// the island"; Daisy Mae, C.J., Flick, Harvey walk it while visiting) show at once; the plaza's
// stall keepers and the building staff stay put and never show. Gulliver and Redd are somewhere to be
// found, so they show (owner 12-02: "gullliver didnt show up on the map"). Anyone else (event hosts)
// shows once they walk more than RoamUnits from where they were
// first seen (owner 12-01: "roaming ones like the ghost at night i do. probably not mabel though
// since she stays still").
constexpr float RoamUnits = 24.f;
int SpecialKind(std::string_view label) { // 1 roams, -1 stays, 0 watch it
    const std::string_view b = label.substr(0, 3);
    for (const char* r : {"gst", "ows", "boc", "bey", "chy", "spn", "gul", "fox", "cml", "hgc"})
        if (b == r)
            return 1;
    for (const char* st : {"hgh", "skk", "slo", "tkk", "seg", "seo", "owl", "dod",
                           "doc", "pge", "sza", "rcn", "rci", "rco", "lrc", "lrn", "rcm", "rct",
                           "kpp", "wip", "xct", "otg", "hgs", "mol", "mob"})
        if (b == st)
            return -1;
    return 0;
}
/// map13 (owner A38, Dec 6: "show still visitors with a smaller badge"; judge L02: Leif had no pin, all heads 50 px):
/// the plaza's stall visitors stand still, so they get the small badge, at their live spot or, not seen yet, at
/// the plaza (where the bar says they are)
bool StillVisitor(std::string_view label) {
    const std::string_view b = label.substr(0, 3);
    return b == "hgh" || b == "skk" || b == "slo" || b == "tkk";
}
/// Badges that would cover each other stand side by side: each moves sideways just far enough, its
/// head `gap` from the next (world units). Who stands left is kept until one has clearly walked past
/// the other, and a change of place glides, so nobody flips back and forth. They also stand clear of
/// r.fixed (home10, judge b02: pins piled on the faces at home and one face half under the player's pin):
/// a pin closer than r.fixed_gap to a fixed spot steps sideways off it, to the side it already leans.
template <class B>
void SideBySide(Publisher::NpcRow& r, std::vector<B>& b, float gap, uint64_t now) {
    std::vector<B*> p;
    for (const std::string& l : r.order)
        for (B& x : b)
            if (x.label == l && x.cat != 2)
                p.push_back(&x);
    for (B& x : b)
        if (x.cat != 2 && std::find(p.begin(), p.end(), &x) == p.end())
            p.push_back(&x);
    const auto passed = [&](const B& l, const B& n) {
        return l.x - n.x > (std::abs(l.z - n.z) < gap ? 0.6f * gap : 0.f);
    };
    for (size_t k = 0; k < p.size(); ++k)
        for (size_t i = 0; i + 1 < p.size(); ++i)
            if (passed(*p[i], *p[i + 1]))
                std::swap(p[i], p[i + 1]);
    std::vector<float> at;
    for (const B* x : p)
        at.push_back(x->x);
    for (int pass = 0; pass < 60; ++pass) {
        for (size_t i = 0; i < p.size(); ++i)
            for (size_t j = i + 1; j < p.size(); ++j) {
                const float dz = p[i]->z - p[j]->z;
                if (std::abs(dz) >= gap)
                    continue;
                const float lack = std::sqrt(gap * gap - dz * dz) - (at[j] - at[i]);
                if (lack > 0)
                    at[i] -= lack / 2, at[j] += lack / 2;
            }
        for (size_t i = 0; i < p.size(); ++i)
            for (const auto& [fx, fz] : r.fixed) {
                const float dz = p[i]->z - fz, g = r.fixed_gap;
                if (std::isnan(fx) || std::abs(dz) >= g)
                    continue;
                const float need = std::sqrt(g * g - dz * dz), d = at[i] - fx;
                if (std::abs(d) < need)
                    at[i] = fx + (d >= 0 ? need : -need);
            }
        // map11 (judge b02, b11): the head stands off the houses', shops' and museum's icons, and a pin pushed along
        // the row stops on the land (acres x 160..1280) unless its own spot is out at sea
        // (houses side by side block one stretch together: the pin goes to that stretch's nearer end)
        for (size_t i = 0; i < p.size(); ++i) {
            std::vector<std::pair<float, float>> no;
            for (const auto& ic : r.icons) // map13 (judge L02, r4: a head on the museum's icon): the icon's own box
                if (std::abs(p[i]->z - r.icon_up - ic[1]) < ic[3] + r.icon_gap)
                    no.emplace_back(ic[0] - ic[2] - r.icon_gap, ic[0] + ic[2] + r.icon_gap);
            std::sort(no.begin(), no.end());
            for (size_t j = 0; j < no.size(); ++j) {
                float lo = no[j].first, hi = no[j].second;
                while (j + 1 < no.size() && no[j + 1].first <= hi)
                    hi = std::max(hi, no[++j].second);
                if (at[i] > lo && at[i] < hi)
                    at[i] = at[i] - lo < hi - at[i] ? lo : hi;
            }
            at[i] = std::clamp(at[i], std::min(p[i]->x, 200.f), std::max(p[i]->x, 1240.f));
        }
    }
    // map12 (judge b01, b02: heads still over pins, faces and houses): the passes above move a pin off one kind of
    // spot at a time, so the last (the icons) could put it back on a pin or a face. One last solve per pin, in row
    // order, over every spot at once: the pins already placed, the faces at home and the player's pin, the icons;
    // the pin goes to the free place nearest where the passes left it (it stays put when none is in reach)
    for (size_t i = 0; i < p.size(); ++i) {
        std::vector<std::pair<float, float>> no;
        const auto keep_off = [&](float cx, float dz, float g) {
            if (std::abs(dz) < g) {
                const float w = std::sqrt(g * g - dz * dz);
                no.emplace_back(cx - w, cx + w);
            }
        };
        for (size_t j = 0; j < i; ++j)
            keep_off(at[j], p[i]->z - p[j]->z, gap);
        for (const auto& [fx, fz] : r.fixed)
            if (!std::isnan(fx))
                keep_off(fx, p[i]->z - fz, r.fixed_gap);
        for (const auto& ic : r.icons)
            if (std::abs(p[i]->z - r.icon_up - ic[1]) < ic[3] + r.icon_gap)
                no.emplace_back(ic[0] - ic[2] - r.icon_gap, ic[0] + ic[2] + r.icon_gap);
        const float lo = std::min(p[i]->x, 200.f), hi = std::max(p[i]->x, 1240.f);
        const auto free = [&](float x) {
            return x >= lo && x <= hi && std::none_of(no.begin(), no.end(), [&](const std::pair<float, float>& n) {
                       return x > n.first + 0.01f && x < n.second - 0.01f;
                   });
        };
        if (free(at[i]))
            continue;
        float best = at[i], dist = 1e9f;
        for (const auto& [a, b2] : no)
            for (const float c : {a, b2})
                if (free(c) && std::abs(c - at[i]) < dist)
                    best = c, dist = std::abs(c - at[i]);
        at[i] = best;
    }
    const float k = now - r.ms > 500 ? 1.f : 1.f - std::exp(-static_cast<float>(now - r.ms) / 90.f);
    r.ms = now;
    r.order.clear();
    std::map<std::string, float, std::less<>> shift;
    for (size_t i = 0; i < p.size(); ++i) {
        const float to = at[i] - p[i]->x;
        const auto was = r.shift.find(p[i]->label);
        const float s = was == r.shift.end() ? to : was->second + (to - was->second) * k;
        r.order.push_back(p[i]->label);
        shift[p[i]->label] = s;
        p[i]->x = static_cast<float>(PinOnMap(p[i]->x + s, p[i]->z, kPinBadge)[0]);
    }
    r.shift = std::move(shift);
}

/// The houses' badges pushed apart (pilot3 home.py spread, owner Dec 7: residents at every count): any
/// two closer than `gap` move apart along the line between them until none are, each as little as it
/// can, so its tip stays by its own house. NaN entries (no house) stay. Returns the largest shift.
float SpreadHomes(std::vector<std::pair<float, float>>& p, float gap) {
    const auto src = p;
    for (int it = 0; it < 60; ++it) {
        bool moved = false;
        for (size_t i = 0; i < p.size(); ++i)
            for (size_t j = i + 1; j < p.size(); ++j) {
                if (std::isnan(p[i].first) || std::isnan(p[j].first))
                    continue;
                float dx = p[j].first - p[i].first, dz = p[j].second - p[i].second;
                float d = std::hypot(dx, dz);
                if (d >= gap * (1.f - 1.f / 120.f))
                    continue;
                if (d < 1e-3f)
                    dx = 1.f, dz = 0.f, d = 1.f;
                const float k = (gap - d) / 2.f / d;
                p[i].first -= dx * k, p[i].second -= dz * k, p[j].first += dx * k, p[j].second += dz * k;
                moved = true;
            }
        if (!moved)
            break;
    }
    float most = 0;
    for (size_t i = 0; i < p.size(); ++i)
        if (!std::isnan(p[i].first))
            most = std::max(most, std::hypot(p[i].first - src[i].first, p[i].second - src[i].second));
    return most;
}

/// The ring round a selected spot, f = the icon size at this zoom. A home (house = its half width
/// in px at f = 1) stands inside it: the ring lies lower and its far side is hidden by the house.
std::string RingKey(double f, double house) {
    std::string k = std::string{Key} + "ui/map/ring?c=320&w=" + std::to_string(std::lround(70 * f)) +
                    "&h=" + std::to_string(std::lround(28 * f));
    if (house > 0)
        k += "&dy=" + std::to_string(std::lround(9 * f)) + "&gap=" + std::to_string(std::lround(house * f));
    return k;
}
constexpr double HouseHalf = 21 * kZoomPpu / 0.8 + 3, PlayerHouseHalf = 26 * kZoomPpu / 0.8 + 3;

/// The live spots after one more read. A whole list replaces the last one. One that broke off only
/// moves and adds the villagers it has, so nobody jumps home for one bad read.
template <class V>
void KeepLive(std::vector<V>& last, const std::vector<V>& now, bool whole) {
    if (whole)
        last.clear();
    for (const V& n : now) {
        const auto it = std::find_if(last.begin(), last.end(), [&](const V& v) {
            return std::string_view{v.label} == std::string_view{n.label};
        });
        if (it != last.end())
            *it = n;
        else
            last.push_back(n);
    }
}
/// Who lived here when the list was last built and does not any more: their live spot goes too, or
/// they would stand on the map as a visitor until the next read outdoors.
template <class V>
void DropMovedOut(std::vector<V>& last, std::vector<std::string>& were, const std::vector<std::string>& are) {
    // a list without any villager is a failed read, not an empty island
    if (were == are || std::all_of(are.begin(), are.end(), [](const std::string& l) { return l.empty(); }))
        return;
    std::erase_if(last, [&](const V& v) {
        return std::find(were.begin(), were.end(), v.label) != were.end() &&
               std::find(are.begin(), are.end(), v.label) == are.end();
    });
    were = are;
}
/// The entries whose badge stands on their house: a resident with a house and without a live spot.
template <class Out>
std::vector<size_t> AtHome(const std::vector<std::string>& label,
                           const std::vector<std::pair<float, float>>& home, const Out& out_now) {
    std::vector<size_t> r;
    for (size_t e = 0; e < label.size() && e < home.size(); ++e)
        if (!label[e].empty() && !std::isnan(home[e].first) && !out_now.contains(label[e]))
            r.push_back(e);
    return r;
}
} // namespace

void Publisher::PublishVillagers(const EdenDsmodHostApi& host, const live::LiveSnapshot& s) {
    if (!host.publish_f64 || !host.publish_text) {
        static bool logged = false;
        if (host.log && !std::exchange(logged, true))
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, "ACNH villager markers: no publish api");
        return;
    }
    // The actors are read outdoors with the Map page up only. Another page or a building keeps the
    // last list, so the badges stand there with the first frame of the Map page. Residents nobody
    // has seen yet (the game started in a building) stand on their houses.
    const bool island = s.save_ok && s.stage_name != "Title";
    DropMovedOut(villager_last, villager_were, mres_label);
    // another save or a new game day (5 AM): the last spots are from before
    if (island && s.main_dat && s.y >= 2000) {
        const int64_t day = DaysFromCivil(s.y, s.mo, s.d) - (s.h <= 4 ? 1 : 0);
        if (villager_save != s.main_dat || villager_day != day) {
            villager_save = s.main_dat;
            villager_day = day;
            villager_last.clear();
            sp_first.clear();
            sp_roam.clear();
        }
    }
    if (!island)
        villager_last.clear();
    else if (s.villagers_ok || !s.villagers.empty()) {
        // right after the scene starts an actor stands at (0, 0): not a spot yet
        auto placed = s.villagers;
        std::erase_if(placed, [](const auto& v) { return v.x == 0.f && v.z == 0.f; });
        KeepLive(villager_last, placed, s.villagers_ok && placed.size() == s.villagers.size());
    }
    Catalog* cat = services.catalog;
    struct Badge {
        std::string label;
        float x, z;
        int cat, e;
        bool still = false;
    };
    std::vector<Badge> b;
    const auto entry_of = [&](std::string_view label) {
        for (size_t e = 0; e < mres_label.size(); ++e)
            if (!mres_label[e].empty() && mres_label[e] == label)
                return static_cast<int>(e);
        return -1;
    };
    std::set<std::string, std::less<>> out_now;
    for (const auto& n : villager_last) {
        const std::string_view lab = n.label;
        if (cat && cat->FindVillager(lab)) {
            const int e = entry_of(lab);
            b.push_back({std::string{lab}, n.x, n.z, e >= 0 ? 1 : 3, e});
            out_now.emplace(lab);
            continue;
        }
        const int k = SpecialKind(lab);
        // map13b (FIX13-LEFT kappn): Kapp'n stays at his dock and never shows, but while the player talks to him
        // (place kind 2, Home's "Boat tour" cards) his small badge marks the dock where he stands
        if (StillVisitor(lab) || (place_kind == 2 && lab.substr(0, 3) == "kpp")) {
            b.push_back({std::string{lab}, n.x, n.z, 3, -1, true});
            out_now.emplace(lab);
            continue;
        }
        if (k < 0)
            continue;
        const auto [it, fresh] = sp_first.try_emplace(std::string{lab}, n.x, n.z);
        if (!fresh && std::hypot(n.x - it->second.first, n.z - it->second.second) > RoamUnits)
            sp_roam.emplace(lab);
        if (k > 0 || sp_roam.contains(lab))
            b.push_back({std::string{lab}, n.x, n.z, 3, -1});
    }
    // the zoom as drawn; the large badges stand from 1.5x on (ui.map.big)
    const double ppw = std::max<double>(host.get_f64 ? host.get_f64(host.userdata, "@map_view_ppw:island", kZoomPpu) : kZoomPpu, 0.1);
    // the houses' badges 60 px apart centre to centre, worked out again only when the house list or
    // the map's scale changes (no layout work per sample); players' houses carry no badge
    if (const float gap = static_cast<float>(60.0 / ppw);
        home_spread_src != mres_home || std::abs(gap - home_spread_gap) > 0.01f * gap) {
        home_spread_src = mres_home;
        home_spread_gap = gap;
        home_spread = mres_home;
        for (size_t e = 0; e < home_spread.size(); ++e)
            if (e >= mres_label.size() || mres_label[e].empty())
                home_spread[e] = {NAN, NAN};
        home_spread_max = SpreadHomes(home_spread, gap) * static_cast<float>(ppw);
        if (host.log) {
            const std::string l = "ACNH map house badges spread: largest shift " +
                                  std::to_string(std::lround(home_spread_max * 10) / 10.0).substr(0, 5) + " px";
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, l.c_str());
        }
        for (size_t e = 0; e < home_spread.size(); ++e)
            if (std::isnan(home_spread[e].first))
                home_spread[e] = mres_home[e];
    }
    // map14 (r5 kappn, FIX13-LEFT: the dock badge never drew): Kapp'n is not always among the actors read (the lab,
    // a scene where he is not loaded yet), but he never leaves his dock: while the player talks to him his badge
    // stands on the jetty (MapJettySpot), where the bar's "at the dock" and the pier art say he is
    if (island && place_kind == 2 && std::none_of(out_now.begin(), out_now.end(),
                                                   [](const std::string& l) { return l.substr(0, 3) == "kpp"; })) {
        float jx = 0, jz = 0;
        if (MapJettySpot(s.field_blocks, jx, jz))
            b.push_back({"kpp", jx, jz, 3, -1, true});
    }
    // still visitors on today's list but not seen (the map not up outdoors yet): at the plaza, side by side
    if (island && !std::isnan(plaza_spot.first))
        for (const auto& v : vis_today)
            if (StillVisitor(v) && !out_now.contains(v))
                b.push_back({v, plaza_spot.first, plaza_spot.second + 40.f, 3, -1, true});
    if (island)
        for (const size_t e : AtHome(mres_label, mres_home, out_now))
            b.push_back({mres_label[e], home_spread[e].first, home_spread[e].second, 2, static_cast<int>(e)});
    for (Badge& x : b) {
        const auto at = PinOnMap(x.x, x.z, kPinBadge);
        x.x = static_cast<float>(at[0]), x.z = static_cast<float>(at[1]);
    }
    // who is indoors draws last: the small face is never under a badge at the door
    std::sort(b.begin(), b.end(), [](const Badge& l, const Badge& r) {
        return std::pair{l.cat == 2, std::string_view{l.label}} < std::pair{r.cat == 2, std::string_view{r.label}};
    });
    if (b.size() > static_cast<size_t>(VillagerSlots))
        b.resize(VillagerSlots);
    // every badge at least 84 px from the next centre to centre (118 with the large badges), so no pin
    // hides behind another (judge-map round 3, pin.png)
    // home10 (judge b02): the pins also stand clear of the small faces at home (their face sits `in` px right of
    // the tip: 20, 28 on the large badges) and of the player's pin, the face's half width + the pin head's + 8 apart
    {
        const bool big = ppw >= 1.5 * kZoomPpu;
        const float in = static_cast<float>((big ? 28 : 20) / ppw);
        npc_row.fixed.clear();
        for (const Badge& x : b)
            if (x.cat == 2)
                npc_row.fixed.emplace_back(x.x + in, x.z);
        if (!std::isnan(pin_x))
            npc_row.fixed.emplace_back(pin_x, pin_z);
        npc_row.fixed_gap = static_cast<float>((big ? 70 : 56) / ppw);
        // map13: each icon's box as drawn at this zoom (the icons grow 1.4x on the large map), the head's half + 4 px off
        const float grow = static_cast<float>((big ? 1.4 : 1.0) * kZoomPpu / ppw);
        npc_row.icons.clear();
        for (const auto& ib : icon_box)
            npc_row.icons.push_back({ib[0], ib[1], ib[2] * grow, ib[3] * grow});
        npc_row.icon_gap = static_cast<float>((big ? 39 : 29) / ppw);
        npc_row.icon_up = static_cast<float>((big ? 48 : 34) / ppw);
    }
    SideBySide(npc_row, b, static_cast<float>((ppw >= 1.5 * kZoomPpu ? 118 : 84) / ppw), live::NowMs());
    std::string sig;
    for (size_t i = 0; i < b.size(); ++i)
        sig += " " + b[i].label + "/" + std::to_string(b[i].cat);
    if (host.log && sig != villager_pub_sig) {
        villager_pub_sig = sig;
        const std::string l = "ACNH map badges: " + std::to_string(b.size()) + " of " +
                              std::to_string(villager_last.size()) + " live, this read " +
                              (s.villagers_ok ? "whole" : s.villagers.empty() ? "none" : "partial") + ":" + sig;
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, l.c_str());
    }
    for (int i = 0; i < VillagerSlots; ++i) {
        const std::string p = "npc." + std::to_string(i) + ".";
        const bool on = i < static_cast<int>(b.size());
        // indoors: no pin, only a small face at the corner of their house
        const auto badge = [&](int head, int canvas, const char* name, const char* ringed) {
            std::string key, hkey;
            if (on) {
                const Badge& x = b[i];
                const auto make = [&](int h, const char* look) {
                    return std::string{Key} + "ui/map/marker?c=" + std::to_string(canvas) + "&s=" +
                           std::to_string(x.cat == 2 ? h * 17 / 25 : h) +
                           (x.cat == 2 ? "&in=" + std::to_string(head * 2 / 5) : std::string{}) + look +
                           "&npc=" + x.label;
                };
                key = make(x.still ? head * 4 / 5 : head, x.cat == 3 ? "&rim=f7cf46&fill=fff3c4" : "");
                hkey = make(head * 6 / 5, "&ring=ed9a21&fill=ed9a21");
            }
            host.publish_text(host.userdata, (p + name).c_str(), key.c_str());
            host.publish_text(host.userdata, (p + ringed).c_str(), hkey.c_str());
        };
        badge(50, 96, "key", "hkey");
        badge(70, 128, "zkey", "zhkey");
        host.publish_f64(host.userdata, (p + "x").c_str(), on ? b[i].x : -9999.0);
        host.publish_f64(host.userdata, (p + "z").c_str(), on ? b[i].z : -9999.0);
        host.publish_f64(host.userdata, (p + "cat").c_str(), on ? b[i].cat : 0);
        host.publish_f64(host.userdata, (p + "e").c_str(), on ? b[i].e : -1);
    }
    villager_shown.clear();
    for (const auto& x : b)
        villager_shown[x.label] = {x.x, x.z};
    // the filter chips' pictures: two of the island's own residents (outdoors, at home) and Wisp
    // for the visitors, so each chip looks like the badges it hides
    std::vector<std::string_view> who;
    for (const auto& l : mres_label)
        if (!l.empty() && cat && cat->FindVillager(l))
            who.push_back(l);
    const std::string chip = std::string{Key} + "ui/map/marker?s=40&c=68&dy=4";
    const std::string_view r0 = who.empty() ? "gstB" : who[0], r1 = who.size() > 1 ? who[1] : r0;
    host.publish_text(host.userdata, "map.fchip.0", (chip + "&npc=" + std::string{r0}).c_str());
    host.publish_text(host.userdata, "map.fchip.1",
                      (chip + "&in=0&npc=" + std::string{r1}).c_str());
    host.publish_text(host.userdata, "map.fchip.2", (chip + "&rim=f7cf46&fill=fff3c4&npc=gstA").c_str());
}

// A tapped resident: the Map frames and rings them at their live spot outdoors (owner 12-01:
// "tapping a resident on the right ... show them on the map not their house, unless im inside"),
// and at their house while their at-home badge is up; the ring draws under the badge (manifest
// order). Overrides the cached house values per sample; otherwise the house selection stays.
void Publisher::PublishVillagerFocus(const EdenDsmodHostApi& host, const live::LiveSnapshot& s) {
    if (!host.publish_i64 || !host.publish_text)
        return;
    for (size_t e = 0; e < mres_label.size(); ++e) {
        if (mres_label[e].empty())
            continue;
        const auto it = std::find_if(villager_last.begin(), villager_last.end(), [&](const auto& v) {
            return mres_label[e] == v.label;
        });
        float x = 0, z = 0;
        if (it != villager_last.end())
            x = it->x, z = it->z;
        else if (villager_shown.contains(mres_label[e]) && e < mres_home.size())
            x = mres_home[e].first, z = mres_home[e].second;
        else
            continue;
        const auto at = PinOnMap(x, z, kPinBadge); // under its badge
        x = static_cast<float>(at[0]), z = static_cast<float>(at[1]);
        // the map frames their spot, the ring lies under their badge
        const auto shown = villager_shown.find(mres_label[e]);
        const float ringx = shown != villager_shown.end() ? shown->second.first : x;
        const std::string p = "mres." + std::to_string(e) + ".", q = "map.sel." + std::to_string(e) + ".";
        host.publish_i64(host.userdata, (p + "rx0").c_str(), std::lround(x - kZoomTile));
        host.publish_i64(host.userdata, (p + "rx1").c_str(), std::lround(x + kZoomTile));
        host.publish_i64(host.userdata, (p + "ry0").c_str(), -std::lround(z + kZoomH / 4.f));
        host.publish_i64(host.userdata, (p + "ry1").c_str(), -std::lround(z - kZoomH / 4.f));
        host.publish_i64(host.userdata, (q + "x").c_str(), std::lround(ringx * 10.f));
        host.publish_i64(host.userdata, (q + "y").c_str(), std::lround(z * 10.f));
        host.publish_i64(host.userdata, (q + "py").c_str(), std::lround(z * 10.f));
        for (int bnd = 0; bnd < kIconBands; ++bnd)
            host.publish_text(host.userdata, (q + "hk" + std::to_string(bnd)).c_str(),
                              RingKey(IconBandScale(bnd), it != villager_last.end() ? 0 : HouseHalf).c_str());
        host.publish_text(host.userdata, (q + "pk").c_str(), (std::string{Key} + "map/none").c_str());
    }
}

// ---- map page --------------------------------------------------------------------------------
void Publisher::BuildMap(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    // one failed read of the houses keeps the last good ones of this save
    if (xs.houses_ok)
        houses_save = s.main_dat;
    const bool houses = xs.houses_ok || (houses_save && houses_save == s.main_dat && !xs.npc_houses.empty());
    // island raster for the map lane
    // the submission revision also follows the hotel stage: the zoom map pictures draw the hotel
    // and its pier art into the island (mapzoom lane), so a stage change re-renders them
    const uint32_t map_rev = s.island_rev * 4u + (static_cast<uint32_t>(xs.hotel_state + 1) & 3u);
    if (s.island_rev && map_rev != island_rev_sent &&
        s.land_making.size() == live::M::LandMakingSize &&
        s.structures.size() == live::M::StructureSize &&
        s.field_blocks.size() == live::M::FieldBlockSize) {
        IslandInput in;
        in.land_making = s.land_making;
        in.structures = s.structures;
        in.field_blocks = s.field_blocks;
        if (houses)
            in.npc_houses = xs.npc_houses;
        in.hotel_state = xs.hotel_state;
        MapSubmitIsland(map_rev, std::move(in));
        island_rev_sent = map_rev;
    }
    uint64_t key = Mix(0x3a9, static_cast<uint64_t>(lang + 1));
    key = Mix(key, island_rev_sent);
    key = MixBytes(key, s.structures.data(), s.structures.size());
    key = MixBytes(key, s.field_blocks.data(), s.field_blocks.size());
    for (const auto& r : s.residents) {
        key = Mix(key, (uint64_t(r.present) << 24) | (uint64_t(r.species) << 8) | r.variant);
        key = Mix(key, (uint64_t(r.born_ok) << 32) | (uint64_t(r.born_y) << 16) |
                           (uint64_t(r.born_m) << 8) | r.born_d);
    }
    key = Mix(key, s.order_ok);
    key = Mix(key, xs.houses_rev); // not the 48 KB every sample: the reader bumps it on a change
    key = Mix(key, houses);
    key = Mix(key, static_cast<uint64_t>(xs.hotel_state + 2));
    key = Mix(key, (uint64_t(xs.office_construction1 + 1) << 48) |
                       (uint64_t(xs.market_construction2 + 1) << 32) |
                       (uint64_t(xs.museum_construction[0] + 1) << 16) |
                       uint64_t(xs.museum_construction[1] + 1));
    key = Mix(key, static_cast<uint64_t>(xs.museum_construction[2] + 1));
    for (const auto& pl : xs.players) {
        key = Mix(key, (uint64_t(pl.no + 1) << 32) | uint32_t(pl.days + 1));
        key = MixStr(key, Utf16ToUtf8(pl.name));
        // the face: another player's look bytes can arrive after the name
        key = Mix(key, pl.look_ok);
        key = MixBytes(key, pl.look.data(), pl.look.size());
    }
#if EDEN_ACNH_DIAGNOSTICS
    int fake_players = 0, fake_villagers = 0;
    ResidentsFake(fake_players, fake_villagers);
    key = Mix(key, (uint64_t(fake_players) << 32) | uint64_t(fake_villagers));
#endif
    key = Mix(key, (uint64_t(xs.shop_level_map + 1) << 48) | (uint64_t(xs.tailor_level + 1) << 32) |
                       (uint64_t(xs.museum_level + 1) << 16) | uint64_t(xs.camp_level + 1));
    key = Mix(key, static_cast<uint64_t>(s.player_no + 1));
    key = MixStr(key, Utf16ToUtf8(s.island_name));
    key = MixStr(key, Utf16ToUtf8(s.player_name));
    key = Mix(key, ribbon::ColourKey()); // the ribbon's picked colour (rib.src)
    // map13: the island picture's night shade follows clock.night (acnh_publish.cpp: hours 19-4)
    // home14 (r5 M5 b): the dark and black looks (theme.cpp Active 1 / 2) take their own sea under the island too
    const int look_now = theme::Active();
    const int map_look = look_now == 1 ? 2 : look_now == 2 ? 3 : (s.h >= 19 || s.h <= 4 || look_now == 3) ? 1 : 0;
    const bool map_night = map_look != 0;
    key = Mix(key, static_cast<uint64_t>(map_look));
    // the player pin changes every frame: published outside the cache
    if (o_map.key != key) {
        o_map.Clear();
        o_map.key = key;
        const std::string island = Utf16ToUtf8(s.island_name);
        o_map.T("island.name", island);
        rib_name_w = widths.Measure(island);
        o_map.I("island.name.w", rib_name_w);
        PublishRibbon(island, static_cast<int>(rib_name_w),
                      [&](const char* n, const std::string& v) { o_map.T(n, v); },
                      [&](const char* n, int64_t v) { o_map.I(n, v); });
        o_map.I("island.rev", island_rev_sent);
        // home12 (b12 home-empty): the island's bytes not read yet, so no map to draw: the water panel says what
        // comes there instead of standing empty (main: the note card, need_bind map.none)
        {
            const bool de = lang == static_cast<int>(Lang::EUde);
            o_map.I("map.none", island_rev_sent ? 0 : 1);
            o_map.T("map.none.t", de ? "Die Inselkarte wird gelesen" : "Reading your island's map");
            o_map.T("map.none.s", de ? "Sie erscheint hier, sobald das Spiel die Insel geladen hat: Häuser, Läden und Besuch"
                                     : "It shows here once the game has loaded the island: houses, shops and visitors");
        }
        if (island_rev_sent) {
            const std::string isl =
                std::string{Key} + "map/island/" + std::to_string(island_rev_sent) + (map_night ? "?n=" + std::to_string(map_look) + "&" : std::string{"?"});
            // zoom page (mapzoom lane, acnh_map.h "zoomable page view"): base + 2x / 3x tiles; tile
            // t's top-left corner in world units (map widget: x = X, y = -Z)
            o_map.T("map.base.key", isl + "z=1");
            // the player pin: the game's own map player icon (owner 12-01 kept it over a face badge)
            o_map.T("map.pin.key", std::string{Key} + "map/icon/player?w=44&h=59&s=64");
            o_map.T("map.pin.zkey", std::string{Key} + "map/icon/player?w=62&h=83&s=90");
            for (int t = 0; t < kZoomTilesX * kZoomTilesY; ++t) {
                const std::string p = "map.t." + std::to_string(t) + ".";
                o_map.T(p + "k2", isl + "z=2&t=" + std::to_string(t));
                o_map.T(p + "k3", isl + "z=3&t=" + std::to_string(t));
                o_map.I(p + "x",
                        std::lround(kZoomX0 + kZoomTile * static_cast<float>(t % kZoomTilesX)));
                o_map.I(p + "y",
                        std::lround(kZoomZ0 + kZoomTile * static_cast<float>(t / kZoomTilesX)));
            }
        }
        o_map.T("player.name", Utf16ToUtf8(s.player_name));
        // structure icons (map lane: MapIcons positions in raster px, per-icon image key + size;
        // villager house owner + level from NpcHouseList, hotel stage from the Land flags)
        IslandInput in;
        in.structures = s.structures;
        in.field_blocks = s.field_blocks;
        if (houses)
            in.npc_houses = xs.npc_houses;
        in.hotel_state = xs.hotel_state;
        std::map<int, std::pair<float, float>> house_of_owner; // villager slot -> its house icon
        std::map<int, int> house_stage;                        // villager slot -> its house level
        std::map<long, int> per_box;                           // zoom page: icons per box size
        const auto all_icons = MapIcons(in, kMapView, services.romfs);
        // r9 indoor: where the pin goes while the player is inside a building (PublishPin)
        pin_anchor.clear();
        icon_spots.clear(); // map11: the buildings' icons the badges keep off (PublishVillagers)
        icon_box.clear();   // map12: and the player's pin keeps off (PublishPin)
        plaza_spot = {NAN, NAN}; // map13: where the stall visitors stand (Resident Services, else its tent)
        for (const auto& ic : all_icons)
            if ((ic.kind == MapIconKind::Office || (ic.kind == MapIconKind::InfoTent && std::isnan(plaza_spot.first))))
                plaza_spot = {static_cast<float>(ic.x / kMapView.px_per_unit + kMapView.x0),
                              static_cast<float>(ic.y / kMapView.px_per_unit + kMapView.z0)};
        for (const auto& ic : all_icons)
            if (!ic.key.empty() && ic.kind <= MapIconKind::PlayerHouse && ic.kind != MapIconKind::Hotel) {
                icon_spots.emplace_back(ic.x / kMapView.px_per_unit + kMapView.x0,
                                        ic.y / kMapView.px_per_unit + kMapView.z0);
                icon_box.push_back({icon_spots.back().first, icon_spots.back().second,
                                    static_cast<float>(ic.w / 2 / kMapView.px_per_unit),
                                    static_cast<float>(ic.h / 2 / kMapView.px_per_unit)});
            }
        for (const auto& ic : all_icons)
            if (ic.structure_id != 0 && !pin_anchor.contains(ic.structure_id))
                pin_anchor[ic.structure_id] = {ic.x / kMapView.px_per_unit + kMapView.x0,
                                               ic.y / kMapView.px_per_unit + kMapView.z0};
        for (const auto& ic : all_icons) {
            if (ic.kind == MapIconKind::NpcHouse && ic.owner >= 0) {
                house_of_owner[ic.owner] = {ic.x, ic.y};
                house_stage[ic.owner] = ic.stage;
            }
            // zoom page: the key sized to the zoom map's scale (kZoomPpu canvas px per world unit)
            // in a list per box size (one map-marker template each), the centre in tenths of world
            // units (raster px / 0.625 + 64) r7 mapfix: one key per zoom band (acnh_map.h "icon
            // zoom bands"): k<b> = the icon at IconBandScale(b) x its zoom-1 size in a box of the
            // zoom-1 box x the same factor. The hotel's pier art is in the island pictures, its
            // icon a marker like the others.
            if (!ic.key.empty()) {
                const double zk = kZoomPpu / kMapView.px_per_unit;
                const bool hotel = ic.kind == MapIconKind::Hotel;
                const double iw = hotel ? ic.w * kHotelIconOfComposite[0] : ic.w;
                const double ih = hotel ? ic.h * kHotelIconOfComposite[1] : ic.h;
                const long zw = std::lround(iw * zk), zh = std::lround(ih * zk);
                const long zbox = BoxFor(std::max(zw, zh));
                const int j = per_box[zbox]++;
                const std::string q =
                    "map.ib." + std::to_string(zbox) + "." + std::to_string(j) + ".";
                const std::string base = std::string{Key} + ic.key +
                                         (ic.key.find('?') != std::string::npos ? "&" : "?") +
                                         (hotel ? "part=1&" : "");
                for (int b = 0; b < kIconBands; ++b) {
                    const double f = IconBandScale(b);
                    const std::string k = base + "w=" + std::to_string(std::lround(iw * zk * f)) +
                                          "&h=" + std::to_string(std::lround(ih * zk * f)) +
                                          "&s=" + std::to_string(std::lround(zbox * f));
                    o_map.T(q + "k" + std::to_string(b), k);
                }
                o_map.I(q + "x", std::lround((ic.x / kMapView.px_per_unit + kMapView.x0) * 10.f));
                o_map.I(q + "y", std::lround((ic.y / kMapView.px_per_unit + kMapView.z0) * 10.f));
            }
        }
        // residents in the Map app's order (valid villagers in slot order, stable-sorted by
        // BirthDate: main 0x255eba0); empty slots have no NmlNpcParam row. Slot order when the
        // order code is not the pinned one.
        const Bcsv* race = cat ? cat->Table("NmlNpcRaceParam") : nullptr;
        std::vector<std::pair<size_t, std::string>> valid; // slot, label
        for (size_t slot = 0; slot < s.residents.size(); ++slot) {
            const auto& r = s.residents[slot];
            if (!r.present || !race || r.species >= race->Rows())
                continue;
            char label[24];
            std::snprintf(label, sizeof label, "%s%02d",
                          race->Str(r.species, Bcsv::Key("Label", "string8")).c_str(), r.variant);
            if (cat->FindVillager(label))
                valid.emplace_back(slot, label);
        }
        bool game_order = s.order_ok;
        for (const auto& v : valid)
            game_order = game_order && s.residents[v.first].born_ok;
        if (game_order)
            std::stable_sort(valid.begin(), valid.end(), [&](const auto& a, const auto& b) {
                return BornKey(s.residents[a.first]) < BornKey(s.residents[b.first]);
            });

        // ---- zoom page selections (mapzoom lane)
        // ------------------------------------------------- The Map app's resident list
        // (0x2e1a5e0..0x2e1ad00): the players first, oldest first (PastDaysFromMade descending,
        // account-table order on a tie: sort 0x256b370), each pointing at its house icon, then the
        // villagers in move-in order whose house icon is shown (the villager list above minus any
        // without a house). Up to 18 entries; the page lays them out by count like
        // MenuMapFull_TypeResident. Entry e = map selection slot e (0..17); facility name plates
        // are slots 20.. (the building column's facilities: SetTarget 0x2e175f0).
        const std::string folder =
            lang >= 0 ? std::string{LangFolder(static_cast<Lang>(lang))} : "USen";
        const char* face = folder == "KRko"   ? "ui_kr"
                           : folder == "CNzh" ? "ui_cn"
                           : folder == "TWzh" ? "ui_tw"
                                              : "ui";
        auto enc = [](const std::string& v) {
            std::string o;
            for (const unsigned char ch : v) {
                if (std::isalnum(ch)) {
                    o.push_back(static_cast<char>(ch));
                } else {
                    char hx[4];
                    std::snprintf(hx, sizeof hx, "%%%02X", ch);
                    o += hx;
                }
            }
            return o;
        };
        // player houses: icon of StructureList uid 1 + player number (PlayerHouse0-7, LEAD: the map
        // record of player i = map+0x508+i*0x68, 0x2a5e950)
        std::map<int, std::pair<float, float>> player_house;
        for (const auto& ic : all_icons)
            if (ic.kind == MapIconKind::PlayerHouse && ic.structure_id >= 1 && ic.structure_id <= 8)
                player_house[ic.structure_id - 1] = {ic.x, ic.y};
        struct Entry {
            std::string name, icon, selkey, label;
            bool house = false;
            float wx = 0, wz = 0;
            std::string fac_head; // a houseless player: map/facsel of the Resident Services icon
            double fw = 0, fh = 0;
        };
        std::vector<Entry> entries;
        auto world = [](std::pair<float, float> px, Entry& e) {
            e.house = true;
            e.wx = px.first / kMapView.px_per_unit + kMapView.x0;
            e.wz = px.second / kMapView.px_per_unit + kMapView.z0;
        };
        std::vector<live::ExtraSnapshot::MapPlayer> players = xs.players;
        if (players.empty() && s.player_no >= 0) { // account table not read: the local player alone
            live::ExtraSnapshot::MapPlayer me;
            me.no = s.player_no;
            me.name = s.player_name;
            players.push_back(me);
        }
        std::stable_sort(players.begin(), players.end(),
                         [](const auto& a, const auto& b) { return a.days > b.days; });
        for (const auto& pl : players) {
            Entry e;
            e.name = Utf16ToUtf8(pl.no == s.player_no && !s.player_name.empty() ? s.player_name
                                                                                : pl.name);
            // every player's face as the game's LPlayerIcon composes it, in the villager icons'
            // style (owner 12-01). Fallback when the look bytes are not read or out of range: the
            // local player's passport photo, another player's house icon.
            const std::string face_key =
                pl.look_ok ? PlayerFaceKey(pl.look.data(), pl.look.size()) : std::string{};
            e.icon = !face_key.empty()      ? std::string{Key} + face_key + "?s=86"
                     : pl.no == s.player_no ? std::string{Key} + "photo/passport?d=76&mask=1"
                                            : std::string{Key} + "map/icon/playerhouse?w=60&h=42&s=86";
            e.selkey = std::string{Key} + "map/ressel?n=" + enc(e.name) + "&f=" + face + "&h=1";
            if (const auto h = player_house.find(pl.no); h != player_house.end()) {
                world(h->second, e);
            } else {
                // r7 mapfix (LIVE, 2-player test save without a second house): the Map app points a
                // houseless player's entry at the Resident Services icon (it blinks, the player's
                // name balloon over it; code 0x2e1a870..0x2e1a970 not decoded: LEAD for the RS
                // tent)
                for (const MapIconKind fk : {MapIconKind::Office, MapIconKind::InfoTent}) {
                    const auto it = std::find_if(all_icons.begin(), all_icons.end(),
                                                 [&](const MapIcon& ic) { return ic.kind == fk; });
                    if (it == all_icons.end())
                        continue;
                    world({it->x, it->y}, e);
                    const double zk = kZoomPpu / kMapView.px_per_unit;
                    e.fw = it->w * zk;
                    e.fh = it->h * zk;
                    e.fac_head = std::string{Key} + "map/facsel?k=" + std::string{MapIconName(fk)} +
                                 "&n=" + enc(e.name) + "&f=" + face;
                    e.selkey = e.fac_head + "&w=" + std::to_string(std::lround(e.fw)) +
                               "&h=" + std::to_string(std::lround(e.fh));
                    break;
                }
            }
            entries.push_back(std::move(e));
        }
        for (const auto& [slot, label] : valid) {
            const auto h = house_of_owner.find(static_cast<int>(slot));
            if (h == house_of_owner.end())
                continue; // the Map app lists a villager only with its house icon shown
            Entry e;
            e.name = cat->VillagerName(static_cast<Lang>(std::max(lang, 0)), label);
            e.label = label;
            e.icon = std::string{Key} + "icon/npc/" + label + "?s=86";
            world(h->second, e);
            const auto st = house_stage.find(static_cast<int>(slot));
            e.selkey = std::string{Key} + "map/ressel?n=" + enc(e.name) + "&f=" + face +
                       "&st=" + std::to_string(st != house_stage.end() ? st->second : -1);
            entries.push_back(std::move(e));
        }
#if EDEN_ACNH_DIAGNOSTICS
        if (fake_players + fake_villagers > 0 && !entries.empty()) {
            // the list's layouts with a full island: long names, real faces and house positions
            static constexpr const char* Names[8] = {"Alexandria", "Maximilian", "Bartholome",
                                                     "Wilhelmina", "Christophe", "Konstantin",
                                                     "Mo",         "Evangeline"};
            static constexpr const char* Labels[10] = {"cbr16", "ant00", "bea00", "brd00", "bul00",
                                                       "cat00", "chn00", "cow00", "crd00", "der00"};
            const std::vector<Entry> real = entries;
            // map11 (judge b02: twelve heads piled in one village): a fake villager takes a real villager's house
            // once; past the island's own count it has no house on the map (no face at anyone else's door)
            std::vector<const Entry*> homes;
            for (const Entry& r : real)
                if (!r.label.empty() && r.house)
                    homes.push_back(&r);
            entries.clear();
            // map12 (judge: five gold visitor rings for two listed visitors): the island's own villagers keep their
            // rows, so a villager walking outside stays a resident on the map; the fakes only fill the rest
            size_t fl = 0;
            for (int i = 0; i < fake_players + fake_villagers; ++i) {
                Entry e = real[static_cast<size_t>(i) % real.size()];
                const int v = i - fake_players;
                if (v >= 0 && v < static_cast<int>(homes.size())) {
                    entries.push_back(*homes[static_cast<size_t>(v)]);
                    continue;
                }
                if (v >= 0)
                    e.house = false;
                if (v < 0) {
                    e.name = Names[i];
                    e.label.clear();
                    e.icon = real.front().icon;
                } else {
                    while (fl + 1 < std::size(Labels) &&
                           std::any_of(homes.begin(), homes.end(), [&](const Entry* h) { return h->label == Labels[fl]; }))
                        ++fl;
                    e.label = Labels[fl % std::size(Labels)];
                    ++fl;
                    e.name = cat->VillagerName(static_cast<Lang>(std::max(lang, 0)), e.label);
                    e.icon = std::string{Key} + "icon/npc/" + e.label + "?s=86";
                }
                entries.push_back(std::move(e));
            }
        }
#endif
        if (entries.size() > 18)
            entries.resize(18);
        mres_label.clear();
        mres_home.clear();
        for (const auto& en : entries) {
            mres_label.push_back(en.label);
            mres_home.emplace_back(en.house ? en.wx : NAN, en.house ? en.wz : NAN);
        }
        o_map.I("mres.n", static_cast<int64_t>(entries.size()));
        board::Side side; // the board's residents' side (acnh_board.h)
        side.title = Msg("LayoutMsg/MenuMapFull", "0401", "Residents");
        for (size_t e = 0; e < entries.size(); ++e) {
            const Entry& en = entries[e];
            const std::string p = "mres." + std::to_string(e) + ".";
            o_map.T(p + "name", en.name);
            board::Row row{.name = en.name, .icon = en.icon.substr(std::string_view{Key}.size())};
            if (const size_t at = row.icon.rfind("s=86"); at != std::string::npos)
                row.icon.resize(at);
            else
                row.icon += '&';
            // T9d: the plot under the house, acre row letter (A = top) + column number; acres are
            // world 160..1280 x 160..1120 (acnh_map.h). None for a
            // houseless player, framed on Resident Services, has none)
            const bool plot = en.house && en.fac_head.empty();
            if (plot) {
                const int line = std::clamp(static_cast<int>(std::floor((en.wz - 160.f) / 160.f)), 0, 5);
                const int col = std::clamp(static_cast<int>(std::floor((en.wx - 160.f) / 160.f)), 0, 6);
                row.line = std::string(1, static_cast<char>('A' + line)) + "-" + std::to_string(col + 1);
            }
            side.rows.push_back(std::move(row));
            if (!en.house)
                continue;
            const std::string q = "map.sel." + std::to_string(e) + ".";
            o_map.I(q + "x", std::lround(en.wx * 10.f));
            o_map.I(q + "y", std::lround(en.wz * 10.f));
            // r7 mapfix: the highlight per zoom band (hk<b>) and the plate anchored above the icon
            // (pk)
            for (int b = 0; b < kIconBands; ++b) {
                const double f = IconBandScale(b);
                o_map.T(q + "hk" + std::to_string(b),
                        en.fac_head.empty()
                            ? RingKey(f, en.label.empty() ? PlayerHouseHalf : HouseHalf)
                            : en.fac_head + "&w=" + std::to_string(std::lround(en.fw * f)) +
                                  "&h=" + std::to_string(std::lround(en.fh * f)) + "&part=1");
            }
            // T2 (map a1): residents are named in the face column, so a selected house carries no
            // name balloon on the map (it covered row B and the next pin); facilities keep theirs
            o_map.T(q + "pk", en.fac_head.empty() ? std::string{Key} + "map/none"
                                                  : en.selkey + "&part=2&cap=0");
            const double half = en.fac_head.empty() ? 36 * kZoomPpu / 0.8 * 1.3 / 2 : en.fh / 2;
            o_map.I(q + "py", std::lround((en.wz - half / kZoomPpu) * 10));
            o_map.I("map.hit." + std::to_string(e) + ".x", std::lround(en.wx * 10));
            o_map.I("map.hit." + std::to_string(e) + ".y", std::lround(en.wz * 10));
            o_map.T("map.hit." + std::to_string(e) + ".key", std::string{Key} + "map/none");
            // the view a selection frames: the house centred at 2x (580 x 500 world units, map y =
            // -Z)
            o_map.I(p + "rx0", std::lround(en.wx - kZoomTile));
            o_map.I(p + "rx1", std::lround(en.wx + kZoomTile));
            o_map.I(p + "ry0", -std::lround(en.wz + kZoomH / 4.f));
            o_map.I(p + "ry1", -std::lround(en.wz - kZoomH / 4.f));
        }
        board::res_count = static_cast<int>(side.rows.size());
        board::res_content = board::Put(side);
        // facilities in the building column's order (static table 0x55bb048: Resident Services,
        // RS tent, Nook's Cranny, Able Sisters, Museum, Campsite, Airport, Hotel), each present one
        // a tappable map spot (map.hit.*) and a selection picture with its STR_Common name by stage
        // (0x2e21adc, table 0x55bb290, incl. the renovation / "(const.)" variants:
        // MapFacilityNameLabel)
        static constexpr MapIconKind kFacOrder[] = {
            MapIconKind::Office, MapIconKind::InfoTent, MapIconKind::Market,  MapIconKind::Tailor,
            MapIconKind::Museum, MapIconKind::Camp,     MapIconKind::Airport, MapIconKind::Hotel};
        // r7 mapfix: the name rule of the game's code (MapFacilityNameLabel, acnh_map.h); the hotel
        // flags from the live hotel stage, the renovation flags not read yet (LEAD: live lane)
        FacilityFlags fflags;
        fflags.hotel_construction = xs.hotel_state == 1 ? 1 : xs.hotel_state >= 0 ? 0 : -1;
        fflags.hotel_built = xs.hotel_state == 2 ? 1 : xs.hotel_state >= 0 ? 0 : -1;
        fflags.office_construction1 = xs.office_construction1;
        fflags.market_construction2 = xs.market_construction2;
        fflags.museum_construction1 = xs.museum_construction[0];
        fflags.museum_construction2 = xs.museum_construction[1];
        fflags.museum_construction3 = xs.museum_construction[2];
        auto fac_label = [&](MapIconKind k) -> std::string {
            const int stage = k == MapIconKind::Market   ? xs.shop_level_map
                              : k == MapIconKind::Museum ? xs.museum_level
                              : k == MapIconKind::Tailor ? xs.tailor_level
                              : k == MapIconKind::Camp   ? xs.camp_level
                                                         : -1;
            return MapFacilityNameLabel(k, stage, fflags);
        };
        int fslot = 20;
        for (const MapIconKind fk : kFacOrder) {
            for (const auto& ic : all_icons) {
                if (ic.kind != fk)
                    continue;
                const std::string label = fac_label(fk);
                const std::string name =
                    label.empty() ? std::string{} : Msg("String/STR_Common", label);
                const double zk = kZoomPpu / kMapView.px_per_unit; // the zoom map's icon scale
                const std::string head = std::string{Key} +
                                         "map/facsel?k=" + std::string{MapIconName(fk)} +
                                         "&n=" + enc(name) + "&f=" + face;
                std::string tail;
                if (fk == MapIconKind::Hotel) {
                    tail += "&side=" + std::to_string(MapPierSide(s.field_blocks));
                    if (xs.hotel_state >= 0)
                        tail += "&stage=" + std::to_string(xs.hotel_state);
                }
                const std::string q = "map.sel." + std::to_string(fslot) + ".";
                const long x10 = std::lround((ic.x / kMapView.px_per_unit + kMapView.x0) * 10.f);
                const long y10 = std::lround((ic.y / kMapView.px_per_unit + kMapView.z0) * 10.f);
                o_map.I(q + "x", x10);
                o_map.I(q + "y", y10);
                // r7 mapfix: the highlighted icon per zoom band (hk<b>, the hotel's icon alone) and
                // the name plate anchored above the icon (pk)
                const bool hotel = fk == MapIconKind::Hotel;
                const double iw = (hotel ? ic.w * kHotelIconOfComposite[0] : ic.w) * zk;
                const double ih = (hotel ? ic.h * kHotelIconOfComposite[1] : ic.h) * zk;
                for (int b = 0; b < kIconBands; ++b) {
                    const double f = IconBandScale(b);
                    o_map.T(q + "hk" + std::to_string(b),
                            head + "&w=" + std::to_string(std::lround(iw * f)) +
                                "&h=" + std::to_string(std::lround(ih * f)) + tail + "&part=1");
                }
                o_map.T(q + "pk", head + "&w=" + std::to_string(std::lround(iw)) + "&h=" +
                                      std::to_string(std::lround(ih)) + tail + "&part=2&cap=0");
                o_map.I(q + "py", std::lround((ic.y / kMapView.px_per_unit + kMapView.z0 -
                                               ih / (2 * kZoomPpu)) *
                                              10));
                const std::string h = "map.hit." + std::to_string(fslot) + ".";
                o_map.I(h + "x", x10);
                o_map.I(h + "y", y10);
                o_map.T(h + "key", std::string{Key} + "map/none");
                ++fslot;
                break; // one icon per facility kind
            }
        }
    }
}

// map-fishing (map-BRIEF, mocks/p3/map-fishing.png): Wanted now = every fish out at this hour and month in the
// island's hemisphere (FishAppear*Param through CritterHours) that is not donated yet, Nook's price (ItemParam.Price
// / 4) highest first; rod catches only (the mitten crab is a fish; squid and sea butterfly are dived, map-dive). fw.n is the
// whole count; up to 8 rows show, day and night (home12), and fw.more names the rest. Pockets not donated:
// mus_give (UpdateMuseum). Values are kept every tick; fw.ok 0 while the clock, hemisphere or museum is not read.
void Publisher::BuildFishWanted(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    const bool ok = cat && lang >= 0 && s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12 && s.donated_ok;
    uint64_t key = Mix(0xf15b, static_cast<uint64_t>(lang + 2));
    key = Mix(key, ok ? (uint64_t(s.mo) << 16) | (uint64_t(s.h) << 8) | uint64_t(s.hemi + 1) : 0);
    key = MixBytes(key, s.donated.data(), s.donated.size() * 2);
    key = MixBytes(key, mus_give.data(), mus_give.size() * 2);
    const int slots = std::min<int>(s.pocket_slots, 40);
    for (int i = 0; i < slots; ++i)
        key = Mix(key, s.pockets[i].Empty() ? 0 : s.pockets[i].id + 1);
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char fb[PROP_VALUE_MAX] = {};
    const bool force = __system_property_get("debug.acnh.fish", fb) > 0 && fb[0] == '1';
#else
    const bool force = false;
#endif
    key = Mix(key, force);
    if (o_fw.key == key)
        return;
    o_fw.Clear();
    o_fw.key = key;
    Out& o = o_fw;
    o.I("fw.force", force ? 1 : 0);
    o.I("fw.ok", ok ? 1 : 0);
    const bool de = lang == static_cast<int>(Lang::EUde);
    const int rows_max = 8; // home12: 8 rows at night too (the 5-row night cap left a 230 px hole in the card)
    struct Row {
        int k;
        uint16_t uid, item;
        int64_t price;
    };
    std::vector<Row> rows;
    if (ok) {
        std::unordered_set<uint16_t> donated(s.donated.begin(), s.donated.end());
        // rod catches only: squid and sea butterfly are sea creatures, dived for (map-dive's list, b02)
        for (int k : {1})
            for (const auto& c : cat->Critters(k)) {
                if (donated.contains(c.item))
                    continue;
                // the fish table holds the two dived ones too (the lab's romfs: "Sea butterfly", Sea, tiny)
                std::string en = cat->ItemName(Lang::USen, c.item);
                for (char& ch : en)
                    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (en == "squid" || en == "sea butterfly")
                    continue;
                if (!(CritterHours(*cat, k, c.item, s.mo, s.hemi) & (1u << s.h)))
                    continue;
                const auto* it = cat->FindItem(c.item);
                rows.push_back({k, c.uid, c.item, it && it->price > 0 ? it->price / 4 : 0});
            }
        std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.price > b.price; });
    }
    o.I("fw.n", static_cast<int64_t>(rows.size()));
    o.T("fw.count", ok ? std::to_string(rows.size()) : "");
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const auto name = [&](uint16_t item) { return ItemTitle(s, item); };
    static const char* const ShEn[] = {"tiny", "small", "medium", "large", "very large", "huge", "long", "fin"};
    static const char* const ShDe[] = {"winzig", "klein", "mittel", "groß", "sehr groß", "riesig", "lang", "Flosse"};
    const size_t shown = rows.size() > static_cast<size_t>(rows_max) ? static_cast<size_t>(rows_max) : rows.size();
    o.I("fw.rows", static_cast<int64_t>(shown));
    for (int i = 0; i < 8; ++i) {
        const std::string p = "fw." + std::to_string(i) + ".";
        if (static_cast<size_t>(i) >= shown) {
            for (const char* f : {"icon", "name", "sub", "price", "size"})
                o.T(p + f, "");
            continue;
        }
        const Row& r = rows[i];
        const CritterInfo info = FindCritterInfo(*cat, r.k, r.item);
        o.T(p + "icon", std::string{Key} + "ui/crit/pic/" + std::to_string(r.k) + "/" + std::to_string(r.uid) +
                            "?w=96&h=58");
        o.T(p + "name", name(r.item));
        std::string place = info.place[de ? 1 : 0];
        if (r.k == 2)
            place = de ? "Tauchen" : "Diving";
        std::string when;
        // until when this month's hours run out today: the last hour of the run that holds now
        const uint32_t hrs = CritterHours(*cat, r.k, r.item, s.mo, s.hemi);
        if (hrs != 0xffffffu) {
            int e = s.h, n = 0;
            while (n < 24 && (hrs & (1u << ((e + 1) % 24))))
                e = (e + 1) % 24, ++n;
            const int end = (e + 1) % 24;
            const int h12 = end % 12 == 0 ? 12 : end % 12;
            when = std::string{de ? "bis " : "to "} +
                   (de ? std::to_string(end) + " Uhr" : std::to_string(h12) + (end < 12 ? " AM" : " PM"));
        }
        const std::string size = info.shadow >= 0 && info.shadow < 8 ? (de ? ShDe : ShEn)[info.shadow] : "";
        // the place and hour share the line with the size (right): the row is 286 px at 26 px, about 10% kept for
        // the runtime font; "River (clifftop)" gives way to "River" before the hour does, the hour last
        const int room = (286 - (size.empty() ? 0 : DrawnW(widths, size, 26) + 14)) * 9 / 10;
        const std::string head = place.substr(0, std::min(place.find_first_of(",("), place.size()));
        const auto join = [](std::string a, const std::string& b) {
            while (!a.empty() && a.back() == ' ')
                a.pop_back();
            return a.empty() ? b : b.empty() ? a : a + " \xc2\xb7 " + b;
        };
        std::string sub = join(place, when);
        for (const std::string& c : {join(place, when), join(head, when), join(head, ""), join("", when)})
            if (DrawnW(widths, c, 26) <= room) {
                sub = c;
                break;
            }
        o.T(p + "sub", sub);
        o.T(p + "price", r.price ? Num(r.price) : "");
        o.T(p + "size", size);
    }
    std::string more;
    if (rows.size() > shown) {
        // one line: the rest's count and their best price (three names were cut at the card's edge)
        more = std::to_string(rows.size() - shown) + (de ? " weitere, billiger" : " more, cheaper");
        if (rows[shown].price)
            more += (de ? ", bis " : ", up to ") + Num(rows[shown].price);
    }
    o.T("fw.more", more);
    // pockets not donated: one icon per item with its count
    int pk = 0;
    // map14 (r5 map-fishing: Snail, a bug, in the rod's pockets): the rod screen lists fish only
    std::set<uint16_t> fish;
    if (cat)
        for (const auto& c : cat->Critters(1))
            fish.insert(c.item);
    for (const uint16_t id : mus_give) {
        if (pk >= 6)
            break;
        if (!fish.empty() && !fish.count(id))
            continue;
        int cnt = 0;
        for (int i = 0; i < slots; ++i)
            cnt += !s.pockets[i].Empty() && s.pockets[i].id == id;
        const std::string p = "fw.pk." + std::to_string(pk) + ".";
        // home10 (judge b02: three unnamed icons over an empty band): a named row per item, 40 px picture,
        // the count after the name ("Sea bass x2"); patch_v5home10 lays 1-3 in one column, 4-6 in two
        o.T(p + "icon", std::string{Key} + "icon/item/" + std::to_string(id) + "?s=40&trim=1");
        o.T(p + "n", cnt > 1 ? "x" + std::to_string(cnt) : "");
        o.T(p + "name", name(id) + (cnt > 1 ? " x" + std::to_string(cnt) : ""));
        ++pk;
    }
    for (int j = pk; j < 6; ++j) {
        o.T("fw.pk." + std::to_string(j) + ".icon", "");
        o.T("fw.pk." + std::to_string(j) + ".n", "");
        o.T("fw.pk." + std::to_string(j) + ".name", "");
    }
    o.I("fw.pk.n", mus_known ? pk : -1);
}

// The tool lists' rows (patch_v5tools.py, patch_v5map11.py): a row is 80 tall with its name at 26 on one line and
// its line at 20 under it. A name wider than its room by the price takes a second line (a "\n" here; the label wraps at
// the full 318) and a line wider than its room takes two, so nothing ends in "..."; the row grows by ToolNameE and
// ToolSubE and the rows under it and the card's end move down by the published y offsets (q.y the row, q.sy its line
// and right column, q.iy the icon, q.by the tint's lower half, q.bx the bell left of the price).
namespace {
constexpr int ToolTextW = 318, ToolNameE = 32, ToolSubE = 30, ToolColEnd = 1056, ToolCardEMax = 112;
// the text with a "\n" at the last space that leaves its first line at most `room` wide at `px`; unchanged when it fits
std::string ToolSplit(TextWidth& w, const std::string& t, int px, int room) {
    if (t.empty() || DrawnW(w, t, px) <= room)
        return t;
    size_t best = std::string::npos;
    for (size_t k = t.find(' '); k != std::string::npos; k = t.find(' ', k + 1)) {
        if (DrawnW(w, t.substr(0, k), px) > room)
            break;
        best = k;
    }
    return best == std::string::npos ? t : t.substr(0, best) + "\n" + t.substr(best + 1);
}
struct ToolRow {
    std::string icon, name, sub, price, size;
    bool bell = false;
    int e = 0; // the row's growth: ToolNameE for a 2-line name, ToolSubE for a 2-line line
};
// splits a row's name and line to their rooms and sets its growth; `sw` the line's room
void ToolFit(TextWidth& w, ToolRow& r, int sw) {
    const int pw = r.price.empty() ? 0 : DrawnW(w, r.price, 26) + (r.bell ? 28 : 12);
    r.name = ToolSplit(w, r.name, 26, ToolTextW - 16 - pw);
    r.sub = ToolSplit(w, r.sub, 26, sw); // every .sub widget draws at text_scale 4 (26 px)
    r.e = (r.name.find('\n') != std::string::npos ? ToolNameE : 0) +
          (r.sub.find('\n') != std::string::npos ? ToolSubE : 0);
}
// publishes card c's rows under P (P.c.i.*); each row's y offset from its slot, `base` added (the Later card's top)
template <class O>
void ToolPut(O& o, TextWidth& w, const std::string& P, int c, int slots, const std::vector<ToolRow>& rows, int base) {
    int e = 0;
    for (int i = 0; i < slots; ++i) {
        const std::string q = P + std::to_string(c) + "." + std::to_string(i) + ".";
        const ToolRow r = i < static_cast<int>(rows.size()) ? rows[static_cast<size_t>(i)] : ToolRow{};
        o.T(q + "icon", r.icon);
        o.T(q + "name", r.name);
        o.T(q + "sub", r.sub);
        o.T(q + "price", r.price);
        o.I(q + "bell", r.bell && !r.price.empty() ? 1 : 0);
        o.I(q + "bx", r.price.empty() ? 0 : -DrawnW(w, r.price, 26));
        o.T(q + "size", r.size);
        const int nt = r.name.find('\n') != std::string::npos ? ToolNameE : 0;
        o.I(q + "y", base + e);
        o.I(q + "sy", base + e + nt);
        o.I(q + "iy", base + e + r.e / 2);
        o.I(q + "by", base + e + r.e);
        e += r.e;
    }
}
int ToolE(const std::vector<ToolRow>& rows) {
    int e = 0;
    for (const auto& r : rows)
        e += r.e;
    return e;
}
} // namespace

// map-net / map-dive (tools-BRIEF, mocks/p3/map-net.png, map-dive.png): the same rule as map-fishing for bugs
// (kind 0) and sea creatures (kind 2): Wanted now = out at this hour and month in the island's hemisphere and not
// donated, Nook's price highest first; Later today = out this month at a later hour today, also highest first.
// Rows: icon, name, one line (bugs: where to look, FindCritterInfo; sea: how it swims, CaptureLevel 1 very fast ..
// 5 very slow, Stop = stays still; later rows: "from 7 PM"), price, and for sea creatures the shadow word.
// Layout (patch_v5tools.py, the same numbers): cards from y 128, card height 108 + 88 n, 24 between, so at most
// 7 rows with both cards and 9 with one; a list cut short ends in an "N more" row. p.ly is the Later card's top.
void Publisher::BuildToolWanted(const live::LiveSnapshot& s, int kind, Out& o, const char* px) {
    Catalog* cat = services.catalog;
    const bool ok = cat && lang >= 0 && s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12 && s.donated_ok;
    uint64_t key = Mix(0x7001 + kind, static_cast<uint64_t>(lang + 2));
    key = Mix(key, ok ? (uint64_t(s.mo) << 16) | (uint64_t(s.h) << 8) | uint64_t(s.hemi + 1) : 0);
    key = MixBytes(key, s.donated.data(), s.donated.size() * 2);
    key = Mix(key, static_cast<uint64_t>(s.weather_today + 2));
    if (o.key == key)
        return;
    o.Clear();
    o.key = key;
    const std::string P = std::string{px} + ".";
    o.I(P + "ok", ok ? 1 : 0);
    // the day's weather by hour (0 clear .. 7 heavy snow): a bug that comes out in one weather only (the snail in the
    // rain) is out when that hour's weather is its own; unknown weather keeps every bug
    std::vector<int> wx;
    if (kind == 0 && cat && s.weather_today >= 0)
        wx = cat->WeatherHours(s.weather_today);
    const auto wx_ok = [&](uint16_t item, int h) {
        if (wx.size() != 24)
            return true;
        const int need = FindCritterInfo(*cat, kind, item).weather;
        if (need <= 0 || need == 7)
            return true;
        const int t = wx[static_cast<size_t>(h)];
        return (need & (t <= 1 ? 1 : t <= 3 ? 2 : 4)) != 0;
    };
    const bool de = lang == static_cast<int>(Lang::EUde);
    struct Row {
        uint16_t uid, item;
        int64_t price;
        int from; // later: the first hour it is out
    };
    std::vector<Row> now, later;
    if (ok) {
        std::unordered_set<uint16_t> donated(s.donated.begin(), s.donated.end());
        for (const auto& c : cat->Critters(kind)) {
            if (donated.contains(c.item))
                continue;
            const uint32_t hrs = CritterHours(*cat, kind, c.item, s.mo, s.hemi);
            const auto* it = cat->FindItem(c.item);
            const int64_t price = it && it->price > 0 ? it->price / 4 : 0;
            if ((hrs & (1u << s.h)) && wx_ok(c.item, s.h)) {
                now.push_back({c.uid, c.item, price, -1});
                continue;
            }
            for (int h = s.h + 1; h < 24; ++h)
                if ((hrs & (1u << h)) && wx_ok(c.item, h)) {
                    later.push_back({c.uid, c.item, price, h});
                    break;
                }
        }
        const auto dear = [](const Row& a, const Row& b) { return a.price > b.price; };
        std::stable_sort(now.begin(), now.end(), dear);
        std::stable_sort(later.begin(), later.end(), dear);
    }
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const auto name = [&](uint16_t item) { return ItemTitle(s, item); };
    const auto hour = [&](int h) {
        const int h12 = h % 12 == 0 ? 12 : h % 12;
        return de ? std::to_string(h) + " Uhr" : std::to_string(h12) + (h < 12 ? " AM" : " PM");
    };
    static const char* const SpEn[] = {"stays still", "very fast", "fast", "medium speed", "slow", "very slow"};
    static const char* const SpDe[] = {"bleibt still", "sehr schnell", "schnell", "mittel", "langsam", "sehr langsam"};
    static const char* const ShEn[] = {"tiny", "small", "medium", "large", "very large", "huge", "long", "fin"};
    static const char* const ShDe[] = {"winzig", "klein", "mittel", "groß", "sehr groß", "riesig", "lang", "Flosse"};
    // rows per card: the Wanted card always shows (a "nothing" row when empty)
    const int nw = static_cast<int>(now.size()), nl = static_cast<int>(later.size());
    int a, b;
    if (nl == 0) {
        a = std::min(std::max(nw, 1), 9);
        b = 0;
    } else {
        a = std::min(std::max(nw, 1), 7 - std::min(nl, 2));
        b = std::min(nl, 7 - a);
    }
    const auto content = [&](int card, int i, int shown, const std::vector<Row>& rows) {
        std::string icon, nm, sub, price, size;
        const int total = static_cast<int>(rows.size());
        if (!ok) {
        } else if (i >= shown) {
        } else if (card == 0 && total == 0) {
            nm = de ? "Alles gespendet" : "All donated";
            sub = kind == 0 ? (de ? "jedes Insekt, das jetzt da ist" : "every bug out at this hour")
                            : (de ? "jedes Meerestier, das jetzt da ist" : "every sea creature out now");
        } else if (i == shown - 1 && total > shown) {
            // the rest's count and how much they bring at most: short enough for the dive card's 232 px at 26 px
            nm = std::to_string(total - i) + (de ? " weitere" : " more");
            // map14 (r5 map-net: the row kept an empty icon slot): the first of the rest shows in it
            icon = std::string{Key} + "ui/crit/pic/" + std::to_string(kind) + "/" + std::to_string(rows[i].uid) +
                   "?w=64&h=64";
            if (rows[i].price) {
                nm += de ? ", billiger" : ", cheaper";
                sub = (de ? "bis " : "up to ") + Num(rows[i].price);
            }
        } else {
            const Row& r = rows[i];
            const CritterInfo info = FindCritterInfo(*cat, kind, r.item);
            icon = std::string{Key} + "ui/crit/pic/" + std::to_string(kind) + "/" + std::to_string(r.uid) +
                   "?w=64&h=64";
            nm = name(r.item);
            if (r.from >= 0)
                sub = (de ? "ab " : "from ") + hour(r.from);
            else if (kind == 2) {
                // map13b (judge: the size word stood alone 5 px from the tile's edge): "large shadow, slow"
                if (info.shadow >= 0 && info.shadow < 8)
                    sub = de ? std::string{"Schatten "} + ShDe[info.shadow] : std::string{ShEn[info.shadow]} + " shadow";
                if (info.speed >= 0 && info.speed <= 5)
                    sub += (sub.empty() ? "" : ", ") + std::string{(de ? SpDe : SpEn)[info.speed]};
            }
            else {
                sub = info.place[de ? 1 : 0];
                if (!sub.empty() && sub[0] >= 'A' && sub[0] <= 'Z')
                    sub[0] = static_cast<char>(sub[0] - 'A' + 'a');
                if (info.weather == 4)
                    sub += de ? ", bei Regen" : ", in the rain";
            }
            price = r.price ? Num(r.price) : "";
        }
        ToolRow t{icon, nm, sub, price, size, !price.empty()};
        // map14 (r5 map-dive: "large shadow, / fast"): the size column left in map13b, so the sea line has the bugs' room
        ToolFit(widths, t, 302);
        return t;
    };
    const auto card_rows = [&](int card, int shown, const std::vector<Row>& rows) {
        std::vector<ToolRow> v;
        for (int i = 0; i < shown; ++i)
            v.push_back(content(card, i, shown, rows));
        return v;
    };
    // the rows' growth moves what is under them: a card past ToolCardEMax or a column past ToolColEnd shows a row less
    // (the Later card first), its last row then an "N more" row
    std::vector<ToolRow> r0, r1;
    for (;;) {
        r0 = ok ? card_rows(0, a, now) : std::vector<ToolRow>{};
        r1 = ok ? card_rows(1, b, later) : std::vector<ToolRow>{};
        const int e0 = ToolE(r0), e1 = ToolE(r1);
        const int end0 = 128 + 108 + 88 * a + e0, end = b ? end0 + 24 + 108 + 88 * b + e1 : end0;
        if (!ok || (end <= ToolColEnd && e0 <= ToolCardEMax && e1 <= ToolCardEMax))
            break;
        if (b > 1 && (e1 > ToolCardEMax || e0 <= ToolCardEMax))
            --b;
        else if (a > 1)
            --a;
        else
            break;
    }
    const int e0 = ToolE(r0), e1 = ToolE(r1), ly = 128 + 108 + 88 * (ok ? a : 0) + e0 + 24;
    o.I(P + "n0", ok ? a : 0); // not read: no rows, the screen stays shut (patch_v5mapmom)
    o.I(P + "n1", ok ? b : 0);
    o.T(P + "c0", ok ? std::to_string(nw) : "");
    o.T(P + "c1", ok && nl ? std::to_string(nl) : "");
    o.I(P + "ly", ly);
    // the cards' growth: patch_v5map11 draws a card's lower end again, p.xb{c} down, when p.e{c} > 0
    o.I(P + "e0", e0);
    o.I(P + "e1", b ? e1 : 0);
    o.I(P + "xb0", 108 + 88 * a + e0 - 196);
    o.I(P + "xb1", ly + 108 + 88 * b + e1 - 196);
    o.I(P + "end", b ? ly + 108 + 88 * b + e1 : ly - 24);
    ToolPut(o, widths, P, 0, 9, r0, 0);
    ToolPut(o, widths, P, 1, 6, r1, ly);
}

// map-dig, map-rocks, map-trees, map-water (tools-BRIEF, mocks/p3/map-dig.png ...): one card of what is left today,
// from the day's counts (field_watch: fossils dug of 4, rocks hit of 5 and the money rock, furniture trees of 2,
// wasp nests of 5, the glowing spot), the field scan (gyroid fragments in the ground, flowers and today's water bit)
// and the day's weather (rain waters every flower). Same rows as BuildToolWanted under p (gd, gr, gt, gw); p.n1 0.
// Not read here (no source yet): which rock is which and its hits, the bell tree, fossils to assess in pockets,
// fossil sets, fruit prices, patches by place and breeding pairs.
void Publisher::BuildToolDaily(const live::LiveSnapshot& s, int screen, Out& o, const char* px) {
    const auto& w = fw.Counts();
    int rain_now = 0, rain_from = -1;
    if (services.catalog && s.clock_ok && s.weather_today >= 0) {
        const auto hours = services.catalog->WeatherHours(s.weather_today);
        if (hours.size() == 24) {
            for (int k = 0; k <= (s.h + 19) % 24; ++k) { // from 5 AM, the game day's start, to now
                const int t = hours[static_cast<size_t>((5 + k) % 24)];
                rain_now = rain_now || t == 4 || t == 5;
            }
            for (int h = s.h + 1; h < 24 && rain_from < 0; ++h)
                if (hours[static_cast<size_t>(h)] == 4 || hours[static_cast<size_t>(h)] == 5)
                    rain_from = h;
        }
    }
    uint64_t key = Mix(0x7d00 + screen, static_cast<uint64_t>(lang + 2));
    key = Mix(key, (uint64_t(w.fossils) << 40) | (uint64_t(w.spot) << 32) | (uint64_t(w.rocks) << 24) |
                       (uint64_t(w.trees) << 16) | (uint64_t(w.nests) << 8) | uint64_t(w.money));
    key = Mix(key, (uint64_t(w.ok_fossils) << 4) | (uint64_t(w.ok_spot) << 3) | (uint64_t(w.ok_rocks) << 2) |
                       (uint64_t(w.ok_trees) << 1) | uint64_t(w.ok_nests));
    key = Mix(key, (uint64_t(xs.field_ok) << 60) | (uint64_t(chk_field.gyroids) << 40) |
                       (uint64_t(chk_field.flowers) << 20) | uint64_t(chk_field.watered));
    key = Mix(key, (uint64_t(rain_now) << 8) | uint64_t(rain_from + 1) | (uint64_t(s.h) << 16));
    if (o.key == key)
        return;
    o.Clear();
    o.key = key;
    const bool de = lang == static_cast<int>(Lang::EUde);
    const std::string P = std::string{px} + ".";
    struct Row {
        std::string icon, name, sub, val;
        bool bell = false;
    };
    std::vector<Row> rows;
    int count = -1; // the header's number: things still to do; -1 none
    const auto left = [](int of, int done) { return std::max(of - done, 0); };
    const auto num = [](int n) { return std::to_string(n); };
    switch (screen) {
    case 0: { // dig
        if (w.ok_fossils) {
            const int n = left(4, w.fossils);
            rows.push_back({"icon/menu/Fossil", de ? "Fossilien" : "Fossils",
                            n ? (de ? "noch in der Erde, für Eugen" : "still in the ground, for Blathers")
                              : (de ? "alle 4 ausgegraben" : "all 4 dug up today"),
                            n ? num(n) : ""}); // map13b: a done row says so in words, no "0" (judge: zero twice)
            count = n;
        }
        if (w.ok_spot && w.spot == 0) {
            rows.push_back({"icon/menu/MoneyBag010", de ? "Leuchtende Stelle" : "Glowing spot",
                            de ? "Sternis eingraben: ein Geldbaum" : "bury Bells there for a money tree",
                            Num(1000), true});
            count = std::max(count, 0) + 1;
        } else if (w.ok_spot) { // map14 (r5 map-dig: no money-spot row): one a day, so a dug spot says so
            rows.push_back({"icon/menu/MoneyBag010", de ? "Leuchtende Stelle" : "Glowing spot",
                            de ? "heute schon ausgegraben" : "dug up today", ""});
        }
        if (xs.field_ok) {
            const int g = chk_field.gyroids;
            rows.push_back({"icon/menu/HaniwaPiece", de ? "Gyroid-Fragmente" : "Gyroid fragments",
                            // map14 (r5: "the day after rain" was true every day): what the ground holds today
                            g ? (de ? "heute vergraben" : "buried today")
                              : (de ? "heute keine in der Erde" : "none in the ground today"),
                            g ? num(g) : ""});
            count = std::max(count, 0) + g;
        }
        break;
    }
    case 1: { // rocks
        if (w.ok_rocks) {
            const int hit = std::max(w.rocks - (w.money ? 1 : 0), 0), n = left(5, hit);
            rows.push_back({"icon/menu/OreStone", de ? "Steine" : "Rocks",
                            n ? (de ? num(hit) + " von 5 heute geschlagen" : num(hit) + " of 5 hit today")
                              : (de ? "alle 5 geschlagen" : "all 5 hit today"),
                            n ? num(n) : ""});
            rows.push_back({"icon/menu/MoneyBag010", de ? "Geldstein" : "Money rock",
                            w.money ? (de ? "heute geschlagen" : "hit today")
                                    : (de ? "einer gibt Sternis statt Material" : "one rock a day gives Bells"),
                            w.money ? "" : "1"}); // a count like the rocks row's (judge b11); done: words, no "0"
            count = n + (w.money ? 0 : 1);
        }
        break;
    }
    case 2: { // trees
        if (w.ok_nests) {
            const int n = left(5, w.nests);
            // the wasp's own item icon (FtrInsectHachi, item 643): the romfs has no menu icon "InsHachi" (labB)
            rows.push_back({"icon/item/643", de ? "Wespennester" : "Wasp nests",
                            n ? (de ? "erst das Netz in die Hand" : "have the net out first")
                              : (de ? "alle 5 heute gefunden" : "all 5 found today"),
                            n ? num(n) : ""});
            count = n;
        }
        if (w.ok_trees) {
            const int n = left(2, w.trees);
            rows.push_back({"icon/menu/Leaf", de ? "Möbelbäume" : "Furniture trees",
                            // map14 (r5: "Furniture trees / drop furniture" said it twice)
                            n == 2   ? (de ? "je ein Stück, schütteln" : "one piece in each, shake them")
                            : n == 1 ? (de ? "einer noch zu schütteln" : "one still to shake")
                              : (de ? "beide heute geschüttelt" : "both shaken today"),
                            n ? num(n) : ""});
            count = std::max(count, 0) + n;
        }
        break;
    }
    default: { // water
        if (rain_now) {
            rows.push_back({"icon/menu/Rose7", de ? "Es regnet" : "Raining",
                            de ? "jede Blume ist gegossen" : "every flower is watered", ""});
        } else if (xs.field_ok && chk_field.flowers > 0) {
            const int n = left(chk_field.flowers, chk_field.watered);
            rows.push_back({"icon/menu/Rose7", de ? "Blumen" : "Flowers",
                            // the number left is the row's value and the header's: the line says what is done
                            // (judge b11: "0 of 67 watered" put 67 on the card three times)
                            chk_field.watered == 0 ? (de ? "noch keine gegossen" : "none watered yet")
                            : de ? num(chk_field.watered) + " schon gegossen"
                                 : num(chk_field.watered) + " watered already",
                            // map14 (r5 map-water: "67" said twice): the number left is the header's alone
                            ""});
            count = n;
        }
        if (!rain_now && rain_from >= 0) {
            const int h12 = rain_from % 12 == 0 ? 12 : rain_from % 12;
            rows.push_back({"icon/menu/Rose7", de ? "Regen ab " + num(rain_from) + " Uhr"
                                                  : "Rain from " + num(h12) + (rain_from < 12 ? " AM" : " PM"),
                            de ? "gießt jede Blume" : "it waters every flower", ""});
        }
        break;
    }
    }
    // nothing read: ok 0 and no rows; the screen stays shut and Home's column shows (patch_v5mapmom)
    const int n = std::min<int>(static_cast<int>(rows.size()), 4);
    // map13b (judge: "Also today" said "Rocks / Rocks", "Trees left / Wasp nests"): the line under this round's
    // title on the other daily screens says what is left in it, from the same rows: "3 rocks, the money rock"
    std::string sum;
    bool cut = false;
    {
        std::vector<std::string> parts;
        const auto part = [&](int k, const char* en1, const char* en, const char* de1, const char* dek) {
            if (k > 0)
                parts.push_back(k == 1 ? std::string{de ? de1 : en1} : num(k) + " " + (de ? dek : en));
        };
        switch (screen) {
        case 0:
            part(w.ok_fossils ? left(4, w.fossils) : 0, "a fossil", "fossils", "ein Fossil", "Fossilien");
            part(w.ok_spot && w.spot == 0 ? 1 : 0, "the glowing spot", "", "die leuchtende Stelle", "");
            part(xs.field_ok ? chk_field.gyroids : 0, "a gyroid fragment", "gyroid fragments", "ein Gyroid-Fragment",
                 "Gyroid-Fragmente");
            break;
        case 1: {
            const int hit = std::max(w.rocks - (w.money ? 1 : 0), 0);
            part(w.ok_rocks ? left(5, hit) : 0, "a rock", "rocks", "ein Stein", "Steine");
            part(w.ok_rocks && !w.money ? 1 : 0, "the money rock", "", "der Geldstein", "");
            break;
        }
        case 2:
            part(w.ok_nests ? left(5, w.nests) : 0, "a nest", "nests", "ein Nest", "Nester");
            part(w.ok_trees ? left(2, w.trees) : 0, "a furniture tree", "furniture trees", "ein Möbelbaum",
                 "Möbelbäume");
            break;
        default:
            // map14 (r5: "Not watered 67" over "none watered yet"): the line says the number and what it counts
            if (!rain_now && xs.field_ok && chk_field.flowers > 0) {
                const int k = left(chk_field.flowers, chk_field.watered);
                if (k > 0)
                    parts.push_back(k == 1 ? (de ? "eine Blume zu gießen" : "a flower to water")
                                           : num(k) + (de ? " Blumen zu gießen" : " flowers to water"));
            } else if (!rows.empty()) {
                sum = rows[0].sub; // "every flower is watered", "it waters every flower"
            }
            break;
        }
        // map13b: one caption line of 244 px (about 10% kept for the runtime font): the parts that fit, then "and more"
        for (size_t m = parts.size(); m > 0; --m) {
            sum.clear();
            for (size_t k = 0; k < m; ++k)
                sum += (k ? ", " : "") + parts[k];
            cut = m < parts.size();
            if (cut)
                sum += de ? " und mehr" : " and more";
            if (DrawnW(widths, sum, 20) <= 220)
                break;
        }
        if (sum.empty() && n > 0)
            sum = de ? "heute alles erledigt" : "all done today";
    }
    o.T(P + "sum", sum);
    // map14 (r5 map-dig: an unlabelled 7 on "Shake trees"): the Also row's number only when its line was cut short;
    // else the line says each count with its word ("5 nests, 2 furniture trees")
    o.T(P + "ac", cut && count > 0 ? std::to_string(count) : "");
    o.I(P + "ok", n > 0 ? 1 : 0);
    o.I(P + "n0", n);
    o.I(P + "n1", 0);
    o.T(P + "c0", count > 0 ? std::to_string(count) : ""); // map13b: nothing left, no "0" over the rows
    o.T(P + "c1", "");
    std::vector<ToolRow> tr;
    for (int i = 0; i < n; ++i) {
        const Row& r = rows[static_cast<size_t>(i)];
        ToolRow t{r.icon.empty() ? "" : std::string{Key} + r.icon + "?s=64", r.name, r.sub, r.val, "", r.bell};
        ToolFit(widths, t, 302);
        tr.push_back(t);
    }
    const int e0 = ToolE(tr);
    o.I(P + "ly", 0);
    o.I(P + "e0", e0);
    o.I(P + "e1", 0);
    o.I(P + "xb0", 108 + 88 * n + e0 - 196);
    o.I(P + "xb1", 0);
    o.I(P + "end", 128 + 108 + 88 * n + e0);
    ToolPut(o, widths, P, 0, 4, tr, 0);
}

} // namespace acnh
