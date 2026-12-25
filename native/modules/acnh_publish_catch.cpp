// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: the personal save's caught lists grow at the end on a first catch and a repeat catch changes nothing, so a list that grew by one to three with its old entries in place names the catch
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

#include "acnh_catalog.h"
#include "acnh_critters.h"
#include "acnh_lang.h"

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {

using namespace pub;

namespace {

constexpr uint64_t CatchShowMs = 90000;
constexpr double StripX = 144, StripW = 332;

std::string CatchHours(uint32_t m, bool de) {
    const auto clock = [de](int h) {
        h %= 24;
        return de ? std::to_string(h) + " Uhr" : std::to_string(h % 12 ? h % 12 : 12) + (h < 12 ? " AM" : " PM");
    };
    m &= 0xffffff;
    if (m == 0xffffff)
        return de ? "Ganztägig" : "All day";
    int start = 0;
    while (start < 24 && ((m >> start) & 1))
        ++start;
    std::string out;
    for (int i = 0; i < 24;) {
        const int a = (start + i) % 24;
        if (!((m >> a) & 1)) {
            ++i;
            continue;
        }
        int n = 0;
        while (n < 24 && ((m >> ((a + n) % 24)) & 1))
            ++n;
        if (!out.empty())
            out += ", ";
        out += clock(a) + " - " + clock(a + n);
        i += n;
    }
    return out;
}

std::string ForcedCatch() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.catch", b) > 0 && b[0] && !(b[0] == '0' && !b[1]))
        return b;
#endif
    return {};
}

std::string Lower(std::string t) {
    for (char& c : t)
        c = c == '_' ? ' ' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return t;
}

}

void Publisher::BuildCatch(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    const uint64_t now = live::NowMs();
    for (int k = 0; k < 3; ++k) {
        const auto& got = s.caught[k];
        auto& last = catch_last[k];
        if (got.empty())
            continue; // WHY: a caught list never empties in play, so an empty one was not read
        if (catch_synced && got.size() > last.size() && got.size() <= last.size() + 3 &&
            std::equal(last.begin(), last.end(), got.begin())) {
            catch_k = k;
            catch_item = got.back();
            catch_at = now;
        }
        last = got;
    }
    if (!catch_synced && (!s.caught[0].empty() || !s.caught[1].empty() || !s.caught[2].empty()))
        catch_synced = true;
    int k = catch_k;
    uint16_t item = catch_item;
    if (k >= 0 && now - catch_at > CatchShowMs)
        k = catch_k = -1;
    const std::string forced = ForcedCatch();
    if (!forced.empty() && cat) {
        const int id = std::atoi(forced.c_str());
        const std::string want = Lower(forced);
        for (int kk = 0; kk < 3 && k < 0; ++kk)
            for (const auto& c : cat->CritterRows(kk))
                if ((id > 0 && c.item == id) || (id <= 0 && Lower(cat->ItemName(Lang::USen, c.item)) == want)) {
                    k = kk, item = c.item;
                    break;
                }
    }
    o_catch.Clear();
    int idx = -1;
    if (k >= 0 && cat) {
        const auto& all = cat->CritterRows(k);
        for (size_t i = 0; i < all.size(); ++i)
            if (all[i].item == item)
                idx = static_cast<int>(i);
    }
    const bool on = idx >= 0 && lang >= 0 && page == 5;
    o_catch.I("catch.on", on ? 1 : 0);
    const auto put = [&](const std::string& n, int v) { o_catch.I(n, on && v ? 1 : 0); };
    if (!on) {
        if (catch_kept.ints.size() > 1 && !catch_off_ms)
            catch_off_ms = now;
        if (catch_off_ms && now - catch_off_ms < static_cast<uint64_t>(motion::CloseCurveMs)) {
            o_catch = catch_kept;
            o_catch.SetI("catch.on", 0);
            return;
        }
        catch_kept.Clear();
        catch_off_ms = 0;
        for (const char* n : {"catch.kind", "catch.lead", "catch.name", "catch.pic", "catch.nook", "catch.p2",
                              "catch.p2.lab", "catch.months", "catch.where", "catch.band.in.txt"})
            o_catch.T(n, "");
        for (const char* n : {"catch.band.on", "catch.band.in", "catch.p2.on", "catch.tick.on", "catch.tick.x"})
            o_catch.I(n, 0);
        for (int i = 0; i < 12; ++i) {
            o_catch.I("catch.m." + std::to_string(i), 0);
            o_catch.I("catch.n." + std::to_string(i), 0);
        }
        return;
    }
    const auto& c = cat->CritterRows(k)[idx];
    const bool de = lang == static_cast<int>(Lang::EUde);
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    std::string nm = ItemTitle(s, c.item);
    if (!nm.empty() && nm[0] >= 'a' && nm[0] <= 'z')
        nm[0] = static_cast<char>(nm[0] - 'a' + 'A');
    o_catch.T("catch.kind", std::string{Key} + "ui/crit/cat/" + std::to_string(k) + "?s=34");
    const char v0 = static_cast<char>(std::tolower(static_cast<unsigned char>(nm.empty() ? 'x' : nm[0])));
    o_catch.T("catch.lead", de ? "Gefangen:" : std::string{"You caught "} + (std::string{"aeiou"}.find(v0) !=
                                                                                     std::string::npos ? "an" : "a"));
    o_catch.T("catch.name", nm + "!");
    const CritterInfo info = FindCritterInfo(*cat, k, c.item);
    int water = k == 0 ? 3 : 2;
    if (k == 1) {
        const std::string p = info.place[0];
        water = p.find("Pond") != std::string::npos                                             ? 1
                : p.find("Sea") != std::string::npos || p.find("Pier") != std::string::npos ? 2
                                                                                             : 0;
    }
    bool all_year = s.hemi >= 0;
    for (int mo = 1; mo <= 12 && all_year; ++mo)
        all_year = CritterHours(*cat, k, c.item, mo, s.hemi) != 0;
    o_catch.T("catch.pic", std::string{Key} + "ui/crit/wpic/" + std::to_string(k) + "/" + std::to_string(c.uid) +
                               (all_year ? "?w=332&h=420" : "?w=332&h=332") + "&full=1&water=" + std::to_string(water));
    const bool given = s.donated_ok && std::find(s.donated.begin(), s.donated.end(), c.item) != s.donated.end();
    const museum::Desk desk = MuseumDesk(s, static_cast<museum::Find>(k));
    const museum::Words say = museum::Say(desk, de);
    const bool lack = s.donated_ok && !given && desk != museum::Desk::Unread;
    put("catch.band.on", lack);
    put("catch.band.owl", lack && desk != museum::Desk::Nook);
    put("catch.band.nook", lack && desk == museum::Desk::Nook);
    o_catch.T("catch.band.txt", say.band);
    put("catch.band.in", given);
    o_catch.T("catch.band.in.txt", de ? "Schon im Museum" : "Already in the museum");
    {
        std::string w = info.place[de ? 1 : 0], h;
        const uint32_t hrs = s.hemi >= 0 && s.mo >= 1 && s.mo <= 12 ? CritterHours(*cat, k, c.item, s.mo, s.hemi) : 0;
        if (hrs)
            h = CatchHours(hrs, de);
        o_catch.T("catch.place", w);
        o_catch.T("catch.hours", h);
        put("catch.both", !w.empty() && !h.empty());
        o_catch.T("catch.where", w + (w.empty() || h.empty() ? "" : "  ·  ") + h);
    }
    const auto* it = cat->FindItem(c.item);
    const int64_t nook = it && it->price > 0 ? it->price / 4 : 0;
    o_catch.T("catch.nook", nook ? Num(nook) : "");
    put("catch.p2.on", k != 2 && nook);
    o_catch.T("catch.p2.lab", k == 0 ? "Flick" : k == 1 ? "C.J." : "");
    o_catch.T("catch.p2", k != 2 && nook ? Num(nook * 3 / 2) : "");
    uint32_t bits = 0;
    const bool known = s.hemi >= 0;
    for (int mo = 1; mo <= 12; ++mo) {
        const bool in = known && CritterHours(*cat, k, c.item, mo, s.hemi);
        if (in)
            bits |= 3u << (2 * (mo - 1));
        put("catch.m." + std::to_string(mo - 1), in);
        put("catch.n." + std::to_string(mo - 1), !in);
    }
    char hex[8];
    std::snprintf(hex, sizeof hex, "%06x", bits & 0xffffff);
    o_catch.T("catch.months", std::string{Key} + "ui/crit/hours?m=" + hex + "&w=" +
                                  std::to_string(static_cast<int>(StripW)) + "&h=26&every=2");
    const bool tick = s.clock_ok && s.mo >= 1 && s.mo <= 12;
    put("catch.tick.on", tick);
    const double q = StripW / 12;
    o_catch.I("catch.tick.x", tick ? static_cast<int64_t>(StripX + (s.mo - 1 + 0.5) * q - 4) : 0);
    catch_kept = o_catch;
    catch_off_ms = 0;
}

}
