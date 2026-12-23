// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#include "acnh_live_save.h"

namespace acnh::hold {
namespace {
template <class T>
void Number(Last<T>& h, bool source, T& v, uint64_t now) {
    if (Held(h, source, v >= 0, v, now, SaveGapMs))
        v = h.value;
}
template <class... T>
void Keep(Last<std::tuple<T...>>& h, bool source, bool& ok, uint64_t now, T&... v) {
    if (ok && source) {
        h.value = std::tie(v...);
        h.ms = now ? now : 1;
    } else if (Held(h, source, false, h.value, now, SaveGapMs)) {
        std::tie(v...) = h.value;
        ok = true;
    }
}
}

void KeepStage(Last<std::string>& name, live::LiveSnapshot& s, bool source, uint64_t now) {
    s.stage_ok = Held(name, source, !s.stage_name.empty(), s.stage_name, now, StageGapMs);
    s.stage_name = name.value;
}

live::LiveSnapshot& SaveGap::Step(live::LiveSnapshot& s, uint64_t now) {
    const bool read = s.save_ok && s.personal_ok;
    const live::SaveData& data = s;
    if (!Held(save, s.stage_name != "Title", read, data, now, SaveGapMs) || read)
        return s;
    shown = s;
    static_cast<live::SaveData&>(shown) = save.value;
    shown.save_held = true;
    return shown;
}

void SaveValues::Step(live::LiveSnapshot& s, uint64_t now) {
    if (!s.save_ok || s.main_dat != main_dat || s.personal_at != personal_at || s.player_no != player) {
        *this = {};
        main_dat = s.main_dat, personal_at = s.personal_at, player = s.player_no;
    }
    const bool me = s.personal_ok, land = s.save_ok;
    Number(wallet, me, s.wallet, now);
    Number(miles, me, s.miles, now);
    Number(bank, me, s.bank, now);
    Number(level, me, s.house_level, now);
    Number(loan, me, s.house_loan, now);
    Number(paid, me, s.house_paid, now);
    Number(cap, me, s.chest_cap, now);
    Number(wish, me, s.wish, now);
    Keep(pockets, me, s.pockets_ok, now, s.pocket_slots, s.pockets);
    Keep(flags, me, s.flags_ok, now, s.event_flags);
    Keep(kabu, land, s.kabu_ok, now, s.kabu_sun, s.kabu, s.kabu_pat);
    Keep(shelf, land, s.cranny_ok, now, s.stock_cranny);
    Keep(stock, land, s.stock_ok, now, s.stock_catalog, s.stock_leif, s.stock_redd, s.stock_tailor);
    Keep(museum, land, s.donated_ok, now, s.donated);
    Keep(recipes, me, s.recipes_ok, now, s.recipe_collect);
}

void ExtraValues::Step(const live::LiveSnapshot& s, live::ExtraSnapshot& x, uint64_t now) {
    if (!s.save_ok || s.main_dat != main_dat || s.personal_at != personal_at) {
        *this = {};
        main_dat = s.main_dat, personal_at = s.personal_at;
    }
    x.rating_ok = Held(rating, s.save_ok, x.rating_ok, x.rating, now, SaveGapMs);
    if (x.rating_ok)
        x.rating = rating.value;
    else
        x.rating.fill(-1);
    if (Held(collect, s.personal_ok, x.collect_ok, x.collect_bits, now, SaveGapMs)) {
        x.collect_bits = collect.value;
        x.collect_ok = true;
    }
}

} // namespace acnh::hold
