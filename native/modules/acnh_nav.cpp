// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_nav.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "core/mods/modules/dsmod_module_sdk.h"

namespace acnh::nav {
namespace {

constexpr float kMoveUnits = 4.f;      // a tile is 10 world units
constexpr uint64_t kMinGapMs = 100;
constexpr uint64_t kPlaceEveryMs = 60000;

struct State {
    float x = 0, z = 0;
    int face = -1;
    std::string stage;
    uint64_t pos_ms = 0, place_ms = 0;
    bool placed = false;
    std::string place_stage;
};
State st; // the module has one live reader; the sample runs on one thread

void Say(const EdenDsmodHostApi& host, const char* line) {
    if (host.log)
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
}

int U16(const uint8_t* p) { return p[0] | p[1] << 8; }
int S16(const uint8_t* p) { return static_cast<int16_t>(U16(p)); }

const char* KindName(int uid, int player_no, char* buf, size_t n) {
    if (uid >= 1 && uid <= 8) {
        if (uid - 1 == player_no)
            return "home";
        std::snprintf(buf, n, "player%d", uid - 1);
        return buf;
    }
    if (uid >= 9 && uid <= 18) { std::snprintf(buf, n, "house%d", uid - 9); return buf; }
    switch (uid) {
    case 19: return "cranny";
    case 20: return "services";
    case 21: return "museum";
    case 22: return "airport";
    case 23: return "tent";
    case 24: return "tailor";
    case 25: return "camp";
    case 42: return "hotel";
    default: return nullptr;
    }
}

void LogPlaces(const EdenDsmodHostApi& host, const live::Guest& g, const live::LiveSnapshot& s) {
    if (s.structures.size() < 47 * 0x14)
        return;
    for (int i = 0; i < 47; ++i) {
        const uint8_t* e = s.structures.data() + i * 0x14;
        if (e[7] & 1)
            continue; // invalid record
        const int uid = U16(e);
        char kb[16];
        const char* kind = KindName(uid, s.player_no, kb, sizeof kb);
        if (!kind)
            continue;
        const float x = S16(e + 2) * 5.f + 2.5f, z = S16(e + 4) * 5.f + 2.5f;
        char line[160];
        int n = std::snprintf(line, sizeof line, "ACNH place %s x=%.1f z=%.1f door_face=%d", kind, x,
                              z, static_cast<int8_t>(e[6]) & 3);
        if (uid >= 9 && uid <= 18 && s.main_dat) {
            // NpcHouseList.HouseList[i] (0x481D20, stride 0x12E8), +0x1C4 s8 = the owner's slot
            int8_t slot = -1;
            if (g.Get(s.main_dat + 0x481D20 + static_cast<uint64_t>(uid - 9) * 0x12E8 + 0x1C4, slot) &&
                slot >= 0 && slot < static_cast<int>(s.residents.size())) {
                const auto& r = s.residents[slot];
                std::snprintf(line + n, sizeof line - n, " owner=%d sp=%d var=%d", slot, r.species,
                              r.variant);
            }
        }
        Say(host, line);
    }
}


} // namespace

void Log(const EdenDsmodHostApi& host, const live::LiveSnapshot& s) {
    if (!host.log || !s.pos_ok)
        return;
    const uint64_t now = live::NowMs();
    const bool stage_changed = s.stage_name != st.stage;
    const float dx = s.px - st.x, dz = s.pz - st.z;
    const bool moved = dx * dx + dz * dz > kMoveUnits * kMoveUnits;
    // The game keeps no facing in the position record, so face is the heading of the last move
    // (0 = toward -z, clockwise, degrees), or -1 until the player has moved.
    int face = st.face;
    if (moved)
        face = (static_cast<int>(std::lround(std::atan2(dx, -dz) * 57.29578f)) + 360) % 360;
    if (stage_changed || (moved && now - st.pos_ms >= kMinGapMs)) {
        st.x = s.px, st.z = s.pz, st.face = face, st.pos_ms = now;
        st.stage = s.stage_name;
        char line[160];
        std::snprintf(line, sizeof line, "ACNH pos x=%.1f z=%.1f face=%d stage=%s", s.px, s.pz, face,
                      s.stage_name.empty() ? "-" : s.stage_name.c_str());
        Say(host, line);
    }
    if (!s.structures.empty() &&
        (!st.placed || s.stage_name != st.place_stage || now - st.place_ms >= kPlaceEveryMs)) {
        st.placed = true, st.place_ms = now, st.place_stage = s.stage_name;
        LogPlaces(host, live::Guest{host}, s);
    }
}

} // namespace acnh::nav
