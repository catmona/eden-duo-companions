// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion diagnostics (acnh_publish.h BuildDiag): what each live domain resolved to, on the
// device. Lines acnh.diag.0 .. acnh.diag.<n-1> for the hidden overlay on the NookPhone page (5 taps
// on the phone clock within 3 s opens it, a tap on it closes it: ui.diag), and the same lines as
// one "ACNH diag:" log line whenever they change (at most every 5 s), so a pulled Eden log carries
// them even without a screenshot. Read-only: nothing here touches the game.

#include "acnh_config.h"
#include "acnh_publish.h"
#include "acnh_ui_art.h"
#include "acnh_ui_prims.h"
#include "acnh_tex.h"
#include "acnh_romfs.h"
#include "acnh_publish_detail.h"

#include <cinttypes>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {
#if EDEN_ACNH_DIAGNOSTICS
using namespace pub;

namespace {
std::string Fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string Fmt(const char* f, ...) {
    char buf[320];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof buf, f, ap);
    va_end(ap);
    return buf;
}
const char* Yn(bool b) {
    return b ? "ok" : "NO";
}
} // namespace

bool Publisher::DiagAction(std::string_view action) {
    const uint64_t now = live::NowMs();
    if (action == "diag_off") {
        diag_on = false;
        diag_taps = 0;
        return true;
    }
    // diag_tap: the 5th tap within 3 s of the first toggles the overlay
    if (!diag_taps || now - diag_tap_ms > 3000) {
        diag_taps = 0;
        diag_tap_ms = now;
    }
    if (++diag_taps >= 5) {
        diag_on = !diag_on;
        diag_taps = 0;
    }
    return true;
}

#if EDEN_ACNH_DIAGNOSTICS
namespace {
/// `adb shell setprop debug.acnh.tex <Model archive>`: one line per texture in it, once per value;
/// the largest one goes as raw RGBA into the app's external files directory (adb pull).
void TexTrace(Romfs* romfs, std::string& last, std::string& log) {
#ifdef __ANDROID__
    char v[PROP_VALUE_MAX] = {};
    __system_property_get("debug.acnh.tex", v);
    if (last == v || !romfs)
        return;
    last = v;
    if (last.empty())
        return;
    const auto arc = romfs->Model(last);
    if (!arc) {
        log += "tex: " + last + " missing\n";
        return;
    }
    const std::vector<uint8_t>* from = nullptr;
    TexInfo best;
    for (const auto& [mn, bytes] : arc->members) {
        const auto list = BntxList(bytes);
        if (list.empty())
            log += "tex: " + last + " " + mn + " no textures\n";
        for (const TexInfo& t : list) {
            char b[64];
            std::snprintf(b, sizeof b, " %dx%d fmt %x\n", t.w, t.h, t.format);
            log += "tex: " + last + " " + mn + " " + t.name + b;
            if (t.w * t.h > best.w * best.h)
                best = t, from = &bytes;
        }
    }
    Image img;
    if (!from || !BfresBntxDecode(*from, best.name, img) || img.Empty()) {
        log += "tex: " + last + " not decoded\n";
        return;
    }
    char pkg[256] = {};
    if (std::FILE* f = std::fopen("/proc/self/cmdline", "rb")) {
        if (std::fread(pkg, 1, sizeof pkg - 1, f) == 0)
            pkg[0] = 0;
        std::fclose(f);
    }
    pkg[std::string_view{pkg}.find_first_of(":") == std::string_view::npos
            ? sizeof pkg - 1
            : std::string_view{pkg}.find(':')] = 0;
    const std::string path = "/sdcard/Android/data/" + std::string{pkg} + "/files/acnh-tex-" +
                             std::to_string(img.w) + "x" + std::to_string(img.h) + ".rgba";
    std::FILE* f = std::fopen(path.c_str(), "wb");
    const bool ok = f && std::fwrite(img.rgba.data(), 1, img.rgba.size(), f) == img.rgba.size();
    if (f)
        std::fclose(f);
    log += "tex: " + best.name + (ok ? " written " : " could not write ") + path + "\n";
#else
    (void)romfs, (void)last, (void)log;
#endif
}
} // namespace
#endif

void Publisher::BuildDiag(const EdenDsmodHostApi& host, const live::LiveSnapshot& s,
                          int64_t sample_us) {
    std::vector<std::string> l;
    const uint64_t heap_mib = s.heap_hi > s.heap_lo ? (s.heap_hi - s.heap_lo) >> 20 : 0;
    l.push_back(Fmt("main 0x%" PRIx64 " +0x%" PRIx64 "  reloc %" PRId64 "  heap 0x%" PRIx64
                    "..0x%" PRIx64 " (%" PRIu64 " MiB)",
                    s.main_base, s.main_size, s.reloc, s.heap_lo, s.heap_hi, heap_mib));
    const bool in_heap =
        s.main_dat && s.heap_hi > s.heap_lo && s.main_dat >= s.heap_lo && s.main_dat < s.heap_hi;
    l.push_back(Fmt("main.dat 0x%" PRIx64 " %s", s.main_dat,
                    !s.main_dat ? "(none)"
                    : in_heap   ? "in heap"
                                : "OUTSIDE heap range"));
    l.push_back(s.dead_pins.empty()
                    ? std::string{"pins: all match"}
                    : Fmt("pins dead (domains 0x%x): %s", s.dead_domains, s.dead_pins.c_str()));
    l.push_back(Fmt("save %s  personal %s  clock %s  lang %s %s  pos %s  player %d", Yn(s.save_ok),
                    Yn(s.personal_ok), Yn(s.clock_ok), Yn(s.lang_ok), s.lang_folder.c_str(),
                    Yn(s.pos_ok), s.player_no));
    l.push_back(Fmt("scene: phone %s %s  player %s %s  camera %s %s  talk %s", Yn(s.phone_ok),
                    s.phone.name.c_str(), Yn(s.player_ok), s.player.name.c_str(), Yn(s.camera_ok),
                    s.camera.name.c_str(), s.talk_label.empty() ? "-" : s.talk_label.c_str()));
    l.push_back(Fmt("apps: defs %zu  flags %s  grid %s (n %d cursor %d)  shown %zu (page %d)",
                    s.app_defs.size(), Yn(s.flags_ok), Yn(s.phone_ui.ok), s.phone_ui.count,
                    s.phone_ui.cursor, apps.size(), page));
    l.push_back("err: " + (s.diag.empty() ? std::string{"-"} : s.diag));
    l.push_back("npcs: " + (s.talk_probe.empty() ? std::string{"-"} : s.talk_probe));
    // the log line: once per change of everything above but the scene states (they move with
    // every step the player takes) and per talk partner, at most every 5 s
    uint64_t key = MixBytes(0xd1a9, s.talk_label.data(), s.talk_label.size());
    key = MixBytes(key, s.player.name.data(), s.player.name.size()); // the probe round reads it
    for (size_t i = 0; i < l.size(); ++i)
        if (i != 4)
            key = MixBytes(key, l[i].data(), l[i].size());
    key = Mix(key, (uint64_t(s.phone_ok) << 2) | (uint64_t(s.player_ok) << 1) | s.camera_ok);
    const uint64_t now = live::NowMs();
    if (key != diag_log_key && now - diag_log_ms >= 5000 && host.log) {
        diag_log_key = key;
        diag_log_ms = now;
        std::string line = "ACNH diag:";
        for (const auto& x : l)
            line += " | " + x;
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
    }
    if (!talk_trace.empty() && host.log) { // BuildScene's per-change talk lines (last sample)
        for (size_t i = 0, j; i < talk_trace.size(); i = j + 1) {
            j = talk_trace.find('\n', i);
            if (j == std::string::npos)
                j = talk_trace.size();
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                     ("ACNH talk: " + talk_trace.substr(i, j - i)).c_str());
        }
        talk_trace.clear();
    }
    TexTrace(services.romfs, tex_prop, card_trace);
    card_trace += TakeTalkCardLog();
    card_trace += ui::TakeGapLog(); // pictures that were missing (drawn as nothing)
    if (!card_trace.empty() && host.log) { // CardAnim's clock lines, picture builds, TexTrace's lines
        for (size_t i = 0, j; i < card_trace.size(); i = j + 1) {
            j = card_trace.find('\n', i);
            if (j == std::string::npos)
                j = card_trace.size();
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                     ("ACNH card: " + card_trace.substr(i, j - i)).c_str());
        }
        card_trace.clear();
    }
    l.push_back(Fmt("sample %" PRId64 " us  #%" PRIu64, sample_us, s.serial));
    if (!diag_on) { // the overlay's gate, every sample like every other published value
        if (host.publish_i64)
            host.publish_i64(host.userdata, "ui.diag", 0);
        return;
    }
    Out o;
    o.I("ui.diag", 1);
    o.I("acnh.diag.n", static_cast<int64_t>(l.size()));
    for (size_t i = 0; i < l.size(); ++i)
        o.T("acnh.diag." + std::to_string(i), l[i]);
    Emit(host, o);
}

#else
bool Publisher::DiagAction(std::string_view) {
    return false;
}
void Publisher::BuildDiag(const EdenDsmodHostApi&, const live::LiveSnapshot&, int64_t) {}
#endif
} // namespace acnh
