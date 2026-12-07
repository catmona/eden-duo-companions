// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_nav.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "core/mods/modules/dsmod_module_sdk.h"

namespace acnh::nav {
namespace {

constexpr float kMoveUnits = 4.f;      // a tile is 10 world units
constexpr int kTurnDegrees = 15;
constexpr uint64_t kMinGapMs = 100;
constexpr uint64_t kPlaceEveryMs = 60000;

struct State {
    float x = 0, z = 0;
    int face = -2;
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

const char* KindName(int uid, char* buf, size_t n) {
    if (uid >= 1 && uid <= 8) { std::snprintf(buf, n, "player%d", uid - 1); return buf; }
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
        const char* kind = KindName(uid, kb, sizeof kb);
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

#if EDEN_ACNH_DIAGNOSTICS
// Facing hunt: hex of the raw position record and of the PlayerActor's first 0x400 bytes, twice a
// second while either changes (the PC side diffs the lines).
void Hunt(const EdenDsmodHostApi& host, const live::LiveSnapshot& s) {
    static uint64_t last_ms = 0;
    static uint8_t last_rec[0x68];
    const uint64_t now = live::NowMs();
    if (now - last_ms < 400)
        return;
    last_ms = now;
    char line[600];
    if (std::memcmp(last_rec, s.pos_rec, sizeof last_rec) != 0) {
        std::memcpy(last_rec, s.pos_rec, sizeof last_rec);
        int n = std::snprintf(line, sizeof line, "ACNH navdump rec");
        for (size_t i = 0; i < sizeof last_rec; ++i)
            n += std::snprintf(line + n, sizeof line - n, "%02x", s.pos_rec[i]);
        Say(host, line);
    }
    if (!s.actor_at)
        return;
    live::Guest g{host};
    static uint8_t last_act[0x400];
    uint8_t act[0x400];
    if (!g.Read(s.actor_at, act, sizeof act) || std::memcmp(act, last_act, sizeof act) == 0)
        return;
    std::memcpy(last_act, act, sizeof act);
    for (size_t o = 0; o < sizeof act; o += 0x100) {
        int n = std::snprintf(line, sizeof line, "ACNH navdump act+%03zx ", o);
        for (size_t i = 0; i < 0x100; ++i)
            n += std::snprintf(line + n, sizeof line - n, "%02x", act[o + i]);
        Say(host, line);
    }
}
#endif

} // namespace

void Log(const EdenDsmodHostApi& host, const live::LiveSnapshot& s) {
    if (!host.log || !s.pos_ok)
        return;
#if EDEN_ACNH_DIAGNOSTICS
    Hunt(host, s);
#endif
    const uint64_t now = live::NowMs();
    const bool stage_changed = s.stage_name != st.stage;
    const float dx = s.px - st.x, dz = s.pz - st.z;
    const bool moved = dx * dx + dz * dz > kMoveUnits * kMoveUnits;
    const int face = s.face_deg;
    int dface = std::abs(face - st.face);
    dface = std::min(dface, 360 - dface);
    const bool turned = face >= 0 && (st.face < 0 || dface > kTurnDegrees);
    if ((stage_changed || ((moved || turned) && now - st.pos_ms >= kMinGapMs))) {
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
