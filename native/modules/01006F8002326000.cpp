// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: every callback catches everything: an exception escaping a module callback takes the emulator down

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "acnh_catalog.h"
#include "acnh_config.h"
#include "acnh_flavor.h"
#include "acnh_font.h"
#include "acnh_lang.h"
#include "acnh_live.h"
#include "acnh_map.h"
#include "acnh_msbt.h"
#include "acnh_ahead.h"
#include "acnh_pics_log.h"
#include "acnh_pack.h"
#include "acnh_romfs.h"
#include "acnh_tex.h"
#include "acnh_types.h"
#include "acnh_ui_theme.h"
#include "acnh_ui_art.h"
#include "core/mods/modules/dsmod_module_sdk.h"

namespace {
using namespace dsmod_sdk::int_types;

constexpr u64 TitleId = UINT64_C(0x01006F8002326000);
// WHY: 3.0.3 (update v2228224) main: the first 16 bytes of the build id, the rest zero
constexpr std::string_view BuildId303 = "ff1d1c05670db6021c85b624a710b963";
constexpr std::string_view KeyPrefix = "module:acnh/";

bool MatchesBuild(std::string_view hex) {
    if (hex.size() < BuildId303.size())
        return false;
    for (size_t i = 0; i < hex.size(); ++i) {
        const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(hex[i])));
        if (i < BuildId303.size() ? c != BuildId303[i] : c != '0')
            return false;
    }
    return true;
}

std::string BuildHex(const EdenDsmodHostApi& h) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    for (const u8 b : h.build_id) {
        out += digits[b >> 4];
        out += digits[b & 15];
    }
    return out;
}

class Module {
public:
    explicit Module(const EdenDsmodHostApi& api)
        : host{api}, romfs{&api}, catalog{romfs}, fonts{romfs},
          font_epoch_host{(api.capabilities & EDEN_DSMOD_CAP_FONT_EPOCH) != 0},
          art{romfs, catalog, fonts,
              acnh::Art::Sources{[this](std::vector<u8>& jpeg, u64& rev) {
                                     return live && acnh::LivePassportJpeg(live, jpeg, rev);
                                 },
                                 [this] {
                                     const int l = live ? acnh::LiveLanguage(live) : -1;
                                     return l >= 0 && l < static_cast<int>(acnh::Lang::Count)
                                                ? static_cast<acnh::Lang>(l)
                                                : acnh::Lang::USen;
                                 }}},
          build_ok{MatchesBuild(BuildHex(api))}, ver_idx{acnh::flavor::BuildIndex(BuildHex(api))} {
        services.romfs = &romfs;
        services.catalog = &catalog;
        services.fonts = &fonts;
        services.image_activity_ms = &image_activity_ms;
        services.image_inflight = &image_inflight;
        services.ahead_own = &ahead_own;
        acnh::MapSetFonts(&fonts);
        // WHY: other builds have other memory layouts: text-only mode reads no game memory, only the romfs font and the version index
        if (build_ok)
            live = acnh::LiveCreate(api, services);
        fonts.SetLanguageCodepoints([this](std::string_view folder) {
            std::vector<u32> out;
            if (folder == "flavor")
                return acnh::flavor::CodepointsAll();
            const acnh::Lang l = acnh::LangFromFolder(folder, acnh::Lang::Count);
            if (l == acnh::Lang::Count)
                return out;
            if (!build_ok)
                return acnh::flavor::Codepoints(l);
            std::vector<bool> seen(0x10000, false);
            for (const char* group : {"String", "LayoutMsg"})
                for (const auto& path : catalog.MessagePaths(l, group)) {
                    const auto m = catalog.Message(l, path);
                    if (!m)
                        continue;
                    for (const auto& [label, raw] : m->All()) {
                        const std::string text = acnh::Msbt::ToUtf8(raw);
                        for (size_t i = 0; i < text.size();) {
                            const char32_t c = acnh::NextCodepoint(text, i);
                            if (c >= 0x20 && c < 0x10000)
                                seen[c] = true;
                        }
                    }
                }
            for (const u32 c : acnh::flavor::Codepoints(l))
                if (c < 0x10000)
                    seen[c] = true;
            for (u32 c = 0x20; c < 0x10000; ++c)
                if (seen[c])
                    out.push_back(c);
            return out;
        });
    }
    ~Module() {
        if (font_prewarm.joinable())
            font_prewarm.join();
        acnh::LiveDestroy(live);
        acnh::MapSetFonts(nullptr);
    }
    Module(const Module&) = delete;
    Module& operator=(const Module&) = delete;

    void Sample(const EdenDsmodHostApi& h) {
        host = h;
        Publish("acnh.build_ok", build_ok ? 1 : 0);
        Publish("acnh.ver.idx", ver_idx);
        if (host.publish_text) {
            if (ver_run.empty())
                ver_run = BuildHex(h).substr(0, BuildId303.size());
            host.publish_text(host.userdata, "acnh.ver.run", ver_run.c_str());
            host.publish_text(host.userdata, "acnh.ver.need", BuildId303.data());
        }
        Publish("acnh.font", font_ok.load() ? 1 : 0);
        {
            const uint64_t now = acnh::live::NowMs();
            if (!boot_ms)
                boot_ms = now;
            boot_shown = boot_shown || now - boot_ms > BootMaxMs ||
                         (font_ok.load() && boot_art.load() == (1u << BootArt.size()) - 1 &&
                          now - boot_art_ms.load() > BootUploadMs);
            Publish("boot.art", boot_shown ? 1 : 0);
        }
        if (font_epoch_host)
            WatchFontLanguage();
        {
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now().time_since_epoch())
                                .count();
            const int n = std::max(1, acnh::flavor::WaitCount());
            Publish("ui.wait.i", static_cast<int64_t>((ms / 4000) % n));
        }
#if EDEN_ACNH_DIAGNOSTICS
        Publish("core.img.n", static_cast<int64_t>(img_count.load()));
        Publish("core.img.fail", static_cast<int64_t>(img_fail.load()));
        Publish("core.img.us_last", static_cast<int64_t>(img_us_last.load()));
        Publish("core.img.us_max", static_cast<int64_t>(img_us_max.load()));
        Publish("core.img.us_total", static_cast<int64_t>(img_us_total.load()));
        Publish("core.img.cache_kb", static_cast<int64_t>(art.CachedBytes() / 1024));
        const auto t0 = std::chrono::steady_clock::now();
#endif
        if (live)
            acnh::LiveSample(live, h);
        else
            Publish("clock.night", 0); // WHY: the runtime drops every value that reads a missing one, and each theme colour reads this one
#if EDEN_ACNH_DIAGNOSTICS
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(
                            std::chrono::steady_clock::now() - t0)
                            .count();
        Publish("core.sample_us", us);
#endif
    }
    void Tick(const EdenDsmodHostApi& h) {
        if (live)
            acnh::LiveTick(live, h);
    }
    void Configure(const EdenDsmodHostExtensions* ext) {
        if (ext && ext->version == EDEN_DSMOD_EXT_VERSION && ext->abi_hash == EDEN_DSMOD_EXT_HASH &&
            ext->struct_size >= sizeof(*ext))
            acnh::SetAstcDecoder(ext->userdata, ext->decode_astc);
    }
    void ConfigureWrite(const EdenDsmodHostWriteApi* w) {
        if (w && w->version == EDEN_DSMOD_WRITE_EXT_VERSION &&
            w->struct_size == sizeof(EdenDsmodHostWriteApi) &&
            w->abi_hash == EDEN_DSMOD_WRITE_EXT_HASH && w->write_batch && live)
            acnh::LiveSetWriteApi(live, *w);
    }
    bool Action(const char* action, s64 argument) {
        return live && action && acnh::LiveAction(live, action, argument);
    }

    // WHY: the host calls this on its asset worker thread
    bool LoadImage(const EdenDsmodHostApi* image_host, const char* key, void* receiver,
                   EdenDsmodImageSink sink) {
        if (!image_host || !key || !sink)
            return false;
        const std::string_view k{key};
        if (!k.starts_with(KeyPrefix))
            return false;
        auto logical = k.substr(KeyPrefix.size());
#if EDEN_ACNH_DIAGNOSTICS
        const auto t0 = std::chrono::steady_clock::now();
#endif
        image_activity_ms.store(acnh::live::NowMs());
        image_inflight.fetch_add(1);
        struct Done {
            Module& m;
            ~Done() {
                const uint64_t now = acnh::live::NowMs();
                m.image_activity_ms.store(now);
                m.image_inflight.fetch_sub(1);
                for (size_t i = 0; i < BootArt.size(); ++i)
                    if (key.starts_with(BootArt[i]) && !(m.boot_art.fetch_or(1u << i) & (1u << i)))
                        m.boot_art_ms.store(now);
            }
            std::string_view key;
        } done{*this, logical};
        acnh::Image img;
        bool ok;
        if (acnh::theme::Sentinel(logical, img)) {
            sink(receiver, 1, 1, img.rgba.data(), img.rgba.size());
            return true;
        }
        struct PicsLine {
            const EdenDsmodHostApi* host;
            std::string_view key;
            const acnh::Image& img;
            bool on;
            std::string_view how = "FAILED";
            uint64_t began = on ? acnh::live::NowMs() : 0;
            std::chrono::steady_clock::time_point start = on ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
            ~PicsLine() {
                if (!on || !host->log)
                    return;
                try {
                    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
                    host->log(host->userdata, EDEN_DSMOD_LOG_INFO, acnh::pics::Line(began, static_cast<uint64_t>(us), how, img.w, img.h, key).c_str());
                } catch (...) {
                }
            }
        } pics{image_host, logical, img, acnh::pics::On(acnh::live::NowMs())};
        ahead_own.Saw(logical);
        const auto gave = [this, &img, asked = logical] { ahead_own.Gave(asked, static_cast<size_t>(img.w) * static_cast<size_t>(img.h) * 4); };
        // WHY: runtime 17 hosts ask for a paged font atlas as "module:acnh/font/<spec>?p=<n>"
        int font_page = -1;
        if (logical.starts_with("font/")) {
            if (const auto q = logical.find("?p="); q != std::string_view::npos) {
                const auto digits = logical.substr(q + 3);
                if (digits.empty() || digits.size() > 4 ||
                    digits.find_first_not_of("0123456789") != std::string_view::npos)
                    return false;
                font_page = std::stoi(std::string{digits});
                logical = logical.substr(0, q);
            }
        }
        // WHY: the host drops pictures and asks again; photo and map keys follow the save and do not name all they show, and the font has its own store
        const bool keep = build_ok && !logical.starts_with("photo/") && !logical.starts_with("map/") &&
                          !logical.starts_with("font/");
        const std::string kept_key =
            keep ? std::string{logical} + '#' + std::to_string(static_cast<int>(art.Language())) : "";
        if (keep && packed.Get(kept_key, img)) {
            pics.how = "kept";
            sink(receiver, static_cast<u32>(img.w), static_cast<u32>(img.h), img.rgba.data(), img.rgba.size());
            gave();
            return true;
        }
        // WHY: the host keeps 64 MB of pictures and one full page is 5 MB, so a page's paper is asked for in row pieces ("<key>?rows=<y>-<h>")
        int row_at = 0, row_n = 0;
        if (const auto q = logical.find("rows="); q != std::string_view::npos && q > 0) {
            if (std::sscanf(std::string{logical.substr(q)}.c_str(), "rows=%d-%d", &row_at, &row_n) != 2 ||
                row_at < 0 || row_n <= 0)
                return false;
            logical = logical.substr(0, q - 1);
        }
        if (!build_ok && !logical.starts_with("font/"))
            ok = false; // WHY: another build's romfs is not mapped: text-only mode serves the font only
        else if (!build_ok)
            ok = logical.find('?') == std::string_view::npos &&
                 art.Load("font/" + FlavorFontSpec(std::string{logical.substr(5)}), img);
        else if (logical.starts_with("map/"))
            ok = acnh::MapLoadImage(romfs, logical, img);
        else if (logical.starts_with("font/") && font_lang_index.load() >= 0 &&
                 logical.find('?') == std::string_view::npos)
            ok = art.Load(
                "font/" + EffectiveFontSpec(std::string{logical.substr(5)}, font_lang_index.load()),
                img);
        else if (row_n) {
            ok = art.LoadRows(logical, row_at, row_n, img);
            row_n = 0;
        } else
            ok = art.Load(logical, img);
        if (ok && font_page >= 0) {
            const int y0 = font_page * static_cast<int>(acnh::AtlasPageRows);
            const int rows = std::min(img.h - y0, static_cast<int>(acnh::AtlasPageRows));
            if (rows <= 0) {
                ok = false;
            } else {
                acnh::Image page{img.w, rows};
                std::memcpy(page.rgba.data(), img.At(0, y0), page.rgba.size());
                img = std::move(page);
            }
        }
        if (ok && row_n) {
            acnh::Image part{img.w, std::min(row_n, img.h - row_at)};
            if (!part.Empty())
                std::memcpy(part.rgba.data(), img.At(0, row_at), part.rgba.size());
            img = std::move(part);
        }
        ok = ok && !img.Empty();
#if EDEN_ACNH_DIAGNOSTICS
        const auto us = static_cast<u64>(std::chrono::duration_cast<std::chrono::microseconds>(
                                             std::chrono::steady_clock::now() - t0)
                                             .count());
        img_count.fetch_add(1);
        img_us_last.store(us);
        img_us_total.fetch_add(us);
        for (u64 m = img_us_max.load(); us > m && !img_us_max.compare_exchange_weak(m, us);) {
        }
        if (image_host->log) {
            char line[384];
            std::snprintf(line, sizeof line, "ACNH load_image %s: %s %dx%d %llu us",
                          std::string{logical}.c_str(), ok ? "ok" : "FAILED", img.w, img.h,
                          static_cast<unsigned long long>(us));
            image_host->log(image_host->userdata,
                            ok ? EDEN_DSMOD_LOG_DEBUG : EDEN_DSMOD_LOG_WARNING, line);
        }
#endif
        if (!ok) {
#if EDEN_ACNH_DIAGNOSTICS
            img_fail.fetch_add(1);
#endif
            return false;
        }
        pics.how = "drawn";
        sink(receiver, static_cast<u32>(img.w), static_cast<u32>(img.h), img.rgba.data(),
             img.rgba.size());
        if (keep)
            packed.Put(kept_key, img);
        gave();
        return true;
    }

    static std::string FlavorFontSpec(const std::string& spec) {
        const auto canon = acnh::Fonts::CanonicalSpec(spec);
        if (!canon)
            return spec;
        return canon->substr(0, canon->rfind(':')) + ":flavor";
    }

    // WHY: the CJK cap steps down until the atlas fits the host's 16 MiB image limit
    std::string EffectiveFontSpec(const std::string& spec, int lang_index) {
        if (lang_index < 0 || lang_index >= static_cast<int>(acnh::Lang::Count) ||
            !acnh::LangIsCjk(static_cast<acnh::Lang>(lang_index)))
            return spec;
        const auto canon = acnh::Fonts::CanonicalSpec(spec);
        if (!canon || !canon->ends_with(":latin"))
            return spec;
        const std::string folder{acnh::LangFolder(static_cast<acnh::Lang>(lang_index))};
        const std::string cache_key = *canon + "#" + folder;
        {
            std::scoped_lock lock{font_mutex};
            if (const auto it = font_effective.find(cache_key); it != font_effective.end())
                return it->second;
        }
        const std::string face = canon->substr(0, canon->find(':'));
        int cap = std::stoi(canon->substr(face.size() + 1));
        std::string eff = spec;
        for (; cap >= 16; cap -= 4) {
            const std::string s = face + ":" + std::to_string(cap) + ":" + folder;
            if (const auto a = fonts.Atlas(s); a && !a->atlas.Empty()) {
                eff = s;
                break;
            }
        }
        std::scoped_lock lock{font_mutex};
        font_effective[cache_key] = eff;
        return eff;
    }

    bool DecodeFont(const u8* bytes, size_t size, void* receiver, EdenDsmodFontSink sink) {
        if (!bytes || !sink || size == 0 || size > 256)
            return false;
        std::string spec{reinterpret_cast<const char*>(bytes), size};
        while (!spec.empty() && std::isspace(static_cast<unsigned char>(spec.back())))
            spec.pop_back();
        // WHY: the host retries a declined decode about once a second, 30 times, then never asks again: decline through attempt 29 and decide on the last; runtime 18 hosts ask again when "__font_epoch" changes
        int decoded_set = -1;
        if (!build_ok) {
            spec = FlavorFontSpec(spec);
        } else {
            const int l = live ? acnh::LiveLanguage(live) : -1;
            if (l < 0 && !font_epoch_host && ++font_attempts < 29)
                return false;
            {
                std::scoped_lock lock{font_mutex};
                font_base_spec = spec;
            }
            decoded_set = FontSetOf(l);
            spec = EffectiveFontSpec(spec, l);
            if (decoded_set >= 0 && !spec.ends_with(acnh::LangFolder(static_cast<acnh::Lang>(l))))
                return false;
        }
        const auto atlas = fonts.Atlas(spec);
        if (!atlas || atlas->glyphs.empty())
            return false;
        font_lang_index.store(decoded_set);
        font_set.store(decoded_set);
        font_ok.store(true);
        sink(receiver, atlas->line_height, atlas->first_codepoint, atlas->glyphs.data(),
             static_cast<u32>(atlas->glyphs.size()));
        return true;
    }

    static int FontSetOf(int lang) {
        return lang >= 0 && lang < static_cast<int>(acnh::Lang::Count) &&
                       acnh::LangIsCjk(static_cast<acnh::Lang>(lang))
                   ? lang
                   : -1;
    }

    // WHY: a CJK set is about 65000 glyphs, so its atlas is built off the tick thread; runtime 18 hosts call decode_font again when "__font_epoch" counts up
    void WatchFontLanguage() {
        Publish("__font_epoch", font_epoch.load());
        if (!build_ok || !font_ok.load() || font_prewarm_busy.load())
            return;
        const int l = live ? acnh::LiveLanguage(live) : -1;
        if (l < 0)
            return;
        const int want = FontSetOf(l);
        if (want == font_set.load() || want == font_requested.load())
            return;
        std::string base;
        {
            std::scoped_lock lock{font_mutex};
            base = font_base_spec;
        }
        if (base.empty())
            return;
        if (font_prewarm.joinable())
            font_prewarm.join();
        if (acnh::live::NowMs() < font_retry_ms.load())
            return;
        const auto log = host.log;
        void* const log_userdata = host.userdata;
        font_requested.store(want);
        font_prewarm_busy.store(true);
        try {
            font_prewarm = std::thread([this, base, l, log, log_userdata] {
                bool ready = false;
                try {
                    const std::string eff = EffectiveFontSpec(base, l);
                    const auto atlas = fonts.Atlas(eff);
                    ready = atlas && !atlas->atlas.Empty() && !atlas->glyphs.empty() &&
                            (FontSetOf(l) < 0 ||
                             eff.ends_with(acnh::LangFolder(static_cast<acnh::Lang>(l))));
                } catch (...) {
                    // WHY: an exception escaping a std::thread calls std::terminate and takes the host down
                }
                if (ready) {
                    font_epoch.fetch_add(1);
                } else {
                    font_requested.store(-2);
                    font_retry_ms.store(acnh::live::NowMs() + 1000);
                    if (log) {
                        try {
                            log(log_userdata, EDEN_DSMOD_LOG_WARNING,
                                "ACNH font refresh failed; will retry");
                        } catch (...) {
                        }
                    }
                }
                font_prewarm_busy.store(false);
            });
        } catch (...) {
            font_requested.store(-2);
            font_retry_ms.store(acnh::live::NowMs() + 1000);
            font_prewarm_busy.store(false);
            throw;
        }
    }

    bool LoadData(const char* key, void* receiver, EdenDsmodDataSink sink) {
        if (!key || !sink)
            return false;
        const std::string_view k{key};
        if (!k.starts_with(KeyPrefix))
            return false;
        const auto logical = k.substr(KeyPrefix.size());
        if (logical.starts_with("font/")) {
            const auto spec = acnh::Fonts::CanonicalSpec(logical.substr(5));
            if (!spec)
                return false;
            sink(receiver, reinterpret_cast<const u8*>(spec->data()), spec->size());
            return true;
        }
        return false;
    }

private:
    void Publish(const char* name, int64_t v) {
        if (host.publish_i64)
            host.publish_i64(host.userdata, name, v);
    }

    EdenDsmodHostApi host;
    acnh::Romfs romfs;
    acnh::Catalog catalog;
    acnh::Fonts fonts;
    int font_attempts = 0;
    const bool font_epoch_host;
    std::atomic<s64> font_epoch{0};
    std::atomic<int> font_set{-2};
    std::atomic<int> font_requested{-2};
    std::atomic<bool> font_prewarm_busy{false};
    std::atomic<uint64_t> font_retry_ms{0};
    std::thread font_prewarm;
    std::string font_base_spec;
    std::atomic<int> font_lang_index{
        -1};
    std::mutex font_mutex;
    std::map<std::string, std::string> font_effective;
    acnh::Art art;
    acnh::PackedPictures packed{48u << 20};
    acnh::Services services;
    acnh::Live* live = nullptr;
    bool build_ok = false;
    std::string ver_run;
    int ver_idx = -1;
    std::atomic<bool> font_ok{false};
#if EDEN_ACNH_DIAGNOSTICS
    std::atomic<u64> img_count{0}, img_fail{0}, img_us_last{0}, img_us_max{0}, img_us_total{0};
#endif
    static constexpr std::array<std::string_view, 5> BootArt = {
        "bg/", "ui/nav/panel", "ui/title/logo", "ui/wait/loadicon?part=map", "ui/wait/loadicon?part=pin"};
    static constexpr uint64_t BootMaxMs = 12000, BootUploadMs = 150;
    uint64_t boot_ms = 0;
    bool boot_shown = false;
    std::atomic<uint64_t> image_activity_ms{0};
    std::atomic<int> image_inflight{0};
    acnh::ahead::Learned ahead_own;
    std::atomic<unsigned> boot_art{0};
    std::atomic<uint64_t> boot_art_ms{0};
};

EdenDsmodBool SupportsBuild(const char* build_id) {
    return build_id && (MatchesBuild(build_id) || acnh::flavor::BuildIndex(build_id) >= 0)
               ? EDEN_DSMOD_TRUE
               : EDEN_DSMOD_FALSE;
}

void* Create(const EdenDsmodHostApi* host, const char*) {
    try {
        if (!dsmod_sdk::HostAbiMatches(host) || host->title_id != TitleId || !host->read_memory)
            return nullptr;
        return new Module{*host};
    } catch (...) {
        return nullptr;
    }
}

void Destroy(void* p) {
    try {
        delete static_cast<Module*>(p);
    } catch (...) {
    }
}

void SampleCallback(void* p, const EdenDsmodHostApi* host) {
    static std::atomic_flag reported = ATOMIC_FLAG_INIT;
    try {
        if (p && host)
            static_cast<Module*>(p)->Sample(*host);
    } catch (...) {
        if (!reported.test_and_set() && host && host->log)
            host->log(host->userdata, EDEN_DSMOD_LOG_ERROR, "ACNH DSMod sample callback failed");
    }
}

void TickCallback(void* p, const EdenDsmodHostApi* host) {
    try {
        if (p && host)
            static_cast<Module*>(p)->Tick(*host);
    } catch (...) {
    }
}

void ConfigureCallback(void* p, const EdenDsmodHostExtensions* ext) {
    try {
        if (p)
            static_cast<Module*>(p)->Configure(ext);
    } catch (...) {
    }
}

void ConfigureWriteCallback(void* p, const EdenDsmodHostWriteApi* w) {
    try {
        if (p)
            static_cast<Module*>(p)->ConfigureWrite(w);
    } catch (...) {
    }
}

EdenDsmodBool ActionCallback(void* p, const char* action, std::int64_t argument) {
    try {
        if (p && static_cast<Module*>(p)->Action(action, argument))
            return EDEN_DSMOD_TRUE;
    } catch (...) {
    }
    return EDEN_DSMOD_FALSE;
}

EdenDsmodBool LoadImageCallback(void* p, const EdenDsmodHostApi* host, const char* key,
                                void* receiver, EdenDsmodImageSink sink) {
    try {
        if (p && static_cast<Module*>(p)->LoadImage(host, key, receiver, sink))
            return EDEN_DSMOD_TRUE;
    } catch (...) {
    }
    return EDEN_DSMOD_FALSE;
}

EdenDsmodBool DecodeFontCallback(void* p, const std::uint8_t* bytes, size_t size, void* receiver,
                                 EdenDsmodFontSink sink) {
    try {
        if (p && static_cast<Module*>(p)->DecodeFont(bytes, size, receiver, sink))
            return EDEN_DSMOD_TRUE;
    } catch (...) {
    }
    return EDEN_DSMOD_FALSE;
}

EdenDsmodBool LoadDataCallback(void* p, const EdenDsmodHostApi*, const char* key, void* receiver,
                               EdenDsmodDataSink sink) {
    try {
        if (p && static_cast<Module*>(p)->LoadData(key, receiver, sink))
            return EDEN_DSMOD_TRUE;
    } catch (...) {
    }
    return EDEN_DSMOD_FALSE;
}

const EdenDsmodModuleApi ModuleApi{EDEN_DSMOD_MODULE_ABI_VERSION,
                                   sizeof(EdenDsmodModuleApi),
                                   0,
                                   EDEN_DSMOD_MODULE_ABI_HASH,
                                   TitleId,
                                   "Animal Crossing: New Horizons DSMod",
                                   EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ,
                                   &SupportsBuild,
                                   &Create,
                                   &Destroy,
                                   &SampleCallback,
                                   &TickCallback};
const EdenDsmodModuleExtensions ModuleExtensions{
    EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions),
    EDEN_DSMOD_EXT_HASH,    &ConfigureCallback,
    &ActionCallback,        &LoadImageCallback};
const EdenDsmodFontExtensions FontExtensions{EDEN_DSMOD_FONT_EXT_VERSION,
                                             sizeof(EdenDsmodFontExtensions),
                                             EDEN_DSMOD_FONT_EXT_HASH, &DecodeFontCallback};
const EdenDsmodModuleDataExtensions DataExtensions{EDEN_DSMOD_DATA_EXT_VERSION,
                                                   sizeof(EdenDsmodModuleDataExtensions),
                                                   EDEN_DSMOD_DATA_EXT_HASH, &LoadDataCallback};
const EdenDsmodModuleWriteExtensions WriteExtensions{
    EDEN_DSMOD_WRITE_EXT_VERSION, sizeof(EdenDsmodModuleWriteExtensions), EDEN_DSMOD_WRITE_EXT_HASH,
    &ConfigureWriteCallback};
}

DSMOD_SDK_EXPORT_MODULE(ModuleApi)
DSMOD_SDK_EXPORT_EXTENSIONS(ModuleExtensions)
DSMOD_SDK_EXPORT_FONT_EXTENSIONS(FontExtensions)
DSMOD_SDK_EXPORT_DATA_EXTENSIONS(DataExtensions)
DSMOD_SDK_EXPORT_WRITE_EXTENSIONS(WriteExtensions)
