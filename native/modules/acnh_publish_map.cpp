// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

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

constexpr long IconBoxes[] = {32, 48, 64, 96, 128, 192, 256};
#if EDEN_ACNH_DIAGNOSTICS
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

long BoxFor(long px) {
    for (const long b : IconBoxes)
        if (b >= px)
            return b;
    return IconBoxes[std::size(IconBoxes) - 1];
}

// WHY: the Map app's resident sort key (0x255eba0 -> 0x262eca4 -> nn::time::ToPosixTimeFromUtc): BirthDate at 05:00 when nn::time::IsValidDate(y, m, d), else 2000-01-01 00:00
int64_t BornKey(const live::LiveSnapshot::Resident& r) {
    static constexpr int Mdays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const int y = r.born_y, m = r.born_m, d = r.born_d;
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    const bool valid = m >= 1 && m <= 12 && d >= 1 && d <= Mdays[m - 1] + (m == 2 && leap);
    return valid ? DaysFromCivil(y, m, d) * 24 + 5 : DaysFromCivil(2000, 1, 1) * 24;
}

}

void Publisher::PublishHomeBar(const EdenDsmodHostApi& host) {
    const home_bar::Frame f = home_bar.Step(live::NowMs(), ev_live_n, ev_bar_sig);
    bar_rows = f.rows;
    map_dy_now = f.dy;
    bar_sink_now = f.sink;
    if (!host.publish_i64)
        return;
    host.publish_i64(host.userdata, "ev.bar.n", f.n);
    host.publish_i64(host.userdata, "ev.bar.on", f.on);
    host.publish_i64(host.userdata, "ev.bar.tap", home_bar.Taps(live::NowMs()) ? 1 : 0);
    host.publish_i64(host.userdata, "ev.bar.dy", f.sink);
    host.publish_i64(host.userdata, "ev.bar.xy", f.sink + std::lround(BarTopPx(std::max(f.n, 1)) - BarTopPx(3)));
    host.publish_i64(host.userdata, "home.mapdy", f.dy);
}

// WHY: inside a building the position is in room coordinates, so the pin goes on the building's icon, where the game's Map app puts it
void Publisher::PublishPin(const EdenDsmodHostApi& host, const live::LiveSnapshot& s) {
    const auto no_edge = [&] {
        swim_pin = SwimPin{};
        if (host.publish_i64) {
            host.publish_i64(host.userdata, "player.edge", 0);
            host.publish_i64(host.userdata, "player.water", kWaterDry);
        }
    };
    if (!s.pos_ok || !host.publish_f64)
        return no_edge();
    const std::string_view scene = s.stage_name;
    double x = s.px, z = s.pz;
    if (scene != "MainField") {
        const auto a = pin_anchor.find(live::SceneStructure(scene));
        if (a == pin_anchor.end())
            return no_edge();
        x = a->second.first, z = a->second.second;
    }
    const EdgeFrame frame = CardFrameAt(bar_rows, rib_w_px, map_dy_now, bar_sink_now);
    const auto at = PlayerPinSpot(x, z);
    host.publish_f64(host.userdata, "player.x", at[0]);
    host.publish_f64(host.userdata, "player.z", at[1]);
    const auto home = scene == "MainField" ? PlayerHomeSpot(x, z, frame) : at;
    host.publish_f64(host.userdata, "player.hx", home[0]);
    host.publish_f64(host.userdata, "player.hz", home[1]);
    swim_pin.Update(x, z, scene == "MainField" && s.player_ok ? WaterOf(s.player.name) : kWaterDry, live::NowMs(), frame);
    host.publish_f64(host.userdata, "map.edge.vx0", frame.x0);
    host.publish_f64(host.userdata, "map.edge.vx1", frame.x1);
    host.publish_f64(host.userdata, "map.edge.vy0", -frame.card_z1);
    host.publish_f64(host.userdata, "map.edge.vy1", -frame.z0);
    if (host.publish_i64) {
        host.publish_i64(host.userdata, "player.edge", swim_pin.edge ? 1 : 0);
        host.publish_i64(host.userdata, "player.edge.a", swim_pin.angle);
        host.publish_i64(host.userdata, "player.water", swim_pin.water);
    }
    if (swim_pin.edge) {
        host.publish_f64(host.userdata, "player.edge.gx", swim_pin.gx);
        host.publish_f64(host.userdata, "player.edge.gz", swim_pin.gz);
        host.publish_f64(host.userdata, "player.edge.ax", swim_pin.ArrowX());
        host.publish_f64(host.userdata, "player.edge.az", swim_pin.ArrowZ());
        if (host.publish_text) {
            const std::string d = "&d=" + std::to_string(swim_pin.far);
            const std::string glow = std::string{Key} + "map/edge/glow?e=" + std::to_string(swim_pin.ribbon ? kEdgeRibbon : swim_pin.side) + d;
            const std::string arrow = std::string{Key} + "map/edge/arrow?a=" + std::to_string(swim_pin.dir) + d;
            host.publish_text(host.userdata, "map.edge.glow.key", glow.c_str());
            host.publish_text(host.userdata, "map.edge.arrow.key", arrow.c_str());
        }
    }
}

// WHY: no save field holds where a villager is, so one without a live spot sits on their house
namespace {
// WHY: Wisp, Celeste, Daisy Mae, C.J., Flick and Harvey walk the island while visiting; the plaza's stall keepers and building staff stay put
constexpr float RoamUnits = 24.f;
int SpecialKind(std::string_view label) {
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
bool StillVisitor(std::string_view label) {
    const std::string_view b = label.substr(0, 3);
    return b == "hgh" || b == "skk" || b == "slo" || b == "tkk";
}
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

std::string RingKey(double f, double house) {
    std::string k = std::string{Key} + "ui/map/ring?c=320&w=" + std::to_string(std::lround(70 * f)) +
                    "&h=" + std::to_string(std::lround(28 * f));
    if (house > 0)
        k += "&dy=" + std::to_string(std::lround(9 * f)) + "&gap=" + std::to_string(std::lround(house * f));
    return k;
}
double RingFrontPx(double f, double house) {
    return (house > 0 ? std::lround(9 * f) : 0) + std::lround(28 * f) / 2.0;
}
// WHY: a tapped resident's view shows the last icon band (i8s) and the big badges (zkey: marker c=128 s=70, its head 83 px over the point, 35 px wide each side; at home a 47 px face 35 px right and up); the island view band 0 and the small ones (key: c=96 s=50, head 59 px up, 28 px wide; at home a 34 px face 25 px right and up); the player pin is kPinPlayer
std::vector<std::array<double, 5>> PlateKeep(const SelView& v, bool big, const std::vector<std::array<double, 5>>& icons,
                                             const std::vector<std::array<double, 3>>& badges, const live::LiveSnapshot& s) {
    constexpr double Face = 10, Building = 3, House = 1;
    std::vector<std::array<double, 5>> k;
    for (const auto& i : icons) {
        const double x = v.PxX(i[0]), y = v.PxY(i[1]), f = big ? IconBandScale(kIconBands - 1) : 1.0;
        k.push_back({x - i[2] * f, y - i[3] * f, x + i[2] * f, y + i[3] * f, i[4] ? House : Building});
    }
    for (const auto& b : badges) {
        const double x = v.PxX(b[0]), y = v.PxY(b[1]);
        const double in = big ? 35 : 25, face = big ? 26 : 19, half = big ? 38 : 28, up = big ? 83 : 59;
        if (b[2] == 2)
            k.push_back({x + in - face, y - in - face, x + in + face, y - in + face, Face});
        else
            k.push_back({x - half, y - up, x + half, y + 4, Face});
    }
    if (s.pos_ok && s.stage_name == "MainField") {
        const auto at = PlayerPinSpot(s.px, s.pz);
        const double x = v.PxX(at[0]), y = v.PxY(at[1]);
        k.push_back({x - kPinPlayer.half, y - kPinPlayer.up, x + kPinPlayer.half, y + kPinPlayer.down, Face});
    }
    return k;
}
constexpr double HouseHalf = 21 * kZoomPpu / 0.8 + 3, PlayerHouseHalf = 26 * kZoomPpu / 0.8 + 3;
// WHY: the tapped resident's badge is ui/map/marker c=128 s=84 anchored at its tail tip (manifest anchor 116/128), its head 100 px over the point; an at-home face (s=57 in=35) tops 64 px over its house; a changed badge size or anchor puts a flipped plate on the face
constexpr double kSelBadgeUpPx = 100.0, kHouseUpPx = 64.0;

template <class V>
void DropMovedOut(std::vector<V>& last, std::vector<std::string>& were, const std::vector<std::string>& are) {
    if (were == are || std::all_of(are.begin(), are.end(), [](const std::string& l) { return l.empty(); }))
        return;
    std::erase_if(last, [&](const V& v) {
        return std::find(were.begin(), were.end(), v.label) != were.end() &&
               std::find(are.begin(), are.end(), v.label) == are.end();
    });
    were = are;
}
template <class Out>
std::vector<size_t> AtHome(const std::vector<std::string>& label,
                           const std::vector<std::pair<float, float>>& home, const Out& out_now) {
    std::vector<size_t> r;
    for (size_t e = 0; e < label.size() && e < home.size(); ++e)
        if (!label[e].empty() && !std::isnan(home[e].first) && !out_now.contains(label[e]))
            r.push_back(e);
    return r;
}
}

void Publisher::PublishVillagers(const EdenDsmodHostApi& host, const live::LiveSnapshot& s) {
    if (!host.publish_f64 || !host.publish_text) {
        static bool logged = false;
        if (host.log && !std::exchange(logged, true))
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, "ACNH villager markers: no publish api");
        return;
    }
    const bool island = s.save_ok && s.stage_name != "Title";
    DropMovedOut(villager_last, villager_were, mres_label);
    hold::Trim(villager_last, villager_seen);
    if (island && s.main_dat && s.clock_ok && s.y >= 2000) {
        const int64_t day = DaysFromCivil(s.y, s.mo, s.d) - (s.h <= 4 ? 1 : 0);
        if (villager_save != s.main_dat || villager_day != day) {
            villager_save = s.main_dat;
            villager_day = day;
            villager_last.clear();
            villager_seen.clear();
            sp_first.clear();
            sp_roam.clear();
        }
    }
    // WHY: villagers are also read on a mystery tour for its own map; their tour-field spots must not move home's badges
    const bool tour = s.stage_name.starts_with("MysteryTour");
    if (!island) {
        villager_last.clear();
        villager_seen.clear();
    } else if (!tour && (s.villagers_ok || !s.villagers.empty())) {
        // WHY: right after a scene starts an actor stands at (0, 0)
        auto placed = s.villagers;
        std::erase_if(placed, [](const auto& v) { return v.x == 0.f && v.z == 0.f; });
        hold::KeepLive(villager_last, villager_seen, placed, s.villagers_ok && placed.size() == s.villagers.size(),
                       live::NowMs());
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
        if (StillVisitor(lab)) {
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
    const double ppw = std::max<double>(host.get_f64 ? host.get_f64(host.userdata, "@map_view_ppw:island", kZoomPpu) : kZoomPpu, 0.1);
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
    if (island && !std::isnan(plaza_spot.first))
        for (const auto& v : vis_today)
            if (StillVisitor(v) && !out_now.contains(v))
                b.push_back({v, plaza_spot.first, plaza_spot.second + 40.f, 3, -1, true});
    if (island)
        for (const size_t e : AtHome(mres_label, mres_home, out_now))
            b.push_back({mres_label[e], home_spread[e].first, home_spread[e].second, 2, static_cast<int>(e)});
    if (island)
        for (size_t k = 0; k < xs.others.size() && k < 7; ++k) {
            const auto& pl = xs.others[k];
            const std::string face = pl.look_ok ? PlayerFaceKey(pl.look.data(), pl.look.size()) : std::string{};
            if (face.rfind("icon/player/", 0) == 0)
                b.push_back({"@p" + std::to_string(k) + ":" + face.substr(12), pl.x, pl.z, 1, -1});
        }
    for (Badge& x : b) {
        const auto at = PinOnMap(x.x, x.z, kPinBadge);
        x.x = static_cast<float>(at[0]), x.z = static_cast<float>(at[1]);
    }
    std::sort(b.begin(), b.end(), [](const Badge& l, const Badge& r) {
        return std::pair{l.cat == 2, std::string_view{l.label}} < std::pair{r.cat == 2, std::string_view{r.label}};
    });
    if (b.size() > static_cast<size_t>(VillagerSlots))
        b.resize(VillagerSlots);
    NudgeApart(b, static_cast<float>((ppw >= 1.5 * kZoomPpu ? 1.4 : 1.0) * kPinBadge.half / ppw));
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
        const auto badge = [&](int head, int canvas, const char* name, const char* ringed) {
            std::string key, hkey;
            if (on) {
                const Badge& x = b[i];
                const auto make = [&](int h, const char* look) {
                    static const char* const Rim[] = {"6fb5e6", "f39ab9", "8cc56a", "f7c948", "b495e0", "f08a5d", "6ccfc1"};
                    const bool player = x.label.rfind("@p", 0) == 0;
                    const size_t colon = x.label.find(':');
                    const int pk = player ? std::atoi(x.label.c_str() + 2) % 7 : 0;
                    const std::string who =
                        player && colon != std::string::npos
                            ? std::string{"&player="} + x.label.substr(colon + 1) + "&rim=" + (nx_v2 ? "2f7a5e" : Rim[pk]) +
                                  "&fill=ffffff"
                            : "&npc=" + x.label;
                    return std::string{Key} + "ui/map/marker?c=" + std::to_string(canvas) + "&s=" +
                           std::to_string(x.cat == 2 ? h * 17 / 25 : h) +
                           (x.cat == 2 ? "&in=" + std::to_string(head / 2) : std::string{}) + look + who;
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
    plate_badges.clear();
    for (const auto& x : b) {
        villager_shown[x.label] = {x.x, x.z};
        plate_badges.push_back({x.x, x.z, static_cast<double>(x.cat)});
    }
    std::vector<std::string_view> who;
    for (const auto& l : mres_label)
        if (!l.empty() && cat && cat->FindVillager(l))
            who.push_back(l);
    const std::string chip = std::string{Key} + "ui/map/marker?s=40&c=68&dy=4";
    const std::string wl = NpcLabel("Wisp"), wisp = wl.empty() ? std::string{"gstA"} : wl;
    const std::string_view r0 = who.empty() ? std::string_view{wisp} : who[0], r1 = who.size() > 1 ? who[1] : r0;
    host.publish_text(host.userdata, "map.fchip.0", (chip + "&npc=" + std::string{r0}).c_str());
    host.publish_text(host.userdata, "map.fchip.1",
                      (chip + "&in=0&npc=" + std::string{r1}).c_str());
    host.publish_text(host.userdata, "map.fchip.2", (chip + "&rim=f7cf46&fill=fff3c4&npc=" + wisp).c_str());
}

std::array<long, 2> Publisher::FacPlate(const std::array<double, 5>& f, const live::LiveSnapshot& s, bool res) const {
    const SelView v = res ? ResSelView(f[1], f[2], bar_rows) : HomeView(bar_rows);
    const double f8 = IconBandScale(kIconBands - 1), y = v.PxY(f[2]), half = f[3] * (res ? f8 : 1.0) / 2;
    const bool house = f[3] < 0;
    const auto at = PlateSpotPx(v.PxX(f[1]), house ? y + RingFrontPx(f8, -f[3]) : y + half, house ? y - kHouseUpPx : y - half,
                                f[4], bar_rows, PlateKeep(v, res, plate_icons, plate_badges, s), !house);
    return {std::lround(v.X(at[0]) * 10), std::lround(v.Z(at[1]) * 10)};
}

void Publisher::PublishVillagerFocus(const EdenDsmodHostApi& host, const live::LiveSnapshot& s) {
    if (!host.publish_i64 || !host.publish_text)
        return;
    for (const bool res : {false, true})
        for (const auto& f : res ? res_fac_plates : fac_plates) {
            if (res && f[0] < mres_label.size() && !mres_label[static_cast<size_t>(f[0])].empty() &&
                villager_shown.contains(mres_label[static_cast<size_t>(f[0])]))
                continue;
            const auto at = FacPlate(f, s, res);
            const std::string q = "map.sel." + std::to_string(static_cast<int>(f[0])) + ".";
            host.publish_i64(host.userdata, (q + "px").c_str(), at[0]);
            host.publish_i64(host.userdata, (q + "py").c_str(), at[1]);
        }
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
        const auto at = PinOnMap(x, z, kPinBadge);
        x = static_cast<float>(at[0]), z = static_cast<float>(at[1]);
        const auto shown = villager_shown.find(mres_label[e]);
        const float ringx = shown != villager_shown.end() ? shown->second.first : x;
        const std::string p = "mres." + std::to_string(e) + ".", q = "map.sel." + std::to_string(e) + ".";
        host.publish_i64(host.userdata, (p + "rx0").c_str(), std::lround(x - kZoomTile));
        host.publish_i64(host.userdata, (p + "rx1").c_str(), std::lround(x + kZoomTile));
        host.publish_i64(host.userdata, (p + "ry0").c_str(), -std::lround(z + kZoomH / 4.f));
        host.publish_i64(host.userdata, (p + "ry1").c_str(), -std::lround(z - kZoomH / 4.f));
        host.publish_i64(host.userdata, (q + "x").c_str(), std::lround(ringx * 10.f));
        host.publish_i64(host.userdata, (q + "y").c_str(), std::lround(z * 10.f));
        const SelView v = ResSelView(x, z, bar_rows);
        const bool out = it != villager_last.end();
        const double bx = shown != villager_shown.end() && out ? shown->second.first : ringx,
                     by = v.PxY(shown != villager_shown.end() && out ? shown->second.second : z);
        const double f8 = IconBandScale(kIconBands - 1), ry = v.PxY(z);
        const auto plate = PlateSpotPx(v.PxX(bx), out ? std::max(by, ry + RingFrontPx(f8, 0)) : ry + RingFrontPx(f8, HouseHalf),
                                       by - (out ? kSelBadgeUpPx : kHouseUpPx),
                                       e < mres_plate_w.size() ? mres_plate_w[e] : ResPlateW(nullptr, "ui", {}), bar_rows,
                                       PlateKeep(v, true, plate_icons, plate_badges, s));
        host.publish_i64(host.userdata, (q + "px").c_str(), std::lround(v.X(plate[0]) * 10));
        host.publish_i64(host.userdata, (q + "py").c_str(), std::lround(v.Z(plate[1]) * 10));
        for (int bnd = 0; bnd < kIconBands; ++bnd)
            host.publish_text(host.userdata, (q + "hk" + std::to_string(bnd)).c_str(),
                              RingKey(IconBandScale(bnd), it != villager_last.end() ? 0 : HouseHalf).c_str());
        host.publish_text(host.userdata, (q + "pk").c_str(),
                          (e < mres_sel.size() && !mres_sel[e].empty() ? mres_sel[e] + "&part=2&mid=1"
                                                                       : std::string{Key} + "map/none")
                              .c_str());
    }
}

void Publisher::BuildMap(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    if (xs.houses_ok)
        houses_save = s.main_dat;
    const bool houses = xs.houses_ok || (houses_save && houses_save == s.main_dat && !xs.npc_houses.empty());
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
    const bool boat = s.visitor_ok && s.visitor_label == "fox";
    key = Mix(key, boat);
    key = MixBytes(key, s.structures.data(), s.structures.size());
    key = MixBytes(key, s.field_blocks.data(), s.field_blocks.size());
    for (const auto& r : s.residents) {
        key = Mix(key, (uint64_t(r.present) << 24) | (uint64_t(r.species) << 8) | r.variant);
        key = Mix(key, (uint64_t(r.born_ok) << 32) | (uint64_t(r.born_y) << 16) |
                           (uint64_t(r.born_m) << 8) | r.born_d);
    }
    key = Mix(key, s.order_ok);
    key = Mix(key, xs.houses_rev);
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
    key = Mix(key, ribbon::ColourKey());
    const int look_now = theme::Active();
    const int map_look = look_now == 1 ? 2 : look_now == 2 ? 3 : (s.h >= 19 || s.h <= 4 || look_now == 3) ? 1 : 0;
    const bool map_night = map_look != 0;
    key = Mix(key, static_cast<uint64_t>(map_look));
    key = Mix(key, static_cast<uint64_t>(bar_rows + 1));
    if (o_map.key != key) {
        o_map.Clear();
        o_map.key = key;
        const std::string island = Utf16ToUtf8(s.island_name);
        o_map.T("island.name", island);
        rib_name_w = widths.Measure(island);
        o_map.I("island.name.w", rib_name_w);
        PublishRibbon(island, static_cast<int>(rib_name_w),
                      [&](const char* n, const std::string& v) { o_map.T(n, v); },
                      [&](const char* n, int64_t v) {
                          if (std::string_view{n} == "rib.w")
                              rib_w_px = static_cast<int>(v);
                          o_map.I(n, v);
                      });
        o_map.I("island.rev", island_rev_sent);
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
            o_map.T("map.base.key", isl + "z=1");
            o_map.T("map.pin.key", std::string{Key} + "map/icon/player?w=44&h=59&s=64");
            o_map.T("map.pin.zkey", std::string{Key} + "map/icon/player?w=62&h=83&s=90");
            o_map.T("map.edge.ripple.key", std::string{Key} + "map/edge/ripple");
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
        IslandInput in;
        in.structures = s.structures;
        in.field_blocks = s.field_blocks;
        if (houses)
            in.npc_houses = xs.npc_houses;
        in.hotel_state = xs.hotel_state;
        std::map<int, std::pair<float, float>> house_of_owner;
        std::map<int, int> house_stage;
        std::map<long, int> per_box;
        auto all_icons = MapIcons(in, kMapView, services.romfs);
        if (!boat)
            std::erase_if(all_icons, [](const MapIcon& ic) { return ic.kind == MapIconKind::Ship; });
        pin_anchor.clear();
        icon_spots.clear();
        plate_icons.clear();
        fac_plates.clear();
        res_fac_plates.clear();
        plaza_spot = {NAN, NAN};
        for (const auto& ic : all_icons)
            if ((ic.kind == MapIconKind::Office || (ic.kind == MapIconKind::InfoTent && std::isnan(plaza_spot.first))))
                plaza_spot = {static_cast<float>(ic.x / kMapView.px_per_unit + kMapView.x0),
                              static_cast<float>(ic.y / kMapView.px_per_unit + kMapView.z0)};
        for (const auto& ic : all_icons)
            if (!ic.key.empty() && ic.kind <= MapIconKind::PlayerHouse && ic.kind != MapIconKind::Hotel) {
                icon_spots.emplace_back(ic.x / kMapView.px_per_unit + kMapView.x0,
                                        ic.y / kMapView.px_per_unit + kMapView.z0);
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
            if (!ic.key.empty()) {
                const double zk = kZoomPpu / kMapView.px_per_unit;
                const bool hotel = ic.kind == MapIconKind::Hotel;
                const double iw = hotel ? ic.w * kHotelIconOfComposite[0] : ic.w;
                const double ih = hotel ? ic.h * kHotelIconOfComposite[1] : ic.h;
                const long zw = std::lround(iw * zk), zh = std::lround(ih * zk);
                plate_icons.push_back({ic.x / kMapView.px_per_unit + kMapView.x0, ic.y / kMapView.px_per_unit + kMapView.z0,
                                       iw * zk / 2, ih * zk / 2,
                                       ic.kind == MapIconKind::NpcHouse || ic.kind == MapIconKind::PlayerHouse ? 1.0 : 0.0});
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
        // WHY: the Map app's resident order: valid villagers in slot order, stable-sorted by BirthDate (0x255eba0); empty slots have no NmlNpcParam row
        const Bcsv* race = cat ? cat->Table("NmlNpcRaceParam") : nullptr;
        std::vector<std::pair<size_t, std::string>> valid;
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

        // WHY: the Map app's resident list (0x2e1a5e0..0x2e1ad00): players first, oldest first (PastDaysFromMade descending, account order on a tie: sort 0x256b370), then villagers in move-in order whose house icon is shown; up to 18 entries; facility name plates are selection slots 20.. (SetTarget 0x2e175f0)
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
        // WHY: player houses: StructureList uid 1 + player number (LEAD: the map record of player i = map+0x508+i*0x68, 0x2a5e950)
        std::map<int, std::pair<float, float>> player_house;
        for (const auto& ic : all_icons)
            if (ic.kind == MapIconKind::PlayerHouse && ic.structure_id >= 1 && ic.structure_id <= 8)
                player_house[ic.structure_id - 1] = {ic.x, ic.y};
        struct Entry {
            std::string name, icon, selkey, label;
            bool house = false;
            float wx = 0, wz = 0;
            std::string fac_head;
            double fw = 0, fh = 0;
        };
        std::vector<Entry> entries;
        auto world = [](std::pair<float, float> px, Entry& e) {
            e.house = true;
            e.wx = px.first / kMapView.px_per_unit + kMapView.x0;
            e.wz = px.second / kMapView.px_per_unit + kMapView.z0;
        };
        std::vector<live::ExtraSnapshot::MapPlayer> players = xs.players;
        if (players.empty() && s.player_no >= 0) {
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
            const std::string face_key =
                pl.look_ok ? PlayerFaceKey(pl.look.data(), pl.look.size()) : std::string{};
            e.icon = !face_key.empty()      ? std::string{Key} + face_key + "?s=86"
                     : pl.no == s.player_no ? std::string{Key} + "photo/passport?d=76&mask=1"
                                            : std::string{Key} + "map/icon/playerhouse?w=60&h=42&s=86";
            e.selkey = std::string{Key} + "map/ressel?n=" + enc(e.name) + "&f=" + face + "&h=1";
            if (const auto h = player_house.find(pl.no); h != player_house.end()) {
                world(h->second, e);
            } else {
                // WHY: the Map app points a houseless player's entry at the Resident Services icon (code 0x2e1a870..0x2e1a970 not decoded: LEAD for the tent)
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
                continue; // WHY: the Map app lists a villager only with its house icon shown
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
            static constexpr const char* Names[8] = {"Alexandria", "Maximilian", "Bartholome",
                                                     "Wilhelmina", "Christophe", "Konstantin",
                                                     "Mo",         "Evangeline"};
            static constexpr const char* Labels[10] = {"cbr16", "ant00", "bea00", "brd00", "bul00",
                                                       "cat00", "chn00", "cow00", "crd00", "der00"};
            const std::vector<Entry> real = entries;
            std::vector<const Entry*> homes;
            for (const Entry& r : real)
                if (!r.label.empty() && r.house)
                    homes.push_back(&r);
            entries.clear();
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
        mres_sel.clear();
        mres_plate_w.clear();
        for (const auto& en : entries) {
            mres_label.push_back(en.label);
            mres_sel.push_back(en.selkey);
            const std::string wk = std::string{face} + '\n' + en.name;
            auto pw = plate_w_seen.find(wk);
            if (pw == plate_w_seen.end())
                pw = plate_w_seen.emplace(wk, ResPlateW(services.romfs, face, en.name)).first;
            mres_plate_w.push_back(pw->second);
            mres_home.emplace_back(en.house ? en.wx : NAN, en.house ? en.wz : NAN);
        }
        o_map.I("mres.n", static_cast<int64_t>(entries.size()));
        board::Side side;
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
            for (int b = 0; b < kIconBands; ++b) {
                const double f = IconBandScale(b);
                o_map.T(q + "hk" + std::to_string(b),
                        en.fac_head.empty()
                            ? RingKey(f, en.label.empty() ? PlayerHouseHalf : HouseHalf)
                            : en.fac_head + "&w=" + std::to_string(std::lround(en.fw * f)) +
                                  "&h=" + std::to_string(std::lround(en.fh * f)) + "&part=1");
            }
            o_map.T(q + "pk", en.selkey + "&part=2&mid=1");
            res_fac_plates.push_back({static_cast<double>(e), en.wx, en.wz,
                                      en.fac_head.empty() ? -(en.label.empty() ? PlayerHouseHalf : HouseHalf) : en.fh,
                                      static_cast<double>(mres_plate_w[e])});
            const auto at = FacPlate(res_fac_plates.back(), s, true);
            o_map.I(q + "px", at[0]);
            o_map.I(q + "py", at[1]);
            o_map.I("map.hit." + std::to_string(e) + ".x", std::lround(en.wx * 10));
            o_map.I("map.hit." + std::to_string(e) + ".y", std::lround(en.wz * 10));
            o_map.T("map.hit." + std::to_string(e) + ".key", std::string{Key} + "map/none");
            o_map.I(p + "rx0", std::lround(en.wx - kZoomTile));
            o_map.I(p + "rx1", std::lround(en.wx + kZoomTile));
            o_map.I(p + "ry0", -std::lround(en.wz + kZoomH / 4.f));
            o_map.I(p + "ry1", -std::lround(en.wz - kZoomH / 4.f));
        }
        board::res_count = static_cast<int>(side.rows.size());
        board::res_content = board::Put(side);
        // WHY: the building column's order is the game's static table 0x55bb048: Resident Services, RS tent, Nook's Cranny, Able Sisters, Museum, Campsite, Airport, Hotel; names STR_Common by stage (0x2e21adc, table 0x55bb290)
        static constexpr MapIconKind kFacOrder[] = {
            MapIconKind::Office, MapIconKind::InfoTent, MapIconKind::Market,  MapIconKind::Tailor,
            MapIconKind::Museum, MapIconKind::Camp,     MapIconKind::Airport, MapIconKind::Hotel};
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
                const double zk = kZoomPpu / kMapView.px_per_unit;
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
                                      std::to_string(std::lround(ih)) + tail + "&part=2&mid=1");
                const std::string wk = std::string{face} + '\n' + name;
                auto pw = plate_w_seen.find(wk);
                if (pw == plate_w_seen.end())
                    pw = plate_w_seen.emplace(wk, ResPlateW(services.romfs, face, name)).first;
                fac_plates.push_back({static_cast<double>(fslot), x10 / 10.0, y10 / 10.0, ih, static_cast<double>(pw->second)});
                const auto at = FacPlate(fac_plates.back(), s, false);
                o_map.I(q + "px", at[0]);
                o_map.I(q + "py", at[1]);
                const std::string h = "map.hit." + std::to_string(fslot) + ".";
                o_map.I(h + "x", x10);
                o_map.I(h + "y", y10);
                o_map.T(h + "key", std::string{Key} + "map/none");
                ++fslot;
                break;
            }
        }
    }
}

namespace {
constexpr int TileRoom = 132, TileRoomSmall = 142, ToolNameE = 32, ToolColEnd = 1056, ToolCardEMax = 112;
std::vector<std::string> TileLines(TextWidth& w, const std::string& t, int px) {
    const int room = px >= 26 ? TileRoom : TileRoomSmall;
    std::vector<std::string> out;
    size_t a = 0;
    while (a <= t.size()) {
        const size_t e = std::min(t.find('\n', a), t.size());
        std::vector<std::pair<std::string, bool>> words;
        for (size_t k = a; k < e;) {
            const size_t sp = std::min(t.find(' ', k), e);
            std::string word = t.substr(k, sp - k);
            bool space = true;
            for (size_t h = word.find('-'); DrawnW(w, word, px) > room && h != std::string::npos && h + 1 < word.size();
                 h = word.find('-')) {
                words.emplace_back(word.substr(0, h + 1), space);
                word = word.substr(h + 1), space = false;
            }
            words.emplace_back(word, space);
            k = sp + 1;
        }
        std::string line;
        for (const auto& [word, space] : words) {
            const std::string tryl = line.empty() ? word : line + (space ? " " : "") + word;
            if (!line.empty() && DrawnW(w, tryl, px) > room)
                out.push_back(line), line = word;
            else
                line = tryl;
        }
        if (!line.empty())
            out.push_back(line);
        a = e + 1;
    }
    return out;
}
std::string TileJoin(const std::vector<std::string>& v, size_t n) {
    std::string s;
    for (size_t i = 0; i < std::min(n, v.size()); ++i)
        s += (i ? "\n" : "") + v[i];
    return s;
}
struct TileText {
    int ne = 0, small = 0;
};
TileText TileFit(TextWidth& w, std::string& name, std::string& sub) {
    auto nl = TileLines(w, name, 26);
    TileText out;
    if (nl.size() > 2)
        nl = TileLines(w, name, 20), out.small = 1;
    name = TileJoin(nl, nl.size());
    out.ne = static_cast<int>(nl.empty() ? 0 : nl.size() - 1) * (out.small ? 22 : 28);
    const size_t room = nl.size() >= 3 ? 0 : 3 - nl.size();
    std::vector<std::string> keep;
    size_t a = 0;
    while (a <= sub.size()) {
        const size_t e = std::min(sub.find('\n', a), sub.size());
        const auto seg = TileLines(w, sub.substr(a, e - a), 20);
        if (keep.size() + seg.size() > room)
            break;
        keep.insert(keep.end(), seg.begin(), seg.end());
        a = e + 1;
    }
    sub = TileJoin(keep, keep.size());
    return out;
}
}

// WHY: the mitten crab is a fish; squid and sea butterfly are dived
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
    const int rows_max = 4;
    struct Row {
        int k;
        uint16_t uid, item;
        int64_t price;
    };
    std::vector<Row> rows;
    if (ok) {
        std::unordered_set<uint16_t> donated(s.donated.begin(), s.donated.end());
        // WHY: squid and sea butterfly are sea creatures, dived for
        for (int k : {1})
            for (const auto& c : cat->Critters(k)) {
                if (donated.contains(c.item))
                    continue;
                // WHY: the game's fish table holds the two dived ones too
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
            o.I(p + "bx", 0);
            o.I(p + "ne", 0);
            o.I(p + "ns", 0);
            continue;
        }
        const Row& r = rows[i];
        const CritterInfo info = FindCritterInfo(*cat, r.k, r.item);
        o.T(p + "icon", std::string{Key} + "ui/crit/pic/" + std::to_string(r.k) + "/" + std::to_string(r.uid) +
                            "?w=96&h=58");
        std::string tile_name = name(r.item);
        std::string place = info.place[de ? 1 : 0];
        if (r.k == 2)
            place = de ? "Tauchen" : "Diving";
        std::string when;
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
        const int room = 180;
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
        std::string tile_sub = size.empty() ? sub : sub + "\n" + size;
        const TileText tt = TileFit(widths, tile_name, tile_sub);
        o.I(p + "ne", tt.ne);
        o.I(p + "ns", tt.small);
        o.T(p + "name", tile_name);
        o.T(p + "sub", tile_sub);
        o.T(p + "price", r.price ? Num(r.price) : "");
        o.I(p + "bx", r.price ? -DrawnW(widths, Num(r.price), 26) : 0);
        o.T(p + "size", size);
    }
    std::string more;
    if (rows.size() > shown) {
        more = std::to_string(rows.size() - shown) + (de ? " weitere, billiger" : " more, cheaper");
        if (rows[shown].price)
            more += (de ? ", bis " : ", up to ") + Num(rows[shown].price);
    }
    o.T("fw.more", more);
    int pk = 0;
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

namespace {
struct ToolRow {
    std::string icon, name, sub, price, size;
    bool bell = false;
    int e = 0, ne = 0, ns = 0;
};
void ToolFit(TextWidth& w, ToolRow& r, int sw) {
    (void)sw;
    if (r.bell) {
        const TileText tt = TileFit(w, r.name, r.sub);
        r.ne = tt.ne, r.ns = tt.small;
    }
    r.e = 0;
}
template <class O>
void ToolPut(O& o, TextWidth& w, const std::string& P, int c, int slots, const std::vector<ToolRow>& rows, int base) {
    int e = 0;
    for (int i = 0; i < slots; ++i) {
        const std::string q = P + std::to_string(c) + "." + std::to_string(i) + ".";
        const ToolRow r = i < static_cast<int>(rows.size()) ? rows[static_cast<size_t>(i)] : ToolRow{};
        o.T(q + "icon", r.icon);
        o.T(q + "name", r.name);
        o.I(q + "ne", r.ne);
        o.I(q + "ns", r.ns);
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
}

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
    // WHY: a bug that comes out in one weather only (the snail in the rain) is out when that hour's weather is its own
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
        int from;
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
    const int nw = static_cast<int>(now.size()), nl = static_cast<int>(later.size());
    int a, b;
    if (nl == 0) {
        a = std::min(std::max(nw, 1), 5);
        b = 0;
    } else {
        a = std::min(std::max(nw, 1), 5);
        b = std::min({nl, 7 - a, 3});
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
            nm = std::to_string(total - i) + (de ? " weitere" : " more");
            icon = std::string{Key} + "ui/crit/pic/" + std::to_string(kind) + "/" + std::to_string(rows[i].uid) +
                   "?w=64&h=64";
            if (rows[i].price)
                nm += (de ? ", bis " : ", up to ") + Num(rows[i].price);
        } else {
            const Row& r = rows[i];
            const CritterInfo info = FindCritterInfo(*cat, kind, r.item);
            icon = std::string{Key} + "ui/crit/pic/" + std::to_string(kind) + "/" + std::to_string(r.uid) +
                   "?w=64&h=64";
            nm = name(r.item);
            if (r.from >= 0)
                sub = (de ? "ab " : "from ") + hour(r.from);
            else if (kind == 2) {
                if (info.shadow >= 0 && info.shadow < 8)
                    sub = de ? std::string{"Schatten "} + ShDe[info.shadow] : std::string{ShEn[info.shadow]} + " shadow";
                if (info.speed >= 0 && info.speed <= 5)
                    sub += (sub.empty() ? "" : "\n") + std::string{(de ? SpDe : SpEn)[info.speed]};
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
        ToolFit(widths, t, 140);
        return t;
    };
    const auto card_rows = [&](int card, int shown, const std::vector<Row>& rows) {
        std::vector<ToolRow> v;
        for (int i = 0; i < shown; ++i)
            v.push_back(content(card, i, shown, rows));
        return v;
    };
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
    o.I(P + "n0", ok ? a : 0);
    o.I(P + "n1", ok ? b : 0);
    o.T(P + "c0", ok ? std::to_string(nw) : "");
    o.T(P + "c1", ok && nl ? std::to_string(nl) : "");
    o.I(P + "ly", ly);
    o.I(P + "e0", e0);
    o.I(P + "e1", b ? e1 : 0);
    o.I(P + "xb0", 108 + 88 * a + e0 - 196);
    o.I(P + "xb1", ly + 108 + 88 * b + e1 - 196);
    o.I(P + "end", b ? ly + 108 + 88 * b + e1 : ly - 24);
    ToolPut(o, widths, P, 0, 9, r0, 0);
    ToolPut(o, widths, P, 1, 6, r1, ly);
}

void Publisher::BuildToolDaily(const live::LiveSnapshot& s, int screen, Out& o, const char* px) {
    const auto& w = fw.Counts();
    int rain_now = 0, rain_from = -1;
    if (services.catalog && s.clock_ok && s.weather_today >= 0) {
        const auto hours = services.catalog->WeatherHours(s.weather_today);
        if (hours.size() == 24) {
            for (int k = 0; k <= (s.h + 19) % 24; ++k) { // WHY: the game day starts at 5 AM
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
    int count = -1;
    const auto left = [](int of, int done) { return std::max(of - done, 0); };
    const auto num = [](int n) { return std::to_string(n); };
    switch (screen) {
    case 0: {
        if (w.ok_fossils) {
            const int n = left(4, w.fossils);
            rows.push_back({"icon/menu/Fossil", de ? "Fossilien" : "Fossils",
                            n ? (de ? "noch in der Erde, für Eugen" : "still in the ground, for Blathers")
                              : (de ? "alle 4 ausgegraben" : "all 4 dug up today"),
                            n ? num(n) : ""});
            count = n;
        }
        if (w.ok_spot && w.spot == 0) {
            rows.push_back({"icon/menu/PltMoney", de ? "Leuchtende Stelle" : "Glowing spot",
                            de ? "Sternis eingraben: ein Geldbaum" : "bury Bells there for a money tree",
                            Num(1000), true});
            count = std::max(count, 0) + 1;
        } else if (w.ok_spot) {
            rows.push_back({"icon/menu/PltMoney", de ? "Leuchtende Stelle" : "Glowing spot",
                            de ? "heute schon ausgegraben" : "dug up today", ""});
        }
        if (xs.field_ok) {
            const int g = chk_field.gyroids;
            rows.push_back({"icon/menu/HaniwaPiece", de ? "Gyroid-Fragmente" : "Gyroid fragments",
                            g ? (de ? "heute vergraben" : "buried today")
                              : (de ? "heute keine in der Erde" : "none in the ground today"),
                            g ? num(g) : ""});
            count = std::max(count, 0) + g;
        }
        break;
    }
    case 1: {
        if (w.ok_rocks) {
            const int hit = std::max(w.rocks - (w.money ? 1 : 0), 0), n = left(5, hit);
            rows.push_back({"icon/menu/OreStone", de ? "Steine" : "Rocks",
                            n ? (de ? num(hit) + " von 5 heute geschlagen" : num(hit) + " of 5 hit today")
                              : (de ? "alle 5 geschlagen" : "all 5 hit today"),
                            n ? num(n) : ""});
            rows.push_back({"icon/menu/MoneyBag010", de ? "Geldstein" : "Money rock",
                            w.money ? (de ? "heute geschlagen" : "hit today")
                                    : (de ? "einer gibt Sternis statt Material" : "one rock a day gives Bells"),
                            w.money ? "" : "1"});
            count = n + (w.money ? 0 : 1);
        }
        break;
    }
    case 2: {
        if (w.ok_nests) {
            const int n = left(5, w.nests);
            // WHY: the romfs has no menu icon "InsHachi", so the wasp uses its item icon (FtrInsectHachi, item 643)
            rows.push_back({"icon/item/643", de ? "Wespennester" : "Wasp nests",
                            n ? (de ? "erst das Netz in die Hand" : "have the net out first")
                              : (de ? "alle 5 heute gefunden" : "all 5 found today"),
                            n ? num(n) : ""});
            count = n;
        }
        if (w.ok_trees) {
            const int n = left(2, w.trees);
            rows.push_back({"icon/menu/Leaf", de ? "Möbelbäume" : "Furniture trees",
                            n == 2   ? (de ? "je ein Stück, schütteln" : "one piece in each, shake them")
                            : n == 1 ? (de ? "einer noch zu schütteln" : "one still to shake")
                              : (de ? "beide heute geschüttelt" : "both shaken today"),
                            n ? num(n) : ""});
            count = std::max(count, 0) + n;
        }
        break;
    }
    default: {
        if (rain_now) {
            rows.push_back({"icon/menu/Rose7", de ? "Es regnet" : "Raining",
                            de ? "jede Blume ist gegossen" : "every flower is watered", ""});
        } else if (xs.field_ok && chk_field.flowers > 0) {
            const int n = left(chk_field.flowers, chk_field.watered);
            rows.push_back({"icon/menu/Rose7", de ? "Blumen" : "Flowers",
                            chk_field.watered == 0 ? (de ? "noch keine gegossen" : "none watered yet")
                            : de ? num(chk_field.watered) + " schon gegossen"
                                 : num(chk_field.watered) + " watered already",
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
    const int n = std::min<int>(static_cast<int>(rows.size()), 4);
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
            if (!rain_now && xs.field_ok && chk_field.flowers > 0) {
                const int k = left(chk_field.flowers, chk_field.watered);
                if (k > 0)
                    parts.push_back(k == 1 ? (de ? "eine Blume zu gießen" : "a flower to water")
                                           : num(k) + (de ? " Blumen zu gießen" : " flowers to water"));
            } else if (!rows.empty()) {
                sum = rows[0].sub;
            }
            break;
        }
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
        o.I(P + "done", sum.empty() && n > 0 ? 1 : 0);
    }
    {
        struct Tile {
            std::string icon, name, v;
            int done = 0;
        };
        std::vector<Tile> t;
        const auto of = [&](int d, int all) { return num(std::min(d, all)) + " / " + num(all); };
        switch (screen) {
        case 0:
            if (w.ok_fossils)
                t.push_back({"icon/menu/Fossil", de ? "Fossilien" : "Fossils", of(w.fossils, 4), w.fossils >= 4});
            if (w.ok_spot)
                t.push_back({"icon/menu/PltMoney", de ? "Leuchtende Stelle" : "Glowing spot", of(w.spot ? 1 : 0, 1),
                             w.spot ? 1 : 0});
            if (xs.field_ok)
                t.push_back({"icon/menu/HaniwaPiece", de ? "Gyroid-Fragmente" : "Gyroid fragments",
                             num(chk_field.gyroids), 0});
            break;
        case 1:
            if (w.ok_rocks) {
                const int hit = std::max(w.rocks - (w.money ? 1 : 0), 0);
                t.push_back({"icon/menu/OreStone", de ? "Steine" : "Rocks", of(hit, 5), hit >= 5});
                t.push_back({"icon/menu/MoneyBag010", de ? "Geldstein" : "Money rock", of(w.money ? 1 : 0, 1),
                             w.money ? 1 : 0});
            }
            break;
        case 2:
            if (w.ok_nests)
                t.push_back({"icon/item/643", de ? "Wespennester" : "Wasp nests", of(w.nests, 5), w.nests >= 5});
            if (w.ok_trees)
                t.push_back({"icon/menu/Leaf", de ? "Möbelbäume" : "Furniture trees", of(w.trees, 2), w.trees >= 2});
            break;
        default:
            if (rain_now)
                t.push_back({"icon/menu/Rose7", de ? "Vom Regen gegossen" : "Watered by the rain", "", 1});
            else if (xs.field_ok && chk_field.flowers > 0)
                t.push_back({"icon/menu/Rose7", de ? "Blumen gegossen" : "Flowers watered",
                             of(chk_field.watered, chk_field.flowers), chk_field.watered >= chk_field.flowers});
            break;
        }
        for (size_t i = 0; i < 3; ++i) {
            const std::string q = P + "t." + std::to_string(i) + ".";
            const Tile x = i < t.size() ? t[i] : Tile{};
            o.T(q + "icon", x.icon.empty() ? "" : std::string{Key} + x.icon + "?s=72&trim=1");
            o.T(q + "name", x.name);
            o.T(q + "v", x.v);
            o.I(q + "done", x.done);
        }
        o.I(P + "tn", static_cast<int64_t>(std::min<size_t>(t.size(), 3)));
        std::string rain;
        if (screen == 3 && !rain_now && rain_from >= 0) {
            const int h12 = rain_from % 12 == 0 ? 12 : rain_from % 12;
            rain = de ? "Regen ab " + num(rain_from) + " Uhr gießt jede Blume"
                      : "Rain from " + num(h12) + (rain_from < 12 ? " AM" : " PM") + " waters every flower";
        }
        o.T(P + "rain", rain);
        static const char* const WhatEn[] = {"Dig", "Rocks", "Trees", "Flowers"};
        static const char* const WhatDe[] = {"Graben", "Steine", "Bäume", "Blumen"};
        o.T(P + "what", (de ? WhatDe : WhatEn)[std::clamp(screen, 0, 3)]);
        o.I(P + "rn", rain.empty() ? 0 : 1);
    }
    o.T(P + "sum", sum);
    o.T(P + "ac", cut && count > 0 ? std::to_string(count) : "");
    o.I(P + "ok", n > 0 ? 1 : 0);
    o.I(P + "n0", n);
    o.I(P + "n1", 0);
    o.T(P + "c0", count > 0 ? std::to_string(count) : "");
    o.T(P + "c1", "");
    std::vector<ToolRow> tr;
    for (int i = 0; i < n; ++i) {
        const Row& r = rows[static_cast<size_t>(i)];
        ToolRow t{r.icon.empty() ? "" : std::string{Key} + r.icon + "?s=64", r.name, r.sub, r.val, "", r.bell};
        ToolFit(widths, t, 140);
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

}
