// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The board beside the map (acnh_board.h): its shops' side (hours in acnh_shops.h, game clock) and its turn.
//   map.shops             1 = the shops' side is, or is turning, to the front
//   board.on.<k>, .k<k>   the angle it stands at, and that picture
//   board.p<i>            pictures to have ready
//   board.s.<class>.<i>   resident i can be tapped in this layout; board.x<i> / .y<i> where
#include <algorithm>
#include <cmath>
#include <string>

#include "acnh_board.h"
#include "acnh_publish.h"
#include "acnh_publish_detail.h"
#include "acnh_shops.h"

namespace acnh {
using namespace pub;

/// Label of a special character in String/Npc/STR_SNpcName by its English name ("" = not there).
std::string Publisher::NpcLabel(const char* en) {
    if (const auto it = npc_labels.find(en); it != npc_labels.end())
        return it->second;
    const auto t = services.catalog ? services.catalog->Message(Lang::USen, "String/Npc/STR_SNpcName") : nullptr;
    if (!t)
        return {};
    std::string hit;
    for (const auto& [label, text] : t->All())
        if (t->Text(label) == en && (hit.empty() || label < hit)) // the table's order is not fixed
            hit = label;
    return npc_labels[en] = hit;
}

namespace {
/// What the board shows. The residents' side is written by BuildMap, the shops' side here.
struct Stand {
    board::Turn turn;
    uint64_t shops_key = ~uint64_t{0};
    int want[2]{}, show[2]{}; ///< content per side: the newest, and the one on the board
    uint64_t since[2]{};      ///< when `want` changed
    int count = 0;            ///< residents on the shown side
} stand;
constexpr uint64_t WaitMs = 600; ///< a picture that takes longer is no longer waited for
constexpr int Ahead = 10;        ///< pictures of the next turn that are ready while the board rests
} // namespace

void Publisher::BuildShops(const live::LiveSnapshot& s) {
    const bool ok = s.clock_ok, de = lang == static_cast<int>(Lang::EUde);
    const uint64_t now = live::NowMs();
    Stand& b = stand;
    // ---- the shops' side
    const uint64_t key = (static_cast<uint64_t>(ok ? s.h * 60 + s.mi : 2000) << 16) |
                         (static_cast<uint64_t>(lang + 1) << 8) | (services.catalog ? 2u : 0u);
    if (b.shops_key != key) {
        b.shops_key = key;
        const auto hour = [de](int h) {
            return de ? std::to_string(h) + " Uhr"
                      : std::to_string(h % 12 ? h % 12 : 12) + (h < 12 || h == 24 ? " AM" : " PM");
        };
        const auto name = [this](const char* en) {
            const std::string lab = NpcLabel(en);
            return lab.empty() ? std::string{en} : Msg("String/Npc/STR_SNpcName", lab, en);
        };
        static constexpr const char* Who[] = {"", "Mabel", "Kicks", "Saharah", "Cyrus", "Leif", "Tortimer", "Redd"};
        board::Side side{.shops = true, .title = de ? "Läden" : "Shops"};
        side.now = ok ? shops::DayMinute(s.h, s.mi) / 12 * 12 : -1; // a step of the marker is 2 px
        for (int i = 0; i < 8; ++i) {
            const shops::State st = shops::At(shops::HoursOf(i, shops::kOrdinance), s.h, s.mi);
            const std::string label = i ? NpcLabel(Who[i]) : std::string{};
            board::Row r;
            r.name = i == 0   ? std::string{de ? "Nooks Laden" : "Nook's Cranny"}
                     : i == 1 ? std::string{de ? "Schneiderei" : "Able Sisters"}
                     : i == 4 ? name("Cyrus") + " & " + name("Reese")
                              : name(Who[i]);
            r.icon = i == 0 ? "leaf" : label.empty() ? std::string{} : "icon/npc/" + label + "?";
            if (ok) {
                r.line = (st.open ? (de ? "bis " : "until ") : (de ? "ab " : "opens ")) + hour(st.hour);
                r.tone = !st.open ? 0 : st.left > 60 ? 1 : 2;
            }
            r.a = st.a;
            r.b = st.b;
            side.rows.push_back(std::move(r));
        }
        if (const int c = board::Put(side); c != b.want[1])
            b.want[1] = c, b.since[1] = now;
    }
    if (board::res_content != b.want[0])
        b.want[0] = board::res_content, b.since[0] = now;

    // ---- the turn, and new contents: at rest only, the side in front once its picture is there
    b.turn.Go(map_shops, now);
    const bool moving = b.turn.Moving(now);
    const int rest = map_shops ? board::RestB : board::RestA;
    for (int i = 0; i < 2; ++i)
        if (b.show[i] != b.want[i] && (!b.show[i] || (!moving && (i != map_shops || now - b.since[i] > WaitMs ||
                                                                  board::Drawn(rest, b.want[i], now))))) {
            b.show[i] = b.want[i];
            if (!i)
                b.count = board::res_count;
        }
    // the nearest angle whose picture is there: never an empty place while one is still being drawn
    const double angle = b.turn.At(now);
    int k = board::Nearest(angle);
    if (now - b.turn.t0 < WaitMs) {
        int best = -1;
        for (int i = 0; i < board::Steps; ++i)
            if (board::Drawn(i, b.show[i > board::Edge], now) &&
                (best < 0 || std::abs(board::Angles[static_cast<size_t>(i)] - angle) <
                                 std::abs(board::Angles[static_cast<size_t>(best)] - angle)))
                best = i;
        if (best >= 0)
            k = best;
    }

    uint64_t sig = 14695981039346656037u;
    for (const int v : {k, b.show[0], b.show[1], b.want[0], b.want[1], b.count, int{moving}, int{map_shops}})
        sig = (sig ^ static_cast<uint64_t>(v)) * 1099511628211u;
    if (o_shops.key == sig)
        return;
    o_shops.Clear();
    o_shops.key = sig;
    Out& o = o_shops;
    o.I("map.shops", map_shops);
    const auto pic = [&](int i, const int* c) {
        return i != board::Edge && !c[i > board::Edge] ? std::string{} : std::string{Key} + board::Key(i, c[0], c[1]);
    };
    for (int i = 0; i < board::Steps; ++i) {
        const std::string n = std::to_string(i);
        o.I("board.on." + n, i == k);
        o.T("board.k" + n, i == k ? pic(i, b.show) : std::string{});
        // asked for ahead, in the order of the turn: at rest the picture in front and the next turn's first
        // ones, in a turn all of them
        const int from = moving ? (map_shops ? 0 : board::Steps - 1) : rest, step = (moving == map_shops) ? 1 : -1;
        const int a = from + step * i;
        const bool ask = a >= 0 && a < board::Steps && (moving || i <= Ahead);
        o.T("board.p" + n, ask ? pic(a, moving ? b.show : b.want) : std::string{});
    }
    // ---- the residents' places, tappable while their side rests in front
    static constexpr int N[] = {3, 6, 10, 18}, H[] = {230, 112, 70, 76};
    const int cls = board::Class(b.count);
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < N[c]; ++i)
            o.I("board.s." + std::to_string(c) + "." + std::to_string(i),
                c == cls && i < b.count && !moving && !map_shops);
    for (int i = 0; i < N[3]; ++i) {
        const board::Cell r = i < b.count ? board::CellOf(b.count, i) : board::Cell{};
        o.I("board.x" + std::to_string(i), board::AxisX - board::BoardW / 2 + r.x);
        o.I("board.y" + std::to_string(i), board::TopY + board::BoardY + r.y + (r.h - H[cls]) / 2);
    }
}

} // namespace acnh
