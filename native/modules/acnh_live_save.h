// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <tuple>
#include <vector>

#include "acnh_live.h"
#include "acnh_live_extra.h"
#include "acnh_live_hold.h"

namespace acnh::hold {

void KeepStage(Last<std::string>& name, live::LiveSnapshot& s, bool source, uint64_t now);

class SaveGap {
public:
    live::LiveSnapshot& Step(live::LiveSnapshot& s, uint64_t now);

private:
    Last<live::SaveData> save;
    live::LiveSnapshot shown;
};

class SaveValues {
public:
    void Step(live::LiveSnapshot& s, uint64_t now);

private:
    using Snap = live::LiveSnapshot;

    uint64_t main_dat = 0, personal_at = 0;
    int player = -1;
    Last<int64_t> wallet, miles, bank, loan, paid;
    Last<int> level, cap, wish;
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

class ExtraValues {
public:
    void Step(const live::LiveSnapshot& s, live::ExtraSnapshot& x, uint64_t now);

private:
    uint64_t main_dat = 0, personal_at = 0;
    Last<decltype(live::ExtraSnapshot::rating)> rating;
    Last<decltype(live::ExtraSnapshot::collect_bits)> collect;
};

} // namespace acnh::hold
