// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#include "acnh_live_save.h"

#include <algorithm>
#include <iterator>

namespace acnh::hold {
namespace {
template <class T>
bool Put(Last<T>& h, bool source, bool fresh, bool read, T& v, uint64_t now, uint64_t most = SaveGapMs) {
    if (source && read) {
        if (fresh)
            h.Step(true, v, now, most);
        return false;
    }
    if (!Held(h, source, false, h.value, now, most))
        return false;
    v = h.value;
    return true;
}
template <class... T>
bool PutAll(Last<std::tuple<T...>>& h, bool source, bool fresh, bool& ok, uint64_t now, uint64_t most, T&... v) {
    if (source && ok) {
        if (fresh) {
            h.value = std::tie(v...);
            h.ms = now ? now : 1;
        }
        return false;
    }
    if (!Held(h, source, false, h.value, now, most))
        return false;
    std::tie(v...) = h.value;
    ok = true;
    return true;
}

template <class F>
void ForInts(live::ExtraSnapshot& x, F f) {
    size_t i = 0;
    for (auto* list : {&x.talked, &x.friendship, &x.moving, &x.gave})
        for (int& v : *list)
            f(i++, v);
    for (int& v : x.daily)
        f(i++, v);
    for (int& v : x.place)
        f(i++, v);
    for (int& v : x.museum_construction)
        f(i++, v);
    for (int* v : {&x.recipes, &x.hotel_state, &x.office_construction1, &x.market_construction2, &x.shop_level_map,
                   &x.tailor_level, &x.museum_level, &x.camp_level, &x.bridge_plus2, &x.early_bird, &x.night_owl})
        f(i++, *v);
}
}

void KeepStage(Last<std::string>& name, live::LiveSnapshot& s, bool source, uint64_t now) {
    s.stage_ok = Held(name, source, !s.stage_name.empty(), s.stage_name, now, StageGapMs);
    s.stage_name = name.value;
}

SaveKey SaveKey::Of(const live::LiveSnapshot& s) {
    return {s.save_at, s.main_dat, s.personal_at, s.land_id, s.player_no};
}

bool SaveKey::Differs(const SaveKey& o) const {
    const auto two = [](auto a, auto b) { return a && b && a != b; };
    return two(save_at, o.save_at) || two(main_dat, o.main_dat) || two(personal_at, o.personal_at) || two(land, o.land) ||
           (player >= 0 && o.player >= 0 && player != o.player);
}

void SaveKey::Learn(const SaveKey& o) {
    if (Differs(o)) {
        *this = o;
        return;
    }
    const auto take = [](auto& a, auto b) { a = b ? b : a; };
    take(save_at, o.save_at);
    take(main_dat, o.main_dat);
    take(personal_at, o.personal_at);
    take(land, o.land);
    player = std::max(player, o.player);
}

live::LiveSnapshot& SaveGap::Step(live::LiveSnapshot& s, uint64_t now) {
    const bool read = s.save_ok && s.personal_ok;
    const live::SaveData& data = s;
    const SaveKey is = SaveKey::Of(s);
    if (read)
        key.Learn(is);
    if (!Held(save, s.stage_name != "Title" && !is.Differs(key), read, data, now, SaveGapMs) || read)
        return s;
    shown = s;
    static_cast<live::SaveData&>(shown) = save.value;
    shown.save_at = key.save_at, shown.land_id = key.land, shown.player_no = key.player;
    shown.save_held = true;
    return shown;
}

void SaveValues::Step(live::LiveSnapshot& s, uint64_t now) {
    if (const SaveKey is = SaveKey::Of(s); !s.save_ok || is.Differs(key)) {
        *this = {};
        key = is;
    }
    const bool me = s.personal_ok, land = s.save_ok, fresh = !s.save_held;
    if (fresh)
        key.Learn(SaveKey::Of(s));
    const auto number = [&](auto& h, auto& v) { s.held |= Put(h, me, fresh, v >= 0, v, now); };
    number(wallet, s.wallet);
    number(miles, s.miles);
    number(bank, s.bank);
    // WHY: a visited island's save holds that island's houses, so these three are the player's own only at home
    const auto at_home = [&](auto& h, auto& v) { s.held |= Put(h, me && s.home == 1, fresh, v >= 0, v, now); };
    at_home(level, s.house_level);
    at_home(loan, s.house_loan);
    at_home(paid, s.house_paid);
    number(cap, s.chest_cap);
    number(wish, s.wish);
    s.held |= PutAll(tool, me, fresh, s.tool_ok, now, ToolGapMs, s.tool_id);
    s.held |= PutAll(pockets, me, fresh, s.pockets_ok, now, SaveGapMs, s.pocket_slots, s.pockets);
    s.held |= PutAll(flags, me, fresh, s.flags_ok, now, SaveGapMs, s.event_flags);
    s.held |= PutAll(kabu, land, fresh, s.kabu_ok, now, SaveGapMs, s.kabu_sun, s.kabu, s.kabu_pat);
    s.held |= PutAll(shelf, land, fresh, s.cranny_ok, now, SaveGapMs, s.stock_cranny);
    s.held |= PutAll(stock, land, fresh, s.stock_ok, now, SaveGapMs, s.stock_catalog, s.stock_leif, s.stock_redd, s.stock_tailor);
    s.held |= PutAll(museum, land, fresh, s.donated_ok, now, SaveGapMs, s.donated);
    s.held |= PutAll(recipes, me, fresh, s.recipes_ok, now, SaveGapMs, s.recipe_collect);
    if (s.storage_idle) {
        storage = {};
        return;
    }
    bool stored = !s.chest.empty();
    s.held |= PutAll(storage, me, fresh, stored, now, SaveGapMs, s.chest, s.chest_hash);
}

void SceneValues::Step(live::LiveSnapshot& s, uint64_t now) {
    const bool read = !s.stage_name.empty();
    if (read && s.stage_name != stage.value)
        *this = {};
    KeepStage(stage, s, true, now);
    s.held |= !read && !s.stage_name.empty();
    s.held |= Put(scene_id, true, true, s.scene_id >= 0, s.scene_id, now, StageGapMs);
    bool tour_ok = stage::TourRead(s.tour_id, s.tour_mo, s.tour_h);
    s.held |= PutAll(tour, stage::OnTour(s.stage_name), true, tour_ok, now, StageGapMs, s.tour_id, s.tour_mo, s.tour_h);

    bool part = false;
    const bool here = !s.player_gone;
    part |= PutAll(player, here, true, s.player_ok, now, SceneGapMs, s.player, s.loading, s.talk_label, s.talk_near);
    part |= PutAll(camera, here, true, s.camera_ok, now, SceneGapMs, s.camera, s.bag_open, s.bag_cursor, s.worn_open);
    part |= PutAll(phone, true, true, s.phone_ok, now, SceneGapMs, s.phone, s.phone_open);
    if (part) {
        s.free = free && !s.loading && !s.phone_open && !s.bag_open;
        s.scene_ok = s.phone_ok || s.player_ok;
    } else {
        free = s.free;
    }
    part |= Put(phone_ui, s.phone_ui.ok || s.phone_ui_torn, true, s.phone_ui.ok, s.phone_ui, now, PhoneGapMs);
    part |= PutAll(pos, here, true, s.pos_ok, now, SceneGapMs, s.px, s.py, s.pz);
    s.held |= part;
}

live::LiveSnapshot& Shown::Step(live::LiveSnapshot& s, uint64_t now) {
    s.save_held = false;
    s.held = s.clock_held;
    if (s.game_gone || s.main_base != main_base) {
        *this = {};
        main_base = s.main_base;
    }
    if (s.game_gone)
        return s;
    live::LiveSnapshot& x = gap.Step(s, now);
    x.held |= x.save_held;
    values.Step(x, now);
    scene.Step(x, now);
    return x;
}

void ExtraValues::Undo(live::ExtraSnapshot& x) {
    if (!x.held)
        return;
    ForInts(x, [&](size_t i, int& v) {
        if (put[i])
            v = -1;
    });
    bool* const ok[] = {&x.houses_ok, &x.collect_ok, &x.nmp_ok, &x.kk_ok, &x.online_ok, &x.visitors_ok, &x.rating_ok};
    for (size_t i = 0; i < std::size(ok); ++i)
        if (put_ok[i])
            *ok[i] = false;
    put.reset();
    put_ok.reset();
    x.held = false;
}

void ExtraValues::Step(const live::LiveSnapshot& s, live::ExtraSnapshot& x, uint64_t now) {
    if (const SaveKey is = SaveKey::Of(s); !s.save_ok || is.Differs(key)) {
        *this = {};
        key = is;
    }
    const bool me = s.personal_ok, land = s.save_ok, fresh = !s.save_held;
    if (fresh)
        key.Learn(SaveKey::Of(s));
    x.held = s.save_held;
    ForInts(x, [&](size_t i, int& v) {
        if (Put(ints[i], land, fresh, v >= 0, v, now))
            put[i] = x.held = true;
    });
    if (x.houses_ok && fresh && land && x.houses_rev == std::get<1>(houses.value) &&
        x.npc_houses.size() == std::get<0>(houses.value).size())
        houses.ms = now ? now : 1;
    else
        Group(x, 0, PutAll(houses, land, fresh, x.houses_ok, now, SaveGapMs, x.npc_houses, x.houses_rev));
    Group(x, 1, PutAll(collect, me, fresh, x.collect_ok, now, SaveGapMs, x.collect_bits));
    Group(x, 2, PutAll(nmp, me, fresh, x.nmp_ok, now, SaveGapMs, x.bonus_v, x.five_quest));
    Group(x, 3, PutAll(kk, land, fresh, x.kk_ok, now, SaveGapMs, x.kk_land, x.kk_temp, x.kk_players));
    Group(x, 4, PutAll(online, land, fresh, x.online_ok, now, SaveGapMs, x.online, x.online_players));
    Group(x, 5, PutAll(visitors, land, fresh, x.visitors_ok, now, SaveGapMs, x.visitors));
    Group(x, 6, PutAll(rating, land, fresh, x.rating_ok, now, SaveGapMs, x.rating));
    if (!x.rating_ok)
        x.rating.fill(-1);
    if (Put(players, land, fresh, !x.players.empty(), x.players, now))
        x.held = true;
}

void ExtraValues::Group(live::ExtraSnapshot& x, size_t i, bool was_put) {
    if (was_put)
        put_ok[i] = x.held = true;
}

} // namespace acnh::hold
