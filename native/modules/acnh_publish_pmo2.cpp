// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: the sale is read from the game's numbers: in the shop only the counter takes items and raises the wallet (eating fruit does not raise it); the save keeps no best sale, so the record is the companion's own (kept slot 364); Timmy and Tommy's faces have no picture source; the shelf item pointed at is not read
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_field.h"
#include "acnh_lang.h"
#include "acnh_live.h"

#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace acnh {

using namespace pub;

namespace {

constexpr const char* StyleWord[] = {"", "Simple", "Gorgeous", "Cool", "Cute", "Active", "Elegant"};
constexpr int CellW = 566, Slot = 132;

struct SoldLines {
    std::string text;
    int two = 0, small = 0;
};

// WHY: the runtime wraps a name past its wrap width on its own and the lab does not, so the receipt breaks its names
// here (at a space, else after a hyphen) and both draw the same lines; a word no break fits takes the 20 px size
SoldLines SoldName(TextWidth& w, const std::string& t) {
    const int room = NameFits(SoldNameW);
    for (const int px : {26, 20}) {
        if (DrawnW(w, t, px) <= room)
            return {t, 0, px == 20};
        for (const char at : {' ', '-'})
            for (size_t i = t.rfind(at); i != std::string::npos && i > 0; i = t.rfind(at, i - 1)) {
                const std::string a = t.substr(0, at == '-' ? i + 1 : i), b = t.substr(i + 1);
                if (DrawnW(w, a, px) <= room && DrawnW(w, b, px) <= room)
                    return {a + "\n" + b, 1, px == 20};
            }
    }
    return {t, 1, 1};
}

bool ForcedTailor() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    return __system_property_get("debug.acnh.tailor", b) > 0 && b[0] == '1';
#else
    return false;
#endif
}

int64_t ForcedSold() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.sold", b) > 0)
        return std::atoll(b);
#endif
    return 0;
}

int64_t ForcedBest() {
#if EDEN_ACNH_DIAGNOSTICS && defined(__ANDROID__)
    char b[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.soldbest", b) > 0)
        return std::atoll(b);
#endif
    return 0;
}

/// Nook's price for one of `id` in a sale: turnips at today's half-day price, the island's fruit at 1/20, else 1/4
int64_t SoldUnit(Catalog& cat, const live::LiveSnapshot& s, uint16_t id) {
    if (field::Turnips(id) > 0) {
        int64_t kabu = 0;
        if (s.clock_ok && s.kabu_ok && s.wday >= 1 && s.wday <= 6)
            kabu = s.kabu[2 + (s.wday - 1) * 2 + (s.h >= 12 ? 1 : 0)];
        return kabu > 0 && kabu < 10000 ? kabu : 0;
    }
    const auto* ci = cat.FindItem(id);
    if (!ci || ci->price <= 0)
        return 0;
    return id == s.fruit ? ci->price / 20 : ci->price / 4;
}

}

const live::LiveSnapshot& Publisher::SoldView(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    const int64_t forced = ForcedSold();
    if (forced <= 0 || !cat || lang < 0 || !ShopInside(s) || !s.pockets_ok || s.wallet < 0)
        return s;
    sold_view = s;
    const int slots = std::clamp(s.pocket_slots, 0, static_cast<int>(s.pockets.size()));
    std::unordered_map<uint16_t, int> cur;
    for (int i = 0; i < slots; ++i) {
        const live::Item& it = s.pockets[i];
        if (it.Empty())
            continue;
        const int tn = field::Turnips(it.id);
        cur[it.id] += tn > 0 ? tn : std::max(1, StackCount(*cat, it));
    }
    const auto& gone = sold_from.empty() ? cur : sold_from;
    int64_t sum = 0;
    for (const auto& [id, n] : gone)
        sum += SoldUnit(*cat, s, id) * n;
    for (int i = 0; i < slots; ++i)
        if (!s.pockets[i].Empty() && gone.count(s.pockets[i].id))
            sold_view.pockets[i] = live::Item{};
    sold_view.wallet = s.wallet + (sum > 0 ? sum : forced);
    return sold_view;
}

void Publisher::BuildSold(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    o_sold.Clear();
    o_sold.I("sold.in", shop_in && cat && lang >= 0 ? 1 : 0);
    const auto off = [&] {
        o_sold.I("sold.on", 0);
        o_sold.I("sold.n", 0);
        o_sold.I("sold.rec", 0);
        o_sold.I("sold.best.on", 0);
        o_sold.T("sold.best", "");
    };
    if (!shop_in || !cat || lang < 0) {
        sold_on = false;
        sold_base_ok = false;
        return off();
    }
    const bool good = whole_read && s.pockets_ok && s.wallet >= 0;
    const uint64_t now = live::NowMs();
    std::unordered_map<uint16_t, int> cur;
    std::unordered_map<uint16_t, uint32_t> free_of;
    int64_t money = s.wallet;
    const int slots = std::clamp(s.pocket_slots, 0, static_cast<int>(s.pockets.size()));
    if (good)
        for (int i = 0; i < slots; ++i) {
            const live::Item& it = s.pockets[i];
            if (it.Empty())
                continue;
            if (const auto* ci = cat->FindItem(it.id); ci && ci->kind == Crc32("Money")) {
                money += ci->price;
                continue;
            }
            const int tn = field::Turnips(it.id);
            cur[it.id] += tn > 0 ? tn : std::max(1, StackCount(*cat, it));
            free_of.emplace(it.id, it.free);
        }
    const auto drops = [&](const std::unordered_map<uint16_t, int>& base) {
        std::vector<std::pair<uint16_t, int>> d;
        for (const auto& [id, n] : base) {
            const auto f = cur.find(id);
            const int left = f == cur.end() ? 0 : f->second;
            if (left < n)
                d.push_back({id, n - left});
        }
        return d;
    };
    if (good) {
        if (!sold_base_ok) {
            sold_base = cur;
            sold_till.Open(money, now);
            sold_base_ok = true;
            sold_drop_at = 0;
        } else if (const int64_t in = sold_till.Step(money, now); in > 0) {
            sold_from = sold_base;
            sold_total = in;
            sold_before = sold_best.loaded ? sold_best.Ever() : -1;
            sold_best.Sale(sold_total);
            sold_on = true;
            sold_at = now;
            sold_base = cur;
            sold_drop_at = 0;
        } else {
            // WHY: items can leave before the wallet rises, so drops wait up to 5 s
            const bool pending = !drops(sold_base).empty();
            if (pending && sold_drop_at == 0)
                sold_drop_at = now;
            if (!pending || (now - sold_at < 3000 && !sold_till.Moving()) || (sold_drop_at && now - sold_drop_at > 5000)) {
                sold_base = cur;
                sold_drop_at = 0;
            }
        }
    }
    const int64_t forced = ForcedSold();
    int64_t& forced_last = sold_forced_last;
    if (forced <= 0)
        forced_last = 0;
    else if (good) {
        if (forced != forced_last) {
            forced_last = forced;
            sold_on = true;
            sold_total = forced;
            sold_before = ForcedBest() > 0 ? ForcedBest() : sold_best.loaded ? sold_best.Ever() : -1;
        }
        if (sold_from.empty())
            for (const auto& [id, n] : cur)
                sold_from[id] = n;
        for (auto& [id, n] : cur)
            if (sold_from.count(id))
                n = 0;
    }
    if (!sold_on)
        return off();

    if (good)
        sold_rows = drops(sold_from);
    if (forced > 0 && good) {
        sold_rows.clear();
        for (const auto& [id, n] : sold_from)
            sold_rows.push_back({id, n});
    }
    const Lang l = static_cast<Lang>(lang);
    const auto unit = [&](uint16_t id) { return SoldUnit(*cat, s, id); };
    struct Row {
        uint16_t id;
        int k;
        int64_t v;
    };
    std::vector<Row> rows;
    for (const auto& [id, k] : sold_rows) {
        rows.push_back({id, k, unit(id) * k});
    }
    std::stable_sort(rows.begin(), rows.end(),
                     [](const Row& a, const Row& b) { return a.v != b.v ? a.v > b.v : a.id < b.id; });
    const int nr = static_cast<int>(rows.size());
    const int shown = nr > 4 ? 4 : nr;
    int64_t total = sold_total, wallet = s.wallet;
    if (forced > 0) {
        int64_t sum = 0;
        for (const Row& r : rows)
            sum += r.v;
        if (sum > 0)
            total = sum;
        if (wallet >= 0)
            wallet += total;
    }
    o_sold.I("sold.on", 1);
    o_sold.T("sold.total", Num(total) + " Bells");
    o_sold.T("sold.wallet", wallet >= 0 ? Num(wallet) : "");
    o_sold.I("sold.wallet.on", s.wallet >= 0 ? 1 : 0);
    const bool rec = sold_before > 0 && total > sold_before;
    o_sold.I("sold.rec", rec ? 1 : 0);
    o_sold.I("sold.best.on", sold_before > 0 ? 1 : 0);
    o_sold.T("sold.best", sold_before <= 0 ? std::string{} : Num(sold_before));
    const std::string best_k = sold_before <= 0 ? std::string{} : rec ? "Record, was" : "Best sale ever";
    o_sold.T("sold.best.k", best_k);
    o_sold.I("sold.best.kx", best_k.empty() ? 0 : DrawnW(widths, best_k, 26) + 10);
    o_sold.I("sold.best.bx", sold_before <= 0 ? 0 : -(static_cast<int64_t>(widths.Measure(Num(sold_before))) * 4 * 106 / 1000));
    o_sold.I("sold.n", shown);
    int lone_x = 0;
    for (int j = 0; j < 4; ++j) {
        const std::string p = "sold.r" + std::to_string(j) + ".";
        if (j >= shown) {
            o_sold.I(p + "on", 0);
            o_sold.T(p + "icon", "");
            o_sold.T(p + "name", "");
            o_sold.I(p + "l2", 0);
            o_sold.I(p + "sm", 0);
            o_sold.T(p + "v", "");
            o_sold.I(p + "vb", 0);
            continue;
        }
        const Row& r = rows[static_cast<size_t>(j)];
        const auto fr = free_of.find(r.id);
        const std::string nm = field::Turnips(r.id) > 0 ? std::string{"Turnips"}
                                                        : ItemTitle(s, r.id, fr == free_of.end() ? 0 : fr->second, false);
        const std::string named = r.k >= 2 ? nm + " x" + std::to_string(r.k) : nm;
        o_sold.I(p + "on", 1);
        o_sold.T(p + "icon", std::string{Key} + "icon/item/" + std::to_string(r.id) + "?s=96&trim=1");
        const SoldLines lines = SoldName(widths, named);
        o_sold.T(p + "name", lines.text);
        o_sold.I(p + "l2", lines.two);
        o_sold.I(p + "sm", lines.small);
        const bool v_on = r.v > 0 && nr > 1;
        o_sold.T(p + "v", v_on ? Num(r.v) : "");
        o_sold.I(p + "vb", v_on ? 1 : 0);
        if (shown == 1) {
            const size_t cut = lines.text.find('\n');
            const int px = lines.small ? 20 : 26;
            const int name_w = std::max(DrawnW(widths, lines.text.substr(0, cut), px),
                                        cut == std::string::npos ? 0 : DrawnW(widths, lines.text.substr(cut + 1), px));
            const int text_w = std::max(name_w, v_on ? 31 + DrawnW(widths, Num(r.v), 26) : 0) * 103 / 100;
            // WHY: the manifest (patch_r1220sold.items) starts a row's ring at x 258 and its words at 334; the receipt's middle is x 620
            lone_x = 620 - (258 + 334 + text_w) / 2;
        }
    }
    o_sold.I("sold.lx", lone_x);
    const int rest = nr - shown;
    int64_t rest_v = 0, unlisted = total;
    bool priced = true;
    for (int j = 0; j < nr; ++j) {
        const int64_t v = rows[static_cast<size_t>(j)].v;
        unlisted -= v;
        priced = priced && v > 0;
        rest_v += j < shown ? 0 : v;
    }
    const bool tail = rest == 0 && nr > 2 && priced && unlisted > 0;
    if (tail)
        rest_v = unlisted;
    const std::string more = rest ? "and " + std::to_string(rest) + " more" : tail ? "and more" : "";
    const int mw = DrawnW(widths, more, 26);
    o_sold.I("sold.more.ix", mw > 0 ? mw + 18 : 0);
    for (int j = 0; j < 6; ++j) {
        const int at = shown + j;
        const std::string p = "sold.more." + std::to_string(j);
        o_sold.T(p + ".icon", rest && mw > 0 && at < nr ? std::string{Key} + "icon/item/" + std::to_string(rows[static_cast<size_t>(at)].id) + "?s=96&trim=1" : "");
        o_sold.I(p + ".on", rest && mw > 0 && at < nr ? 1 : 0);
    }
    o_sold.T("sold.more.v", rest_v > 0 ? Num(rest_v) : "");
    o_sold.I("sold.more.vb", rest_v > 0 ? 1 : 0);
    o_sold.I("sold.more.bx", rest ? 691 - DrawnW(widths, Num(rest_v), 26) : mw + 10);
    o_sold.T("sold.more", more);
    o_sold.I("sold.more.on", more.empty() ? 0 : 1);
    o_sold.I("sold.more.off", more.empty() ? 1 : 0);
    o_sold.I("sold.none", shown == 0 ? 1 : 0);
}

void Publisher::BuildTailor(const live::LiveSnapshot& s) {
    const int st = live::SceneStructure(s.stage_name);
    const bool inside = ForcedTailor() || st == 24;
    if (!inside)
        tailor_dismissed = false;
    Catalog* cat = services.catalog;
    const bool on = inside && !tailor_dismissed && cat && lang >= 0 &&
                    (ForcedTailor() || !page_priority::Yields(page_priority::Pg::Tailor, claims));
    o_tailor.Clear();
    o_tailor.I("tailor.on", on ? 1 : 0);
    if (!inside || !cat || lang < 0)
        return;
    o_tailor.T("tailor.wallet", s.wallet >= 0 ? Num(s.wallet) : "");
    o_tailor.I("tailor.wallet.on", s.wallet >= 0 ? 1 : 0);
    const Lang lg = static_cast<Lang>(lang);

    struct Res {
        std::string label, name;
        int st[2] = {0, 0};
    };
    std::vector<Res> res;
    uint64_t key = Mix(0x7a11, static_cast<uint64_t>(lang));
    if (const Bcsv* race = cat->Table("NmlNpcRaceParam"))
        for (const auto& r : s.residents) {
            if (!r.present || r.species >= race->Rows())
                continue;
            char label[24];
            std::snprintf(label, sizeof label, "%s%02d", race->Str(r.species, Bcsv::Key("Label", "string8")).c_str(),
                          r.variant);
            const auto* v = cat->FindVillager(label);
            if (!v)
                continue;
            Res e{label, cat->VillagerName(lg, label), {v->style1, v->style2}};
            if (e.st[1] == e.st[0])
                e.st[1] = 0;
            key = MixBytes(key, label, std::strlen(label));
            res.push_back(std::move(e));
        }
    o_tailor.I("tailor.res.on", res.empty() ? 0 : 1);
    o_tailor.I("tailor.res.none", res.empty() ? 1 : 0);
    std::vector<int> idx = {1, 2, 3, 4, 5, 6};
    std::vector<std::vector<const Res*>> who(7);
    for (const auto& r : res)
        for (const int x : r.st)
            if (x >= 1 && x <= 6)
                who[static_cast<size_t>(x)].push_back(&r);
    std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) {
        if (who[a].size() != who[b].size())
            return who[a].size() > who[b].size();
        return std::strcmp(StyleWord[a], StyleWord[b]) < 0;
    });
    for (int j = 0; j < 6; ++j) {
        const int sx = idx[static_cast<size_t>(j)];
        const auto& w = who[static_cast<size_t>(sx)];
        const std::string p = "tailor.c" + std::to_string(j) + ".";
        const int n = static_cast<int>(w.size());
        o_tailor.T(p + "name", StyleWord[sx]);
        o_tailor.T(p + "cnt", n >= 2 ? std::to_string(n) + " residents" : n == 1 ? "1 resident" : "");
        o_tailor.I(p + "on", n > 0 || res.empty() ? 1 : 0);
        const int on_n = [&] {
            int c = 0;
            for (int x = 1; x <= 6; ++x)
                c += who[static_cast<size_t>(x)].empty() && !res.empty() ? 0 : 1;
            return c;
        }();
        const bool wide = (on_n % 2) == 1 && j == on_n - 1;
        // WHY: a lone last cell keeps its size and stands centred under the pair above it
        const int shift = wide ? (1156 - CellW) / 2 : 0;
        const int stw = DrawnW(widths, StyleWord[sx], 26);
        o_tailor.I(p + "cx", stw > 0 ? stw + 16 + shift : 0);
        o_tailor.I(p + "nx", shift);
        o_tailor.I(p + "wide", wide ? 1 : 0);
        o_tailor.I(p + "narrow", (n > 0 || res.empty()) && !wide ? 1 : 0);
        o_tailor.I(p + "none", 0);
        o_tailor.T(p + "nonetxt", n == 0 ? std::string{"No resident wears it"} : "");
        const int k3 = n > 4 ? 3 : n, plus = n > 4 ? n - 3 : 0, cols = k3 + (plus ? 1 : 0);
        o_tailor.I(p + "n", k3);
        o_tailor.T(p + "plus", plus ? "+" + std::to_string(plus) : "");
        o_tailor.I(p + "plus.on", plus ? 1 : 0);
        const int sl = cols >= 4 ? Slot : 176;
        o_tailor.I(p + "plusx", (CellW - cols * sl) / 2 + 3 * sl + sl / 2 + (wide ? (1156 - CellW) / 2 : 0));
        for (int k = 0; k < 4; ++k) {
            const std::string q = p + "f" + std::to_string(k) + ".";
            if (k >= k3) {
                o_tailor.I(q + "on", 0);
                o_tailor.T(q + "face", "");
                o_tailor.T(q + "name", "");
                continue;
            }
            const Res* r = w[static_cast<size_t>(k)];
            o_tailor.I(q + "on", 1);
            // WHY: a lone last cell spans both columns (1156 px), so its faces centre across the row
            o_tailor.I(q + "x", (CellW - cols * sl) / 2 + k * sl + sl / 2 + (wide ? (1156 - CellW) / 2 : 0));
            o_tailor.T(q + "face", "module:acnh/icon/npc/" + r->label + "?s=80");
            o_tailor.T(q + "name", r->name);
        }
    }
    std::string nobody;
    for (int x = 1; x <= 6; ++x)
        if (who[static_cast<size_t>(x)].empty() && !res.empty())
            nobody += (nobody.empty() ? "" : ", ") + std::string{StyleWord[x]};
    o_tailor.T("tailor.nobody", nobody.empty() ? "" : "nobody wears " + nobody);
    int cells = 0;
    for (int x = 1; x <= 6; ++x)
        cells += who[static_cast<size_t>(x)].empty() && !res.empty() ? 0 : 1;
    // WHY: the style cells stand in three rows of 278 px over a card of 39 strips of 20 px; rows nobody wears close up
    const int gone = 3 - std::max(1, (cells + 1) / 2);
    o_tailor.I("tailor.foot", -278 * gone);
    o_tailor.I("tailor.midn", 39 - 278 * gone / 20);
    o_tailor.key = key;
}

}
