// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: the personal save's caught lists grow at the end on a first catch and a repeat catch changes nothing, so a list that grew by one to three with its old entries in place names the catch
#include "acnh_motion.h"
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
constexpr int kMomentsVersion = 2;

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
            for (const auto& c : cat->Critters(kk))
                if ((id > 0 && c.item == id) || (id <= 0 && Lower(cat->ItemName(Lang::USen, c.item)) == want)) {
                    k = kk, item = c.item;
                    break;
                }
    }
    o_catch.Clear();
    int idx = -1;
    if (k >= 0 && cat) {
        const auto& all = cat->Critters(k);
        for (size_t i = 0; i < all.size(); ++i)
            if (all[i].item == item)
                idx = static_cast<int>(i);
    }
    const bool on = idx >= 0 && lang >= 0 && page == 5;
    o_catch.I("catch.on", on ? 1 : 0);
    const auto put = [&](const std::string& n, int v) { o_catch.I(n, on && v ? 1 : 0); };
    if (!on) {
        for (const char* n : {"catch.kind", "catch.lead", "catch.name", "catch.pic", "catch.nook", "catch.p2",
                              "catch.p2.lab", "catch.months", "catch.where", "catch.band.in.txt", "catch.band.on.txt"})
            o_catch.T(n, "");
        for (const char* n : {"catch.band.on", "catch.band.in", "catch.p2.on", "catch.tick.on", "catch.tick.x", "catch.mus.pct", "catch.mus.on"})
            o_catch.I(n, 0);
        for (int i = 0; i < 12; ++i) {
            o_catch.I("catch.m." + std::to_string(i), 0);
            o_catch.I("catch.n." + std::to_string(i), 0);
        }
        return;
    }
    const auto& c = cat->Critters(k)[idx];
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
    o_catch.T("catch.pic", std::string{Key} + "ui/crit/wpic/" + std::to_string(k) + "/" + std::to_string(c.uid) +
                               "?w=332&h=332&full=1&water=" + std::to_string(water));
    const bool given = catch_k < 0 && s.donated_ok &&
                       std::find(s.donated.begin(), s.donated.end(), c.item) != s.donated.end();
    put("catch.band.on", !given);
    put("catch.band.in", given);
    {
        LoadBook();
        std::vector<uint16_t> in_book(book_items[k].begin(), book_items[k].end());
        if (in_book.empty())
            for (const int i : book_art[k])
                in_book.push_back(cat->Critters(k)[static_cast<size_t>(i)].item);
        int got = 0;
        for (const uint16_t it : in_book)
            got += std::find(s.donated.begin(), s.donated.end(), it) != s.donated.end() ? 1 : 0;
        const std::string of = std::to_string(got) + (de ? " von " : " of ") + std::to_string(in_book.size());
        const char* kind = k == 0 ? (de ? " Insekten" : " insects") : k == 1 ? (de ? " Fischen" : " fish") : (de ? " Meerestieren" : " sea creatures");
        const bool counts = s.donated_ok && !in_book.empty();
        o_catch.T("catch.band.in.txt", counts ? (de ? "Im Museum: " : "In the museum: ") + of + kind
                                              : de ? "Schon im Museum" : "Already in the museum");
        o_catch.T("catch.band.on.txt", counts ? (de ? "Neu f\xC3\xBC" "rs Museum: " : "New for the museum: ") + of + kind
                                              : de ? "Neu f\xC3\xBC" "rs Museum" : "New for the museum");
        const int64_t want = counts ? got * 1000 / static_cast<int64_t>(in_book.size()) : 0;
        // WHY: a donation made while the card is up eases the fill over motion::PopMs; the first value seen never moves (MOTION-LIMITS: NoPop)
        static int64_t from = -1, to = -1;
        static uint64_t t0 = 0;
        const uint64_t now = live::NowMs();
        if (to < 0 || want < to)
            from = to = want, t0 = 0;
        else if (want > to)
            from = to, to = want, t0 = now;
        const double f = t0 ? std::min(1.0, static_cast<double>(now - t0) / motion::PopMs) : 1.0;
        const double e = 1 - (1 - f) * (1 - f) * (1 - f);
        o_catch.I("catch.mus.pct", from + static_cast<int64_t>((to - from) * e));
        o_catch.I("catch.mus.on", counts ? 1 : 0);
    }
    {
        std::string w = info.place[de ? 1 : 0];
        const uint32_t hrs = s.hemi >= 0 && s.mo >= 1 && s.mo <= 12 ? CritterHours(*cat, k, c.item, s.mo, s.hemi) : 0;
        if (hrs)
            w += (w.empty() ? "" : "  ·  ") + CatchHours(hrs, de);
        o_catch.T("catch.where", w);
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
}

}
