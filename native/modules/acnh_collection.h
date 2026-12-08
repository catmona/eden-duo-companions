// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The Collection, opened from Pockets: its tabs, and the art guide's list, choice, motion and measures
// (no game access, so a PC test can run it). Data: acnh_collection_data.h.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "acnh_collection_data.h"

namespace acnh::coll {

inline constexpr std::array Tabs{14, 15}; ///< page numbers (ui.pg): art, flowers; page_coll.py TABS
inline constexpr int Closed = 100;        ///< ui.coll: closed again; Closed + tab: reached by a tab

struct Place {
    double x, y, w, h;
};

/// The white photo frame round every picture (ui/coll/pic): its width outside the picture.
inline constexpr double Frame = 15;

/// Where the picture itself is drawn inside its w x h place: room for the frame and its shadow;
/// `top` = at the top of the place, level with a text column beside it (art page, fix14).
inline Place FitIn(const Artwork& a, int w, int h, bool top = false) {
    const double m = Frame + 6;
    (void)a.statue;
    const double k = std::min((w - 2 * m) / a.w, (h - 2 * m) / a.h);
    const double pw = std::round(a.w * k), ph = std::round(a.h * k);
    return {std::round((w - pw) / 2), top ? m - 6 : std::round((h - ph) / 2), pw, ph};
}

class ArtPage {
public:
    static constexpr int N = static_cast<int>(Artworks.size());
    static constexpr int Cols = 9, CellW = 129, CellH = 88;
    static constexpr int PicW = 264, PicH = 302, OneW = 528, RingBox = 80, Steps = 12, Badge = 62;

    std::vector<std::pair<std::string, int64_t>> ints;
    std::vector<std::pair<std::string, std::string>> texts;

    ArtPage() {
        List(0);
    }
    /// What the museum has, and fakes in the pockets; `known_` false = nothing read yet, nothing faded.
    void Set(const std::array<bool, N>& have_, const std::array<bool, N>& bad_, bool known_, int64_t ms) {
        if (have == have_ && bad == bad_ && known == known_)
            return;
        have = have_;
        bad = bad_;
        known = known_;
        if (!known)
            missing = false;
        List(missing ? ms : 0);
        dirty = true;
    }
    bool Pick(int64_t cell, int64_t ms) {
        if (cell < 0 || cell >= static_cast<int64_t>(list.size()))
            return false;
        if (list[cell] != sel) {
            const auto [x, y] = Hand(ms);
            sel = list[cell];
            from_x = x;
            from_y = y;
            hand_ms = pop_ms = ms;
            dirty = true;
        }
        return true;
    }
    bool Filter(bool m, int64_t ms) {
        if (!known || m == missing)
            return known;
        const int old = sel;
        const auto [x, y] = Hand(ms);
        missing = m;
        List(ms);
        from_x = x;
        from_y = y;
        hand_ms = ms;
        if (sel != old)
            pop_ms = ms;
        dirty = true;
        return true;
    }
    /// The page opens: the picture springs up and the rings draw themselves.
    void Open(int64_t ms) {
        pop_ms = ms;
        hand_ms = list_ms = Never;
        dirty = true;
    }
    const Artwork& Sel() const {
        return Artworks[sel];
    }
    int Have() const {
        return static_cast<int>(std::count(have.begin(), have.end(), true));
    }

    /// Writes ints and texts; false = nothing changed since the last call.
    bool Facts(int64_t ms) {
        const bool moving = ms - pop_ms < PopEnd || ms - hand_ms < HandMs || ms - list_ms < ListMs + 100;
        if (!dirty && !moving && !moved)
            return false;
        moved = moving; // one more call after the motion writes the values at rest
        dirty = false;
        ints.clear();
        texts.clear();
        const auto I = [&](std::string n, double v) { ints.emplace_back(std::move(n), std::llround(v)); };
        const auto T = [&](std::string n, std::string v) { texts.emplace_back(std::move(n), std::move(v)); };
        I("art.known", known);
        I("art.miss", known && missing);
        I("art.all", known && !missing); // both 0 = unread: no filter
        I("art.n", static_cast<double>(list.size()));
        T("art.count", std::to_string(Have()) + " / " + std::to_string(N));
        const double gone = Left(static_cast<double>(ms - list_ms), ListMs);
        for (int i = 0; i < N; ++i) {
            const std::string p = "art." + std::to_string(i) + ".";
            if (i >= static_cast<int>(list.size())) {
                I(p + "bad", 0);
                T(p + "pic", "");
                continue;
            }
            const int a = list[i], o = old_at[a];
            I(p + "x", o < 0 ? 0 : (o % Cols - i % Cols) * CellW * gone);
            I(p + "y", o < 0 ? 0 : (o / Cols - i / Cols) * CellH * gone);
            I(p + "s", o < 0 ? 1000 * Spring(static_cast<double>(ms - list_ms), 0, ListMs + 100) : 1000);
            I(p + "bad", bad[a]);
            T(p + "pic", "module:acnh/ui/coll/icon?id=" + std::to_string(Artworks[a].id) + (known && !have[a] ? "&off=1" : ""));
        }
        const int at = At(sel);
        const auto [hx, hy] = Hand(ms);
        I("art.sel.on", at >= 0);
        I("art.hand.x", hx);
        I("art.hand.y", hy);
        Card(ms, I, T);
        return true;
    }

private:
    static constexpr int64_t HandMs = 220, ListMs = 320, PopEnd = 1250, Never = -100000;
    std::array<bool, N> have{}, bad{};
    std::array<int, N> old_at{};
    std::vector<int> list;
    bool known = false, missing = false, dirty = true, moved = false;
    int sel = 0;
    double from_x = 0, from_y = 0;
    int64_t hand_ms = Never, pop_ms = Never, list_ms = Never;

    static double Spring(double gone, double start, double ms) {
        const double t = (gone - start) / ms;
        return t <= 0 ? 0.0 : t >= 1 ? 1.0 : 1 - std::exp(-6 * t) * std::cos(9 * t);
    }
    static double Left(double gone, double ms) {
        return std::pow(std::clamp(1 - gone / ms, 0.0, 1.0), 3);
    }
    int At(int a) const {
        const auto it = std::find(list.begin(), list.end(), a);
        return it == list.end() ? -1 : static_cast<int>(it - list.begin());
    }
    std::pair<double, double> Hand(int64_t ms) const {
        const int at = std::max(At(sel), 0);
        const double k = Left(static_cast<double>(ms - hand_ms), HandMs), x = at % Cols * CellW, y = at / Cols * CellH;
        return {x + (from_x - x) * k, y + (from_y - y) * k};
    }
    void List(int64_t ms) {
        for (int a = 0; a < N; ++a)
            old_at[a] = At(a);
        list.clear();
        for (int a = 0; a < N; ++a)
            if (!missing || !have[a])
                list.push_back(a);
        if (!list.empty() && At(sel) < 0)
            sel = list.front();
        list_ms = ms ? ms : Never;
    }
    template <class I, class T>
    void Card(int64_t ms, I&& i64, T&& text) {
        const Artwork& a = Sel();
        const double gone = static_cast<double>(ms - pop_ms);
        const bool two = a.fake != 0;
        const auto key = [&](bool fake, int w) {
            return "module:acnh/ui/coll/pic?id=" + std::to_string(a.id) + (fake ? "&fake=1" : "") + "&w=" + std::to_string(w) + "&h=" + std::to_string(PicH);
        };
        i64("art.two", two);
        text("art.pic.one", two ? "" : key(false, OneW));
        text("art.pic.real", two ? key(false, PicW) : "");
        text("art.pic.fake", two ? key(true, PicW) : "");
        i64("art.pop", 1000 * (0.6 + 0.4 * Spring(gone, 0, 520)));
        i64("art.pop2", 1000 * (0.6 + 0.4 * Spring(gone, 70, 520)));
        // green first, then red; the badge of each springs up when its ring is closed
        for (int side = 0; side < 2; ++side) {
            const double start = side ? 700 : 340;
            const std::string s = side ? "r" : "g";
            const int place = two ? PicW : OneW;
            const Place b = FitIn(a, place, PicH);
            i64("art." + s + ".badge", two || !side ? 1000 * Spring(gone, two ? start + 200 : 260, 300) : 0);
            // inside the top right corner of the frame, as a sticker
            i64("art." + s + ".bx", b.x + b.w - 28 - Badge / 2.0);
            // at the top right, or below when a spot of either picture is there
            bool low = false;
            for (const Spot& p : {a.spot[0], a.spot[1], a.spot_fake[0], a.spot_fake[1]})
                low |= two && p.r > 0 && p.x > 0.6 && p.y < 0.3;
            i64("art." + s + ".by", low ? b.y + b.h - 25 - Badge / 2.0 : b.y + 22 - Badge / 2.0);
            for (int n = 0; n < 2; ++n) {
                const Spot& p = (side ? a.spot_fake : a.spot)[n];
                const std::string r = "art." + s + std::to_string(n) + ".";
                const int step = p.r > 0 ? static_cast<int>(std::ceil(std::clamp((gone - start) / 280, 0.0, 1.0) * Steps)) : 0;
                i64(r + "on", step > 0);
                i64(r + "x", b.x + p.x * b.w - RingBox / 2.0);
                i64(r + "y", b.y + p.y * b.h - RingBox / 2.0);
                i64(r + "s", 1000 * std::clamp(p.r * b.w / 30, 1.0, 1.5));
                text(r + "pic", step > 0 ? "module:acnh/ui/coll/ring?c=" + std::string(side ? "d8362a" : "3f9a5a") + "&k=" + std::to_string(step) : "");
            }
        }
    }
};

/// A museum plaque (title lines, "artist, year", what it is made of) as {title, second title line, artist}.
inline std::array<std::string, 3> Plaque(std::string_view text) {
    std::vector<std::string> lines;
    const auto trim = [](std::string_view s) {
        for (bool go = true; go;) {
            go = false;
            for (const std::string_view sp : {std::string_view{" "}, std::string_view{"\xE3\x80\x80"}, std::string_view{"\r"}}) {
                if (s.starts_with(sp))
                    s.remove_prefix(sp.size()), go = true;
                if (s.ends_with(sp))
                    s.remove_suffix(sp.size()), go = true;
            }
        }
        return std::string{s};
    };
    while (!text.empty()) {
        const size_t e = std::min(text.find('\n'), text.size());
        if (auto l = trim(text.substr(0, e)); !l.empty())
            lines.push_back(std::move(l));
        text.remove_prefix(std::min(e + 1, text.size()));
    }
    if (lines.size() < 2)
        return {};
    const bool year = std::any_of(lines[1].begin(), lines[1].end(), [](char c) { return c >= '0' && c <= '9'; });
    const size_t at = year || lines.size() < 3 ? 1 : 2;
    std::string artist = lines[at];
    for (const std::string_view comma : {",", "\xE3\x80\x81", "\xEF\xBC\x8C"})
        artist = artist.substr(0, artist.find(comma));
    return {lines[0], at == 2 ? lines[1] : "", trim(artist)};
}

} // namespace acnh::coll
