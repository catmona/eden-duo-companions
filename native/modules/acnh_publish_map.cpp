// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing: the Map page (acnh_publish.h). Island raster submission, structure
// icons and their zoom bands, residents in the Map app's order, facility selection.

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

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
#include "acnh_lang.h"
#include "acnh_lang_grammar.h"
#include "acnh_map.h"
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
    const auto at = PinOnMap(x, z, kPinPlayer);
    host.publish_f64(host.userdata, "player.x", at[0]);
    host.publish_f64(host.userdata, "player.z", at[1]);
}

// Live map badges (owner issue 7, "map doesnt have villager locations"; 12-01: "if a villager is
// home ... a special house icon thing", "visitors, event people (like the ghost and other npcs)
// also showed up on the map ... diff colored ones"). One slot per badge, label order, so a face
// never swaps with its neighbour:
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
// Badges whose heads would cover each other fan out above the spots (the head moves, the tail
// still points at the spot), see Fan. The module sees neither the zoom nor the filter chips, so
// each size fans for the widest zoom it shows at and counts badges a chip hides.
namespace {
// Special NPCs that walk the island (Nookipedia, Dec 1 2026: Wisp and Celeste "wandering around
// the island"; Daisy Mae, C.J., Flick, Harvey walk it while visiting) show at once; the stall
// keepers, the beach and boat visitors and the building staff stay put and never show. Anyone
// else (event hosts, Saharah, ...) shows once they walk more than RoamUnits from where they were
// first seen (owner 12-01: "roaming ones like the ghost at night i do. probably not mabel though
// since she stays still").
constexpr float RoamUnits = 24.f;
int SpecialKind(std::string_view label) { // 1 roams, -1 stays, 0 watch it
    const std::string_view b = label.substr(0, 3);
    for (const char* r : {"gst", "ows", "boc", "bey", "chy", "spn"})
        if (b == r)
            return 1;
    for (const char* st : {"hgh", "skk", "slo", "tkk", "gul", "seg", "fox", "seo", "owl", "dod",
                           "doc", "pge", "sza", "rcn", "rci", "rco", "lrc", "lrn", "rcm", "rct",
                           "kpp", "wip", "xct", "otg", "hgs", "mol", "mob"})
        if (b == st)
            return -1;
    return 0;
}
/// One badge size: head px, picture canvas, the room a head takes (px), canvas px per world unit
/// at the widest zoom it shows at, and how far a head may move off its spot.
struct FanSize {
    int head, canvas, step;
    double ppu;
    int max_dx, max_dy;
};
constexpr FanSize FanSmall{50, 288, 64, kZoomPpu, 104, 192};
constexpr FanSize FanBig{70, 400, 88, 1.5 * kZoomPpu, 144, 264};
struct FanSpot {
    int dx = 0, dy = 0;
};

struct FanP {
    double x = 0, y = 0;
    bool operator==(const FanP&) const = default;
};
template <class B>
std::vector<FanP> FanAt(const std::vector<B>& b, const FanSize& f) {
    std::vector<FanP> r;
    for (const B& x : b)
        r.push_back({x.x * f.ppu, x.z * f.ppu});
    return r;
}
/// In steps of 8 px, so that a short walk does not shuffle the heads.
template <class B>
std::vector<FanP> FanSpots(const std::vector<B>& b, const FanSize& f) {
    std::vector<FanP> r;
    for (const B& x : b)
        r.push_back({std::round(x.x * f.ppu / 8) * 8, std::round(x.z * f.ppu / 8) * 8});
    return r;
}

/// Do the lines h - s and g - t cross?
inline bool FanCross(FanP h, FanP s, FanP g, FanP t) {
    const auto side = [](FanP p, FanP a, FanP c) {
        return (c.x - a.x) * (p.y - a.y) - (c.y - a.y) * (p.x - a.x) > 0;
    };
    return side(h, g, t) != side(s, g, t) && side(g, h, s) != side(t, h, s);
}
/// Where a head's middle lies for a spot and its offset.
inline FanP FanHead(const FanSize& f, FanP s, FanSpot o) {
    return {s.x + o.dx, s.y + o.dy - f.head / 2.0 - 9 * f.head / 50.0};
}
/// How far a head at `h` reaches past the map's edge, px: it costs, so that a moved head stays on it.
inline double FanOff(const FanSize& f, FanP h) {
    const double r = f.head / 2.0;
    return std::max({0.0, kZoomX0 * f.ppu - (h.x - r), h.x + r - (kZoomX0 + kZoomW) * f.ppu,
                     kZoomZ0 * f.ppu - (h.y - r), h.y + r - (kZoomZ0 + kZoomH) * f.ppu});
}
/// No two stems cross, whatever the search left or a walk did since: two badges whose stems cross trade
/// heads, which always makes the two stems shorter together. Where a head would leave its picture, one
/// of them takes the free place nearest to it.
inline void FanUntangle(const std::vector<FanP>& s, const FanSize& f, std::vector<FanSpot>& at) {
    const size_t n = s.size();
    std::vector<FanP> h;
    for (size_t i = 0; i < n; ++i)
        h.push_back(FanHead(f, s[i], at[i]));
    const auto set = [&](size_t i, FanSpot o) {
        at[i] = o;
        h[i] = FanHead(f, s[i], o);
    };
    const auto crosses = [&](size_t i) {
        for (size_t j = 0; j < n; ++j)
            if (j != i && FanCross(h[i], s[i], h[j], s[j]))
                return true;
        return false;
    };
    const auto trade = [&](size_t i, size_t j) {
        const FanSpot a = at[i], c = at[j];
        const int x = static_cast<int>(std::lround(s[j].x - s[i].x)), y = static_cast<int>(std::lround(s[j].y - s[i].y));
        const auto fit = [&](FanSpot o) { // up to 8 px outside are pushed back in
            return FanSpot{std::clamp(o.dx, -f.max_dx, f.max_dx), std::clamp(o.dy, -f.max_dy, 0)};
        };
        const FanSpot wa{c.dx + x, c.dy + y}, wc{a.dx - x, a.dy - y}, na = fit(wa), nc = fit(wc);
        if (std::max({std::abs(na.dx - wa.dx), std::abs(na.dy - wa.dy), std::abs(nc.dx - wc.dx), std::abs(nc.dy - wc.dy)}) > 8)
            return false;
        set(i, na);
        set(j, nc);
        if (!FanCross(h[i], s[i], h[j], s[j]))
            return true;
        set(i, a);
        set(j, c);
        return false;
    };
    const auto reseat = [&](size_t i) {
        const FanSpot was = at[i];
        FanSpot to = was;
        double best = 1e30;
        for (int dy = 0; dy >= -f.max_dy; dy -= 16)
            for (int dx = -f.max_dx; dx <= f.max_dx; dx += 16) {
                set(i, {dx, dy});
                double c = std::abs(dx - was.dx) + std::abs(dy - was.dy);
                if (const double off = FanOff(f, h[i]); off > 0)
                    c += 1000 + 40 * off;
                for (size_t j = 0; j < n && c < best; ++j) {
                    const double vx = h[i].x - h[j].x, vy = h[i].y - h[j].y;
                    const double apart = std::sqrt(vx * vx + vy * vy);
                    if (j != i && apart < f.step)
                        c += 2000 + 20 * (f.step - apart) * (f.step - apart);
                }
                if (c < best && !crosses(i)) {
                    best = c;
                    to = {dx, dy};
                }
            }
        set(i, to);
        return best < 1e30;
    };
    int seats = 0;
    for (int round = 0; round < 40; ++round) {
        bool any = false;
        for (size_t i = 0; i < n; ++i)
            for (size_t j = i + 1; j < n; ++j)
                if (FanCross(h[i], s[i], h[j], s[j])) {
                    any = true;
                    if (!trade(i, j) && seats < 12) {
                        ++seats;
                        if (!reseat(i))
                            reseat(j);
                    }
                }
        if (!any)
            return;
    }
    // Still a pair: both stand straight over their spots, where stems are parallel. Each pass adds one at least.
    for (bool any = true; any;) {
        any = false;
        for (size_t i = 0; i < n; ++i)
            for (size_t j = i + 1; j < n; ++j)
                if (FanCross(h[i], s[i], h[j], s[j]) && (at[i].dx || at[i].dy || at[j].dx || at[j].dy)) {
                    set(i, {0, 0});
                    set(j, {0, 0});
                    any = true;
                }
    }
}

/// The search for the head offsets of every badge, in slices. A head stays straight above its spot
/// while it has room there. Else each head in turn takes the cheapest place the others leave: heads
/// must not touch, a stem must not run through a head or across another stem, spots stay free, and
/// stems are short.
struct FanJob {
    FanSize f{};
    std::vector<FanP> spot;
    std::vector<FanSpot> at;
    int pass = 0;
    size_t i = 0, j = 0;             ///< the head in turn, the partner to trade with
    int dx = 0, dy = 0;              ///< the next place to try for it
    double best = -1;                ///< its cheapest cost so far, below 0 = not started
    bool trade = false, moved = false;
    long work = 0; ///< pairs of badges compared

    void Start(std::vector<FanP> spots, const FanSize& size) {
        *this = FanJob{};
        f = size;
        spot = std::move(spots);
        at.resize(spot.size());
    }
    static double Far(double x, double y) { return std::sqrt(x * x + y * y); }
    /// What a head at o costs; stops counting at `limit`.
    double Cost(size_t me, FanSpot o, double limit) {
        const double lift = f.head / 2.0 + 9 * f.head / 50.0; // the head's middle above its tip
        const double room = f.head / 2.0 + 7;
        // how far a head at p reaches into the stem a - c
        const auto into = [&](FanP p, FanP a, FanP c) {
            const double vx = c.x - a.x, vy = c.y - a.y;
            const double t = std::clamp(((p.x - a.x) * vx + (p.y - a.y) * vy) / (vx * vx + vy * vy), 0.0, 1.0);
            return room - Far(p.x - a.x - vx * t, p.y - a.y - vy * t);
        };
        const FanP s = spot[me], h{s.x + o.dx, s.y + o.dy - lift};
        const double len = Far(o.dx, o.dy);
        double sum = len + len * len / f.head;
        if (const double off = FanOff(f, h); off > 0)
            sum += 1000 + 40 * off;
        ++work;
        for (size_t k = 0; k < spot.size() && sum < limit; ++k) {
            const FanP t = spot[k], g{t.x + at[k].dx, t.y + at[k].dy - lift};
            if (k == me || std::abs(t.x - s.x) > 2 * f.max_dx + f.step ||
                std::abs(t.y - s.y) > f.max_dy + 2 * f.step)
                continue;
            ++work;
            const double apart = Far(h.x - g.x, h.y - g.y);
            if (apart < f.step) // the square shares a crowd out evenly
                sum += 2000 + 20 * (f.step - apart) * (f.step - apart);
            if (sum >= limit)
                break;
            for (const double d : {into(g, h, s), into(h, g, t)})
                sum += d > 0 ? 200 + 4 * d * d : 0;
            if (FanCross(h, s, g, t))
                sum += 4000;
            for (const double d : {room - Far(h.x - t.x, h.y - t.y), room - Far(g.x - s.x, g.y - s.y)})
                sum += d > 0 ? 500 + 12 * d : 0;
        }
        return sum;
    }
    /// The cheapest place for head i; false when the slice ended first.
    bool Place(long end) {
        if (best < 0) {
            best = Cost(i, at[i], 1e30);
            dx = -f.max_dx;
            dy = 0;
        }
        for (; best >= 1 && dy >= -f.max_dy; dy -= 16, dx = -f.max_dx)
            for (; dx <= f.max_dx; dx += 8) {
                if (work >= end)
                    return false;
                const double c = Cost(i, {dx, dy}, best - 0.5);
                if (c < best - 0.5) {
                    best = c;
                    at[i] = {dx, dy};
                    moved = true;
                }
            }
        best = -1;
        return true;
    }
    /// Two heads may also trade places, which uncrosses their stems.
    bool Trade(long end) {
        for (j = std::max(j, i + 1); j < spot.size(); ++j) {
            if (work >= end)
                return false;
            const int x = static_cast<int>(spot[j].x - spot[i].x), y = static_cast<int>(spot[j].y - spot[i].y);
            const FanSpot a = at[i], c = at[j], na{c.dx + x, c.dy + y}, nc{a.dx - x, a.dy - y};
            if (std::max(std::abs(na.dx), std::abs(nc.dx)) > f.max_dx || std::max(na.dy, nc.dy) > 0 ||
                std::min(na.dy, nc.dy) < -f.max_dy)
                continue;
            const double was = Cost(i, a, 1e30) + Cost(j, c, 1e30) - 0.5;
            at[i] = na;
            at[j] = nc;
            const double now = Cost(i, na, was);
            if (now < was && now + Cost(j, nc, was - now) < was) {
                moved = true;
            } else {
                at[i] = a;
                at[j] = c;
            }
        }
        j = 0;
        return true;
    }
    /// Goes on for about `budget` pairs; true when the offsets are final.
    bool Step(long budget) {
        for (const long end = work + budget; work < end;) {
            if (i >= spot.size()) {
                i = 0;
                if (trade && (!moved || ++pass >= 10))
                    return true;
                if (trade)
                    moved = false;
                trade = !trade;
            }
            if (spot.empty())
                return true;
            if (trade ? Trade(end) : Place(end))
                ++i;
            ++work;
        }
        return false;
    }
};
template <class B>
std::vector<FanSpot> Fan(const std::vector<B>& b, const FanSize& f) {
    FanJob j;
    j.Start(FanSpots(b, f), f);
    while (!j.Step(1000000)) {
    }
    FanUntangle(FanAt(b, f), f, j.at);
    return j.at;
}

/// The offsets to show now. A search starts when someone came, went or left their 8 px step, at most
/// 4 times a second and with the Map page up (`run`), and takes a slice per call; until it is done
/// every badge keeps its last offset.
constexpr long FanSlice = 15000;
constexpr uint64_t FanEveryMs = 250;
template <class B>
std::vector<FanSpot> FanKept(const std::vector<B>& b, const FanSize& f, bool run, uint64_t now) {
    struct Kept {
        std::vector<std::string> label, job_label;
        std::vector<FanP> spot;
        std::vector<FanSpot> at;
        FanJob job;
        bool busy = false;
        uint64_t started = 0;
    };
    static Kept both[2];
    Kept& k = both[f.head == FanBig.head];
    if (run && !k.busy && (k.started == 0 || now - k.started >= FanEveryMs)) {
        std::vector<FanP> spot = FanSpots(b, f);
        const bool same = std::equal(b.begin(), b.end(), k.label.begin(), k.label.end(),
                                     [](const B& x, const std::string& l) { return x.label == l; });
        if (!same || spot != k.spot) {
            k.job_label.clear();
            for (const B& x : b)
                k.job_label.push_back(x.label);
            k.job.Start(std::move(spot), f);
            k.busy = true;
            k.started = now;
        }
    }
    if (run && k.busy && k.job.Step(FanSlice)) {
        k.busy = false;
        k.label = k.job_label;
        k.spot = k.job.spot;
        k.at = k.job.at;
    }
    std::vector<FanSpot> r(b.size());
    for (size_t i = 0; i < b.size(); ++i)
        for (size_t j = 0; j < k.label.size(); ++j)
            if (k.label[j] == b[i].label) {
                r[i] = k.at[j];
                break;
            }
    FanUntangle(FanAt(b, f), f, r);
    // kept, so that a walk changes a place once and not at every call
    for (size_t i = 0; i < b.size(); ++i)
        for (size_t j = 0; j < k.label.size(); ++j)
            if (k.label[j] == b[i].label) {
                k.at[j] = r[i];
                break;
            }
    return r;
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
    else if (s.villagers_ok || !s.villagers.empty())
        KeepLive(villager_last, s.villagers, s.villagers_ok);
    Catalog* cat = services.catalog;
    struct Badge {
        std::string label;
        float x, z;
        int cat, e;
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
        if (n.x == 0.f && n.z == 0.f)
            continue;
        const std::string_view lab = n.label;
        if (cat && cat->FindVillager(lab)) {
            const int e = entry_of(lab);
            b.push_back({std::string{lab}, n.x, n.z, e >= 0 ? 1 : 3, e});
            out_now.emplace(lab);
            continue;
        }
        const int k = SpecialKind(lab);
        if (k < 0)
            continue;
        const auto [it, fresh] = sp_first.try_emplace(std::string{lab}, n.x, n.z);
        if (!fresh && std::hypot(n.x - it->second.first, n.z - it->second.second) > RoamUnits)
            sp_roam.emplace(lab);
        if (k > 0 || sp_roam.contains(lab))
            b.push_back({std::string{lab}, n.x, n.z, 3, -1});
    }
    if (island)
        for (const size_t e : AtHome(mres_label, mres_home, out_now))
            b.push_back({mres_label[e], mres_home[e].first, mres_home[e].second, 2, static_cast<int>(e)});
    for (Badge& x : b) {
        const auto at = PinOnMap(x.x, x.z, kPinBadge);
        x.x = static_cast<float>(at[0]), x.z = static_cast<float>(at[1]);
    }
    std::sort(b.begin(), b.end(), [](const Badge& l, const Badge& r) { return l.label < r.label; });
    if (b.size() > static_cast<size_t>(VillagerSlots))
        b.resize(VillagerSlots);
    const std::vector<FanSpot> small = FanKept(b, FanSmall, page == 1 || Prewarming(), live::NowMs()),
                               big = FanKept(b, FanBig, page == 1 || Prewarming(), live::NowMs());
    std::string sig;
    for (size_t i = 0; i < b.size(); ++i)
        sig += " " + b[i].label + "/" + std::to_string(b[i].cat) + "(" + std::to_string(small[i].dx) +
               "," + std::to_string(small[i].dy) + ")";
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
        const auto badge = [&](const FanSize& f, const std::vector<FanSpot>& at, const char* name,
                               const char* ringed) {
            std::string key, hkey;
            if (on) {
                const Badge& x = b[i];
                const auto make = [&](int head, int dy, const char* look) {
                    return std::string{Key} + "ui/map/marker?s=" + std::to_string(head) + "&c=" +
                           std::to_string(f.canvas) + "&dx=" + std::to_string(at[i].dx) + "&dy=" +
                           std::to_string(dy) +
                           (x.cat == 2 ? "&house=" + std::string{MapHouseStyle} : std::string{}) + look +
                           "&npc=" + x.label;
                };
                key = make(f.head, at[i].dy, x.cat == 3 ? "&rim=f7cf46&fill=fff3c4" : "");
                // the larger head keeps its middle, so it stays on the picture and over its own place
                const int head = f.head * 6 / 5;
                const int down = static_cast<int>(std::lround((head - f.head) * 0.68));
                const bool moved = at[i].dx != 0 || at[i].dy != 0;
                hkey = make(head, at[i].dy + (moved ? down : 0), "&ring=ed9a21&fill=ed9a21");
            }
            host.publish_text(host.userdata, (p + name).c_str(), key.c_str());
            host.publish_text(host.userdata, (p + ringed).c_str(), hkey.c_str());
        };
        badge(FanSmall, small, "key", "hkey");
        badge(FanBig, big, "zkey", "zhkey");
        host.publish_f64(host.userdata, (p + "x").c_str(), on ? b[i].x : -9999.0);
        host.publish_f64(host.userdata, (p + "z").c_str(), on ? b[i].z : -9999.0);
        host.publish_f64(host.userdata, (p + "cat").c_str(), on ? b[i].cat : 0);
        host.publish_f64(host.userdata, (p + "e").c_str(), on ? b[i].e : -1);
    }
    villager_home.clear();
    for (const auto& x : b)
        if (x.cat == 2)
            villager_home.emplace(x.label);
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
                      (chip + "&house=" + MapHouseStyle + "&npc=" + std::string{r1}).c_str());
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
            return mres_label[e] == v.label && (v.x != 0.f || v.z != 0.f);
        });
        float x = 0, z = 0;
        if (it != villager_last.end())
            x = it->x, z = it->z;
        else if (villager_home.contains(mres_label[e]) && e < mres_home.size())
            x = mres_home[e].first, z = mres_home[e].second;
        else
            continue;
        const auto at = PinOnMap(x, z, kPinBadge); // under its badge
        x = static_cast<float>(at[0]), z = static_cast<float>(at[1]);
        const std::string p = "mres." + std::to_string(e) + ".", q = "map.sel." + std::to_string(e) + ".";
        host.publish_i64(host.userdata, (p + "rx0").c_str(), std::lround(x - kZoomTile));
        host.publish_i64(host.userdata, (p + "rx1").c_str(), std::lround(x + kZoomTile));
        host.publish_i64(host.userdata, (p + "ry0").c_str(), -std::lround(z + kZoomH / 4.f));
        host.publish_i64(host.userdata, (p + "ry1").c_str(), -std::lround(z - kZoomH / 4.f));
        host.publish_i64(host.userdata, (q + "x").c_str(), std::lround(x * 10.f));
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
    // the player pin changes every frame: published outside the cache
    if (o_map.key != key) {
        o_map.Clear();
        o_map.key = key;
        const std::string island = Utf16ToUtf8(s.island_name);
        o_map.T("island.name", island);
        o_map.I("island.name.w", widths.Measure(island));
        o_map.I("island.rev", island_rev_sent);
        if (island_rev_sent) {
            const std::string isl =
                std::string{Key} + "map/island/" + std::to_string(island_rev_sent);
            // zoom page (mapzoom lane, acnh_map.h "zoomable page view"): base + 2x / 3x tiles; tile
            // t's top-left corner in world units (map widget: x = X, y = -Z)
            o_map.T("map.base.key", isl + "?z=1");
            // the player pin: the game's own map player icon (owner 12-01 kept it over a face badge)
            o_map.T("map.pin.key", std::string{Key} + "map/icon/player?w=44&h=59&s=64");
            o_map.T("map.pin.zkey", std::string{Key} + "map/icon/player?w=62&h=83&s=90");
            for (int t = 0; t < kZoomTilesX * kZoomTilesY; ++t) {
                const std::string p = "map.t." + std::to_string(t) + ".";
                o_map.T(p + "k2", isl + "?z=2&t=" + std::to_string(t));
                o_map.T(p + "k3", isl + "?z=3&t=" + std::to_string(t));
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
            entries.clear();
            for (int i = 0; i < fake_players + fake_villagers; ++i) {
                Entry e = real[static_cast<size_t>(i) % real.size()];
                const int v = i - fake_players;
                if (v < 0) {
                    e.name = Names[i];
                    e.label.clear();
                    e.icon = real.front().icon;
                } else {
                    e.label = Labels[v];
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
        // two columns: one name that is too wide at text scale 4 makes the whole list smaller
        // (.w is measured at scale 10, a plate has 122 px)
        o_map.I("mres.tight", std::any_of(entries.begin(), entries.end(), [&](const Entry& en) {
                    return widths.Measure(en.name) * 4 > 122 * 10;
                }) ? 1 : 0);
        for (size_t e = 0; e < entries.size(); ++e) {
            const Entry& en = entries[e];
            const std::string p = "mres." + std::to_string(e) + ".";
            o_map.T(p + "name", en.name);
            // the runtime samples nearest-neighbour, so ?s= must equal the drawn rect: .icon is the
            // one-column cards' face (up to 6 entries), the others are the two-column layouts'
            const auto sized = [&](int sz) {
                std::string ic = en.icon;
                if (const size_t at = ic.rfind("s=86"); at != std::string::npos)
                    ic.replace(at, 4, "s=" + std::to_string(sz));
                return ic;
            };
            o_map.T(p + "icon", sized(112));
            for (const int sz : {74, 64, 56})
                o_map.T(p + "icon" + std::to_string(sz), sized(sz));
            // T9d: the plot under the house, acre row letter (A = top) + column number; acres are
            // world 160..1280 x 160..1120 (acnh_map.h). mres.<e>.hp = 1 while a plot reads (a
            // houseless player, framed on Resident Services, has none)
            const bool plot = en.house && en.fac_head.empty();
            o_map.I(p + "hp", plot ? 1 : 0);
            if (!plot)
                o_map.T(p + "plot", "");
            if (!en.house)
                continue;
            if (plot) {
                const int row = std::clamp(static_cast<int>(std::floor((en.wz - 160.f) / 160.f)), 0, 5);
                const int col = std::clamp(static_cast<int>(std::floor((en.wx - 160.f) / 160.f)), 0, 6);
                o_map.T(p + "plot", std::string(1, static_cast<char>('A' + row)) + "-" +
                                        std::to_string(col + 1));
            }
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

} // namespace acnh
