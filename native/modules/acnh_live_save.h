// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <bitset>
#include <string>
#include <tuple>
#include <vector>

#include "acnh_live.h"
#include "acnh_live_extra.h"
#include "acnh_live_hold.h"

namespace acnh::hold {

void KeepStage(Last<std::string>& name, live::LiveSnapshot& s, bool source, uint64_t now);

/// Whose save a value was read from. A part that is not readable in one of two keys (0, -1) does not tell them apart.
struct SaveKey {
    uint64_t save_at = 0, main_dat = 0, personal_at = 0;
    uint32_t land = 0;
    int player = -1;

    static SaveKey Of(const live::LiveSnapshot& s);
    bool Differs(const SaveKey& o) const;
    void Learn(const SaveKey& o);
};

/// The whole save for SaveGapMs while it cannot be read, and only while nothing readable says it is another one.
class SaveGap {
public:
    live::LiveSnapshot& Step(live::LiveSnapshot& s, uint64_t now);

private:
    Last<live::SaveData> save;
    SaveKey key;
    live::LiveSnapshot shown;
};

/// Single values of a save that is read. In a save gap nothing here is recorded: a held value is no new read.
class SaveValues {
public:
    void Step(live::LiveSnapshot& s, uint64_t now);

private:
    using Snap = live::LiveSnapshot;

    SaveKey key;
    Last<int64_t> wallet, miles, bank, loan, paid;
    Last<int> level, cap, wish;
    Last<std::tuple<uint16_t>> tool;
    Last<std::tuple<int, decltype(Snap::pockets)>> pockets;
    Last<std::tuple<decltype(Snap::event_flags)>> flags;
    Last<std::tuple<uint32_t, decltype(Snap::kabu), uint32_t>> kabu;
    Last<std::tuple<decltype(Snap::stock_cranny)>> shelf;
    Last<std::tuple<decltype(Snap::stock_catalog), decltype(Snap::stock_leif), decltype(Snap::stock_redd),
                    decltype(Snap::stock_tailor)>>
        stock;
    Last<std::tuple<std::vector<uint16_t>>> museum;
    Last<std::tuple<decltype(Snap::recipe_collect)>> recipes;
};

/// The place, and what the player, the camera and the phone are doing there. Another place that is read ends every hold
/// of the last one.
class SceneValues {
public:
    void Step(live::LiveSnapshot& s, uint64_t now);

private:
    using Snap = live::LiveSnapshot;

    Last<std::string> stage;
    Last<int> scene_id, tour;
    Last<std::tuple<live::StateName, bool, std::string, std::string>> player;
    Last<std::tuple<live::StateName, bool, int, bool>> camera;
    Last<std::tuple<live::StateName, bool>> phone;
    Last<Snap::PhoneUi> phone_ui;
    Last<std::tuple<float, float, float>> pos;
    bool free = false;
};

/// The pages' snapshot of a sample: what it read itself, and for a short time the last good value of what it could not
/// read. `held` says there is one. Nothing is held once the game is gone.
class Shown {
public:
    live::LiveSnapshot& Step(live::LiveSnapshot& s, uint64_t now);

private:
    uint64_t main_base = 0;
    SaveGap gap;
    SaveValues values;
    SceneValues scene;
};

class ExtraValues {
public:
    /// Before the reader: a value put in by Step is unread again, so it is never taken for a read.
    void Undo(live::ExtraSnapshot& x);
    void Step(const live::LiveSnapshot& s, live::ExtraSnapshot& x, uint64_t now);

private:
    using X = live::ExtraSnapshot;

    void Group(live::ExtraSnapshot& x, size_t i, bool was_put);

    SaveKey key;
    std::array<Last<int>, 80> ints;
    std::bitset<80> put;
    std::bitset<8> put_ok;
    Last<std::tuple<decltype(X::rating)>> rating;
    Last<std::tuple<decltype(X::collect_bits)>> collect;
    Last<std::tuple<decltype(X::bonus_v), int>> nmp;
    Last<std::tuple<decltype(X::npc_houses), uint32_t>> houses;
    Last<decltype(X::players)> players;
    Last<std::tuple<bool, int>> online;
    Last<std::tuple<decltype(X::visitors)>> visitors;
    Last<std::tuple<decltype(X::kk_land), decltype(X::kk_temp), decltype(X::kk_players)>> kk;
};

} // namespace acnh::hold
