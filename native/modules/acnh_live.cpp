// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_live.h"
#include "acnh_live_save.h"
#include "acnh_ui_theme.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <string_view>
#include <tuple>
#include <vector>

#include "acnh_bag.h"
#include "acnh_config.h"
#include "acnh_home_island.h"
#include "acnh_lab.h"
#include "acnh_lang.h"
#include "acnh_nav.h"
#include "acnh_photo_keep.h"
#include "acnh_pins.h"
#include "acnh_publish.h"
#include "acnh_talk.h"
#include "acnh_types.h"
#include "core/mods/modules/dsmod_module_sdk.h"

namespace acnh::live {
namespace {

using Pin = CodePin; // WHY: the generated .inc names the type Pin
#include "acnh_live_pins.inc"

const Pin* const AllPins[] = {
    &PinSaveMgr,        &PinSaveSlotData, &PinSaveSlotTree, &PinGetPersonal,   &PinLocalPlayerNo,
    &PinClock,          &PinLang,         &PinLangTable,    &PinPlayerPos,     &PinDeviceSeq,
    &PinSmNames,        &PinSmChange,     &PinActorList,    &PinActorListComp, &PinPlayerActorName, &PinNpcActorName,
    &PinPlayerSm,       &PinCameraComp,   &PinCameraSm,     &PinAppTable,      &PinAppOrder,
    &PinAppInstalled,   &PinFlagRead,     &PinAppFrame,     &PinPhoneRoot,     &PinPhoneSeqSlot,
    &PinPhoneSeqVt,     &PinPhoneCursor,  &PinPhoneList,    &PinResOrderCall,  &PinResOrderKey,
    &PinDateToCalendar, &PinBookLoad,     &PinBookCell,     &PinVisitorCall,   &PinTodayVisitor,
    &PinVisitorGst,     &PinVisitorLabel, &PinPocketSlot,   &PinPocketVt,      &PinPocketCursor,
    &PinCaseTable, &PinStageName, &PinTourId};

void AddDiag(std::string& diag, std::string_view what) {
    if (diag.size() > 400)
        return;
    if (!diag.empty())
        diag += ';';
    diag += what;
}

bool IsHeapPtr(uint64_t p) {
    return p >= 0x1000 && p < (uint64_t{1} << 39) && (p & 7) == 0;
}

std::u16string Utf16(const uint8_t* p, size_t units) {
    std::u16string s;
    for (size_t i = 0; i < units; ++i) {
        const char16_t c = static_cast<char16_t>(p[i * 2] | p[i * 2 + 1] << 8);
        if (c == 0)
            break;
        s += c;
    }
    return s;
}

enum Domain : uint32_t {
    DSave = 1,
    DClock = 2,
    DLang = 4,
    DPos = 8,
    DPhone = 16,
    DPlayer = 32,
    DCamera = 64,
    DApps = 128,
    DOrder = 256,
    DVisitor = 512,
    DPocketUi = 1024,
    DText = 2048,
    DTour = 4096
};
uint32_t PinDomains(const Pin* p) {
    if (p == &PinSaveMgr || p == &PinSaveSlotData || p == &PinSaveSlotTree || p == &PinGetPersonal)
        return DSave;
    if (p == &PinLocalPlayerNo)
        return DSave | DPos;
    if (p == &PinClock)
        return DClock;
    if (p == &PinLang || p == &PinLangTable)
        return DLang;
    if (p == &PinPlayerPos || p == &PinStageName)
        return DPos;
    if (p == &PinDeviceSeq)
        return DPhone;
    if (p == &PinSmNames || p == &PinSmChange)
        return DPhone | DPlayer | DCamera;
    if (p == &PinAppTable || p == &PinAppOrder || p == &PinAppInstalled || p == &PinFlagRead ||
        p == &PinAppFrame || p == &PinPhoneRoot || p == &PinPhoneSeqSlot || p == &PinPhoneSeqVt ||
        p == &PinPhoneCursor || p == &PinPhoneList)
        return DApps;
    if (p == &PinCameraComp || p == &PinCameraSm)
        return DCamera;
    if (p == &PinResOrderCall || p == &PinResOrderKey || p == &PinDateToCalendar ||
        p == &PinBookLoad || p == &PinBookCell)
        return DOrder;
    if (p == &PinVisitorCall || p == &PinTodayVisitor || p == &PinVisitorGst ||
        p == &PinVisitorLabel)
        return DVisitor;
    if (p == &PinPocketSlot || p == &PinPocketVt || p == &PinPocketCursor)
        return DPocketUi;
    if (p == &PinCaseTable)
        return DText;
    if (p == &PinTourId)
        return DTour;
    return DPlayer | DCamera;
}

}

std::atomic<int64_t> now_offset_ms{0}, now_held_ms{0};

uint64_t NowMs() {
#if EDEN_ACNH_LAB
    if (const int64_t held = now_held_ms.load(std::memory_order_relaxed))
        return static_cast<uint64_t>(held + now_offset_ms.load(std::memory_order_relaxed));
#endif
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                     std::chrono::steady_clock::now().time_since_epoch())
                                     .count()
#if EDEN_ACNH_LAB
                                 + now_offset_ms.load(std::memory_order_relaxed)
#endif
    );
}

double NowMsFine() {
#if EDEN_ACNH_LAB
    if (now_held_ms.load(std::memory_order_relaxed) || now_offset_ms.load(std::memory_order_relaxed))
        return static_cast<double>(NowMs());
#endif
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool Guest::Read(uint64_t at, void* out, size_t n) const {
    // WHY: read_memory checks the range itself (is_mapped first, MODULE_GUIDE 1.3)
    if (!at || !n || at > std::numeric_limits<uint64_t>::max() - n || !host.read_memory)
        return false;
    return host.read_memory(host.userdata, at, out, n) != 0;
}

bool DecodeEncryptedInt(const uint8_t* p, int64_t& value) {
    uint32_t enc;
    uint16_t adjust;
    std::memcpy(&enc, p, 4);
    std::memcpy(&adjust, p + 4, 2);
    const uint8_t shift = p[6], check = p[7];
    const uint8_t sum = static_cast<uint8_t>(p[0] + p[1] + p[2] + p[3] - 0x2D);
    if (sum != check)
        return false;
    const unsigned r = (shift + 3u) & 31u;
    const uint32_t v = r ? (enc >> r) | (enc << (32 - r)) : enc;
    value = static_cast<uint32_t>(v + 0x80E32B11u - adjust);
    return true;
}

int Weekday(int y, int m, int d) {
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 1 || m > 12)
        return 0;
    if (m < 3)
        y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

bool Reader::CheckPins(const Guest& g, std::string& diag) {
    dead_domains = 0;
    dead_pins.clear();
    pins_read = true;
    for (const Pin* p : AllPins) {
        const PinState pin = ReadPin(g, *p);
        pins_read = pins_read && pin != PinState::Unread;
        if (pin != PinState::Same) {
            dead_domains |= PinDomains(p);
            if (dead_pins.size() < 200)
                dead_pins += std::string{dead_pins.empty() ? "" : ","} + p->name;
            AddDiag(diag, std::string{"pin "} + p->name);
        }
    }
    return dead_domains == 0;
}

bool Reader::Resolve(const Guest& g, std::string& diag) {
    resolved = false;
    roots = {};
    main_base = g.host.main_base;
    main_size = g.host.main_size;
    if (!main_base || !main_size) {
        AddDiag(diag, "no main image");
        return false;
    }
    CheckPins(g, diag);
    const uint64_t b = main_base;
    auto at = [&](const Pin& p, size_t a, size_t o) { return PinData(g, p, a, o); };
    roots.save_mgr = at(PinSaveMgr, 0, 1);
    roots.time_mgr = at(PinClock, 0, 1);
    roots.lang = at(PinLang, 0, 1);
    roots.lang_table = at(PinLangTable, 0, 6);
    roots.pno_override = at(PinLocalPlayerNo, 0, 1);
    roots.pno_session = at(PinLocalPlayerNo, 5, 6);
    roots.pno_local = at(PinLocalPlayerNo, 30, 31);
    roots.pos_table = at(PinPlayerPos, 3, 5);
    roots.pos_fallback = at(PinPlayerPos, 22, 23);
    roots.pos_scene = at(PinPlayerPos, 26, 27);
    roots.stage_name = at(PinStageName, 0, 2);
    roots.tour = at(PinTourId, 0, 1);
    roots.device_mgr = at(PinDeviceSeq, 0, 1);
    roots.actor_list = at(PinActorList, 0, 1);
    roots.save_vt_slot2 = b + PinSaveSlotData.offset;
    roots.save_vt_slot7 = b + PinSaveSlotTree.offset;
    roots.player_actor_name = b + PinPlayerActorName.offset;
    roots.npc_actor_name = b + PinNpcActorName.offset;
    roots.camera_slot = b + PinCameraComp.offset;
    roots.app_table = at(PinAppTable, 0, 1);
    roots.app_order = at(PinAppOrder, 0, 1);
    roots.app_frames = at(PinAppFrame, 3, 4);
    roots.phone_root = at(PinPhoneRoot, 0, 1);
    roots.phone_seq_vt = at(PinPhoneSeqVt, 0, 1);
    roots.visitor_labels = at(PinVisitorLabel, 5, 6);
    roots.pocket_vt = at(PinPocketVt, 0, 1);
    roots.case_table = at(PinCaseTable, 4, 5);
    case_table.reset();
    roots.visitor_gst = at(PinVisitorGst, 9, 10);
    app_defs.clear();
    app_defs_sent = false;
    resolved = true;
    return true;
}

bool Reader::SaveData(const Guest& g, uint64_t& main_dat, std::string& diag) const {
    // WHY: SaveMgr: mgr = [g]; set = [mgr+0x10]; obj = (mgr+0x453 & 1) ? [set+0x130] : [set]
    uint64_t mgr = 0, set = 0, obj = 0, vt = 0, slot2 = 0, slot7 = 0, data = 0, tree = 0;
    uint8_t alt = 0;
    if (!roots.save_mgr || !g.Get(roots.save_mgr, mgr) || !IsHeapPtr(mgr) ||
        !g.Get(mgr + 0x453, alt) || !g.Get(mgr + 0x10, set) || !IsHeapPtr(set) ||
        !g.Get(set + ((alt & 1) ? 0x130 : 0), obj) || !IsHeapPtr(obj)) {
        AddDiag(diag, "save mgr");
        return false;
    }
    // WHY: the save object's vtable slots 2 and 7 are the pinned accessors
    if (!g.Get(obj, vt) || !g.InMain(vt, 0x40) || !g.Get(vt + 0x10, slot2) ||
        !g.Get(vt + 0x38, slot7) || slot2 != roots.save_vt_slot2 || slot7 != roots.save_vt_slot7) {
        AddDiag(diag, "save vtable");
        return false;
    }
    if (!g.Get(obj + 0x10, data) || !IsHeapPtr(data) || !g.Get(obj + 0x20, tree) ||
        !IsHeapPtr(tree)) {
        AddDiag(diag, "save data");
        return false;
    }
    // WHY: tree+0x70 is the Land handle {vt, base, offset} (GSaveMain.Land at 0x110); its base must be the same bytes
    uint64_t hbase = 0, hoff = 0;
    if (!g.Get(tree + 0x78, hbase) || !g.Get(tree + 0x80, hoff) || hbase != data || hoff != 0x110) {
        AddDiag(diag, "save handle");
        return false;
    }
    main_dat = data;
    save_tree = tree;
    return true;
}

bool Reader::PersonalData(const Guest& g, int player_no, uint64_t& personal, int& slot) const {
    // WHY: GetPersonal: first slot i with {id == player_no, valid == 1} at mgr+0x90+i*8, then [[mgr+0x10]+0x60+i*8]+0x10
    uint64_t mgr = 0, set = 0, obj = 0, data = 0;
    if (player_no < 0 || player_no > 7 || !roots.save_mgr || !g.Get(roots.save_mgr, mgr) ||
        !IsHeapPtr(mgr))
        return false;
    uint32_t slots[16];
    if (!g.Read(mgr + 0x90, slots, sizeof slots))
        return false;
    int found = -1;
    for (int i = 0; i < 8; ++i)
        if (slots[i * 2 + 1] == 1 && slots[i * 2] == static_cast<uint32_t>(player_no)) {
            found = i;
            break;
        }
    if (found < 0 || !g.Get(mgr + 0x10, set) || !IsHeapPtr(set) ||
        !g.Get(set + 0x60 + found * 8, obj) || !IsHeapPtr(obj) || !g.Get(obj + 0x10, data) ||
        !IsHeapPtr(data))
        return false;
    personal = data;
    slot = found;
    return true;
}

int Reader::LocalPlayerNo(const Guest& g) const {
    uint8_t v = 0xff;
    // WHY: the game takes the first of three bytes that is set, so one that is not readable must not pass the turn to the next: it names another player
    if (roots.pno_override && !g.Get(roots.pno_override, v))
        return -1;
    if (roots.pno_override && v < 8)
        return v;
    uint64_t session = 0, x = 0;
    if (roots.pno_session && !g.Get(roots.pno_session, session))
        return -1;
    if (IsHeapPtr(session) && !g.Get(session, x))
        return -1;
    if (IsHeapPtr(session) && IsHeapPtr(x)) {
        int8_t idx = -1;
        uint64_t from = roots.pno_local; // WHY: the pin's GOT slot holds this same byte's address
        if (!g.Get(x + 0x473, idx))
            return -1;
        if (idx != -1) {
            const uint64_t ent =
                x + 0x48 + (static_cast<uint8_t>(idx) < 8 ? uint64_t(uint8_t(idx)) << 7 : 0);
            uint32_t flags = 0;
            if (!g.Get(ent, flags))
                return -1;
            if (flags & 8)
                from = x + 0x471;
        }
        if (from && !g.Get(from, v))
            return -1;
        if (from && v < 8)
            return v;
    }
    if (roots.pno_local && g.Get(roots.pno_local, v) && v < 8)
        return v;
    return -1;
}

bool Reader::ReadClock(const Guest& g, LiveSnapshot& out) const {
    uint64_t tm = 0, a = 0, b2 = 0;
    if (!roots.time_mgr || !g.Get(roots.time_mgr, tm) || !IsHeapPtr(tm) || !g.Get(tm + 0x4060, a) ||
        !g.Get(tm + 0x4060, b2) || a != b2)
        return false;
    const int y = static_cast<int>(a & 0xffff), mo = (a >> 16) & 0xff, d = (a >> 24) & 0xff,
              h = (a >> 32) & 0xff, mi = (a >> 40) & 0xff, s = (a >> 48) & 0xff;
    if (y < 2000 || y > 2100 || mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || s > 60)
        return false;
    out.y = y, out.mo = mo, out.d = d, out.h = h, out.mi = mi, out.s = s;
    out.wday = Weekday(y, mo, d);
    return true;
}

// WHY: TodayVisitor (0x27d6b0c): VisitorNpc s32[7] at the handle [save tree]+0x70+0x1bf240 (VisitorCall 0x24aa650); day = TimeMgr+0x4068 when its year is set, else the clock date with hours 0-4 in the previous day; index = weekday (0 Sunday); online nobody; values >= 12 are 0; labels VisitorLabel 0x24aa7cc, "gstA" for 4 (0x24aa698)
void Reader::ReadVisitor(const Guest& g, LiveSnapshot& out) const {
    out.visitor_ok = false;
    out.visitor_today = -1;
    out.visitor_wday = -1;
    out.visitor_label.clear();
    if ((dead_domains & (DVisitor | DClock | DSave)) || !save_tree || !roots.time_mgr)
        return;
    uint64_t hb = 0, ho = 0, main_dat = 0;
    if (!g.Get(save_tree + 0x70 + 0x1bf240, hb) || !g.Get(save_tree + 0x70 + 0x1bf248, ho))
        return;
    // WHY: the game's handle is {offset, base} or {base, offset} (the code adds both)
    main_dat = IsHeapPtr(hb) ? hb : ho;
    const uint64_t arr = hb + ho;
    if (arr != main_dat + M::VisitorNpc)
        return;
    std::array<int32_t, 7> a{};
    if (!g.Read(arr, a.data(), sizeof a))
        return;
    uint64_t tm = 0, cal = 0, over = 0;
    if (!g.Get(roots.time_mgr, tm) || !IsHeapPtr(tm) || !g.Get(tm + 0x4060, cal) ||
        !g.Get(tm + 0x4068, over))
        return;
    int y, m, d;
    if (over & 0xffff) {
        y = static_cast<int>(over & 0xffff), m = (over >> 16) & 0xff, d = (over >> 24) & 0xff;
    } else {
        y = static_cast<int>(cal & 0xffff), m = (cal >> 16) & 0xff, d = (cal >> 24) & 0xff;
        const int h = static_cast<int8_t>((cal >> 32) & 0xff);
        if (h <= 4) { // WHY: the game's day: ToPosixTimeFromUtc - 86400 -> ToCalendarTimeInUtc
            static constexpr int Mdays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
            if (--d < 1) {
                if (--m < 1)
                    m = 12, --y;
                const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
                d = m >= 1 && m <= 12 ? Mdays[m - 1] + (m == 2 && leap) : 1;
            }
        }
    }
    if (y < 2000 || y > 2100 || m < 1 || m > 12 || d < 1 || d > 31)
        return;
    const int wday = Weekday(y, m, d);
    uint64_t session = 0, sx = 0;
    uint32_t mode = 0;
    const bool online = roots.pno_session && g.Get(roots.pno_session, session) &&
                        IsHeapPtr(session) && g.Get(session + 0x28, sx) && sx &&
                        g.Get(session + 0x80, mode) && mode == 1;
    const uint32_t raw = static_cast<uint32_t>(a[wday < 7 ? wday : 0]);
    const int v = online ? 0 : (raw < 12 ? static_cast<int>(raw) : 0);
    std::string label;
    if (v == 4) {
        char buf[8] = {};
        if (!roots.visitor_gst || !g.Read(roots.visitor_gst, buf, 5) || buf[4] != 0)
            return;
        label = buf;
    } else if (v > 0) {
        uint64_t table = 0, str = 0;
        char buf[9] = {};
        if (!roots.visitor_labels || !g.Get(roots.visitor_labels, table) ||
            !g.InMain(table, 0x38 + 12 * 8) || !g.Get(table + 0x38 + uint64_t(v) * 8, str) ||
            !g.InMain(str, 8) || !g.Read(str, buf, 8))
            return;
        label.assign(buf, strnlen(buf, 8));
        if (label.empty() || label.size() > 6)
            return;
    }
    out.visitor_today = v;
    out.visitor_wday = wday;
    out.visitor_label = std::move(label);
    out.visitor_ok = true;
}

// WHY: pocket menu = [UI root]+0x88 (PocketSlot 0x32874e8, vtable PocketVt); PocketCursor 0x3087b60 stores the focused slot 0..39 at menu+0x1c515, 0xff none; the object outlives the menu with its last slot, so it is read only while the camera is cItemMenu
void Reader::ReadPocketCursor(const Guest& g, LiveSnapshot& out) const {
    out.bag_cursor = -1;
    out.worn_open = false;
    if ((dead_domains & (DPocketUi | DApps)) || !out.bag_open || !roots.phone_root ||
        !roots.pocket_vt)
        return;
    uint64_t root = 0, menu = 0, vt = 0;
    uint8_t cur = 0xff;
    if (!g.Get(roots.phone_root, root) || !IsHeapPtr(root) || !g.Get(root + 0x88, menu) ||
        !IsHeapPtr(menu) || !g.Get(menu, vt) || vt != roots.pocket_vt)
        return;
    if (g.Get(menu + 0x1c515, cur) && cur < 40)
        out.bag_cursor = cur;
    // WHY: worn-1220 logcat: the pocket menu's own state machine (menu+0x1a8, names cInit .. cInsectCheckWin) is cLookPlayerInfo exactly while the worn panel ("Remove what?") is open; its cursor was not found in the menu, so the panel gets no cursor
    StateName sm;
    out.worn_open = StateOf(g, menu + 0x1a8, sm) && sm.name == "cLookPlayerInfo";
}

bool Reader::ReadLanguage(const Guest& g, LiveSnapshot& out) const {
    uint64_t obj = 0, table = 0, folder = 0;
    uint32_t idx = 0;
    if (!roots.lang || !g.Get(roots.lang, obj) || !IsHeapPtr(obj) || !g.Get(obj, idx) || idx > 15 ||
        !roots.lang_table || !g.Get(roots.lang_table, table) || !g.InMain(table, 0x60 + 16 * 8) ||
        !g.Get(table + 0x60 + idx * 8, folder) || !g.InMain(folder, 6))
        return false;
    char name[6] = {};
    if (!g.Read(folder, name, 5) || name[4] != 0)
        return false;
    for (int i = 0; i < 4; ++i)
        if (!((name[i] >= 'A' && name[i] <= 'Z') || (name[i] >= 'a' && name[i] <= 'z')))
            return false;
    out.lang_folder.assign(name, 4);
    return true;
}

bool Reader::ReadPosition(const Guest& g, int no, LiveSnapshot& out) const {
    if (no < 0 || no > 7 || !roots.pos_scene)
        return false;
    uint64_t table = 0, rec = 0;
    if (roots.pos_table && g.Get(roots.pos_table, table) && IsHeapPtr(table)) {
        uint32_t flip = 0;
        if (!g.Get(table + 0xd68 + no * 4, flip))
            return false;
        rec = table + no * 0xd0 + (flip & 1) * 0x68 + 0x6e8;
    } else if (roots.pos_fallback) {
        rec = roots.pos_fallback;
    } else {
        return false;
    }
    uint8_t buf[0x68], again[0x68];
    uint16_t scene = 0;
    if (!g.Get(roots.pos_scene, scene))
        return false;
    out.scene_id = scene;
    if (!g.Read(rec, buf, sizeof buf) || !buf[0x64] ||
        (buf[0] | buf[1] << 8) != scene || !g.Read(rec, again, sizeof again) ||
        std::memcmp(buf + 0xc, again + 0xc, 12) != 0)
        return false;
    float p[3];
    std::memcpy(p, buf + 0xc, sizeof p);
    for (const float v : p)
        if (!(v > -1000.f && v < 3000.f))
            return false;
    out.px = p[0], out.py = p[1], out.pz = p[2];
    return true;
}

bool Reader::StateOf(const Guest& g, uint64_t sm, StateName& out) const {
    // WHY: state machine: +8 current id, +0x38 name count, +0x40 names (16-byte SafeString, +8 C string in main's rodata)
    int32_t cur = -1;
    uint32_t count = 0;
    uint64_t names = 0, str = 0;
    if (!g.Get(sm + 8, cur) || !g.Get(sm + 0x38, count) || !g.Get(sm + 0x40, names) || count == 0 ||
        count > 1024 || !IsHeapPtr(names))
        return false;
    out.id = cur;
    out.name.clear();
    if (cur < 0)
        return true;
    if (static_cast<uint32_t>(cur) >= count || !g.Get(names + cur * 16 + 8, str) ||
        !g.InMain(str, 1))
        return false;
    char buf[48] = {};
    if (!g.Read(str, buf, sizeof buf - 1))
        return false;
    out.name.assign(buf, strnlen(buf, sizeof buf - 1));
    int32_t again = -2;
    return g.Get(sm + 8, again) && again == cur;
}

uint64_t Reader::FindPlayerActor(const Guest& g, std::string& why, bool& gone) const {
    // WHY: ActorList: mgr = [g]; head [mgr+0x10], count [mgr+0x20], node offset [mgr+0x24]; an entry is comp+0x290 of a component whose owner actor is at comp+0x48; the player's class name accessor (vtable slot 2) is the pinned PlayerActor one
    uint64_t mgr = 0, node = 0;
    int32_t count = 0, nodeoff = 0;
    if (!roots.actor_list || !g.Get(roots.actor_list, mgr) || !IsHeapPtr(mgr) ||
        !g.Get(mgr + 0x10, node) || !g.Get(mgr + 0x20, count) || !g.Get(mgr + 0x24, nodeoff) ||
        count < 0 || count > 512 || nodeoff < 0 || nodeoff > 0x1000) {
        why = "actor list";
        return 0;
    }
    const uint64_t want_vt = PinData(g, PinActorListComp, 0, 1);
    uint64_t found = 0;
    int players = 0, entries = 0;
    for (int k = 0; k <= count && IsHeapPtr(node); ++k) {
        const uint64_t obj = node - nodeoff, comp = obj - 0x290;
        uint64_t vt = 0, back = 0, actor = 0, avt = 0, name_fn = 0, next = 0;
        if (g.Get(comp, vt) && vt == want_vt) {
            ++entries;
            if (g.Get(comp + 0x278, back) && back == obj && g.Get(comp + 0x48, actor) &&
                IsHeapPtr(actor) && g.Get(actor, avt) && g.InMain(avt, 0x18) &&
                g.Get(avt + 0x10, name_fn) && name_fn == roots.player_actor_name) {
                ++players;
                found = actor;
            }
        }
        if (!g.Get(node, next))
            break;
        node = next;
    }
    if (players != 1) {
        // WHY: a complete walk without a PlayerActor is a real game state (the title island, Isabelle's morning announcement); the list is push-front {next, prev}, circular through mgr+0x10
        const uint64_t end = mgr + 0x10;
        uint64_t n = 0;
        bool whole = entries == count && g.Get(end, n);
        for (int k = 0; whole && k < count; ++k)
            whole = g.Get(n, n);
        whole = whole && (n == 0 || n == end);
        gone = whole && !players;
        why = players ? "several players" : (whole ? "no player in this scene" : "no player actor");
        return 0;
    }
    return found;
}

uint64_t Reader::FindCamera(const Guest& g, uint64_t actor) const {
    // WHY: components ring: node at comp+0x38 {next, prev}, owner comp+0x48; from [actor+0x70], the camera component's vtable slot 11 is the pinned CameraComp accessor; camera = [comp+0x298]
    uint64_t c0 = 0;
    if (!g.Get(actor + 0x70, c0) || !IsHeapPtr(c0))
        return 0;
    const uint64_t start = c0 + 0x38;
    uint64_t n = start;
    for (int k = 0; k < 96; ++k) {
        uint64_t next = 0;
        if (!g.Get(n, next) || !IsHeapPtr(next) || next == start)
            return 0;
        n = next;
        const uint64_t comp = n - 0x38;
        uint64_t owner = 0, vt = 0, fn = 0, cam = 0;
        if (!g.Get(n + 0x10, owner) || owner != actor)
            continue;
        if (g.Get(comp, vt) && g.InMain(vt, 0x60) && g.Get(vt + 0x58, fn) &&
            fn == roots.camera_slot && g.Get(comp + 0x298, cam) && IsHeapPtr(cam))
            return cam;
    }
    return 0;
}

std::string Reader::FindTalkPartner(const Guest& g, uint64_t player, std::string_view keep, std::string* nearest,
                                    std::string* probe) const {
    // WHY: no pointer links the talking player and the NPC: the partner is the visible NpcActor in a talk state, else the nearest visible one; world position 3 floats at +0x160, NpcActor label inline at +0x3f4; Orville across his counter is 20.4
    constexpr float TalkReach = 40.f;
    float pp[3] = {};
    uint64_t mgr = 0, node = 0;
    int32_t count = 0, nodeoff = 0;
    if (!roots.npc_actor_name || !g.Read(player + 0x160, pp, sizeof pp) || !roots.actor_list ||
        !g.Get(roots.actor_list, mgr) || !IsHeapPtr(mgr) || !g.Get(mgr + 0x10, node) ||
        !g.Get(mgr + 0x20, count) || !g.Get(mgr + 0x24, nodeoff) || count < 0 || count > 512 ||
        nodeoff < 0 || nodeoff > 0x1000)
        return {};
    // WHY: +0x160 is where the actor was placed, not where it is now; the player's live position is the position record
    if (live_ok)
        pp[0] = live_xz[0], pp[2] = live_xz[1];
    // WHY: a villager's live position is 3 floats at *(npc + 0x108) + 0x16c; +0x160 is the walk's goal
    const auto live_pos = [&](uint64_t npc, float (&q)[3]) {
        uint64_t p = 0;
        if (g.Get(npc + 0x108, p) && IsHeapPtr(p) && g.Read(p + 0x16c, q, sizeof q) &&
            q[0] > -1000.f && q[0] < 3000.f && q[2] > -1000.f && q[2] < 3000.f)
            return true;
        return g.Read(npc + 0x160, q, sizeof q);
    };
    const uint64_t want_vt = PinData(g, PinActorListComp, 0, 1);
    std::vector<std::pair<float, std::string>> seen;
    std::string best, talk;
    float best_d = TalkReach;
    std::vector<TalkCand> cands;
    std::vector<std::string> labs;
    for (int k = 0; k <= count && IsHeapPtr(node); ++k) {
        const uint64_t obj = node - nodeoff, comp = obj - 0x290;
        uint64_t vt = 0, back = 0, npc = 0, avt = 0, name_fn = 0, holder = 0, next = 0;
        StateName sm;
        float q[3] = {};
        char lab[9] = {};
        if (g.Get(comp, vt) && vt == want_vt && g.Get(comp + 0x278, back) && back == obj &&
            g.Get(comp + 0x48, npc) && IsHeapPtr(npc) && g.Get(npc, avt) &&
            g.InMain(avt, 0x18) && g.Get(avt + 0x10, name_fn) &&
            name_fn == roots.npc_actor_name && g.Get(npc + 0x70, holder) && IsHeapPtr(holder) &&
            StateOf(g, holder + 0x278, sm) && sm.name != "cInvisible" &&
            live_pos(npc, q) && g.Read(npc + 0x3f4, lab, 8)) {
            const float dx = q[0] - pp[0], dz = q[2] - pp[2];
            const float d = std::sqrt(dx * dx + dz * dz);
            const size_t n = strnlen(lab, 8);
            const bool word = n >= 3 && n < 8 && std::all_of(lab, lab + n, [](char c) {
                                  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                         (c >= '0' && c <= '9');
                              });
            // WHY: NPCs stay in cReaction for the whole talk (Mabel at her stall, villagers), and cConversationTalk, cGreetTalk and the like are the AI's talk states
            const bool talky = sm.name == "cReaction" || sm.name.find("Talk") != std::string::npos ||
                               sm.name.find("Conversation") != std::string::npos;
            if (word && talky && d < 60.f && cands.size() < 16) {
                labs.emplace_back(lab, n);
                cands.push_back({{}, d, true, sm.name == "cReaction"});
            }
            if (word && d < best_d) {
                best_d = d;
                best.assign(lab, n);
            }
            if (probe && d < 120.f) {
                char buf[96];
                std::snprintf(buf, sizeof buf, "%s d=%.1f ok st=%s", word ? std::string(lab, n).c_str() : "?",
                              d, sm.name.c_str());
                seen.emplace_back(d, buf);
            }
        }
        else if (probe && vt == want_vt && back == obj && IsHeapPtr(npc) &&
                 live_pos(npc, q)) {
            const float dx = q[0] - pp[0], dz = q[2] - pp[2];
            const float d = std::sqrt(dx * dx + dz * dz);
            if (d < 120.f) {
                char l2[9] = {};
                g.Read(npc + 0x3f4, l2, 8);
                for (char& c : l2)
                    if (c && (c < 0x21 || c > 0x7e))
                        c = '?';
                StateName s2;
                const bool st = g.Get(npc + 0x70, holder) && IsHeapPtr(holder) &&
                                StateOf(g, holder + 0x278, s2);
                char buf[96];
                std::snprintf(buf, sizeof buf, "%s d=%.1f fn=%s st=%s", l2, d,
                              name_fn == roots.npc_actor_name ? "y" : "n",
                              st ? s2.name.c_str() : "?");
                seen.emplace_back(d, buf);
            }
        }
        if (!g.Get(node, next))
            break;
        node = next;
    }
    for (size_t i = 0; i < cands.size(); ++i)
        cands[i].label = labs[i];
    if (const int pk = PickTalkPartner(cands.data(), cands.size(), keep); pk >= 0)
        talk = labs[static_cast<size_t>(pk)];
    if (probe) {
        std::sort(seen.begin(), seen.end());
        probe->clear();
        for (size_t i = 0; i < seen.size() && i < 5; ++i)
            *probe += (i ? "; " : "") + seen[i].second;
        if (!talk.empty())
            *probe = "talk " + talk + (probe->empty() ? "" : "; ") + *probe;
        else if (!best.empty())
            *probe = "best " + best + " d=" + std::to_string(best_d) + (probe->empty() ? "" : "; ") + *probe;
    }
    if (nearest)
        *nearest = best;
    return talk;
}

void Reader::ReadVillagers(const Guest& g, LiveSnapshot& out) const {
    // WHY: the villager object is rebuilt with the scene, so positions are read fresh every sample
    out.villagers.clear();
    uint64_t mgr = 0, node = 0;
    int32_t count = 0, nodeoff = 0;
    if (!roots.npc_actor_name || !roots.actor_list || !g.Get(roots.actor_list, mgr) ||
        !IsHeapPtr(mgr) || !g.Get(mgr + 0x10, node) || !g.Get(mgr + 0x20, count) ||
        !g.Get(mgr + 0x24, nodeoff) || count < 0 || count > 512 || nodeoff < 0 || nodeoff > 0x1000)
        return;
    const uint64_t want_vt = PinData(g, PinActorListComp, 0, 1);
    out.villagers_ok = want_vt != 0;
    for (int k = 0; k <= count && IsHeapPtr(node) && out.villagers.size() < 24; ++k) {
        const uint64_t obj = node - nodeoff, comp = obj - 0x290;
        uint64_t vt = 0, back = 0, npc = 0, avt = 0, name_fn = 0, holder = 0, next = 0, p = 0;
        StateName sm;
        float q[3] = {};
        char lab[9] = {};
        if (g.Get(comp, vt) && vt == want_vt && g.Get(comp + 0x278, back) && back == obj &&
            g.Get(comp + 0x48, npc) && IsHeapPtr(npc) && g.Get(npc, avt) && g.InMain(avt, 0x18) &&
            g.Get(avt + 0x10, name_fn) && name_fn == roots.npc_actor_name &&
            g.Get(npc + 0x70, holder) && IsHeapPtr(holder) && StateOf(g, holder + 0x278, sm) &&
            sm.name != "cInvisible" && g.Get(npc + 0x108, p) && IsHeapPtr(p) &&
            g.Read(p + 0x16c, q, sizeof q) && q[0] > -1000.f && q[0] < 3000.f && q[2] > -1000.f &&
            q[2] < 3000.f && g.Read(npc + 0x3f4, lab, 8)) {
            const size_t n = strnlen(lab, 8);
            const bool word = n >= 3 && n < 8 && std::all_of(lab, lab + n, [](char c) {
                                  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                         (c >= '0' && c <= '9');
                              });
            if (word) {
                LiveSnapshot::Villager v;
                std::memcpy(v.label, lab, n);
                v.x = q[0], v.z = q[2];
                out.villagers.push_back(v);
            }
        }
        if (!g.Get(node, next)) {
            out.villagers_ok = false;
            break;
        }
        node = next;
    }
    if (out.villagers.size() >= 24)
        out.villagers_ok = false;
    uint64_t sig = out.villagers.size() + 1;
    for (const auto& v : out.villagers)
        sig = sig * 1099511628211ull + std::hash<std::string_view>{}(v.label);
    const uint64_t log_now = NowMs();
    if ((sig != villager_sig || log_now - villager_log_ms >= 5000) && g.host.log) {
        villager_sig = sig, villager_log_ms = log_now;
        std::string l = "ACNH villagers: " + std::to_string(out.villagers.size()) + " of " +
                        std::to_string(count) + " actors:";
        for (const auto& v : out.villagers) {
            char b[48];
            std::snprintf(b, sizeof b, " %s(%.0f,%.0f)", v.label, v.x, v.z);
            l += b;
        }
        g.host.log(g.host.userdata, EDEN_DSMOD_LOG_INFO, l.c_str());
    }
}

#if EDEN_ACNH_DIAGNOSTICS
namespace {
// WHY: a vtable's slot 2 returns the class name when it is "adrp x0; add x0, x0; ret"
std::string ClassName(const Guest& g, uint64_t vt) {
    uint64_t fn = 0;
    uint32_t w[3] = {};
    if (!g.InMain(vt, 0x18) || !g.Get(vt + 0x10, fn) || !g.InMain(fn, 12) || !g.Read(fn, w, 12) ||
        (w[0] & 0x9F00001F) != 0x90000000 || (w[1] & 0xFFC003FF) != 0x91000000 ||
        w[2] != 0xd65f03c0)
        return "?";
    const int64_t imm = ((int64_t(((w[0] >> 5) & 0x7FFFF) << 2 | ((w[0] >> 29) & 3)) << 43) >> 43)
                        << 12;
    const uint64_t at = (fn & ~uint64_t{0xFFF}) + imm + ((w[1] >> 10) & 0xFFF);
    char buf[48] = {};
    if (!g.Read(at, buf, sizeof buf - 1))
        return "?";
    return std::string(buf, strnlen(buf, sizeof buf - 1));
}

std::string Printable(const char* p, size_t n) {
    std::string s(p, strnlen(p, n));
    for (char& c : s)
        if (c < 0x21 || c > 0x7e)
            c = '?';
    return s;
}

void ScanRange(const Guest& g, uint64_t lo, uint64_t hi, const std::vector<uint64_t>& want,
               std::vector<std::pair<uint64_t, size_t>>& hits, size_t cap) {
    constexpr size_t Chunk = 1 << 20, Sub = 1 << 14;
    std::vector<uint64_t> buf(Chunk / 8);
    const auto scan = [&](uint64_t at, size_t n) {
        for (size_t i = 0; i < n / 8 && hits.size() < cap; ++i)
            for (size_t k = 0; k < want.size(); ++k)
                if (buf[i] == want[k])
                    hits.emplace_back(at + i * 8, k);
    };
    for (uint64_t a = lo & ~uint64_t{7}; a < hi && hits.size() < cap; a += Chunk) {
        const size_t n = static_cast<size_t>(std::min<uint64_t>(Chunk, hi - a)) & ~size_t{7};
        if (g.Read(a, buf.data(), n)) {
            scan(a, n);
            continue;
        }
        for (uint64_t s = a; s < a + n && hits.size() < cap; s += Sub) {
            const size_t m = static_cast<size_t>(std::min<uint64_t>(Sub, a + n - s));
            if (g.Read(s, buf.data(), m))
                scan(s, m);
        }
    }
}
}

void Reader::TalkScan(const Guest& g, uint64_t player, const char* why) const {
    if (!g.host.log)
        return;
    const auto log = [&](const std::string& s) {
        g.host.log(g.host.userdata, EDEN_DSMOD_LOG_INFO, ("ACNH talkscan: " + s).c_str());
    };
    const auto t0 = std::chrono::steady_clock::now();
    float pp[3] = {};
    g.Read(player + 0x160, pp, sizeof pp);
    const float placed[2] = {pp[0], pp[2]};
    if (live_ok)
        pp[0] = live_xz[0], pp[2] = live_xz[1];
    const auto dist = [&](uint64_t obj) {
        float q[3] = {};
        if (!g.Read(obj + 0x160, q, sizeof q))
            return -1.f;
        const float dx = q[0] - pp[0], dz = q[2] - pp[2];
        return std::sqrt(dx * dx + dz * dz);
    };
    const auto state = [&](uint64_t obj) {
        uint64_t holder = 0;
        StateName s;
        return g.Get(obj + 0x70, holder) && IsHeapPtr(holder) && StateOf(g, holder + 0x278, s)
                   ? s.name
                   : std::string{"?"};
    };
    const auto label = [&](uint64_t obj) {
        char l[9] = {};
        g.Read(obj + 0x3f4, l, 8);
        return Printable(l, 8);
    };
    const uint64_t b = main_base;
    char line[256];
    std::snprintf(line, sizeof line, "begin %s player 0x%llx pos %.1f %.1f %.1f (%s; placed %.1f %.1f) st %s",
                  why, (unsigned long long)player, pp[0], pp[1], pp[2], live_ok ? "live" : "no live",
                  placed[0], placed[1], state(player).c_str());
    log(line);

    uint64_t mgr = 0, node = 0;
    int32_t count = 0, nodeoff = 0;
    std::map<std::string, int> classes;
    std::vector<uint64_t> npc_vts;
    const uint64_t npc_vt = b + 0x495d200 + g.DataDelta();
    uint64_t chk = 0;
    if (g.Get(npc_vt + 0x10, chk) && chk == roots.npc_actor_name)
        npc_vts.push_back(npc_vt);
    else
        log("NpcActor vtable not at main+0x495d200");
    std::string near;
    if (roots.actor_list && g.Get(roots.actor_list, mgr) && IsHeapPtr(mgr) &&
        g.Get(mgr + 0x10, node) && g.Get(mgr + 0x20, count) && g.Get(mgr + 0x24, nodeoff)) {
        for (int k = 0; k <= count + 8 && IsHeapPtr(node); ++k) {
            const uint64_t obj = node - nodeoff, comp = obj - 0x290;
            uint64_t cvt = 0, actor = 0, avt = 0, next = 0;
            g.Get(comp, cvt);
            std::string cls = "-";
            if (g.Get(comp + 0x48, actor) && IsHeapPtr(actor) && g.Get(actor, avt) &&
                g.InMain(avt, 0x18)) {
                cls = ClassName(g, avt);
                if (cls.find("Npc") != std::string::npos &&
                    std::find(npc_vts.begin(), npc_vts.end(), avt) == npc_vts.end() &&
                    npc_vts.size() < 8)
                    npc_vts.push_back(avt);
                const float d = dist(actor);
                if (d >= 0 && d < 200 && near.size() < 1500) {
                    std::snprintf(line, sizeof line, "%s %s d=%.1f st=%s; ", cls.c_str(),
                                  label(actor).c_str(), d, state(actor).c_str());
                    near += line;
                }
            }
            std::snprintf(line, sizeof line, "%s/c%llx", cls.c_str(),
                          (unsigned long long)(g.InMain(cvt, 8) ? cvt - b : 0));
            ++classes[line];
            if (!g.Get(node, next))
                break;
            node = next;
        }
    }
    std::string hist = "list n=" + std::to_string(count) + ":";
    for (const auto& [k, v] : classes)
        hist += " " + k + "x" + std::to_string(v);
    for (size_t i = 0; i < hist.size(); i += 900)
        log(hist.substr(i, 900));
    log("near: " + (near.empty() ? std::string{"-"} : near));

    std::string vts = "npc vtables:";
    for (const uint64_t v : npc_vts) {
        std::snprintf(line, sizeof line, " %s@+0x%llx", ClassName(g, v).c_str(),
                      (unsigned long long)(v - b));
        vts += line;
    }
    log(vts);
    std::vector<std::pair<uint64_t, size_t>> hits;
    const uint64_t hlo = g.HeapBegin(), hhi = g.HeapEnd();
    ScanRange(g, hlo, hhi, npc_vts, hits, 512);
    std::vector<std::tuple<float, uint64_t, size_t>> objs;
    for (const auto& [at, k] : hits) {
        const float d = dist(at);
        objs.emplace_back(d < 0 ? 1e9f : d, at, k);
    }
    std::sort(objs.begin(), objs.end());
    std::snprintf(line, sizeof line, "npc objects %zu (heap 0x%llx..0x%llx)", objs.size(),
                  (unsigned long long)hlo, (unsigned long long)hhi);
    log(line);
    std::string list;
    for (size_t i = 0; i < objs.size() && i < 40; ++i) {
        const auto& [d, at, k] = objs[i];
        std::snprintf(line, sizeof line, "v%zu 0x%llx %s d=%.1f st=%s; ", k,
                      (unsigned long long)at, label(at).c_str(), d, state(at).c_str());
        list += line;
        if (list.size() > 800) {
            log(list);
            list.clear();
        }
    }
    if (!list.empty())
        log(list);

    std::vector<uint64_t> targets;
    for (size_t i = 0; i < objs.size() && targets.size() < 3; ++i)
        if (std::get<0>(objs[i]) < 80.f)
            targets.push_back(std::get<1>(objs[i]));
    if (!targets.empty()) {
        std::vector<std::pair<uint64_t, size_t>> refs;
        ScanRange(g, b, b + main_size, targets, refs, 64);
        ScanRange(g, hlo, hhi, targets, refs, 192);
        std::string r;
        for (const auto& [at, k] : refs) {
            // WHY: a main vtable's slot 0 points into main
            std::string owner = "?";
            for (uint64_t p = at & ~uint64_t{7}, n = 0; n < 0x800 / 8; ++n, p -= 8) {
                uint64_t v = 0, f = 0;
                if (g.Get(p, v) && g.InMain(v, 0x18) && g.Get(v, f) && g.InMain(f, 4)) {
                    std::snprintf(line, sizeof line, "%s@+0x%llx+0x%llx", ClassName(g, v).c_str(),
                                  (unsigned long long)(v - b), (unsigned long long)(at - p));
                    owner = line;
                    break;
                }
            }
            std::snprintf(line, sizeof line, "t%zu <- %s0x%llx %s; ", k,
                          g.InMain(at, 8) ? "main+" : "",
                          (unsigned long long)(g.InMain(at, 8) ? at - b : at), owner.c_str());
            r += line;
            if (r.size() > 800) {
                log("refs " + r);
                r.clear();
            }
        }
        log("refs " + (r.empty() ? std::string{"-"} : r));
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - t0)
                        .count();
    log("end " + std::to_string(ms) + " ms");
}
#endif

void Reader::ReadScene(const Guest& g, LiveSnapshot& out) {
    // WHY: NookPhone: device manager [g], sequence machine at +0x440 (the pin reads +0x448 = its +8)
    uint64_t dev = 0;
    out.phone_ok = !(dead_domains & DPhone) && roots.device_mgr && g.Get(roots.device_mgr, dev) &&
                   IsHeapPtr(dev) && StateOf(g, dev + 0x440, out.phone);
    out.player_ok = out.camera_ok = out.player_gone = false;
    out.actor_at = 0;
    const std::string was_talk = std::exchange(out.talk_label, {});
    if (!(dead_domains & DPlayer)) {
        std::string why;
        const uint64_t actor = FindPlayerActor(g, why, out.player_gone);
        out.actor_at = actor;
        uint64_t holder = 0;
        if (actor && g.Get(actor + 0x70, holder) && IsHeapPtr(holder))
            out.player_ok = StateOf(g, holder + 0x278, out.player);
        else
            AddDiag(out.diag, why.empty() ? "player sm" : why);
        if (actor && !(dead_domains & DCamera)) {
            const uint64_t cam = FindCamera(g, actor);
            out.camera_ok = cam && StateOf(g, cam + 0x408, out.camera);
        }
        live_ok = out.pos_ok, live_xz[0] = out.px, live_xz[1] = out.pz;
#if EDEN_ACNH_DIAGNOSTICS
        out.talk_probe.clear();
        if (actor)
            (void)FindTalkPartner(g, actor, {}, nullptr, &out.talk_probe);
        {
            const bool talking = actor && out.player_ok &&
                                 out.player.name.find("Talk") != std::string::npos;
            const uint64_t now = NowMs();
            if (talking && !scan_talking) {
                scan_talking = true, scan_ms = now, scan_again = true;
                TalkScan(g, actor, "talk start");
            }
            else if (talking && scan_again && now - scan_ms >= 6000) {
                scan_again = false;
                TalkScan(g, actor, "talk +6s");
            }
            else if (!talking) {
                scan_talking = false;
                if (!scan_baseline && actor && out.player_ok && out.player.name == "cWait") {
                    scan_baseline = true;
                    TalkScan(g, actor, "baseline");
                }
            }
        }
#endif
    }
    const auto is = [](const StateName& s, std::initializer_list<std::string_view> names) {
        return std::any_of(names.begin(), names.end(),
                           [&](std::string_view n) { return s.name == n; });
    };
    out.phone_open = out.phone_ok && out.phone.id >= 0 && out.phone.name != "cIdle";
    out.bag_open = out.camera_ok && out.camera.name == "cItemMenu";
    // WHY: during a scene rebuild the player actor is missing, and doors and stairs put the player in hidden / warp / stage states
    out.loading = !out.player_ok || out.player.id < 0 || out.player.name.starts_with("cHide") ||
                  out.player.name.starts_with("cStage") ||
                  is(out.player, {"cWaitAfterWarp", "cWaitNoController"});
    out.free = !out.loading && !out.phone_open && out.camera_ok && out.player_ok &&
               // WHY: cIdrRoom is the camera inside shops and facilities; X switches it to cItemMenu as in rooms
               is(out.camera, {"cNormalField", "cNormalRoom", "cIdrRoom"}) &&
               is(out.player, {"cWait", "cMove", "cTurn"});
    static unsigned tick = 0;
    if (out.loading || out.phone_open || !out.actor_at)
        out.talk_near.clear();
    else if (out.player.name.find("Talk") != std::string::npos || (!out.free && !was_talk.empty()))
        out.talk_label = FindTalkPartner(g, out.actor_at, was_talk, &out.talk_near);
    else if (out.free && ++tick % 15 == 0)
        (void)FindTalkPartner(g, out.actor_at, {}, &out.talk_near);
    out.scene_ok = out.phone_ok || out.player_ok;
}

void Reader::ReadPhone(const Guest& g, LiveSnapshot& out) {
    out.phone_ui = {};
    out.phone_ui_torn = false;
    if (dead_domains & DApps)
        return;
    // WHY: the app table (static initializer 0x2e59b80) is read once the initializer has run (18 distinct ids 0..17)
    if (app_defs.empty() && roots.app_table && roots.app_order && roots.app_frames) {
        int32_t order[18];
        float frames[18];
        std::vector<LiveSnapshot::AppDef> defs;
        bool ok = g.Read(roots.app_order, order, sizeof order) &&
                  g.Read(roots.app_frames, frames, sizeof frames);
        uint32_t seen = 0;
        auto cstr = [&](uint64_t at, std::string& s) {
            uint64_t p = 0;
            char buf[64] = {};
            if (!g.Get(at, p) || !g.InMain(p, 1) || !g.Read(p, buf, sizeof buf - 1))
                return false;
            s.assign(buf, strnlen(buf, sizeof buf - 1));
            return true;
        };
        for (int k = 0; ok && k < 18; ++k) {
            if (order[k] < 0 || order[k] > 17 || (seen >> order[k] & 1)) {
                ok = false;
                break;
            }
            seen |= 1u << order[k];
            bool found = false;
            for (int e = 0; e < 18 && ok; ++e) {
                int32_t id = -1;
                if (!g.Get(roots.app_table + e * 0x38, id)) {
                    ok = false;
                    break;
                }
                if (id != order[k])
                    continue;
                LiveSnapshot::AppDef d;
                d.id = id;
                const float frame = frames[id];
                ok = std::isfinite(frame) && frame >= 0.0f && frame < 256.0f; // WHY: float-to-int of an out-of-range value is undefined behaviour
                d.frame = ok ? static_cast<int>(frame) : 0;
                ok = ok && cstr(roots.app_table + e * 0x38 + 0x10, d.label) &&
                     cstr(roots.app_table + e * 0x38 + 0x20, d.flag) && d.label.size() == 4;
                found = true;
                defs.push_back(std::move(d));
                break;
            }
            ok = ok && found;
        }
        if (ok && defs.size() == 18)
            app_defs = std::move(defs);
        app_defs_sent = false;
    }
    if (!app_defs_sent) {
        out.app_defs = app_defs;
        app_defs_sent = !app_defs.empty();
    }
    // WHY: home seq = [[root]+0x90] with the pinned vtable, present while the home grid is built
    uint64_t root = 0, seq = 0, vt = 0, arr = 0;
    if (!roots.phone_root || !g.Get(roots.phone_root, root) || !IsHeapPtr(root) ||
        !g.Get(root + 0x90, seq) || !IsHeapPtr(seq) || !g.Get(seq, vt) || vt != roots.phone_seq_vt)
        return;
    const auto torn = [&] { out.phone_ui_torn = true; };
    int32_t v[4] = {};
    if (!g.Get(seq + 0x228, v[0]) || !g.Get(seq + 0x308, v[1]) || !g.Get(seq + 0x30c, v[2]) ||
        !g.Get(seq + 0x2b4, v[3]) || v[0] < 0 || v[0] > 18 || !g.Get(seq + 0x230, arr) ||
        !IsHeapPtr(arr))
        return torn();
    auto& p = out.phone_ui;
    for (int i = 0; i < v[0]; ++i) {
        uint64_t e = 0;
        int32_t id = -1;
        if (!g.Get(arr + i * 8, e) || !IsHeapPtr(e) || !g.Get(e, id) || id < 0 || id > 17) {
            p = {};
            return torn();
        }
        p.ids.push_back(id);
    }
    int32_t again = -1;
    if (!g.Get(seq + 0x308, again) || again != v[1]) {
        p = {};
        return torn();
    }
    p.count = v[0], p.cursor = v[1], p.page = v[2], p.pages = v[3];
    p.ok = true;
}

void Reader::ReadIsland(const Guest& g, uint64_t main_dat, LiveSnapshot& out) {
    const uint64_t now = NowMs();
    if (island_source != main_dat) {
        island_source = main_dat;
        island_last_ms = 0;
    }
    if (island_rev && now - island_last_ms < 1000)
        return;
    island_buf[0].resize(M::LandMakingSize);
    island_buf[1].resize(M::FieldBlockSize);
    island_buf[2].resize(M::StructureSize);
    if (!g.Read(main_dat + M::LandMaking, island_buf[0].data(), island_buf[0].size()) ||
        !g.Read(main_dat + M::FieldBlocks, island_buf[1].data(), island_buf[1].size()) ||
        !g.Read(main_dat + M::Structures, island_buf[2].data(), island_buf[2].size()))
        return;
    island_last_ms = now;
    if (island_rev && island_buf[0] == out.land_making && island_buf[1] == out.field_blocks &&
        island_buf[2] == island_structures)
        return;
    // WHY: a relocation touches the structure list, so reading it again catches a torn read
    std::vector<uint8_t>& st2 = island_buf[3];
    st2.resize(M::StructureSize);
    if (!g.Read(main_dat + M::Structures, st2.data(), st2.size()) || st2 != island_buf[2])
        return;
    out.island_rev = ++island_rev;
    out.land_making.swap(island_buf[0]);
    out.field_blocks.swap(island_buf[1]);
    island_structures.swap(island_buf[2]);
}

void Reader::Sample(const Guest& g, const Need& need, LiveSnapshot& out) {
    ++out.serial;
    out.storage_idle = !need.chest;
    out.game_gone = out.stage_ok = false;
    out.diag.clear();
    out.donated_ok = out.pockets_ok = out.tool_ok = false;
    out.wish = -1;
    out.pocket_slots = 0;
    out.pockets.fill(Item{});
    out.wallet = out.miles = out.bank = -1;
    out.house_level = -1, out.house_loan = out.house_paid = -1, out.chest_cap = -1;
    out.kabu_ok = out.stock_ok = out.cranny_ok = out.flags_ok = out.recipes_ok = false;
    out.weather_today = -1;
    out.residents.fill({});
    out.residents_ok = false;
    out.structures.clear();
    if (!resolved || g.host.main_base != main_base || g.host.main_size != main_size) {
        clock_hold.Reset();
        home_known.Reset();
        out.home = -1;
        game_end = {};
        if (!Resolve(g, out.diag)) {
            out.game_gone = true;
            out.code_ok = out.save_ok = out.personal_ok = out.clock_ok = out.lang_ok = false;
            out.pos_ok = out.scene_ok = out.phone_ok = out.player_ok = out.camera_ok = false;
            out.order_ok = false;
            out.scene_id = -1;
            out.stage_name.clear();
            out.stage_ok = out.clock_held = false;
            out.personal_at = out.actor_at = out.save_at = 0;
            out.player_no = -1;
            out.chest.clear();
            out.chest_hash = 0;
            chest_source = 0;
            return;
        }
    } else if (!pins_read) {
        CheckPins(g, out.diag);
    }
    // WHY: the host keeps the addresses of a game that is closing, and every read of it fails from then on; a running game's code word can fail for a tick
    uint32_t code = 0;
    out.game_gone = game_end.Step(g.Get(main_base + PinSaveSlotData.offset, code), NowMs());
    if (out.game_gone)
        clock_hold.Reset();
    out.code_ok = dead_domains == 0;
    if (dead_domains)
        AddDiag(out.diag, "code");
    out.dead_pins = dead_pins;
    out.dead_domains = dead_domains;
    out.main_base = main_base, out.main_size = main_size;
    out.reloc = g.DataDelta();
    out.heap_lo = g.HeapBegin(), out.heap_hi = g.HeapEnd();
    out.main_dat = 0;

    out.order_ok = !(dead_domains & DOrder);
    if (!case_table && !(dead_domains & DText) && roots.case_table) {
        // WHY: the game's case table: {lower, upper} pairs sorted by lower
        std::vector<uint16_t> pairs(188 * 2);
        bool ok = g.Read(roots.case_table, pairs.data(), pairs.size() * 2) && pairs[0] == 'a' &&
                  pairs[1] == 'A';
        for (size_t i = 2; ok && i < pairs.size(); i += 2)
            ok = pairs[i] > pairs[i - 2];
        if (ok)
            case_table = std::make_shared<const std::vector<uint16_t>>(std::move(pairs));
    }
    out.case_table = case_table;
    {
        const bool live = !(dead_domains & DClock);
        const bool read = live && ReadClock(g, out);
        out.clock_ok = hold::Held(clock_hold, live, read, {out.y, out.mo, out.d, out.h, out.mi, out.s, out.wday},
                                  NowMs(), hold::ClockGapMs);
        if (out.clock_ok && !read) {
            const ClockRead& c = clock_hold.value;
            out.y = c.y, out.mo = c.mo, out.d = c.d, out.h = c.h, out.mi = c.mi, out.s = c.s, out.wday = c.wday;
        }
        out.clock_held = out.clock_ok && !read;
    }
    out.lang_ok = !(dead_domains & DLang) && ReadLanguage(g, out);
    out.player_no = (dead_domains & DSave) && (dead_domains & DPos) ? -1 : LocalPlayerNo(g);
    out.scene_id = -1;
    out.stage_name.clear();
    if (!(dead_domains & DPos)) {
        // WHY: StageName: a SafeString object in main, +8 its text, +0x10 its capacity; position is absent at the title
        uint64_t object = 0, text = 0;
        uint16_t scene = 0, again = 0;
        char name[32]{};
        if (g.Get(roots.pos_scene, scene) && g.Get(roots.stage_name, object) &&
            g.InMain(object, 0x40) && g.Get(object + 8, text) && g.InMain(text, sizeof name) &&
            g.Read(text, name, sizeof name) && g.Get(roots.pos_scene, again) && scene == again &&
            std::memchr(name, 0, sizeof name)) {
            out.scene_id = scene;
            out.stage_name = name;
        }
    }
    const int named_scene = out.scene_id;
    out.pos_ok = !(dead_domains & DPos) && ReadPosition(g, out.player_no, out);
    if (out.scene_id != named_scene)
        out.stage_name.clear();
    out.tour_id = -1, out.tour_mo = 0, out.tour_h = -1;
    if (!(dead_domains & DTour) && stage::OnTour(out.stage_name)) {
        uint64_t object = 0, date = 0;
        uint16_t id = 0;
        if (g.Get(roots.tour, object) && IsHeapPtr(object) && g.Get(object + 8, id)) {
            out.tour_id = id;
            // WHY: the object starts with the date of departure (u16 year, u8 month, day, hour); Kapp'n's boat writes the island's own month and day over it (0x1b5bb40, 3.0.3)
            const bool read = g.Get(object, date);
            const int y = date & 0xffff, mo = (date >> 16) & 0xff, d = (date >> 24) & 0xff, h = (date >> 32) & 0xff;
            if (read && y >= 2000 && y <= 2060 && mo >= 1 && mo <= 12 && d >= 1 && d <= 31 && h <= 23)
                out.tour_mo = mo, out.tour_h = h;
        }
    }

    if (need.scene)
        ReadScene(g, out);
    out.villagers.clear();
    out.villagers_ok = false;
    if (need.Villagers(out.stage_name) && !(dead_domains & DPlayer))
        ReadVillagers(g, out);
    if (need.pockets && need.scene)
        ReadPocketCursor(g, out);
    out.phone_ui = {};
    out.phone_ui_torn = false;
    if (need.phone)
        ReadPhone(g, out);
#if EDEN_ACNH_DIAGNOSTICS
    if (need.scene)
        Probe(g, out);
#endif

    uint64_t main_dat = 0;
    out.save_ok = !(dead_domains & DSave) && SaveData(g, main_dat, out.diag);
    out.save_at = main_dat;
    if (!main_dat || !g.Get(main_dat + 0x1E34C0 + 0x10, out.land_id))
        out.land_id = 0;
    if (out.save_ok) {
        // WHY: the main.dat header's version words (GSaveMain.Version) start the blob
        uint32_t ver[2] = {};
        if (!g.Read(main_dat, ver, sizeof ver) || ver[0] != 0xA0002u || ver[1] != 0xA0028u) {
            out.save_ok = false;
            AddDiag(out.diag, "save version");
        }
    }
    if (out.save_ok) {
        out.main_dat = main_dat;
        if (out.land_id && out.land_id != island_land) {
            island_land = out.land_id;
            island_source = chest_source = 0;
            out.land_making.clear(), out.field_blocks.clear(), out.island_rev = 0;
        }
        uint8_t name[20], wa[4];
        if (g.Read(main_dat + M::IslandName, name, sizeof name))
            out.island_name = Utf16(name, 10);
        if (g.Read(main_dat + M::WeatherArea, wa, sizeof wa)) {
            int32_t v;
            std::memcpy(&v, wa, 4);
            out.hemi = v == 0 || v == 1 ? v : -1;
        }
        if (need.residents || need.island) {
            out.residents_ok = true;
            for (uint32_t i = 0; i < M::VillagerCount; ++i) {
                uint8_t id[3] = {};
                auto& r = out.residents[i];
                r = {};
                if (!g.Read(main_dat + M::Villager + i * M::VillagerStride, id, 3)) {
                    out.residents_ok = false;
                } else {
                    r.species = id[0], r.variant = id[1], r.personality = id[2];
                    r.present = true;
                    uint8_t bd[4];
                    if (g.Read(main_dat + M::Villager + i * M::VillagerStride +
                                   M::VillagerBirthDate,
                               bd, 4)) {
                        r.born_ok = true;
                        r.born_y = static_cast<uint16_t>(bd[0] | bd[1] << 8);
                        r.born_m = bd[2], r.born_d = bd[3];
                    }
                }
            }
            out.structures.resize(M::StructureSize);
            if (!g.Read(main_dat + M::Structures, out.structures.data(), out.structures.size()))
                out.structures.clear();
        }
        if (need.island)
            ReadIsland(g, main_dat, out);
        if (need.today || need.kabu) {
            uint8_t kabu[0x44];
            out.kabu_ok = g.Read(main_dat + M::ShopKabu, kabu, sizeof kabu);
            if (out.kabu_ok) {
                std::memcpy(&out.kabu_sun, kabu, 4);
                std::memcpy(out.kabu.data(), kabu + 4, 14 * 4);
                std::memcpy(&out.kabu_pat, kabu + 0x3C, 4);
            }
        }
        if (need.today) {
            int32_t wt = -1;
            out.weather_today = g.Get(main_dat + M::WeatherToday, wt) ? wt : -1;
            ReadVisitor(g, out);
            const auto stock = [&](uint32_t at, Item* to, uint32_t n) {
                uint8_t b[8 * 22];
                if (n > 22 || !g.Read(main_dat + at, b, n * 8))
                    return false;
                for (uint32_t i = 0; i < n; ++i) {
                    const uint8_t* r = b + i * 8;
                    to[i].id = static_cast<uint16_t>(r[0] | r[1] << 8);
                    to[i].sys = r[2];
                    to[i].add = r[3];
                    std::memcpy(&to[i].free, r + 4, 4);
                    if (!to[i].id) // WHY: Redd's unused tail holds zeros
                        to[i].id = 0xFFFE;
                }
                return true;
            };
            out.stock_ok = stock(M::StockCatalog, out.stock_catalog.data(), M::StockCatalogN) &&
                           stock(M::StockLeif, out.stock_leif.data(), M::StockLeifN) &&
                           stock(M::StockRedd, out.stock_redd.data(), M::StockReddN) &&
                           stock(M::StockTailor, out.stock_tailor.data(), M::StockTailorN);
            out.cranny_ok = true;
            for (uint32_t k = 0; k < M::StockCrannyDays && out.cranny_ok; ++k)
                out.cranny_ok = stock(M::StockCranny + k * M::StockCrannyStride, out.stock_cranny[k].data(),
                                      M::StockCrannyN);
        }
        if (need.critters || need.museum) {
            auto& items = museum_buf;
            out.donated.clear();
            out.donated_ok = g.Read(main_dat + M::MuseumItems, items.data(), items.size());
            if (out.donated_ok)
                for (uint32_t i = 0; i < M::MuseumCount; ++i) {
                    const uint16_t id = static_cast<uint16_t>(items[i * 8] | items[i * 8 + 1] << 8);
                    if (id != 0xFFFE && id != 0)
                        out.donated.push_back(id);
                }
        }
    }

    uint64_t per = 0;
    out.home = -1;
    out.personal_ok = out.save_ok && PersonalData(g, out.player_no, per, out.personal_slot);
    out.personal_at = out.personal_ok ? per : 0;
    if (!out.personal_ok) {
        home_known.Reset();
        out.tool_id = 0xFFFE;
        if (out.save_ok)
            AddDiag(out.diag, "personal");
        out.chest.clear();
        out.chest_hash = 0;
        chest_source = 0;
        return;
    }
    {
        uint8_t id[0x38];
        if (g.Read(per + P::PlayerId, id, sizeof id))
            out.player_name = Utf16(id + 0x20, 10);
    }
    {
        uint8_t a[8] = {}, b2[8] = {};
        const bool read = g.Read(per + P::ToolItem, a, 8) && g.Read(per + P::ToolItem, b2, 8) && std::memcmp(a, b2, 8) == 0;
        out.tool_ok = read;
        out.tool_id = read ? static_cast<uint16_t>(a[0] | a[1] << 8) : uint16_t{0xFFFE};
    }
    if (need.pockets || need.money || need.recipes) {
        constexpr uint32_t span = P::ExpandBaggage + 1 - P::ItemBag;
        uint8_t a[span], b2[span];
        // WHY: the player moving items tears the read, so the pockets are read again until two reads agree
        bool same = g.Read(per + P::ItemBag, a, span);
        for (int tries = 0; same && tries < 8; ++tries) {
            if (!g.Read(per + P::ItemBag, b2, span)) {
                same = false;
                break;
            }
            if (std::memcmp(a, b2, span) == 0)
                break;
            std::memcpy(a, b2, span);
            if (tries == 7)
                same = false;
        }
        if (same) {
            auto item = [&](uint32_t off) {
                Item it;
                const uint8_t* p = a + off;
                it.id = static_cast<uint16_t>(p[0] | p[1] << 8);
                it.sys = p[2], it.add = p[3];
                std::memcpy(&it.free, p + 4, 4);
                return it;
            };
            for (int i = 0; i < 20; ++i) {
                out.pockets[i] = item(P::ItemPocket - P::ItemBag + i * 8);
                out.pockets[i].fav = static_cast<int8_t>(a[P::PocketFav - P::ItemBag + i]);
                out.pockets[20 + i] = item(i * 8);
                out.pockets[20 + i].fav = static_cast<int8_t>(a[P::BagFav - P::ItemBag + i]);
            }
            for (size_t k = 0; k < out.worn.size(); ++k) {
                uint8_t w[8] = {}, w2[8] = {};
                out.worn[k] = Item{};
                if (g.Read(per + P::WornSlots[k], w, 8) && g.Read(per + P::WornSlots[k], w2, 8) &&
                    std::memcmp(w, w2, 8) == 0) {
                    out.worn[k].id = static_cast<uint16_t>(w[0] | w[1] << 8);
                    out.worn[k].sys = w[2], out.worn[k].add = w[3];
                    std::memcpy(&out.worn[k].free, w + 4, 4);
                }
            }
            const uint8_t expand = a[P::ExpandBaggage - P::ItemBag];
            out.pocket_slots = expand == 0 ? 20 : expand == 1 ? 30 : expand == 2 ? 40 : 0;
            int64_t v;
            out.wallet = DecodeEncryptedInt(a + (P::Wallet - P::ItemBag), v) ? v : -1;
            out.pockets_ok = out.pocket_slots != 0;
        } else {
            out.pocket_slots = 0;
            AddDiag(out.diag, "pockets torn");
        }
    }
    if (need.money) {
        uint8_t m[16], s[8];
        int64_t v;
        out.miles = out.bank = -1;
        if (g.Read(per + P::MilesNow, m, sizeof m)) {
            out.miles = DecodeEncryptedInt(m, v) ? v : -1;
        }
        if (g.Read(per + P::Savings, s, sizeof s))
            out.bank = DecodeEncryptedInt(s, v) ? v : -1;
        out.house_level = -1, out.house_loan = out.house_paid = -1, out.chest_cap = -1;
        uint8_t h[0x20];
        if (main_dat && out.player_no >= 0 && out.player_no < 8 &&
            g.Read(main_dat + M::PlayerHouses + static_cast<uint64_t>(out.player_no) * M::PlayerHouseStride, h, sizeof h)) {
            uint32_t lv = 0;
            std::memcpy(&lv, h, 4);
            if (lv >= 1 && lv <= 8) {
                out.house_level = static_cast<int>(lv);
                out.house_loan = DecodeEncryptedInt(h + 0x10, v) && v >= 0 && v < 10000000 ? v : -1;
                out.house_paid = DecodeEncryptedInt(h + 0x18, v) && v >= 0 && v < 100000000 ? v : -1;
            }
        }
        if (uint32_t cap = 0; g.Get(per + P::ChestOpen, cap) && cap >= 1 && cap <= P::ChestCount)
            out.chest_cap = static_cast<int>(cap);
    }
    {
        uint32_t mine = 0, land = 0;
        const bool read = g.Get(per + P::PlayerId, mine) && g.Get(main_dat + M::LandId, land);
        out.home = home_known.Step(main_dat, per, read, mine, land, NowMs());
        home_island::House(out, out.home == 1);
    }
    if (need.critters) {
        // WHY: Fish[100] u16 + NewFlag[13] + Count u8, Insect[100] + [13] + Count, Dive[60] + [8] + Count
        uint8_t c[0x67DCD - P::Fish];
        if (g.Read(per + P::Fish, c, sizeof c)) {
            auto list = [&](uint32_t off, int n, uint32_t count_off, std::vector<uint16_t>& v) {
                v.clear();
                const int count = c[count_off - P::Fish];
                for (int i = 0; i < n && i < count; ++i) {
                    const uint16_t id = static_cast<uint16_t>(c[off - P::Fish + i * 2] |
                                                              c[off - P::Fish + i * 2 + 1] << 8);
                    if (id != 0xFFFE && id != 0)
                        v.push_back(id);
                }
            };
            list(P::Insect, 100, 0x67D4B, out.caught[0]);
            list(P::Fish, 100, 0x67C75, out.caught[1]);
            list(P::Dive, 60, 0x67DCC, out.caught[2]);
        }
    }
    out.flags_ok = (need.phone || need.recipes) &&
                   g.Read(per + P::EventFlag, out.event_flags.data(), sizeof out.event_flags);
    if (uint16_t v = 0; need.wish && g.Get(per + P::EventFlag + 430 * 2, v) && v <= 20)
        out.wish = v;
    if (need.chest) {
        if (chest_source != per) {
            chest_source = per;
            out.chest.clear();
            out.chest_hash = 0;
            chest_last_ms = 0;
        }
        const uint64_t now = NowMs();
        if (out.chest.empty() || now - chest_last_ms > 2000) {
            auto& c = chest_buf;
            c.resize(P::ChestCount * 8);
            if (g.Read(per + P::Chest, c.data(), c.size())) {
                chest_last_ms = now;
                out.chest.resize(P::ChestCount);
                for (uint32_t i = 0; i < P::ChestCount; ++i) {
                    Item& it = out.chest[i];
                    it.id = static_cast<uint16_t>(c[i * 8] | c[i * 8 + 1] << 8);
                    it.sys = c[i * 8 + 2], it.add = c[i * 8 + 3];
                    std::memcpy(&it.free, &c[i * 8 + 4], 4);
                }
                out.chest_hash = dsmod_sdk::Fnv1a64(c.data(), c.size());
            } else {
                out.chest.clear();
                out.chest_hash = 0;
            }
        }
    } else if (!out.chest.empty()) {
        out.chest.clear();
        out.chest_hash = 0;
    }
    if (need.recipes) {
        uint8_t r[0x400];
        if (g.Read(per + P::RecipeCollect, r, sizeof r)) {
            std::memcpy(out.recipe_collect.data(), r, 0x100);
            std::memcpy(out.recipe_made.data(), r + 0x100, 0x100);
            std::memcpy(out.recipe_new.data(), r + 0x200, 0x100);
            std::memcpy(out.recipe_fav.data(), r + 0x300, 0x100);
            out.recipes_ok = true;
        }
    }
    if (need.today || need.profile) {
        uint8_t ls[0xE0D4 - P::LifeSupport];
        if (g.Read(per + P::LifeSupport, ls, sizeof ls)) {
            std::memcpy(out.nmp_flags.data(), ls, 0x400);
            const uint8_t* entry = ls + (P::EntryDaily - P::LifeSupport); // WHY: EntryDaily u8[512]
            std::memcpy(out.nmp_reward.data(), ls + (P::RewardDaily - P::LifeSupport), 512);
            std::memcpy(out.nmp_bonus.data(), ls + (P::BonusDaily - P::LifeSupport), 512);
            out.nmp_order.clear();
            for (int i = 0; i < 8; ++i) {
                const uint8_t* p = ls + (P::DailyOrder - P::LifeSupport) + i * 2;
                const uint16_t id = static_cast<uint16_t>(p[0] | p[1] << 8);
                if (id < 512 && entry[id])
                    out.nmp_order.push_back(id);
            }
            for (uint16_t id = 0; id < 512; ++id)
                if (entry[id] && std::find(out.nmp_order.begin(), out.nmp_order.end(), id) ==
                                     out.nmp_order.end())
                    out.nmp_order.push_back(id);
        }
        uint8_t pr[0x3660C + 4 - P::ProfileBirthday];
        if (g.Read(per + P::ProfileBirthday, pr, sizeof pr)) {
            out.birth_m = pr[0], out.birth_d = pr[1];
            out.fruit = static_cast<uint16_t>(pr[4] | pr[5] << 8);
            const uint8_t* ts = pr + (P::ProfileStamp - P::ProfileBirthday);
            out.reg_y = static_cast<uint16_t>(ts[0] | ts[1] << 8), out.reg_m = ts[2],
            out.reg_d = ts[3];
        }
    }
}

bool Reader::PassportJpeg(const Guest& g, std::vector<uint8_t>& jpeg) {
    if (!resolved || (dead_domains & DSave))
        return false;
    uint64_t main_dat = 0, per = 0;
    std::string diag;
    int slot = -1;
    if (!SaveData(g, main_dat, diag) || !PersonalData(g, LocalPlayerNo(g), per, slot))
        return false;
    int32_t size = 0;
    if (!g.Get(per + P::JpegSize, size) || size < 4 || size > static_cast<int32_t>(P::JpegMax))
        return false;
    jpeg.resize(static_cast<size_t>(size));
    if (!g.Read(per + P::Jpeg, jpeg.data(), jpeg.size()) || jpeg[0] != 0xFF || jpeg[1] != 0xD8)
        return false;
    return true;
}

}

#ifndef EDEN_ACNH_READER_ONLY
namespace acnh {

class Live {
public:
    Live(const EdenDsmodHostApi& h, const Services& s) : services{s}, publisher{s}, bag{s.catalog} {
        (void)h;
    }
    Services services;
    live::Reader reader;
    live::LiveSnapshot snap;
    hold::Shown shown;
    Publisher publisher;
    bag::Writer bag;
    std::mutex jpeg_mutex;
    PhotoKeep photo;
    hold::SaveKey photo_key;
    std::atomic<int> lang{-1};
#if EDEN_ACNH_LAB
    std::string lab_dir = lab::SwitchDir();
    bool lab_host = false;
    int lab_step = -1;
    bool lab_island = false;
    lab::Scenario lab_scn;
    decltype(lab::Scenario::actions) lab_retry;
    decltype(lab::Scenario::actions) lab_note;
    decltype(lab::Scenario::actions) lab_cal;
    int lab_cal_wait = 0;
    int lab_note_wait = 0;
    std::vector<int64_t> lab_press;
    bool lab_active = false;
#endif
};

Live* LiveCreate(const EdenDsmodHostApi& host, const Services& services) {
    try {
        return new Live{host, services};
    } catch (...) {
        return nullptr;
    }
}

void LiveDestroy(Live* live) {
    delete live;
}

#if EDEN_ACNH_LAB
namespace {
constexpr int LabNoteCap = 200;
void LabActions(Live& live) {
    live.lab_note.clear();
    live.lab_note_wait = 0;
    live.lab_cal.clear();
    live.lab_cal_wait = 0;
    for (const auto& [name, arg] : live.lab_scn.actions)
        if ((name == "cal_open" || name == "cal_close") && (!live.publisher.LabCalReady() || !live.lab_cal.empty()))
            live.lab_cal.emplace_back(name, arg);
        else if ((name == "note_write" || name == "note_list") && !live.publisher.LabNoteReady())
            live.lab_note.emplace_back(name, arg);
        else if (!live.lab_retry.empty() || !live.publisher.Action(name.c_str(), arg))
            live.lab_retry.emplace_back(name, arg);
}
bool LabSample(Live& live, const EdenDsmodHostApi& host) {
    const int step = live.lab_host ? live.lab_step : lab::StepProp();
    if (step < 0) {
        if (live.lab_step >= 0) {
            live.lab_step = -1;
            live.publisher.LabExtra(nullptr);
            live.lab_press = std::move(live.lab_scn.reset);
            live.lab_scn.reset.clear();
        }
        return false;
    }
    if (step != live.lab_step) {
        live.lab_step = step;
        std::string text, why;
        if (std::FILE* f = std::fopen((live.lab_dir + std::to_string(step) + ".json").c_str(), "rb")) {
            char buf[16384];
            for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;)
                text.append(buf, n);
            std::fclose(f);
        }
        lab::Scenario next;
        const bool ok = !text.empty() && lab::Parse(text, next, why);
        if (ok) {
            live.lab_press = std::move(live.lab_scn.reset);
            live.lab_press.insert(live.lab_press.end(), next.press.begin(), next.press.end());
            live.lab_scn = std::move(next);
            const Publisher::LabGates gates = live.publisher.LabGatesNow();
            std::destroy_at(&live.publisher);
            [&]() noexcept { ::new (static_cast<void*>(&live.publisher)) Publisher{live.services}; }();
            live.publisher.LabGatesSet(gates);
            live.shown = {};
            live.lab_island = false;
            live.lab_retry.clear();
            LabActions(live);
        }
        if (host.log) {
            const std::string line = "ACNH lab: step " + std::to_string(step) + " id=" + live.lab_scn.id +
                                     (ok ? " ok" : " bad " + (text.empty() ? std::string{"no file"} : why));
            host.log(host.userdata, 1, line.c_str());
        }
    } else if (!live.lab_retry.empty()) {
        for (const auto& [name, arg] : live.lab_retry)
            live.publisher.Action(name.c_str(), arg);
        live.lab_retry.clear();
    }
    if (!live.lab_cal.empty() && (live.publisher.LabCalReady() || ++live.lab_cal_wait >= LabNoteCap)) {
        for (const auto& [name, arg] : live.lab_cal)
            live.publisher.Action(name.c_str(), arg);
        live.lab_cal.clear();
    }
    if (!live.lab_note.empty() && (live.publisher.LabNoteReady() || ++live.lab_note_wait >= LabNoteCap)) {
        for (const auto& [name, arg] : live.lab_note)
            live.publisher.Action(name.c_str(), arg);
        live.lab_note.clear();
    }
    const uint64_t serial = live.snap.serial;
    live.snap = live.lab_scn.snap;
    live.snap.home = live.lab_scn.xs.home;
    home_island::House(live.snap, live.snap.home == 1);
    live.snap.serial = serial + 1;
    live.publisher.LabExtra(&live.lab_scn.xs);
    return true;
}
// WHY: the runtime sets module_ready/module_error at the start of each module call, so the forced binds run after the sample and again from the tick
void LabForce(Live& live, const EdenDsmodHostApi& host) {
    for (const auto& [bind, v] : live.lab_scn.force) {
        char* end = nullptr;
        const long long n = std::strtoll(v.c_str(), &end, 10);
        if (!v.empty() && end && *end == 0) {
            if (host.publish_i64)
                host.publish_i64(host.userdata, bind.c_str(), n);
        } else if (host.publish_text) {
            host.publish_text(host.userdata, bind.c_str(), v.c_str());
        }
    }
}
}

void LiveLabSet(Live* live, const lab::Scenario& scenario) {
    if (!live)
        return;
    live->lab_host = true;
    live->lab_step = 0;
    live->lab_island = false;
    live->lab_scn = scenario;
    live->lab_retry.clear();
    live->publisher.LabNewScenario();
    LabActions(*live);
}
#endif

void LiveSample(Live* live, const EdenDsmodHostApi& raw_host) {
    if (!live)
        return;
    const EdenDsmodHostApi host = theme::Wrap(raw_host);
#if EDEN_ACNH_DIAGNOSTICS
    const auto t0 = std::chrono::steady_clock::now();
#endif
    live::Guest g{host};
    const live::Need need = live->publisher.WhatToRead();
#if EDEN_ACNH_LAB
    const bool lab_on = (live->lab_host || !live->lab_dir.empty()) && LabSample(*live, host);
#else
    constexpr bool lab_on = false;
#endif
    if (!lab_on)
        live->reader.Sample(g, need, live->snap);
#if EDEN_ACNH_LAB
    if (lab_on) {
        live::Need kept = need;
        kept.island = live->lab_island = live->lab_island || need.island;
        kept.Leave(live->snap);
    }
#endif
    const live::Now read{live->snap};
    live::LiveSnapshot& shown = live->shown.Step(live->snap, live::NowMs());
#if EDEN_ACNH_LAB
    if (!live->lab_press.empty() && live->publisher.Action("pr_f", live->lab_press.front()))
        live->lab_press.erase(live->lab_press.begin());
#endif
    nav::Log(host, live->snap);
    if (live->snap.lang_ok) {
        const Lang l = LangFromFolder(live->snap.lang_folder, Lang::Count);
        live->lang.store(l == Lang::Count ? -1 : static_cast<int>(l));
    }
    if (const auto is = hold::SaveKey::Of(live->snap); is.Differs(live->photo_key)) {
        std::lock_guard lock{live->jpeg_mutex};
        live->photo.Drop();
    }
    live->photo_key.Learn(hold::SaveKey::Of(live->snap));
    if (need.profile && live->snap.personal_ok && !lab_on) {
        const live::LiveSnapshot& sn = live->snap;
        const uint64_t who = dsmod_sdk::Fnv1a64(reinterpret_cast<const uint8_t*>(sn.player_name.data()), sn.player_name.size() * sizeof(sn.player_name[0])) ^
                             dsmod_sdk::Fnv1a64(reinterpret_cast<const uint8_t*>(sn.island_name.data()), sn.island_name.size() * sizeof(sn.island_name[0])) * 31 ^ static_cast<uint64_t>(sn.player_no + 1);
        bool due = false;
        {
            std::lock_guard lock{live->jpeg_mutex};
            live->photo.For(who);
            due = live->photo.Due(live::NowMs());
        }
        std::vector<uint8_t> j;
        if (due && live->reader.PassportJpeg(g, j)) {
            const uint64_t h = dsmod_sdk::Fnv1a64(j.data(), j.size());
            std::lock_guard lock{live->jpeg_mutex};
            live->photo.Take(std::move(j), h);
        }
    }
#if EDEN_ACNH_DIAGNOSTICS
    const auto us =
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0)
            .count();
#else
    constexpr int64_t us = 0;
#endif
    live->publisher.Publish(host, shown, read, us);
#if EDEN_ACNH_LAB
    live->lab_active = lab_on;
    if (lab_on)
        LabForce(*live, host);
#endif
    if (!lab_on)
        live->bag.Sample(host, g, read, live->reader.roots.phone_root,
                         live->publisher.Page() == 2, live->publisher.PhoneDriveBusy(),
                         live->publisher.BagSel());
}

void LiveSetWriteApi(Live* live, const EdenDsmodHostWriteApi& api) {
    if (live)
        live->bag.SetWriteApi(api);
}

void LiveTick(Live* live, const EdenDsmodHostApi& host) {
#if EDEN_ACNH_LAB
    if (live && live->lab_active && !live->lab_scn.force.empty())
        LabForce(*live, host);
#else
    (void)live;
    (void)host;
#endif
}

bool LiveAction(Live* live, const char* action, int64_t argument) {
    if (!live || !action)
        return false;
    const std::string_view name{action};
    if (name == "phone_open" && live->bag.DriveBusy())
        return false;
    if (bool queued_ok = false; live->publisher.PressQueue(name, argument, queued_ok))
        return queued_ok;
    bool handled = false;
    const bool ok = live->bag.Action(name, argument, handled);
    const bool ran = handled ? ok : live->publisher.Action(action, argument);
    if (ran)
        live->publisher.PressStamp(name, argument);
    return ran;
}

bool LivePassportJpeg(Live* live, std::vector<uint8_t>& jpeg, uint64_t& revision) {
    if (!live)
        return false;
    std::lock_guard lock{live->jpeg_mutex};
    if (live->photo.jpeg.empty())
        return false;
    jpeg = live->photo.jpeg;
    revision = live->photo.rev;
    return true;
}

int LiveLanguage(Live* live) {
    return live ? live->lang.load() : -1;
}

}
#endif
