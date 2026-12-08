// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH signal probe (diagnostics build only, Reader::Probe in acnh_live.h). "ACNH probe:" log lines
// for finding what the game exposes while the player uses a piece of furniture or a menu:
//  - every change of the stage name and the player / camera / NookPhone state names;
//  - every change of the UI root's child objects (offset -> class);
//  - a census of every state machine in the guest heap (found by shape: current id +8, previous
//    +0x10, name count +0x38, SafeString names +0x40 whose first name is "c<Upper>..."), each name
//    table once, then the machines' state changes between censuses and, sample by sample, the
//    changes of every machine found (busy machines are muted);
//  - the pocket menu's first bytes and cursor area, u32 by u32, against the last census.
// A census runs 1.5 s after a stage / camera / phone / UI change (at most every 3 s) and whenever
// `adb shell setprop debug.acnh.probe <tag>` changes (a tag starting with "full" lists every
// machine, not only the differences). Read-only: nothing here touches the game.

#include "acnh_config.h"
#include "acnh_live.h"

#if EDEN_ACNH_DIAGNOSTICS
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

#include "core/mods/modules/dsmod_module_sdk.h"

namespace acnh::live {
namespace {

bool HeapPtr(uint64_t p) {
    return p >= 0x1000 && p < (uint64_t{1} << 39) && (p & 7) == 0;
}

std::string Hex(uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof b, "%llx", static_cast<unsigned long long>(v));
    return b;
}

// The class name a vtable's slot 2 returns when that slot is "adrp x0; add x0, x0; ret".
std::string ClassOf(const Guest& g, uint64_t vt) {
    uint64_t fn = 0;
    uint32_t w[3] = {};
    if (!g.InMain(vt, 0x18) || !g.Get(vt + 0x10, fn) || !g.InMain(fn, 12) || !g.Read(fn, w, 12) ||
        (w[0] & 0x9F00001F) != 0x90000000 || (w[1] & 0xFFC003FF) != 0x91000000 ||
        w[2] != 0xd65f03c0)
        return {};
    const int64_t imm = ((int64_t(((w[0] >> 5) & 0x7FFFF) << 2 | ((w[0] >> 29) & 3)) << 43) >> 43)
                        << 12;
    const uint64_t at = (fn & ~uint64_t{0xFFF}) + imm + ((w[1] >> 10) & 0xFFF);
    char buf[48] = {};
    if (!g.InMain(at, 1) || !g.Read(at, buf, sizeof buf - 1))
        return {};
    std::string s(buf, strnlen(buf, sizeof buf - 1));
    for (const char c : s)
        if (c < 0x21 || c > 0x7e)
            return {};
    return s;
}

/// "Class" or "vt<offset in main>" of a heap object, "" when its first qword is no main vtable.
std::string ObjClass(const Guest& g, uint64_t obj) {
    uint64_t vt = 0, f = 0;
    if (!HeapPtr(obj) || !g.Get(obj, vt) || !g.InMain(vt, 0x18) || !g.Get(vt, f) || !g.InMain(f, 4))
        return {};
    std::string c = ClassOf(g, vt);
    return c.empty() ? "vt" + Hex(vt - g.Base()) : c;
}

struct Machine {
    uint64_t at = 0, names = 0;
    uint32_t count = 0;
    int32_t cur = -1;
    int table = -1;
    std::string owner;
};

struct ProbeState {
    uint64_t t0 = 0;
    std::map<std::string, std::string> last; ///< stage / player / camera / phone
    std::map<uint64_t, std::string> ui;      ///< UI root offset -> child class
    bool ui_seen = false;
    // name tables: by content; names pointer -> table index (cache)
    std::vector<std::vector<std::string>> tables;
    std::map<std::string, int> table_by_key;
    std::map<uint64_t, int> table_by_ptr;
    uint64_t sstr_vt = 0; ///< SafeString vtable (the player machine's first name)
    // census
    std::map<uint64_t, Machine> census; ///< by address, last census
    std::vector<Machine> watch;
    std::map<uint64_t, std::deque<uint64_t>> recent; ///< watched machine -> its last change times
    std::set<uint64_t> muted;
    int census_no = 0;
    uint64_t census_due = 0, census_ms = 0;
    std::string due_why, prop;
    std::vector<uint8_t> pocket; ///< pocket menu bytes at the last census
};

void Log(const Guest& g, const std::string& s) {
    if (!g.host.log)
        return;
    for (size_t i = 0; i < s.size() || i == 0; i += 900) {
        g.host.log(g.host.userdata, EDEN_DSMOD_LOG_INFO,
                   ("ACNH probe: " + (i ? std::string{"  ..."} : std::string{}) + s.substr(i, 900))
                       .c_str());
        if (s.empty())
            break;
    }
}

/// Logs `items` joined by spaces, a line per ~850 characters, each starting with `head`.
void LogList(const Guest& g, const std::string& head, const std::vector<std::string>& items) {
    std::string line = head;
    for (const auto& it : items) {
        if (line.size() + it.size() > 850 && line.size() > head.size()) {
            Log(g, line);
            line = head + " ...";
        }
        line += " " + it;
    }
    Log(g, line);
}

std::string NameAt(const Guest& g, uint64_t names, uint32_t i) {
    uint64_t str = 0;
    char buf[48] = {};
    if (!g.Get(names + i * 16 + 8, str) || !g.InMain(str, 1) || !g.Read(str, buf, sizeof buf - 1))
        return "?";
    std::string s(buf, strnlen(buf, sizeof buf - 1));
    for (char& c : s)
        if (c < 0x21 || c > 0x7e)
            c = '?';
    return s;
}

/// The table index of a machine's names (logged the first time its content is seen).
int TableOf(const Guest& g, ProbeState& st, uint64_t names, uint32_t count) {
    if (const auto it = st.table_by_ptr.find(names); it != st.table_by_ptr.end() &&
                                                     st.tables[it->second].size() == count)
        return it->second;
    std::vector<std::string> t;
    t.reserve(count);
    std::string key;
    for (uint32_t i = 0; i < count; ++i) {
        t.push_back(NameAt(g, names, i));
        key += t.back() + ",";
    }
    int idx;
    if (const auto it = st.table_by_key.find(key); it != st.table_by_key.end()) {
        idx = it->second;
    } else {
        idx = static_cast<int>(st.tables.size());
        st.tables.push_back(t);
        st.table_by_key[key] = idx;
        LogList(g, "table T" + std::to_string(idx) + " n=" + std::to_string(count) + ":", t);
    }
    if (st.table_by_ptr.size() > 20000)
        st.table_by_ptr.clear();
    st.table_by_ptr[names] = idx;
    return idx;
}

std::string StateText(const ProbeState& st, const Machine& m, int32_t cur) {
    if (cur < 0)
        return "-";
    if (m.table < 0 || static_cast<size_t>(cur) >= st.tables[m.table].size())
        return "#" + std::to_string(cur);
    return st.tables[m.table][cur];
}

/// The nearest main vtable at or below `at` (within 0x800): "Class+0xdelta" (the machine's owner).
std::string OwnerOf(const Guest& g, uint64_t at) {
    uint64_t buf[0x100];
    const uint64_t lo = at >= 0x800 ? at - 0x7f8 : at;
    const size_t n = static_cast<size_t>((at - lo) / 8 + 1);
    if (!g.Read(lo, buf, n * 8))
        return "?";
    for (size_t k = n; k-- > 0;) {
        const uint64_t v = buf[k];
        uint64_t f = 0;
        if (g.InMain(v, 0x18) && g.Get(v, f) && g.InMain(f, 4)) {
            std::string c = ClassOf(g, v);
            if (c.empty())
                c = "vt" + Hex(v - g.Base());
            return c + "+" + Hex(at - (lo + k * 8));
        }
    }
    return "?";
}

/// A state machine at `at` by shape (see the file comment); fills m.
bool MachineAt(const Guest& g, const ProbeState& st, uint64_t at, Machine& m) {
    uint8_t b[0x48];
    if (!g.Read(at, b, sizeof b))
        return false;
    int32_t cur, prev;
    uint32_t count;
    uint64_t names;
    std::memcpy(&cur, b + 8, 4);
    std::memcpy(&prev, b + 0x10, 4);
    std::memcpy(&count, b + 0x38, 4);
    std::memcpy(&names, b + 0x40, 8);
    if (count == 0 || count > 600 || cur < -1 || cur >= int32_t(count) || prev < -1 ||
        prev >= int32_t(count) || !HeapPtr(names))
        return false;
    uint64_t e[4] = {};
    if (!g.Read(names, e, count > 1 ? 32 : 16) || !g.InMain(e[1], 2))
        return false;
    if (st.sstr_vt && e[0] != st.sstr_vt)
        return false;
    char c[2] = {};
    if (!g.Read(e[1], c, 2) || c[0] != 'c' || c[1] < 'A' || c[1] > 'Z')
        return false;
    if (count > 1 && (!g.InMain(e[3], 2) || (st.sstr_vt && e[2] != st.sstr_vt)))
        return false;
    uint64_t last = 0;
    if (!g.Get(names + (count - 1) * 16 + 8, last) || !g.InMain(last, 2))
        return false;
    m.at = at, m.names = names, m.count = count, m.cur = cur;
    return true;
}

std::string Short(const ProbeState& st, const Machine& m) {
    return Hex(m.at & 0xffffffffffull) + ":" + m.owner + "/T" + std::to_string(m.table) + "=" +
           StateText(st, m, m.cur);
}

} // namespace

void Reader::Probe(const Guest& g, const LiveSnapshot& out) {
    if (!probe)
        probe = std::make_shared<ProbeState>();
    ProbeState& st = *static_cast<ProbeState*>(probe.get());
    const uint64_t now = NowMs();
    if (!st.t0)
        st.t0 = now;
    char ts[32];
    std::snprintf(ts, sizeof ts, "t=%.1f", (now - st.t0) / 1000.0);

    // the three known machines: addresses (to skip them in the watch) and the SafeString vtable
    uint64_t sm_player = 0, sm_camera = 0, sm_phone = 0, holder = 0, dev = 0;
    if (out.actor_at && g.Get(out.actor_at + 0x70, holder) && HeapPtr(holder)) {
        sm_player = holder + 0x278;
        uint64_t names = 0, vt = 0;
        if (!st.sstr_vt && g.Get(sm_player + 0x40, names) && HeapPtr(names) && g.Get(names, vt) &&
            g.InMain(vt, 8)) {
            st.sstr_vt = vt;
            Log(g, "SafeString vtable main+0x" + Hex(vt - g.Base()));
        }
    }
    if (out.actor_at)
        if (const uint64_t cam = FindCamera(g, out.actor_at))
            sm_camera = cam + 0x408;
    if (roots.device_mgr && g.Get(roots.device_mgr, dev) && HeapPtr(dev))
        sm_phone = dev + 0x440;

    // (1) stage and the three known machines
    const std::string ctx = "| stage=" + out.stage_name + " player=" + out.player.name +
                            " cam=" + out.camera.name + " phone=" + out.phone.name + " " + ts;
    bool trigger = false;
    std::string why;
    const auto set = [&](const char* key, const std::string& v, bool triggers) {
        std::string& was = st.last[key];
        if (was == v)
            return;
        Log(g, std::string{key} + " " + (was.empty() ? "(none)" : was) + " -> " +
                   (v.empty() ? "(none)" : v) + " " + ctx);
        was = v;
        if (triggers)
            trigger = true, why = key;
    };
    set("stage", out.stage_name, true);
    set("camera", out.camera_ok ? out.camera.name : "?", true);
    set("phone", out.phone_ok ? out.phone.name : "?", true);
    const std::string& pn = out.player.name;
    set("player", out.player_ok ? pn : "?",
        !(pn == "cWait" || pn == "cMove" || pn == "cTurn" || pn == "cRun" || pn == "cDash"));
    // the machines' name tables, once each
    for (const uint64_t sm : {sm_player, sm_camera, sm_phone}) {
        uint32_t count = 0;
        uint64_t names = 0;
        if (sm && g.Get(sm + 0x38, count) && g.Get(sm + 0x40, names) && count && count <= 600 &&
            HeapPtr(names) && !st.table_by_ptr.count(names)) {
            const int t = TableOf(g, st, names, count);
            Log(g, std::string{sm == sm_player ? "player" : sm == sm_camera ? "camera" : "phone"} +
                       " machine uses T" + std::to_string(t));
        }
    }

    // (2) the UI root's children
    uint64_t root = 0;
    if (roots.phone_root && g.Get(roots.phone_root, root) && HeapPtr(root)) {
        uint64_t q[0x80] = {};
        size_t n = 0x80;
        while (n >= 0x10 && !g.Read(root, q, n * 8))
            n /= 2;
        std::map<uint64_t, std::string> now_ui;
        for (size_t i = 1; i < n && n >= 0x10; ++i)
            if (std::string c = ObjClass(g, q[i]); !c.empty())
                now_ui[i * 8] = c;
        if (!st.ui_seen) {
            std::vector<std::string> items;
            for (const auto& [off, c] : now_ui)
                items.push_back("+" + Hex(off) + "=" + c);
            LogList(g, "ui root " + ObjClass(g, root) + ":", items);
            st.ui_seen = true;
        } else {
            for (const auto& [off, c] : now_ui)
                if (const auto it = st.ui.find(off); it == st.ui.end() || it->second != c) {
                    Log(g, "ui +" + Hex(off) + " " + (it == st.ui.end() ? "-" : it->second) + " -> " + c +
                               " " + ctx);
                    trigger = true, why = "ui";
                }
            for (const auto& [off, c] : st.ui)
                if (!now_ui.count(off)) {
                    Log(g, "ui +" + Hex(off) + " " + c + " -> - " + ctx);
                    trigger = true, why = "ui";
                }
        }
        st.ui = std::move(now_ui);
    }

    // (3) the watched machines, sample by sample
    for (auto it = st.watch.begin(); it != st.watch.end();) {
        Machine& m = *it;
        int32_t cur = -2;
        if (!g.Get(m.at + 8, cur) || cur == m.cur) {
            ++it;
            continue;
        }
        uint64_t names = 0;
        uint32_t count = 0;
        if (!g.Get(m.at + 0x40, names) || names != m.names || !g.Get(m.at + 0x38, count) ||
            count != m.count || cur < -1 || cur >= int32_t(count)) {
            it = st.watch.erase(it); // freed or reused
            continue;
        }
        const int32_t was = m.cur;
        m.cur = cur;
        ++it;
        if (m.at == sm_player || m.at == sm_camera || m.at == sm_phone || st.muted.count(m.at))
            continue;
        auto& r = st.recent[m.at];
        r.push_back(now);
        while (!r.empty() && now - r.front() > 10000)
            r.pop_front();
        if (r.size() >= 8) {
            st.muted.insert(m.at);
            Log(g, "sm " + Hex(m.at & 0xffffffffffull) + ":" + m.owner + "/T" +
                       std::to_string(m.table) + " muted (8 changes in 10 s)");
            continue;
        }
        Log(g, "sm " + Hex(m.at & 0xffffffffffull) + ":" + m.owner + "/T" + std::to_string(m.table) +
                   " " + StateText(st, m, was) + " -> " + StateText(st, m, cur) + " " + ctx);
    }

    // (4) the census: on a prop change, or 1.5 s after a trigger (at most every 3 s)
    std::string tag;
#ifdef __ANDROID__
    char v[PROP_VALUE_MAX] = {};
    __system_property_get("debug.acnh.probe", v);
    if (st.prop != v) {
        st.prop = v;
        if (!st.prop.empty())
            tag = st.prop;
    }
#endif
    if (trigger)
        st.census_due = now + 1500, st.due_why = why;
    if (tag.empty() && st.census_due && now >= st.census_due && now - st.census_ms >= 3000 &&
        out.player_ok)
        tag = "auto:" + st.due_why;
    if (tag.empty() && !st.census_no && out.player_ok && out.free)
        tag = "full:first";
    if (tag.empty())
        return;
    st.census_due = 0;
    const uint64_t c0 = NowMs();
    const uint64_t hlo = g.HeapBegin(), hhi = g.HeapEnd();
    if (!hlo || hhi <= hlo) {
        Log(g, "census " + tag + ": no heap range");
        st.census_ms = c0;
        ++st.census_no;
        return;
    }
    constexpr size_t Chunk = 1 << 20, Sub = 1 << 14, Over = 0x80;
    std::vector<uint64_t> buf(Chunk / 8);
    std::vector<uint64_t> cands;
    const auto scan = [&](uint64_t a, size_t n, size_t step) {
        const size_t words = n / 8;
        for (size_t i = 0; i + 9 <= words && i * 8 < step; ++i) {
            const uint32_t count = static_cast<uint32_t>(buf[i + 7]);
            if (count - 1 >= 600 || !HeapPtr(buf[i + 8]))
                continue;
            const int32_t cur = static_cast<int32_t>(buf[i + 1]),
                          prev = static_cast<int32_t>(buf[i + 2]);
            if (cur < -1 || cur >= int32_t(count) || prev < -1 || prev >= int32_t(count))
                continue;
            if (cands.size() < 400000)
                cands.push_back(a + i * 8);
        }
    };
    for (uint64_t a = hlo & ~uint64_t{7}; a < hhi; a += Chunk - Over) {
        const size_t n = static_cast<size_t>(std::min<uint64_t>(Chunk, hhi - a)) & ~size_t{7};
        const size_t step = a + n >= hhi ? n : Chunk - Over;
        if (g.Read(a, buf.data(), n)) {
            scan(a, n, step);
            continue;
        }
        for (uint64_t s = a; s < a + step; s += Sub - Over) {
            const size_t m = static_cast<size_t>(std::min<uint64_t>(Sub, a + n - s)) & ~size_t{7};
            if (m >= 0x48 && g.Read(s, buf.data(), m))
                scan(s, m, std::min<uint64_t>(Sub - Over, a + step - s));
        }
    }
    const uint64_t c1 = NowMs();
    std::map<uint64_t, Machine> found;
    for (const uint64_t at : cands) {
        Machine m;
        if (found.size() >= 6000 || !MachineAt(g, st, at, m))
            continue;
        m.table = TableOf(g, st, m.names, m.count);
        const auto old = st.census.find(at);
        m.owner = old != st.census.end() && old->second.names == m.names ? old->second.owner
                                                                          : OwnerOf(g, at);
        found[at] = m;
    }
    ++st.census_no;
    st.census_ms = NowMs();
    char head[200];
    std::snprintf(head, sizeof head, "census #%d %s: %zu machines (%zu candidates, scan %llu ms, %llu ms) ",
                  st.census_no, tag.c_str(), found.size(), cands.size(),
                  static_cast<unsigned long long>(c1 - c0),
                  static_cast<unsigned long long>(st.census_ms - c0));
    Log(g, head + ctx);
    const bool full = st.census_no == 1 || tag.rfind("full", 0) == 0;
    std::vector<std::string> added, gone, changed, all;
    for (const auto& [at, m] : found) {
        if (full)
            all.push_back(Short(st, m));
        const auto o = st.census.find(at);
        if (o == st.census.end() || o->second.names != m.names)
            added.push_back(Short(st, m));
        else if (o->second.cur != m.cur)
            changed.push_back(Hex(at & 0xffffffffffull) + ":" + m.owner + "/T" +
                              std::to_string(m.table) + "=" + StateText(st, o->second, o->second.cur) +
                              ">" + StateText(st, m, m.cur));
    }
    for (const auto& [at, m] : st.census)
        if (const auto f = found.find(at); f == found.end() || f->second.names != m.names)
            gone.push_back(Short(st, m));
    const std::string n = "#" + std::to_string(st.census_no);
    if (full)
        LogList(g, "census " + n + " all:", all);
    if (st.census_no > 1) {
        LogList(g, "census " + n + " new:", added);
        LogList(g, "census " + n + " gone:", gone);
        LogList(g, "census " + n + " changed:", changed);
    }
    st.census = std::move(found);
    st.watch.clear();
    for (const auto& [at, m] : st.census)
        st.watch.push_back(m);

    // the pocket menu's bytes against the last census (a mode field for storage / wardrobe?)
    uint64_t menu = 0, vt = 0;
    if (root && g.Get(root + 0x88, menu) && HeapPtr(menu) && g.Get(menu, vt) &&
        vt == roots.pocket_vt) {
        std::vector<uint8_t> now_bytes(0x800 + 0x300);
        if (g.Read(menu, now_bytes.data(), 0x800) &&
            g.Read(menu + 0x1c400, now_bytes.data() + 0x800, 0x300)) {
            if (st.pocket.size() == now_bytes.size()) {
                std::vector<std::string> d;
                for (size_t i = 0; i < now_bytes.size() && d.size() < 80; i += 4) {
                    uint32_t a, b;
                    std::memcpy(&a, st.pocket.data() + i, 4);
                    std::memcpy(&b, now_bytes.data() + i, 4);
                    if (a != b)
                        d.push_back("+" + Hex(i < 0x800 ? i : 0x1c400 + (i - 0x800)) + ":" + Hex(a) +
                                    ">" + Hex(b));
                }
                LogList(g, "pocket diff " + n + ":", d);
            }
            st.pocket = std::move(now_bytes);
        }
    }
}

} // namespace acnh::live
#endif
