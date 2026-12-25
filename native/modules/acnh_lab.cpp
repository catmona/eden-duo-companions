// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_lab.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <sys/stat.h>

#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

#if EDEN_ACNH_LAB
namespace acnh {
namespace live {
extern std::atomic<int64_t> now_offset_ms, now_held_ms;
}

namespace lab {
namespace {

struct J {
    enum T { Null, Bool, Num, Str, Arr, Obj } t = Null;
    double n = 0;
    std::string s;
    std::vector<J> a;
    std::vector<std::pair<std::string, J>> o;
    const J* Get(std::string_view k) const {
        for (const auto& [key, v] : o)
            if (key == k)
                return &v;
        return nullptr;
    }
    bool B() const {
        return t == Bool ? n != 0 : t == Num ? n != 0 : false;
    }
    int64_t I() const {
        return t == Num || t == Bool ? static_cast<int64_t>(std::llround(n)) : 0;
    }
};

class Parser {
public:
    explicit Parser(std::string_view t) : p{t.data()}, e{t.data() + t.size()} {}
    bool Doc(J& out, std::string& why) {
        if (!Value(out, 0) || (Ws(), p != e)) {
            why = "json: bad at byte " + std::to_string(p - b0());
            return false;
        }
        return true;
    }

private:
    const char* p;
    const char* e;
    const char* start = p;
    const char* b0() const {
        return start;
    }
    void Ws() {
        while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t'))
            ++p;
    }
    bool Lit(const char* w) {
        const size_t n = std::strlen(w);
        if (static_cast<size_t>(e - p) < n || std::memcmp(p, w, n) != 0)
            return false;
        p += n;
        return true;
    }
    static void Utf8(std::string& o, uint32_t c) {
        if (c < 0x80) {
            o += static_cast<char>(c);
        } else if (c < 0x800) {
            o += static_cast<char>(0xC0 | c >> 6);
            o += static_cast<char>(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            o += static_cast<char>(0xE0 | c >> 12);
            o += static_cast<char>(0x80 | (c >> 6 & 0x3F));
            o += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            o += static_cast<char>(0xF0 | c >> 18);
            o += static_cast<char>(0x80 | (c >> 12 & 0x3F));
            o += static_cast<char>(0x80 | (c >> 6 & 0x3F));
            o += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    bool Hex4(uint32_t& c) {
        if (e - p < 4)
            return false;
        c = 0;
        for (int k = 0; k < 4; ++k, ++p) {
            const char h = *p;
            c = c << 4 | (h >= '0' && h <= '9'   ? h - '0'
                          : h >= 'a' && h <= 'f' ? h - 'a' + 10
                          : h >= 'A' && h <= 'F' ? h - 'A' + 10
                                                 : 99);
            if (c & ~0xFFFFu)
                return false;
        }
        return true;
    }
    bool String(std::string& o) {
        if (p >= e || *p != '"')
            return false;
        ++p;
        while (p < e && *p != '"') {
            if (*p != '\\') {
                o += *p++;
                continue;
            }
            if (++p >= e)
                return false;
            const char c = *p++;
            switch (c) {
            case 'n': o += '\n'; break;
            case 't': o += '\t'; break;
            case 'r': o += '\r'; break;
            case 'b': o += '\b'; break;
            case 'f': o += '\f'; break;
            case 'u': {
                uint32_t u;
                if (!Hex4(u))
                    return false;
                if (u >= 0xD800 && u < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                    p += 2;
                    uint32_t lo;
                    if (!Hex4(lo))
                        return false;
                    u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                }
                Utf8(o, u);
                break;
            }
            default: o += c;
            }
        }
        if (p >= e)
            return false;
        ++p;
        return true;
    }
    bool Value(J& v, int depth) {
        if (depth > 64)
            return false;
        Ws();
        if (p >= e)
            return false;
        if (*p == '{') {
            v.t = J::Obj;
            ++p;
            Ws();
            if (p < e && *p == '}')
                return ++p, true;
            for (;;) {
                Ws();
                std::string k;
                if (!String(k))
                    return false;
                Ws();
                if (p >= e || *p++ != ':')
                    return false;
                J x;
                if (!Value(x, depth + 1))
                    return false;
                v.o.emplace_back(std::move(k), std::move(x));
                Ws();
                if (p < e && *p == ',') {
                    ++p;
                    continue;
                }
                return p < e && *p++ == '}';
            }
        }
        if (*p == '[') {
            v.t = J::Arr;
            ++p;
            Ws();
            if (p < e && *p == ']')
                return ++p, true;
            for (;;) {
                J x;
                if (!Value(x, depth + 1))
                    return false;
                v.a.push_back(std::move(x));
                Ws();
                if (p < e && *p == ',') {
                    ++p;
                    continue;
                }
                return p < e && *p++ == ']';
            }
        }
        if (*p == '"') {
            v.t = J::Str;
            return String(v.s);
        }
        if (Lit("true"))
            return v.t = J::Bool, v.n = 1, true;
        if (Lit("false"))
            return v.t = J::Bool, v.n = 0, true;
        if (Lit("null"))
            return v.t = J::Null, true;
        const char* q = p;
        while (q < e && (std::strchr("+-.eE", *q) || (*q >= '0' && *q <= '9')))
            ++q;
        if (q == p)
            return false;
        const std::string num{p, q};
        char* end = nullptr;
        v.n = std::strtod(num.c_str(), &end);
        if (!end || *end)
            return false;
        v.t = J::Num;
        p = q;
        return true;
    }
};

std::u16string U16(const std::string& s) {
    std::u16string o;
    for (size_t i = 0; i < s.size();) {
        const auto c = static_cast<uint8_t>(s[i]);
        uint32_t u = c;
        int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        u = more == 3 ? c & 7 : more == 2 ? c & 15 : more == 1 ? c & 31 : c;
        ++i;
        for (; more > 0 && i < s.size(); --more, ++i)
            u = u << 6 | (static_cast<uint8_t>(s[i]) & 0x3F);
        if (u >= 0x10000) {
            u -= 0x10000;
            o += static_cast<char16_t>(0xD800 + (u >> 10));
            o += static_cast<char16_t>(0xDC00 + (u & 0x3FF));
        } else {
            o += static_cast<char16_t>(u);
        }
    }
    return o;
}

live::Item ItemOf(const J& v) {
    live::Item it;
    auto count = [&](int64_t n) { it.free = static_cast<uint32_t>(n > 0 ? n - 1 : 0); };
    if (v.t == J::Num) {
        it.id = static_cast<uint16_t>(v.I());
    } else if (v.t == J::Arr && !v.a.empty()) {
        it.id = static_cast<uint16_t>(v.a[0].I());
        if (v.a.size() > 1)
            count(v.a[1].I());
    } else if (v.t == J::Obj) {
        if (const J* x = v.Get("id"))
            it.id = static_cast<uint16_t>(x->I());
        if (const J* x = v.Get("n"))
            count(x->I());
        if (const J* x = v.Get("free"))
            it.free = static_cast<uint32_t>(x->I());
        if (const J* x = v.Get("sys"))
            it.sys = static_cast<uint8_t>(x->I());
        if (const J* x = v.Get("add"))
            it.add = static_cast<uint8_t>(x->I());
        if (const J* x = v.Get("fav"))
            it.fav = static_cast<int8_t>(x->I());
    }
    return it;
}

template <class C>
void Items(const J& v, C& out) {
    for (size_t k = 0; k < v.a.size() && k < out.size(); ++k)
        out[k] = ItemOf(v.a[k]);
}

template <class C>
void Nums(const J& v, C& out) {
    for (size_t k = 0; k < v.a.size() && k < out.size(); ++k)
        out[k] = static_cast<typename C::value_type>(v.a[k].I());
}

template <class C>
void Vec(const J& v, C& out) {
    out.clear();
    for (const J& x : v.a)
        out.push_back(static_cast<typename C::value_type>(x.I()));
}

template <class C>
void Indexed(const J& v, C& out) {
    for (const auto& [k, x] : v.o) {
        const long i = std::strtol(k.c_str(), nullptr, 10);
        if (i >= 0 && static_cast<size_t>(i) < out.size())
            out[i] = static_cast<typename C::value_type>(x.I());
    }
}

template <size_t N>
void Bits(const J& v, std::array<uint8_t, N>& out) {
    for (const J& x : v.a)
        if (const int64_t i = x.I(); i >= 0 && static_cast<size_t>(i >> 3) < N)
            out[i >> 3] |= static_cast<uint8_t>(1u << (i & 7));
}

std::vector<uint8_t> Hex(const std::string& s) {
    std::vector<uint8_t> o;
    auto h = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
    for (size_t i = 0; i + 1 < s.size(); i += 2)
        o.push_back(static_cast<uint8_t>(h(s[i]) << 4 | h(s[i + 1])));
    return o;
}

using live::LiveSnapshot;
// WHY: each std::function lambda has its own __func type, vtable and relocations (about 6 MB of the module file), so field tables are captureless lambdas
template <class S>
struct Field {
    const char* name;
    void (*set)(S&, const J&);
};

template <class S, size_t N>
const Field<S>* Find(const Field<S> (&t)[N], std::string_view k) {
    for (const Field<S>& f : t)
        if (k == f.name)
            return &f;
    return nullptr;
}

#define LAB_B(f) {#f, [](S& s, const J& v) { s.f = v.B(); }}
#define LAB_I(f) {#f, [](S& s, const J& v) { s.f = static_cast<decltype(s.f)>(v.I()); }}
#define LAB_F(f) {#f, [](S& s, const J& v) { s.f = static_cast<float>(v.n); }}
#define LAB_S(f) {#f, [](S& s, const J& v) { s.f = v.s; }}

using S = LiveSnapshot;
constexpr Field<S> SnapFields[] = {
        LAB_B(code_ok), LAB_B(save_ok), LAB_B(personal_ok), LAB_B(clock_ok), LAB_B(lang_ok),
        LAB_B(pos_ok), LAB_B(phone_ok), LAB_B(player_ok), LAB_B(camera_ok), LAB_B(order_ok),
        LAB_B(tool_ok), LAB_B(donated_ok), LAB_B(pockets_ok), LAB_B(kabu_ok), LAB_B(visitor_ok),
        LAB_B(stock_ok), LAB_B(cranny_ok), LAB_B(flags_ok), LAB_B(recipes_ok), LAB_B(villagers_ok), LAB_B(scene_ok), LAB_B(residents_ok),
        LAB_B(free), LAB_B(phone_open), LAB_B(bag_open), LAB_B(worn_open), LAB_B(loading),
        LAB_I(y), LAB_I(mo), LAB_I(d), LAB_I(h), LAB_I(mi), LAB_I(s), LAB_I(wday), LAB_I(player_no),
        LAB_I(personal_slot), LAB_I(hemi), LAB_I(scene_id), LAB_I(pocket_slots), LAB_I(bag_cursor),
        LAB_I(tool_id), LAB_I(wallet), LAB_I(miles), LAB_I(bank), LAB_I(house_level), LAB_I(house_loan),
        LAB_I(house_paid), LAB_I(chest_cap), LAB_I(birth_m), LAB_I(birth_d), LAB_I(fruit), LAB_I(reg_y),
        LAB_I(reg_m), LAB_I(reg_d), LAB_I(wish), LAB_I(kabu_sun), LAB_I(kabu_pat), LAB_I(weather_today),
        LAB_I(visitor_today), LAB_I(visitor_wday), LAB_I(island_rev), LAB_I(personal_at), LAB_I(actor_at), LAB_I(tour_id), LAB_I(tour_mo), LAB_I(tour_h),
        LAB_F(px), LAB_F(py), LAB_F(pz),
        LAB_S(diag), LAB_S(lang_folder), LAB_S(stage_name), LAB_S(visitor_label), LAB_S(talk_label),
        LAB_S(talk_near),
        {"island_name", [](LiveSnapshot& s, const J& v) { s.island_name = U16(v.s); }},
        {"player_name", [](LiveSnapshot& s, const J& v) { s.player_name = U16(v.s); }},
        {"residents",
         [](LiveSnapshot& s, const J& v) {
             s.residents_ok = true;
             for (size_t k = 0; k < v.a.size() && k < s.residents.size(); ++k) {
                 const J& r = v.a[k];
                 auto& o = s.residents[k];
                 o = {};
                 if (r.t != J::Obj)
                     continue;
                 o.present = true;
                 if (const J* x = r.Get("species"))
                     o.species = static_cast<uint8_t>(x->I());
                 if (const J* x = r.Get("variant"))
                     o.variant = static_cast<uint8_t>(x->I());
                 if (const J* x = r.Get("personality"))
                     o.personality = static_cast<uint8_t>(x->I());
                 if (const J* x = r.Get("born"); x && x->a.size() == 3) {
                     o.born_ok = true;
                     o.born_y = static_cast<uint16_t>(x->a[0].I());
                     o.born_m = static_cast<uint8_t>(x->a[1].I());
                     o.born_d = static_cast<uint8_t>(x->a[2].I());
                 }
             }
         }},
        {"pockets", [](LiveSnapshot& s, const J& v) { Items(v, s.pockets); }},
        {"worn", [](LiveSnapshot& s, const J& v) { Items(v, s.worn); }},
        {"chest",
         [](LiveSnapshot& s, const J& v) {
             s.chest.clear();
             s.chest_hash = 0;
             if (v.t != J::Arr)
                 return;
             for (const J& x : v.a)
                 s.chest.push_back(ItemOf(x));
             while (s.chest.size() < live::P::ChestCount)
                 s.chest.push_back(live::Item{});
             s.chest_hash = 1;
             for (const live::Item& it : s.chest)
                 s.chest_hash = (s.chest_hash ^ (uint64_t{it.id} << 32 | it.free)) * 1099511628211ull;
         }},
        {"caught",
         [](LiveSnapshot& s, const J& v) {
             for (size_t k = 0; k < v.a.size() && k < 3; ++k)
                 Vec(v.a[k], s.caught[k]);
         }},
        {"donated", [](LiveSnapshot& s, const J& v) { Vec(v, s.donated); }},
        {"recipe_collect", [](LiveSnapshot& s, const J& v) { Bits(v, s.recipe_collect), s.recipes_ok = true; }},
        {"recipe_made", [](LiveSnapshot& s, const J& v) { Bits(v, s.recipe_made); }},
        {"recipe_new", [](LiveSnapshot& s, const J& v) { Bits(v, s.recipe_new); }},
        {"recipe_fav", [](LiveSnapshot& s, const J& v) { Bits(v, s.recipe_fav); }},
        {"nmp_order", [](LiveSnapshot& s, const J& v) { Vec(v, s.nmp_order); }},
        {"nmp_flags", [](LiveSnapshot& s, const J& v) { Indexed(v, s.nmp_flags); }},
        {"nmp_reward", [](LiveSnapshot& s, const J& v) { Indexed(v, s.nmp_reward); }},
        {"nmp_bonus", [](LiveSnapshot& s, const J& v) { Indexed(v, s.nmp_bonus); }},
        {"kabu", [](LiveSnapshot& s, const J& v) { Nums(v, s.kabu); }},
        {"stock_catalog", [](LiveSnapshot& s, const J& v) { Items(v, s.stock_catalog); }},
        {"stock_leif", [](LiveSnapshot& s, const J& v) { Items(v, s.stock_leif); }},
        {"stock_redd", [](LiveSnapshot& s, const J& v) { Items(v, s.stock_redd); }},
        {"stock_tailor", [](LiveSnapshot& s, const J& v) { Items(v, s.stock_tailor); }},
        {"stock_cranny",
         [](LiveSnapshot& s, const J& v) {
             for (size_t k = 0; k < v.a.size() && k < s.stock_cranny.size(); ++k)
                 Items(v.a[k], s.stock_cranny[k]);
         }},
        {"event_flags", [](LiveSnapshot& s, const J& v) { Indexed(v, s.event_flags); }},
        {"structures", [](LiveSnapshot& s, const J& v) { s.structures = Hex(v.s); }},
        {"land_making", [](LiveSnapshot& s, const J& v) { s.land_making = Hex(v.s); }},
        {"field_blocks", [](LiveSnapshot& s, const J& v) { s.field_blocks = Hex(v.s); }},
        {"app_defs",
         [](LiveSnapshot& s, const J& v) {
             s.app_defs.clear();
             for (const J& x : v.a) {
                 LiveSnapshot::AppDef a;
                 if (const J* f = x.Get("id"))
                     a.id = static_cast<int>(f->I());
                 if (const J* f = x.Get("label"))
                     a.label = f->s;
                 if (const J* f = x.Get("flag"))
                     a.flag = f->s;
                 if (const J* f = x.Get("frame"))
                     a.frame = static_cast<int>(f->I());
                 s.app_defs.push_back(a);
             }
         }},
        {"phone_ui",
         [](LiveSnapshot& s, const J& v) {
             auto& u = s.phone_ui;
             for (const auto& [k, x] : v.o) {
                 if (k == "ok")
                     u.ok = x.B();
                 else if (k == "count")
                     u.count = static_cast<int>(x.I());
                 else if (k == "cursor")
                     u.cursor = static_cast<int>(x.I());
                 else if (k == "page")
                     u.page = static_cast<int>(x.I());
                 else if (k == "pages")
                     u.pages = static_cast<int>(x.I());
                 else if (k == "ids")
                     Vec(x, u.ids);
             }
         }},
        {"phone", [](LiveSnapshot& s, const J& v) { s.phone = {static_cast<int>(v.Get("id") ? v.Get("id")->I() : -1), v.Get("name") ? v.Get("name")->s : ""}; }},
        {"player", [](LiveSnapshot& s, const J& v) { s.player = {static_cast<int>(v.Get("id") ? v.Get("id")->I() : -1), v.Get("name") ? v.Get("name")->s : ""}; }},
        {"camera", [](LiveSnapshot& s, const J& v) { s.camera = {static_cast<int>(v.Get("id") ? v.Get("id")->I() : -1), v.Get("name") ? v.Get("name")->s : ""}; }},
        {"villagers",
         [](LiveSnapshot& s, const J& v) {
             s.villagers.clear();
             for (const J& x : v.a) {
                 LiveSnapshot::Villager w;
                 if (x.a.size() >= 3) {
                     std::snprintf(w.label, sizeof w.label, "%s", x.a[0].s.c_str());
                     w.x = static_cast<float>(x.a[1].n);
                     w.z = static_cast<float>(x.a[2].n);
                 }
                 s.villagers.push_back(w);
             }
         }},
    };

using live::ExtraSnapshot;
}
namespace xf {
using S = ExtraSnapshot;
constexpr Field<S> ExtraFields[] = {
        LAB_B(collect_ok), LAB_B(nmp_ok), LAB_B(visitors_ok), LAB_B(online), LAB_B(kk_ok), LAB_I(online_players),
        LAB_B(houses_ok), LAB_B(field_ok), LAB_I(home),
        LAB_I(five_quest), LAB_I(houses_rev), LAB_I(hotel_state), LAB_I(office_construction1),
        LAB_I(market_construction2), LAB_I(shop_level_map), LAB_I(tailor_level), LAB_I(museum_level),
        LAB_I(camp_level), LAB_I(field_rev), LAB_I(field_y), LAB_I(field_m), LAB_I(field_d),
        LAB_I(land_id), LAB_I(recipes), LAB_I(early_bird), LAB_I(night_owl), LAB_I(bridge_plus2),
        {"collect",
         [](ExtraSnapshot& x, const J& v) {
             x.collect_bits.assign(0x754, 0);
             for (const J& i : v.a)
                 if (const int64_t id = i.I(); id >= 0 && static_cast<size_t>(id >> 3) < x.collect_bits.size())
                     x.collect_bits[id >> 3] |= static_cast<uint8_t>(1u << (id & 7));
         }},
        {"bonus_v", [](ExtraSnapshot& x, const J& v) { Indexed(v, x.bonus_v); }},
        {"visitors",
         [](ExtraSnapshot& x, const J& v) {
             x.visitors.clear();
             for (const J& i : v.a)
                 x.visitors.push_back(i.s);
         }},
        {"kk_land",
         [](ExtraSnapshot& x, const J& v) {
             x.kk_land.assign(640, 0);
             Indexed(v, x.kk_land);
         }},
        {"kk_temp",
         [](ExtraSnapshot& x, const J& v) {
             x.kk_temp.assign(128, 0);
             Indexed(v, x.kk_temp);
         }},
        {"kk_players",
         [](ExtraSnapshot& x, const J& v) {
             x.kk_players.clear();
             for (const J& i : v.a) {
                 ExtraSnapshot::KkPlayer p;
                 for (const auto& [k, f] : i.o)
                     (k == "no" ? p.no : k == "count" ? p.count : k == "y" ? p.y : k == "m" ? p.m : p.d) =
                         static_cast<int>(f.I());
                 x.kk_players.push_back(p);
             }
         }},
        {"npc_houses", [](ExtraSnapshot& x, const J& v) { x.npc_houses = Hex(v.s); }},
        {"field", [](ExtraSnapshot& x, const J& v) { x.field = Hex(v.s); }},
        {"field_tiles",
         [](ExtraSnapshot& x, const J& v) {
             for (const auto& [at, tile] : v.o)
                 if (const std::vector<uint8_t> bytes = Hex(tile.s); std::strtoull(at.c_str(), nullptr, 10) + bytes.size() <= x.field.size())
                     std::copy(bytes.begin(), bytes.end(), x.field.begin() + static_cast<std::ptrdiff_t>(std::strtoull(at.c_str(), nullptr, 10)));
         }},
        {"museum_construction", [](ExtraSnapshot& x, const J& v) {
             for (size_t k = 0; k < v.a.size() && k < 3; ++k)
                 x.museum_construction[k] = static_cast<int>(v.a[k].I());
         }},
        {"players",
         [](ExtraSnapshot& x, const J& v) {
             x.players.clear();
             for (const J& i : v.a) {
                 ExtraSnapshot::MapPlayer p;
                 if (const J* f = i.Get("no"))
                     p.no = static_cast<int>(f->I());
                 if (const J* f = i.Get("name"))
                     p.name = U16(f->s);
                 if (const J* f = i.Get("days"))
                     p.days = static_cast<int>(f->I());
                 if (const J* f = i.Get("look")) {
                     Nums(*f, p.look);
                     p.look_ok = true;
                 }
                 x.players.push_back(p);
             }
         }},
        {"others",
         [](ExtraSnapshot& x, const J& v) {
             x.others.clear();
             for (const J& i : v.a) {
                 ExtraSnapshot::OtherPlayer p;
                 if (const J* f = i.Get("name"))
                     p.name = U16(f->s);
                 if (const J* f = i.Get("x"))
                     p.x = static_cast<float>(f->n);
                 if (const J* f = i.Get("z"))
                     p.z = static_cast<float>(f->n);
                 if (const J* f = i.Get("look")) {
                     Nums(*f, p.look);
                     p.look_ok = true;
                 }
                 x.others.push_back(p);
             }
         }},
        {"daily", [](ExtraSnapshot& x, const J& v) { Nums(v, x.daily); }},
        {"talked", [](ExtraSnapshot& x, const J& v) { Nums(v, x.talked); }},
        {"friendship", [](ExtraSnapshot& x, const J& v) { Nums(v, x.friendship); }},
        {"moving", [](ExtraSnapshot& x, const J& v) { Nums(v, x.moving); }},
        {"gave", [](ExtraSnapshot& x, const J& v) { Nums(v, x.gave); }},
        {"place", [](ExtraSnapshot& x, const J& v) { Nums(v, x.place); }},
        {"rating", [](ExtraSnapshot& x, const J& v) { Nums(v, x.rating); x.rating_ok = x.rating[ExtraSnapshot::REvalUnlock] >= 0; }},
    };
}
namespace {

#undef LAB_B
#undef LAB_I
#undef LAB_F
#undef LAB_S

}

void Unread(std::string_view part, live::LiveSnapshot& s, live::ExtraSnapshot& xs) {
    const auto player_off = [&] {
        s.player_ok = s.free = false;
        s.loading = true;
        s.talk_label.clear();
        s.talk_near.clear();
    };
    const auto camera_off = [&] {
        s.camera_ok = s.free = s.bag_open = s.worn_open = false;
        s.bag_cursor = -1;
    };
    if (part == "save" || part == "gone")
        static_cast<live::SaveData&>(s) = {};
    if (part == "gone") {
        player_off();
        camera_off();
        s.phone_ok = s.phone_open = s.scene_ok = s.pos_ok = false;
        s.stage_name.clear();
        s.game_gone = true;
    }
    if (part == "extra") {
        live::ExtraSnapshot off;
        off.others = xs.others;
        off.home = xs.home;
        off.field_ok = xs.field_ok, off.field = xs.field, off.field_rev = xs.field_rev;
        off.field_y = xs.field_y, off.field_m = xs.field_m, off.field_d = xs.field_d, off.land_id = xs.land_id;
        off.online_ok = false;
        xs = off;
    }
    if (part == "player_no") {
        s.player_no = -1;
        s.personal_ok = s.pos_ok = false;
        s.personal_at = 0;
    }
    if (part == "player")
        player_off();
    if (part == "camera")
        camera_off();
    if (part == "phone") {
        s.phone_ok = s.phone_open = false;
        s.phone_ui_torn = s.phone_ui.ok;
        s.phone_ui = {};
    }
    if (part == "stage")
        s.stage_name.clear(), s.scene_id = -1;
    if (part == "flags")
        s.flags_ok = false;
}

bool Parse(std::string_view json, Scenario& out, std::string& why) {
    J doc;
    if (!Parser{json}.Doc(doc, why))
        return false;
    if (doc.t != J::Obj) {
        why = "scenario: not an object";
        return false;
    }
    if (const J* v = doc.Get("id"))
        out.id = v->s;
    if (const J* v = doc.Get("settle_ms"))
        out.settle_ms = static_cast<int>(v->I());
    if (const J* v = doc.Get("own"))
        out.own = static_cast<int>(v->I());
    if (const J* v = doc.Get("gap"))
        out.gap = static_cast<int>(v->I());
    if (const J* v = doc.Get("gap_parts")) {
        out.gap_parts.clear();
        for (const J& p : v->a)
            out.gap_parts.push_back(p.s);
    }
    if (const J* v = doc.Get("loads"))
        out.loads = std::clamp(static_cast<int>(v->I()), 0, 1000);
    if (const J* v = doc.Get("loads_late"))
        out.loads_late = v->I() != 0;
    if (const J* v = doc.Get("loads_full"))
        out.loads_full = v->I() != 0;
    if (const J* v = doc.Get("step_ms"))
        out.step_ms = std::clamp(static_cast<int>(v->I()), 5, 100);
    if (const J* v = doc.Get("props"))
        for (const auto& [k, x] : v->o)
            out.props[k] = x.t == J::Str ? x.s : std::to_string(x.I());
    if (const J* v = doc.Get("tap")) {
        if (const J* ms = v->Get("ms"))
            out.tap_ms = static_cast<int>(ms->I());
        if (const J* ac = v->Get("actions"))
            for (const J& a : ac->a)
                if (a.t == J::Arr && !a.a.empty() && a.a[0].t == J::Str)
                    out.tap_actions.emplace_back(a.a[0].s, a.a.size() > 1 ? a.a[1].I() : 0);
    }
    if (const J* v = doc.Get("later")) {
        if (const J* ms = v->Get("ms"))
            out.later_ms = static_cast<int>(ms->I());
        if (const J* pr = v->Get("props"))
            for (const auto& [k, x] : pr->o)
                out.later_props[k] = x.t == J::Str ? x.s : std::to_string(x.I());
        if (const J* ac = v->Get("actions"))
            for (const J& a : ac->a)
                if (a.t == J::Arr && !a.a.empty() && a.a[0].t == J::Str)
                    out.later_actions.emplace_back(a.a[0].s, a.a.size() > 1 ? a.a[1].I() : 0);
    }
    if (const J* v = doc.Get("pages"))
        for (const J& p : v->a)
            if (p.a.size() == 2)
                out.pages.emplace_back(static_cast<int>(p.a[0].I()), p.a[1].s);
    if (const J* v = doc.Get("finger"))
        for (const J& t : v->a)
            out.finger.push_back(static_cast<int>(t.I()));
    if (const J* v = doc.Get("f64"))
        for (const auto& [k, x] : v->o)
            out.f64[k] = x.n;
    if (const J* v = doc.Get("kept"))
        for (const auto& [k, x] : v->o)
            if (x.t == J::Num && !k.empty() && k.find_first_not_of("0123456789") == std::string::npos)
                out.kept[std::atoi(k.c_str())] = x.I();
    if (const J* v = doc.Get("force"))
        for (const auto& [k, x] : v->o)
            out.force[k] = x.t == J::Str ? x.s : std::to_string(x.I());
    for (const auto& [key, list] : {std::pair{"press", &out.press}, std::pair{"reset", &out.reset}})
        if (const J* v = doc.Get(key))
            for (const J& a : v->a)
                list->push_back(a.I());
    if (const J* v = doc.Get("actions"))
        for (const J& a : v->a)
            if (a.t == J::Arr && !a.a.empty() && a.a[0].t == J::Str)
                out.actions.emplace_back(a.a[0].s, a.a.size() > 1 ? a.a[1].I() : 0);
    if (const J* v = doc.Get("snap")) {
        for (const auto& [k, x] : v->o)
            if (const Field<LiveSnapshot>* f = Find(SnapFields, k))
                f->set(out.snap, x);
    }
    if (const J* v = doc.Get("extra")) {
        for (const auto& [k, x] : v->o)
            if (const Field<live::ExtraSnapshot>* f = Find(xf::ExtraFields, k))
                f->set(out.xs, x);
    }
    if (const J* l = doc.Get("later"))
        if (const J* v = l->Get("extra")) {
            out.later_has_xs = true;
            out.later_xs = out.xs;
            for (const auto& [k, x] : v->o)
                if (const Field<live::ExtraSnapshot>* f = Find(xf::ExtraFields, k))
                    f->set(out.later_xs, x);
        }
    if (const J* l = doc.Get("later"))
        if (const J* v = l->Get("snap")) {
            out.later_has_snap = true;
            out.later_snap = out.snap;
            for (const auto& [k, x] : v->o)
                if (const Field<LiveSnapshot>* f = Find(SnapFields, k))
                    f->set(out.later_snap, x);
        }
    if (const J* l = doc.Get("steps"))
        for (const J& v : l->a) {
            Step st{.snap = out.snap, .xs = out.xs};
            if (const J* ms = v.Get("ms"))
                st.ms = static_cast<int>(ms->I());
            if (const J* s = v.Get("snap"))
                for (const auto& [k, x] : s->o)
                    if (const Field<LiveSnapshot>* f = Find(SnapFields, k))
                        f->set(st.snap, x);
            if (const J* s = v.Get("extra"))
                for (const auto& [k, x] : s->o)
                    if (const Field<live::ExtraSnapshot>* f = Find(xf::ExtraFields, k))
                        f->set(st.xs, x);
            if (const J* h = v.Get("f64"))
                for (const auto& [k, x] : h->o)
                    st.f64[k] = x.n;
            if (const J* u = v.Get("unread"))
                for (const J& p : u->a)
                    Unread(p.s, st.snap, st.xs);
            for (const auto& [name, list] : {std::pair{"actions", &st.actions}, std::pair{"taps", &st.taps}})
                if (const J* ac = v.Get(name))
                    for (const J& a : ac->a)
                        if (a.t == J::Arr && !a.a.empty() && a.a[0].t == J::Str)
                            list->emplace_back(a.a[0].s, a.a.size() > 1 ? a.a[1].I() : 0);
            out.steps.push_back(std::move(st));
        }
    return true;
}

std::vector<std::string> Scenario::NeverRan(int last_ms) const {
    std::vector<std::string> out;
    const auto see = [&](const char* what, bool is, int at) {
        if (is && (at < 0 || at > last_ms))
            out.push_back(std::string{what} + (at < 0 ? " has no time" : " at " + std::to_string(at) + " ms never ran") +
                          ": the last tick is at " + std::to_string(last_ms) + " ms");
    };
    see("the tap", !tap_actions.empty(), tap_ms);
    see("the later change", !later_props.empty() || !later_actions.empty() || later_has_xs || later_has_snap, later_ms);
    for (const Step& st : steps)
        see("the step", true, st.ms);
    for (const auto& [at, id] : pages)
        see("the page's turn", true, at);
    for (const int at : finger)
        see("the finger", true, at);
    return out;
}

std::string SwitchDir() {
#ifdef __ANDROID__
    char pkg[256] = {};
    if (std::FILE* f = std::fopen("/proc/self/cmdline", "rb")) {
        if (std::fread(pkg, 1, sizeof pkg - 1, f) == 0)
            pkg[0] = 0;
        std::fclose(f);
    }
    if (char* c = std::strchr(pkg, ':'))
        *c = 0;
    const std::string dir = "/sdcard/Android/data/" + std::string{pkg} + "/files/acnh-lab/";
    struct stat st{};
    return pkg[0] && ::stat(dir.c_str(), &st) == 0 && S_ISDIR(st.st_mode) ? dir : std::string{};
#else
    return {};
#endif
}

int StepProp() {
#ifdef __ANDROID__
    char v[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.acnh.lab", v) <= 0 || !v[0])
        return -1;
    char* end = nullptr;
    const long n = std::strtol(v, &end, 10);
    return end && !*end && n >= 0 ? static_cast<int>(n) : -1;
#else
    return -1;
#endif
}

void HoldMs(int64_t at) {
    live::now_held_ms.store(at ? at - live::now_offset_ms.load(std::memory_order_relaxed) : 0, std::memory_order_relaxed);
}

void AdvanceMs(int64_t ms) {
    live::now_offset_ms.fetch_add(ms, std::memory_order_relaxed);
}

void AdvanceTo(int64_t at) {
    AdvanceMs(std::max<int64_t>(0, at - static_cast<int64_t>(live::NowMs())));
}

}
}
#endif
