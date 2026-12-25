// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <variant>
#include <vector>

#include "acnh_ahead.h"
#include "acnh_bcsv.h"
#include "acnh_calendar.h"
#include "acnh_catalog.h"
#include "acnh_date_words.h"
#include "acnh_dish_rows.h"
#include "acnh_field.h"
#include "acnh_flavor.h"
#include "acnh_font.h"
#include "acnh_diy_panel.h"
#include "acnh_goods.h"
#include "acnh_lab.h"
#include "acnh_lang_grammar.h"
#include "acnh_map.h"
#include "acnh_map_layout.h"
#include "acnh_msbt.h"
#include "acnh_nm_short.h"
#include "acnh_publish.h"
#include "acnh_romfs.h"
#include "acnh_types.h"
#include "acnh_ui_theme.h"

namespace {

using Value = std::variant<int64_t, double, std::string>;

struct Host {
    std::vector<std::string> roots;
    std::map<std::string, Value> out;
    const acnh::lab::Scenario* scn = nullptr;
    std::map<std::string, std::string> props;
    std::string page;            ///< what "__page" says
    std::set<std::string> twice; ///< the names two groups of the module send
    std::map<std::string, double> now;
};
Host g_host;

/// The pictures the module asks for ahead, one landing every `each` ms, as the runtime's workers load them.
struct Loads {
    std::atomic<uint64_t> activity{0};
    std::atomic<int> inflight{0};
    acnh::ahead::Learned own;
    std::set<std::string> known;
    std::vector<std::string> next; ///< asked for in the last tick
    std::deque<std::pair<std::string, uint64_t>> waiting; ///< with the time each one lands
    int each = 0;
    bool late = false;
    uint64_t free_at = 0;

    void Begin(const std::string& key, uint64_t now) {
        free_at = std::max(free_at, now) + each, ++inflight, activity = now;
        waiting.emplace_back(key.substr(std::string_view{"module:acnh/"}.size()), free_at);
        own.Saw(waiting.back().first);
    }
    void Tick() {
        const uint64_t now = acnh::live::NowMs();
        for (const auto& key : std::exchange(next, {}))
            Begin(key, now);
        for (; !waiting.empty() && waiting.front().second <= now; waiting.pop_front(), --inflight, activity = now)
            own.Gave(waiting.front().first, 0);
        // WHY: the runtime loads only what the shown page draws, and only Home and the Daily checklist draw the pixels that ask ahead
        if (!g_host.page.empty() && g_host.page != "main" && g_host.page != "check")
            return;
        const auto n = g_host.out.find("ahead.n");
        const int64_t* count = n == g_host.out.end() ? nullptr : std::get_if<int64_t>(&n->second);
        for (int64_t i = 0; count && i < *count; ++i)
            if (const auto at = g_host.out.find("ahead." + std::to_string(i)); at != g_host.out.end())
                if (const auto* key = std::get_if<std::string>(&at->second); key && known.insert(*key).second) {
                    if (late)
                        next.push_back(*key);
                    else
                        Begin(*key, now);
                }
    }
};

FILE* Open(const std::string& path) {
    for (const auto& r : g_host.roots) {
        std::string p = r + path;
        if (FILE* f = std::fopen(p.c_str(), "rb"))
            return f;
    }
    return nullptr;
}

// WHY: the manifest names some map/ pictures itself (src, src_format "...th=%d" on bind thv, which the manifest's derived thv sets to 0-3), so no published value carries them; lab.py sets ACNH_REPO to the checkout the host is built from
std::vector<std::string> ManifestMapKeys() {
    std::vector<std::string> keys;
    const char* repo = std::getenv("ACNH_REPO");
    if (!repo)
        return keys;
    std::ifstream f(std::string{repo} + "/packages/AnimalCrossingNH/dualscreen/manifest.json", std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string text = ss.str();
    static constexpr std::string_view Lead = "\"module:acnh/map/";
    for (size_t at = text.find(Lead); at != std::string::npos; at = text.find(Lead, at + 1)) {
        const size_t end = text.find('"', at + 1);
        if (end == std::string::npos)
            break;
        const std::string key = text.substr(at + 1, end - at - 1);
        const size_t d = key.find("%d");
        if (d == std::string::npos) {
            keys.push_back(key);
            continue;
        }
        for (int th = 0; th <= 3; ++th)
            keys.push_back(key.substr(0, d) + std::to_string(th) + key.substr(d + 2));
    }
    std::sort(keys.begin(), keys.end());
    keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
    return keys;
}

size_t ReadRomfs(void*, const char* path, uint64_t offset, void* output, size_t size) {
    FILE* f = Open(path[0] == '/' ? path : std::string{"/"} + path);
    if (!f)
        return 0;
    size_t n = 0;
    if (!output) {
        _fseeki64(f, 0, SEEK_END);
        n = static_cast<size_t>(_ftelli64(f));
    } else {
        _fseeki64(f, static_cast<int64_t>(offset), SEEK_SET);
        n = std::fread(output, 1, size, f);
    }
    std::fclose(f);
    return n;
}

void PubI(void*, const char* name, int64_t v) {
    g_host.out[name] = v;
}
void PubF(void*, const char* name, double v) {
    if (std::isfinite(v))
        g_host.out[name] = v;
}
void PubT(void*, const char* name, const char* v) {
    if (v)
        g_host.out[name] = std::string{v};
}
void PubA(void*, const char* name, uint64_t v) {
    g_host.out[name] = static_cast<int64_t>(v);
}
void Nop(void*) {}
void Log(void*, uint32_t level, const char* msg) {
    if (msg && std::strncmp(msg, "ACNH two groups", 15) == 0) {
        g_host.twice.insert(msg);
        return;
    }
    if (level <= 1 && msg && std::strncmp(msg, "ACNH lab", 8) != 0)
        std::fprintf(stderr, "  log %u %s\n", level, msg);
}
int64_t GetI(void*, const char* name, int64_t fallback) {
    if (auto it = g_host.now.find(name); it != g_host.now.end())
        return static_cast<int64_t>(it->second);
    if (g_host.scn)
        if (auto it = g_host.scn->f64.find(name); it != g_host.scn->f64.end())
            return static_cast<int64_t>(it->second);
    if (auto it = g_host.out.find(name); it != g_host.out.end())
        if (const int64_t* v = std::get_if<int64_t>(&it->second))
            return *v;
    return fallback;
}
double GetF(void*, const char* name, double fallback) {
    if (auto it = g_host.now.find(name); it != g_host.now.end())
        return it->second;
    if (g_host.scn)
        if (auto it = g_host.scn->f64.find(name); it != g_host.scn->f64.end())
            return it->second;
    return fallback;
}
const char* GetT(void*, const char* name) {
    return std::strcmp(name, "__page") == 0 && !g_host.page.empty() ? g_host.page.c_str() : nullptr;
}
uint64_t Tick(void*) {
    return static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
}

void Esc(std::string& o, const std::string& s) {
    o += '"';
    for (unsigned char c : s) {
        switch (c) {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        case '\t': o += "\\t"; break;
        default:
            if (c < 0x20) {
                char b[8];
                std::snprintf(b, sizeof b, "\\u%04x", c);
                o += b;
            } else
                o += static_cast<char>(c);
        }
    }
    o += '"';
}

std::string Json(const std::map<std::string, Value>& m) {
    std::string o = "{\n";
    bool first = true;
    for (const auto& [k, v] : m) {
        if (!first)
            o += ",\n";
        first = false;
        Esc(o, k);
        o += ": ";
        if (auto* i = std::get_if<int64_t>(&v))
            o += std::to_string(*i);
        else if (auto* d = std::get_if<double>(&v)) {
            char b[40];
            std::snprintf(b, sizeof b, "%.9g", *d);
            o += b;
            if (!std::strpbrk(b, ".e"))
                o += ".0";
        } else
            Esc(o, std::get<std::string>(v));
    }
    return o + "\n}\n";
}

}

// WHY: the module reads debug.acnh.* through the Android property call; the lab answers it from the scenario
extern "C" int __system_property_get(const char* name, char* value) {
    value[0] = 0;
    auto it = g_host.props.find(name);
    if (it == g_host.props.end())
        return 0;
    const size_t n = std::min<size_t>(it->second.size(), 91);
    std::memcpy(value, it->second.data(), n);
    value[n] = 0;
    return static_cast<int>(n);
}

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: lab_host <out dir> <romfs root>[;<root>...] <scenario.json>...\n");
        return 2;
    }
    const std::string out_dir = argv[1];
    for (std::stringstream ss{argv[2]}; ss.good();) {
        std::string r;
        std::getline(ss, r, ';');
        if (!r.empty())
            g_host.roots.push_back(r);
    }
    EdenDsmodHostApi api{};
    api.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION;
    api.struct_size = sizeof api;
    api.title_id = 0x01006F8002326000ull;
    api.get_tick = Tick;
    api.log = Log;
    api.begin_output = Nop;
    api.end_output = Nop;
    api.publish_i64 = PubI;
    api.publish_f64 = PubF;
    api.publish_text = PubT;
    api.publish_address = PubA;
    api.read_romfs = ReadRomfs;
    api.get_i64 = GetI;
    api.get_f64 = GetF;
    api.get_text = GetT;

    const auto t0 = std::chrono::steady_clock::now();
    acnh::Romfs romfs{&api};
    acnh::Catalog catalog{romfs};
    acnh::Fonts fonts{romfs};
    acnh::MapSetFonts(&fonts);
    acnh::Services services;
    services.romfs = &romfs;
    services.catalog = &catalog;
    services.fonts = &fonts;
    if (std::string{argv[3]} == "--tables") {
        catalog.Load();
        std::ofstream o(out_dir, std::ios::binary);
        const auto q = [](const std::string& t) {
            std::string r = "\"";
            for (const char c : t)
                r += c == '"' || c == '\\' ? std::string{"\\"} + c : std::string(1, c);
            return r + "\"";
        };
        o << "{\"items\":[";
        bool first = true;
        for (const auto& it : catalog.Items()) {
            o << (first ? "" : ",") << "[" << it.id << "," << q(it.label) << "," << it.price << "," << it.stack_max
              << "," << it.kind << "]";
            first = false;
        }
        o << "],\"critters\":[";
        for (int k = 0; k < 3; ++k) {
            o << (k ? "," : "") << "[";
            first = true;
            for (const auto& c : catalog.Critters(k)) {
                o << (first ? "" : ",") << "[" << c.uid << "," << c.item << "," << q(c.label) << "]";
                first = false;
            }
            o << "]";
        }
        o << "],\"villagers\":[";
        first = true;
        for (const auto& v : catalog.Villagers()) {
            o << (first ? "" : ",") << "[" << q(v.label) << "," << int{v.personality} << "," << int{v.birth_month}
              << "," << int{v.birth_day} << "]";
            first = false;
        }
        o << "],\"races\":[";
        if (const acnh::Bcsv* race = catalog.Table("NmlNpcRaceParam"))
            for (size_t r = 0; r < race->Rows(); ++r)
                o << (r ? "," : "") << q(race->Str(r, acnh::Bcsv::Key("Label", "string8")));
        o << "]}";
        std::printf("LAB tables %zu items\n", catalog.Items().size());
        return 0;
    }
    if (std::string{argv[3]} == "--texts") {
        catalog.Load();
        std::ofstream o(out_dir, std::ios::binary);
        int n = 0;
        const auto put = [&](std::string_view folder, const std::string& where, std::string t) {
            std::replace(t.begin(), t.end(), '\n', '|');
            std::replace(t.begin(), t.end(), '\r', '|');
            o << folder << '\t' << where << '\t' << t << '\n';
            ++n;
        };
        for (int li = 0; li < static_cast<int>(acnh::Lang::Count); ++li) {
            const auto l = static_cast<acnh::Lang>(li);
            const std::string_view folder = acnh::LangFolder(l);
            for (const char* group : {"String", "LayoutMsg", "System"})
                for (const std::string& path : catalog.MessagePaths(l, group))
                    if (const auto m = catalog.Message(l, path))
                        for (const auto& [label, raw] : m->All())
                            put(folder, path + ":" + label, m->Text(label));
            acnh::Catalog::Outfit of;
            for (const auto& it : catalog.Items()) {
                const std::string id = std::to_string(it.id);
                put(folder, "name:" + id, catalog.PocketItemName(l, it.id, 0, false));
                put(folder, "names:" + id, catalog.PocketItemName(l, it.id, 0, true));
                if (catalog.OutfitOf(l, it.id, of))
                    put(folder, "colour:" + id, of.colour);
            }
        }
        std::printf("LAB texts %d lines\n", n);
        return n ? 0 : 1;
    }
    if (std::string{argv[3]} == "--plates") {
        catalog.Load();
        static constexpr const char* Labels[] = {"1001_00", "1002_00", "1002_01", "1002_02", "1003_00", "1003_01", "1003_02",
                                                 "1003_03", "1004_00", "1004_01", "1004_02", "1004_03", "1005_00", "1005_01",
                                                 "1006_00", "1006_01", "1007_00", "1007_01"};
        const int room = static_cast<int>(acnh::kPlateBoxPx) - 4 - 60;
        int n = 0, shrunk = 0, bad = 0, widest = 0;
        for (int li = 0; li < static_cast<int>(acnh::Lang::Count); ++li) {
            const auto l = static_cast<acnh::Lang>(li);
            const std::string_view folder = acnh::LangFolder(l);
            const char* face = folder == "KRko" ? "ui_kr" : folder == "CNzh" ? "ui_cn" : folder == "TWzh" ? "ui_tw" : "ui";
            for (const char* label : Labels) {
                const std::string t = catalog.Text(l, "String/STR_Common", label);
                if (t.empty())
                    continue;
                const int ink = acnh::ResPlateInk(romfs, face, t);
                ++n, widest = std::max(widest, ink);
                if (ink > room) {
                    ++shrunk;
                    const bool small = ink * 4 > room * 5;
                    bad += small;
                    std::printf("LAB PLATE %s %.*s %s \"%s\" ink %d > %d: drawn at %d %%\n", small ? "SMALL" : "SHRUNK",
                                static_cast<int>(folder.size()), folder.data(), label, t.c_str(), ink, room, room * 100 / ink);
                }
            }
        }
        std::printf("LAB PLATES names=%d widest=%d room=%d shrunk=%d below_80pct=%d %s\n", n, widest, room, shrunk, bad,
                    n && !bad ? "PASS" : "FAIL");
        return n && !bad ? 0 : 1;
    }
    if (std::string{argv[3]} == "--nmtitles") {
        catalog.Load();
        acnh::TextWidth widths{&romfs, &fonts};
        const acnh::Bcsv* nmp = catalog.Table("EventFlagsLifeSupportDailyParam");
        std::ofstream o(out_dir, std::ios::binary);
        const auto q = [](const std::string& t) {
            std::string r = "\"";
            for (const char c : t)
                r += c == '"' || c == '\\' ? std::string{"\\"} + c : std::string(1, c);
            return r + "\"";
        };
        int n = 0, two = 0;
        std::map<std::string, int> measured;
        const auto measure = [&](const std::string& t) {
            if (!t.empty())
                measured.emplace(t, widths.Measure(t));
        };
        if (argc > 4) {
            std::ifstream in(argv[4], std::ios::binary);
            for (std::string line; std::getline(in, line);) {
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                measure(line);
            }
        }
        o << "{\"rows\": [";
        for (int li = 0; nmp && li < static_cast<int>(acnh::Lang::Count); ++li) {
            const auto l = static_cast<acnh::Lang>(li);
            const std::string_view folder = acnh::LangFolder(l);
            const auto titles = catalog.Message(l, "System/NookMilage/NookMilagePlus_Title");
            const auto articles = catalog.Message(l, "String/STR_Article");
            for (size_t r = 0; titles && r < nmp->Rows(); ++r) {
                char lab[16];
                std::snprintf(lab, sizeof lab, "%03u", static_cast<unsigned>(nmp->U(r, acnh::Bcsv::Key("MsID", "u16"))));
                const uint32_t item = nmp->U(r, acnh::Bcsv::Key("ItemNameUniqueID", "u16"));
                const uint32_t reward = nmp->U(r, acnh::Bcsv::Key("Reward", "u16"));
                std::string rw = std::to_string(reward);
                for (int k = static_cast<int>(rw.size()) - 3; k > 0; k -= 3)
                    rw.insert(static_cast<size_t>(k), folder == "EUde" ? "." : ",");
                std::string bare, only, key;
                const std::u16string* raw = titles->Raw(lab);
                if (raw && item != 0xFFFE && item != 0xFFFF) {
                    const acnh::ItemNameRaw name = acnh::FindItemNameRaw(catalog, l, static_cast<uint16_t>(item));
                    bare = acnh::ComposeItemMessage(l, acnh::NmShortItemMessage(*raw, false), name, 1, articles.get(), nullptr);
                    only = acnh::ComposeItemMessage(l, acnh::NmShortItemMessage(*raw, true), name, 1, articles.get(), nullptr);
                    key = acnh::Msbt::ToUtf8(name.singular);
                }
                const acnh::NmTitle t = acnh::NmFitTitle(catalog, widths, l, lab, item, rw, nullptr);
                if (t.text.empty())
                    continue;
                const std::string full = item != 0xFFFE && item != 0xFFFF
                                             ? acnh::ComposeItemMessage(catalog, l, "System/NookMilage/NookMilagePlus_Title", lab,
                                                                        static_cast<uint16_t>(item), 1, nullptr)
                                             : catalog.Text(l, "System/NookMilage/NookMilagePlus_Title", lab);
                o << (n ? ",\n" : "") << "[" << q(std::string{folder}) << "," << nmp->U(r, acnh::Bcsv::Key("UniqueID", "u16"))
                  << "," << q(lab) << "," << q(rw) << "," << item << "," << q(full) << "," << q(bare) << "," << q(only) << ","
                  << q(key) << "," << q(t.text) << "," << (t.small ? 1 : 0) << "," << (t.fits ? 1 : 0) << "]";
                for (const std::string& x : {full, bare, only, rw, t.text})
                    measure(x);
                ++n;
                if (!t.fits) {
                    ++two;
                    std::printf("LAB NMTITLE TWO LINES %.*s uid %u \"%s\" (full \"%s\")\n", static_cast<int>(folder.size()),
                                folder.data(), static_cast<unsigned>(nmp->U(r, acnh::Bcsv::Key("UniqueID", "u16"))), t.text.c_str(),
                                full.c_str());
                }
            }
        }
        o << "],\n\"widths\": {";
        bool first = true;
        for (const auto& [t, w] : measured) {
            o << (first ? "" : ",\n") << q(t) << ": " << w;
            first = false;
        }
        o << "}}";
        std::printf("LAB NMTITLES titles=%d two_lines=%d %s\n", n, two, n && !two ? "PASS" : "FAIL");
        return n && !two ? 0 : 1;
    }
    if (std::string{argv[3]} == "--goods") {
        catalog.Load();
        acnh::TextWidth widths{&romfs, &fonts};
        constexpr std::string_view NoStart =
            "\u3041\u3043\u3045\u3047\u3049\u3063\u3083\u3085\u3087\u308e\u30a1\u30a3\u30a5\u30a7\u30a9\u30c3\u30e3\u30e5\u30e7\u30ee\u30f5\u30f6\u30fc\u30fb"
            "\u3001\u3002\u3005\u3099\u309a\u309d\u309e\u30fd\u30fe\uff61\uff63\uff64\uff65\uff67\uff68\uff69\uff6a\uff6b\uff6c\uff6d\uff6e\uff6f\uff70\uff9e\uff9f";
        static constexpr std::pair<acnh::Lang, const char*> All[] = {
            {acnh::Lang::USen, "USen"}, {acnh::Lang::EUde, "EUde"}, {acnh::Lang::EUfr, "EUfr"}, {acnh::Lang::EUru, "EUru"}, {acnh::Lang::EUnl, "EUnl"},
            {acnh::Lang::JPja, "JPja"}, {acnh::Lang::CNzh, "CNzh"}, {acnh::Lang::TWzh, "TWzh"}, {acnh::Lang::KRko, "KRko"}};
        const auto wide_script = [](const std::string& x) {
            return std::any_of(x.begin(), x.end(), [](char ch) { return static_cast<unsigned char>(ch) >= 0xe3 && static_cast<unsigned char>(ch) <= 0xed; });
        };
        int bad = 0;
        std::map<std::string, int> told;
        const auto fault = [&](const char* what, const char* tag, int px, const std::string& t, std::string b) {
            ++bad;
            std::replace(b.begin(), b.end(), '\n', '|');
            if (++told[std::string{what} + tag] <= 6)
                std::printf("LAB GOODS %s %s %d \"%s\" -> \"%s\"\n", what, tag, px, t.c_str(), b.c_str());
        };
        const auto read = [&](size_t n, const char* what, std::string_view in) {
            if (n == 0) {
                ++bad;
                std::printf("LAB GOODS NOTHING READ: no %s in %.*s\n", what, static_cast<int>(in.size()), in.data());
            }
        };
        const auto look = [&](const char* tag, const std::string& t, const std::string& b, int px, int room) {
            for (size_t a = 0, e; a <= b.size(); a = e + 1) {
                e = std::min(b.find('\n', a), b.size());
                const std::string line = b.substr(a, e - a);
                if (acnh::pub::LineW(widths, line, px) > room)
                    fault("OVER", tag, px, t, b);
                if (a > 0 && (line.starts_with('-') || line.starts_with(' ')))
                    fault("START", tag, px, t, b);
                if (e < b.size() && line.ends_with(' '))
                    fault("END", tag, px, t, b);
                if (a > 0 && line.size() >= 3 && static_cast<unsigned char>(line[0]) >= 0xe0 &&
                    NoStart.find(line.substr(0, 3)) != std::string_view::npos)
                    fault("START", tag, px, t, b);
                if (e < b.size() && line.ends_with('-') && wide_script(t) && t.find(line) == std::string::npos)
                    fault("HYPHEN", tag, px, t, b);
            }
        };
        struct Box {
            const char* id;
            int room, lines;
        };
        std::vector<Box> all_boxes;
        using namespace acnh::pub;
        for (const GoodsForm& form : {GoodsBig3, GoodsTall3, GoodsTickets3, GoodsBig5, GoodsMid5, GoodsWide3, GoodsLow3, GoodsRow2, GoodsShelf4}) {
            all_boxes.push_back({form.id, form.room, form.lines});
            if (form.lines_tagged != form.lines)
                all_boxes.push_back({"tagged", form.room, form.lines_tagged});
        }
        const std::vector<Box> counted{{GoodsWide3.id, GoodsWide3.room, GoodsWide3.lines}, {GoodsLow3.id, GoodsLow3.room, GoodsLow3.lines}};
        for (const auto& [l, tag] : All)
            for (const char* count : {"", " x10"}) {
                const std::vector<Box>& boxes = *count ? counted : all_boxes;
                int n = 0;
                std::vector<int> big(boxes.size());
                for (const auto& it : catalog.Items()) {
                    const std::string name = catalog.PocketItemName(l, it.id, 0, false);
                    if (name.empty())
                        continue;
                    ++n;
                    const std::string t = name + count;
                    std::map<std::pair<int, int>, bool> known;
                    for (size_t k = 0; k < boxes.size(); ++k) {
                        const auto [at, fresh] = known.try_emplace({boxes[k].room, boxes[k].lines}, false);
                        if (fresh) {
                            const std::string b = FitName(widths, t, 26, boxes[k].room, boxes[k].lines, false);
                            at->second = !b.empty();
                            if (std::count(b.begin(), b.end(), '\n') >= boxes[k].lines)
                                fault("LINES", tag, 26, t, b);
                            const std::string small = b.empty() ? FitName(widths, t, 20, boxes[k].room, 2, true) : b;
                            if (boxes[k].id == std::string_view{GoodsRow2.id} && small.find('\n') != std::string::npos)
                                fault("TWO LINES", tag, 20, t, small);
                            look(tag, t, small, b.empty() ? 20 : 26, boxes[k].room);
                        }
                        big[k] += at->second ? 1 : 0;
                    }
                }
                read(static_cast<size_t>(n), "item name", tag);
                std::printf("LAB GOODS %s%s names=%d at 26 px in", tag, count, n);
                for (size_t k = 0; k < boxes.size(); ++k)
                    std::printf(" %s(%dx%d):%.1f%%", boxes[k].id, boxes[k].room, boxes[k].lines, 100.0 * big[k] / std::max(1, n));
                std::printf("\n");
            }
        for (int li = 0; li < static_cast<int>(acnh::Lang::Count); ++li) {
            const auto l = static_cast<acnh::Lang>(li);
            const std::string_view folder = acnh::LangFolder(l);
            std::printf("LAB GOODS %.*s souvenirs in %s:", static_cast<int>(folder.size()), folder.data(), GoodsTickets3.id);
            for (const char* label : {"FtrHotelMug", "FtrHotelClockW", "FtrHotelTowelrackWall", "FtrHotelSnowglobe"}) {
                const auto it = std::find_if(catalog.Items().begin(), catalog.Items().end(), [&](const auto& x) { return x.label == label; });
                const std::string t = it == catalog.Items().end() ? std::string{} : catalog.PocketItemName(l, it->id, 0, false);
                std::printf(" \"%s\" %d", t.c_str(), t.empty() ? 0 : LineW(widths, t, 26));
                if (t.empty())
                    fault("NO NAME", "souvenir", 26, label, "");
                else if (const std::string small = FitName(widths, t, 20, GoodsTickets3.room, 2, true);
                         FitName(widths, t, 26, GoodsTickets3.room, GoodsTickets3.lines_tagged, false).empty() && small.find('\n') != std::string::npos)
                    fault("TWO LINES UNDER A TAG", "souvenir", 20, t, small);
            }
            std::printf(" of %d\n", GoodsTickets3.room);
        }
        // WHY: the page shows Publisher::ItemTitle, the name with the game's capital at its start; its table is in the game's memory, so the letters of the 14 languages are raised by their code points here
        const auto capital = [](std::string t, acnh::Lang l) {
            const auto at = [&](size_t i) { return i < t.size() ? static_cast<unsigned char>(t[i]) : 0; };
            if (at(0) >= 'a' && at(0) <= 'z')
                t[0] -= 32;
            else if (at(0) == 0xC3 && at(1) >= 0xA0 && at(1) <= 0xBE && at(1) != 0xB7)
                t[1] -= 32;
            else if (at(0) == 0xD0 && at(1) >= 0xB0)
                t[1] -= 32;
            else if (at(0) == 0xD1 && at(1) <= 0x8F)
                t[0] = static_cast<char>(0xD0), t[1] += 32;
            if (l == acnh::Lang::EUnl && t.starts_with("Ij"))
                t[1] = 'J';
            return t;
        };
        static constexpr struct {
            std::string_view lang;
            int mats, item;
        } BenchCut[] = {
#include "bench_cut.inc"
        };
        std::map<std::tuple<std::string_view, int, int>, bool> bench_cut;
        for (const auto& c : BenchCut)
            bench_cut[{c.lang, c.mats, c.item}] = false;
        int bench_over = 0;
        for (int li = 0; li < static_cast<int>(acnh::Lang::Count); ++li) {
            const auto l = static_cast<acnh::Lang>(li);
            const std::string_view folder = acnh::LangFolder(l);
            std::map<std::pair<int, uint16_t>, bool> known;
            std::map<std::pair<int, uint16_t>, std::string> cut_here;
            int over = 0;
            std::map<std::pair<int, int>, int> sizes;
            for (const auto& r : catalog.Recipes())
                for (int j = 0; j < static_cast<int>(r.materials.size()); ++j) {
                    const uint16_t m = r.materials[static_cast<size_t>(j)].first;
                    const int n = std::min(static_cast<int>(r.materials.size()), acnh::diy::Most);
                    const std::string t = capital(catalog.PocketItemName(l, m, 0, false), l);
                    if (t.empty())
                        continue;
                    if (LineW(widths, t, acnh::diy::BenchName[static_cast<size_t>(n - 1)]) > acnh::diy::BenchRoomAt(n, j))
                        cut_here[{n, m}] = t;
                    if (!known.try_emplace({n, m}, true).second)
                        continue;
                    const acnh::diy::Form& form = acnh::diy::FormOf(n);
                    const SizedName b = FitSizes(widths, t, NameSizes(form), form.room);
                    const int was = bad;
                    look("material", t, b.text, b.px, form.room);
                    ++sizes[{n, b.px * 10 + b.lines}];
                    over += bad > was;
                }
            for (const auto& [c, t] : cut_here) {
                ++bench_over;
                if (const auto it = bench_cut.find({folder, c.first, c.second}); it != bench_cut.end())
                    it->second = true;
                else {
                    ++bad;
                    std::printf("LAB GOODS WORKBENCH NAME CUT, not on the list: {\"%.*s\", %d, %d}, \"%s\"\n", static_cast<int>(folder.size()), folder.data(), c.first, c.second, t.c_str());
                }
            }
            read(known.size(), "material of a recipe", folder);
            std::printf("LAB GOODS %.*s materials: %d of %zu do not fit their DIY tile\n", static_cast<int>(folder.size()), folder.data(), over, known.size());
            for (const auto& [k, v] : sizes)
                std::printf(" n%d:%d=%d", k.first, k.second, v);
            std::printf("\n");
        }
        for (const bool de : {false, true})
            for (const int mats : {1, 2, 3})
                for (const auto& [own, kept] : std::vector<std::pair<const char*, const char*>>{{"0", ""}, {"29", ""}, {"999", ""}, {"9999", ""}, {"12", "345"}, {"1200", "8000"}}) {
                    const acnh::diy::Form& form = acnh::diy::FormOf(mats);
                    const std::string t = HaveWords(widths, form, de, own, kept, std::to_string(std::atoi(own) + std::atoi(kept)));
                    look("have", std::string{own} + " + " + kept, t, form.have_px, form.have_room);
                }
        std::printf("LAB GOODS workbench names too wide: %d (known, polish list)\n", bench_over);
        for (const auto& [c, seen] : bench_cut)
            if (!seen) {
                ++bad;
                std::printf("LAB GOODS WORKBENCH NAME FITS NOW, take it off the list: {\"%.*s\", %d, %d},\n", static_cast<int>(std::get<0>(c).size()), std::get<0>(c).data(), std::get<1>(c), std::get<2>(c));
            }
        for (const bool de : {false, true})
            for (const int room : {acnh::diy::BenchRoom[0], acnh::diy::BenchRoom[1], acnh::diy::BenchRoom[2], acnh::diy::BenchRoom[3], acnh::diy::BenchRoom[4], acnh::diy::BenchThird})
                for (const auto& [own, kept] : std::vector<std::pair<const char*, const char*>>{{"0", ""}, {"9999", ""}, {"12", "345"}, {"1200", "8000"}}) {
                    const acnh::diy::Form form{.have_px = 20, .have_room = room};
                    look("have at the bench", std::string{own} + " + " + kept, HaveWords(widths, form, de, own, kept, std::to_string(std::atoi(own) + std::atoi(kept))), 20, room);
                }
        for (const int mats : {4, 5, 6})
            for (const char* t : {"0/1", "12/30", "999/30", "1500/30", "9999/30"})
                look("count", t, t, acnh::diy::FormOf(mats).have_px, acnh::diy::FormOf(mats).have_room);
        for (int li = 0; li < static_cast<int>(acnh::Lang::Count); ++li) {
            namespace cal = acnh::cal;
            const auto l = static_cast<acnh::Lang>(li);
            const std::string_view folder = acnh::LangFolder(l);
            const auto msg = [&](std::string_view path, std::string_view label, std::string_view fb) {
                const std::string t = catalog.Text(l, path, label);
                return t.empty() ? std::string{fb} : t;
            };
            cal::Names n;
            n.tongue = cal::TongueOf(l);
            n.year = 2026;
            n.villager = [&](const std::string& label) { return catalog.VillagerName(l, label); };

            n.npc = [&](const std::string& label) { return msg("String/Npc/STR_SNpcName", label, label); };
            n.me = [] { return std::string{}; };
            n.month = [&](int m) { return acnh::dates::Month(l, msg, m); };
            n.weekday = [&](int d) { return std::to_string(d); };
            n.date = [&](int m, int d) { return acnh::dates::Day(l, msg, m, d); };
            n.width = [&](const std::string& t) { return widths.Measure(t) * 4 / 10; };
            const std::string mark_tag = "mark in " + std::string{folder}, day_tag = "mark's day in " + std::string{folder};
            std::map<std::string, bool> known;
            const int was = bad;
            size_t fewest = 99;
            for (int m = 1; m <= 12; ++m) {
                std::vector<std::pair<int, cal::Birthday>> born;
                for (const auto& v : catalog.Villagers())
                    if (v.birth_month == m)
                        born.push_back({-n.width(n.villager(v.label)), {m, v.birth_day, v.label}});
                std::sort(born.begin(), born.end(), [](const auto& a, const auto& b) { return std::tie(a.first, a.second.who) < std::tie(b.first, b.second.who); });
                for (size_t count = 0; count <= 11; ++count) {
                    cal::Input in;
                    in.y = 2026;
                    in.m = m;
                    in.hemi = 0;
                    in.events = catalog.Table("CalendarEventParam");
                    in.season = catalog.Table("SeasonCalendar");
                    in.kk = true;
                    if (count > 10)
                        in.birthdays.push_back({m, 28, {}});
                    for (size_t i = 0; i < std::min<size_t>(count, 10) && i < born.size(); ++i)
                        in.birthdays.push_back(born[i].second);
                    const cal::Month mo = cal::Compute(in);
                    for (const int64_t today : {cal::DayOf(2026, m, 1), cal::DayOf(2026, m, 12), cal::DayOf(2026, m, 1) - 1}) {
                        cal::View view;
                        view.sel = 1;
                        cal::Facts f;
                        cal::BuildFacts(view, mo, today, cal::Weather{}, n, f);
                        for (const auto& [k, t] : f.texts) {
                            const bool name = k.starts_with("cal.k.") && k.ends_with(".t");
                            if (t.empty() || !(name || (k.starts_with("cal.k.") && k.ends_with(".s"))))
                                continue;
                            if (!known.try_emplace(k.back() + t, true).second)
                                continue;
                            // WHY: the page's label for a mark's name (cal.k.{i}.t) goes from 26 to 20 px when the name is too wide
                            look((name ? mark_tag : day_tag).c_str(), t, t, name && LineW(widths, t, 26) <= cal::LegendW ? 26 : 20, cal::LegendW);
                            if (!name && t.find(n.Say("marked above", "siehe oben", "plus haut", "上に")) != std::string::npos)
                                fewest = std::min(fewest, count);
                        }
                    }
                }
            }
            read(known.size(), "line of the calendar's legend", folder);
            std::printf("LAB GOODS %.*s calendar legend: %d of %zu lines too wide, the birthdays are only counted from %zu in one month on (99 = never seen)\n",
                        static_cast<int>(folder.size()), folder.data(), bad - was, known.size(), fewest);
        }
        for (int li = 0; li < static_cast<int>(acnh::Lang::Count); ++li) {
            const auto l = static_cast<acnh::Lang>(li);
            const std::string_view folder = acnh::LangFolder(l);
            int widest = 0;
            std::string at;
            for (int k = 0; k < 3; ++k)
                for (const auto& c : catalog.Critters(k)) {
                    const std::string t = catalog.PocketItemName(l, c.item, 0, false);
                    if (const int w = LineW(widths, t, 34); w > widest)
                        widest = w, at = t;
                    // WHY: patch_r1223fu31.critter_names gives a name 500 px, and the bars start where the widest name on the page ends
                    look("critter", t, t, 34, 500);
                }
            read(static_cast<size_t>(widest), "critter name", folder);
            std::printf("LAB GOODS %.*s critters: widest \"%s\" %d of 500\n", static_cast<int>(folder.size()), folder.data(), at.c_str(), widest);
        }
        for (int li = 0; li < static_cast<int>(acnh::Lang::Count); ++li) {
            const auto l = static_cast<acnh::Lang>(li);
            const std::string_view folder = acnh::LangFolder(l);
            int widest = 0, dishes = 0, whole = 0, unused = 0, over = 0;
            std::string at, left;
            struct Row {
                std::string name;
                std::vector<std::string> needs, parts, tiles;
                std::vector<int> counts;
            };
            std::vector<Row> rows;
            // WHY: the recipe table keeps dishes of older games' fruit (2524 lemon, 2526 perfect apple); most languages have no name for that fruit
            constexpr std::array<uint16_t, 16> OldFruitDishes{1930, 1931, 1932, 1933, 1934, 1935, 1936, 1937, 1938, 1939, 1940, 1941, 1942, 1943, 12783, 12789};
            const auto wide = [&](const std::string& t) { return LineW(widths, t, 26); };
            for (const auto& r : catalog.Recipes())
                if (r.data_type == acnh::Crc32("Cooking")) {
                    Row row{catalog.PocketItemName(l, r.item, 0, false), {}, {}, {}, {}};
                    if (const int w = wide(row.name); w > widest)
                        widest = w, at = row.name;
                    ++dishes;
                    bool named = !row.name.empty();
                    for (const auto& [m, count] : r.materials) {
                        const std::string t = catalog.PocketItemName(l, m, 0, false);
                        named = named && !t.empty();
                        row.needs.push_back(t + (acnh::field::Turnips(m) > 0 ? " (split a bundle)" : count > 1 ? " x" + std::to_string(count) : ""));
                        row.parts.push_back(t);
                        row.tiles.push_back((acnh::field::Turnips(m) > 0 ? "Bundle of " : "") + t);
                        row.counts.push_back(count);
                    }
                    if (r.materials.size() > static_cast<size_t>(DishThingsMax))
                        fault("MORE THAN THE ROW HOLDS", "dish", 26, row.name, std::to_string(r.materials.size()));
                    if (!named) {
                        ++unused;
                        if (std::find(OldFruitDishes.begin(), OldFruitDishes.end(), r.item) == OldFruitDishes.end())
                            fault("A DISH OR ITS THING HAS NO NAME", "dish", 26, std::to_string(r.item), row.name);
                    } else
                        rows.push_back(std::move(row));
                }
            // WHY: acnh_publish_moments2.cpp cooking: a plate's face is 1144 px; "Needs" stands after the widest dish name of the three rows, at worst the widest of all
            const int from = 22 + 50 + widest + 36 + wide("Needs") + 14, room = 1144 - 20 - from;
            const int ready = 1144 - 20 - (20 + wide("Ready to cook") + DishReadyGap) - DishReadyGap - wide("+999");
            const auto fit = [&](const Row& r, const std::vector<size_t>& at) {
                std::vector<DishThing> w;
                for (const size_t k : at)
                    w.push_back({40 + wide(r.needs[k]), r.counts[k] > 1 ? 40 + wide("x" + std::to_string(r.counts[k])) : 32, r.needs[k].ends_with(')')});
                return ThingsOfDish(w, room, wide("+9"));
            };
            for (const char* t : {"needs 9, you have 99", "needs 10, have 9,999"})
                look("what it takes", t, t, 26, 306);
            for (const Row& r : rows) {
                const size_t size = r.needs.size();
                for (size_t a = 0; a < size; ++a) {
                    if (fit(r, {a}).named.empty())
                        fault("A MISSING THING HAS NO NAME", "dish", 26, r.name, r.needs[a]);
                    for (size_t b = a + 1; b < size; ++b)
                        if (const DishThings f = fit(r, {a, b}); f.named.empty() || f.left > 0)
                            fault("A MISSING THING HAS NO NAME", "dish", 26, r.name, r.needs[a] + ", " + r.needs[b]);
                    if (wide("Still needs " + r.needs[a] + (size > 1 ? "  +9 more" : "")) > 780)
                        fault("WIDER THAN THE BAND", "still needs", 26, r.name, r.needs[a]);
                    const std::string n = std::to_string(r.counts[a]);
                    if (size == 1 && 56 + LineW(widths, r.tiles[a] + ": needs " + n + ", you have 999", 34) > 1144 - 40)
                        fault("WIDER THAN ITS TILE", "what it takes", 34, r.name, r.parts[a]);
                    if (size == 2 && wide(r.tiles[a] + ", needs " + n) > 530)
                        fault("WIDER THAN ITS TILE", "what it takes", 26, r.name, r.parts[a]);
                    if (size > 2 && a < 3 && LineW(widths, r.tiles[a], 20) > 344)
                        fault("WIDER THAN ITS TILE", "what it takes", 20, r.name, r.tiles[a]);
                }
                if (50 + wide(r.name) > ready)
                    fault("WIDER THAN THE ROW", "ready to cook", 26, r.name, r.name);
                std::vector<size_t> every(size);
                std::iota(every.begin(), every.end(), size_t{0});
                const DishThings all = fit(r, every);
                const size_t n = all.named.size();
                if (n == 0)
                    fault("A MISSING THING HAS NO NAME", "dish", 26, r.name, size > 0 ? r.needs[0] : "");
                if (all.left > 0)
                    fault("A MISSING THING IS NOT SHOWN", "dish", 26, r.name, std::to_string(all.left));
                if (n == size)
                    ++whole;
                else if (const int k = static_cast<int>(size - n); k > over)
                    over = k, left = r.name;
            }
            read(rows.size(), "dish", folder);
            std::printf("LAB GOODS %.*s dishes: beside the widest name (\"%s\", %d) %d of %d have all they need named in one row, the others show at most %d as pictures only (\"%s\"); %d with a thing the game has no name for\n",
                        static_cast<int>(folder.size()), folder.data(), at.c_str(), widest, whole, dishes - unused, over, left.c_str(), unused);
        }
        for (const char* t : {"\u6728\u88fd\u306etablecloth", "\u6728\u88fd\u306e\u30c6\u30fc\u30d6\u30ebtablecloth", "\uac00\uad6c\uc138\ud2b8tablecloth", "\u30ac\u30fc\u30c7\u30f3-\u30c6\u30fc\u30d6\u30eb\u30bb\u30c3\u30c8", "\u6728\u88fd-tablecloth",
                              "\u30ab\u3099\u30fc\u30c6\u3099\u30f3\u30c6\u30fc\u30d5\u3099\u30eb\u30bb\u30c3\u30c8", "\uff7a\uff9e\uff70\uff99\uff83\uff9e\uff9d\uff84\uff9b\uff8c\uff68\uff70\uff7a\uff9e\uff70\uff99\uff83\uff9e\uff9d\uff84\uff9b\uff8c\uff68\uff70",
                              "Bernsteinrosenkamelienanemone Weihnachtsbaumkugelanemone Kamelienanemonenspross Bernsteinrosen",
                              "Kamelie - Bernsteinrosen", "Rose - Anemone - Tulpen", "Blaue Rose - Anemone"})
            for (int room : {120, 150, 188, 204}) {
                const std::string b = acnh::pub::FitName(widths, t, 26, room, 3, false);
                if (!b.empty())
                    look("made-up", t, b, 26, room);
                int extra = 0;
                const std::string c = acnh::BreakName(widths, t, 20, room, &extra, acnh::NameCuts::Syllables);
                if (wide_script(t))
                    look("made-up", t, c, 20, room * 106 / 100);
            }
        std::printf("LAB GOODS %s faults=%d\n", bad ? "FAIL" : "PASS", bad);
        return bad ? 1 : 0;
    }
    if (std::string{argv[3]} == "--names") {
        catalog.Load();
        acnh::TextWidth widths{&romfs, &fonts};
        const int fit = acnh::NameFits(acnh::MzNameW);
        int over = 0, frag = 0, unread = 0;
        const auto letters = [](const std::string& x) {
            int n = 0;
            for (const char ch : x)
                n += (static_cast<unsigned char>(ch) & 0xC0) != 0x80 && ch != '-' && ch != ' ' && ch != '\'' ? 1 : 0;
            return n;
        };
        for (const auto& [l, tag] : {std::pair{acnh::Lang::EUde, "EUde"}, std::pair{acnh::Lang::EUfr, "EUfr"},
                                     std::pair{acnh::Lang::USfr, "USfr"}, std::pair{acnh::Lang::USen, "USen"},
                                     std::pair{acnh::Lang::EUru, "EUru"}, std::pair{acnh::Lang::EUnl, "EUnl"},
                                     std::pair{acnh::Lang::JPja, "JPja"},
                                     std::pair{acnh::Lang::CNzh, "CNzh"}, std::pair{acnh::Lang::TWzh, "TWzh"},
                                     std::pair{acnh::Lang::KRko, "KRko"}}) {
            const bool cjk = l == acnh::Lang::JPja || l == acnh::Lang::CNzh || l == acnh::Lang::TWzh || l == acnh::Lang::KRko;
            int n = 0, two = 0, hyph = 0, widest = 0;
            for (int k = 0; k < 3; ++k)
                for (const auto& c : catalog.Critters(k)) {
                    std::string t = catalog.PocketItemName(l, c.item, 0, false);
                    if (t.empty())
                        continue;
                    if (t[0] >= 'a' && t[0] <= 'z')
                        t[0] = static_cast<char>(t[0] - 'a' + 'A');
                    int tw = 0;
                    const std::string b = acnh::BreakName(widths, t, 20, acnh::MzNameW, &tw, acnh::NameCuts::Syllables);
                    const size_t nl = b.find('\n');
                    const bool cut = nl != std::string::npos && nl > 0 && b[nl - 1] == '-' &&
                                     t.find(b.substr(0, nl)) == std::string::npos;
                    ++n, two += tw, hyph += cut;
                    frag += cjk && cut ? 1 : 0;
                    if (cut)
                        std::printf("LAB NAME HYPH %s \"%s\" / \"%s\"\n", tag, b.substr(0, nl).c_str(), b.substr(nl + 1).c_str());
                    for (size_t a = 0, e; a <= b.size(); a = e + 1) {
                        e = b.find('\n', a);
                        e = e == std::string::npos ? b.size() : e;
                        const std::string line = b.substr(a, e - a);
                        const int w = acnh::DrawnW(widths, line, 20);
                        widest = std::max(widest, w);
                        if (w > fit) {
                            ++over;
                            std::printf("LAB NAME OVER %s \"%s\" %d > %d\n", tag, line.c_str(), w, fit);
                        }
                        if (tw && letters(line) < (cjk ? 2 : 3)) {
                            ++frag;
                            std::printf("LAB NAME FRAGMENT %s \"%s\"\n", tag, line.c_str());
                        }
                    }
                }
            unread += n == 0;
            std::printf("LAB NAMES %s names=%d two_lines=%d hyphenated=%d widest=%d fit=%d\n", tag, n, two, hyph, widest, fit);
        }
        std::printf("LAB NAMES %s over=%d fragments=%d languages_without_names=%d\n", over || frag || unread ? "FAIL" : "PASS", over, frag, unread);
        return over || frag || unread ? 1 : 0;
    }
    const std::vector<std::string> manifest_keys = ManifestMapKeys();
    int bad = 0;
    for (int a = 3; a < argc; ++a) {
        const auto ts = std::chrono::steady_clock::now();
        std::ifstream f(argv[a], std::ios::binary);
        std::stringstream text;
        text << f.rdbuf();
        acnh::lab::Scenario scn;
        std::string why;
        if (!f || !acnh::lab::Parse(text.str(), scn, why)) {
            std::printf("LAB %s BAD %s\n", argv[a], why.c_str());
            ++bad;
            continue;
        }
        if (scn.id.empty())
            scn.id = std::filesystem::path(argv[a]).stem().string();
        g_host.out.clear();
        g_host.out["module_ready"] = int64_t{1};
        g_host.out["module_error"] = int64_t{0};
        g_host.out["acnh.build_ok"] = int64_t{1};
        g_host.out["acnh.ver.idx"] = int64_t{acnh::flavor::BuildIndex("FF1D1C05670DB602")};
        // WHY: the module's Sample (01006F8002326000.cpp) publishes these two from the running game's build id, which the lab has none of; the lab shows the 3.0.3 id it needs for both
        g_host.out["acnh.ver.need"] = std::string{"ff1d1c05670db6021c85b624a710b963"};
        g_host.out["acnh.ver.run"] = std::string{"ff1d1c05670db6021c85b624a710b963"};
        g_host.out["acnh.font"] = int64_t{1};
        g_host.out["boot.art"] = int64_t{1};
        const auto seeded = g_host.out;
        // WHY: the module's clock is the PC's own plus an offset. Held at one start for every row and never let go, it is the row's own time alone: neither a slow PC nor the rows before it change a value
        acnh::lab::HoldMs(86'400'000);
        g_host.props = scn.props;
        g_host.scn = &scn;
        g_host.page = scn.pages.empty() ? std::string{} : scn.pages.front().second;
        g_host.twice.clear();
        g_host.now.clear();
        // WHY: on the device every page loads ui/th?n=<th.n>, which is how the module learns the look (Sentinel); the map's picture follows it
        if (const auto n = scn.f64.find("th.n"); n != scn.f64.end()) {
            acnh::Image dot;
            acnh::theme::Sentinel("ui/th?n=" + std::to_string(static_cast<int>(n->second)), dot);
        }
        acnh::MapSetFonts(&fonts);
        Loads loads;
        loads.each = scn.loads;
        loads.late = scn.loads_late;
        if (scn.loads_full)
            loads.own.Gave("the pictures of the start", acnh::ahead::StoreBytes);
        services.image_activity_ms = scn.loads ? &loads.activity : nullptr;
        services.image_inflight = scn.loads ? &loads.inflight : nullptr;
        services.ahead_own = scn.loads ? &loads.own : nullptr;
        acnh::Live* live = acnh::LiveCreate(api, services);
        // WHY: a console page is looked at long after it was opened, so a row's page is open from the first publish
        acnh::lab::Scenario start = scn, rest = scn;
        start.actions.resize(scn.Openings());
        rest.actions.erase(rest.actions.begin(), rest.actions.begin() + static_cast<ptrdiff_t>(scn.Openings()));
        acnh::LiveLabSet(live, start);
        // WHY: the runtime runs the manifest's enforce rules every tick (mod_state.cpp:1481) and so hands over one kept flag a tick; a page at rest stands after the last one
        const auto hand_over = [&] {
            const auto at = g_host.out.find("kf.at");
            const int64_t* slot = at == g_host.out.end() ? nullptr : std::get_if<int64_t>(&at->second);
            if (!slot || *slot <= 0)
                return false;
            const auto held = scn.kept.find(static_cast<int>(*slot));
            const int64_t value = held == scn.kept.end() ? 0 : held->second;
            for (int bit = 0; bit < acnh::KeptFlags::Bits; ++bit)
                if (value >> bit & 1)
                    acnh::LiveAction(live, "kf_bit", bit);
            return acnh::LiveAction(live, "kf_next", 0);
        };
        // WHY: all kept flags are in before the row's time and its taps begin, and its clock stands meanwhile: kf_next in the tick of a tap takes the tap's press stamp away
        const uint64_t begin_ms = acnh::live::NowMs();
        const auto stand = [&] { acnh::lab::AdvanceMs(static_cast<int64_t>(begin_ms) - static_cast<int64_t>(acnh::live::NowMs())); };
        for (int n = 0; n < 1000 && (n == 0 || hand_over()); ++n) {
            g_host.out = seeded;
            stand();
            acnh::LiveSample(live, api);
            acnh::LiveTick(live, api);
        }
        stand();
        acnh::LiveLabSet(live, rest);
        acnh::live::LiveSnapshot shown = scn.snap;
        acnh::live::ExtraSnapshot shown_xs = scn.xs;
        int ticks = 0;
        for (int ms = 0; ms < scn.settle_ms; ms += scn.step_ms, ++ticks) {
            if (scn.Due(scn.tap_ms, ms))
                for (const auto& [name, arg] : scn.tap_actions)
                    acnh::LiveAction(live, name.c_str(), arg);
            for (const auto& [at, id] : scn.pages)
                if (at < ms || &id == &scn.pages.front().second)
                    g_host.page = id;
            PubI(nullptr, "lab.once.i", 1);
            PubF(nullptr, "lab.once.f", 1);
            PubT(nullptr, "lab.once.t", "1");
            PubA(nullptr, "lab.once.a", 1);
            // WHY: the Thor's runtime empties its values before every sample (Peanuts 0.2.2.1 mod_runtime.cpp:691-695) and the module sends the seeded ones again each tick; a value a page sends only once is gone there
            g_host.out = seeded;
            if (scn.Due(scn.later_ms, ms)) {
                for (const auto& [k, x] : scn.later_props)
                    g_host.props[k] = x;
                for (const auto& [name, arg] : scn.later_actions)
                    acnh::LiveAction(live, name.c_str(), arg);
                if (scn.later_has_xs || scn.later_has_snap) {
                    acnh::lab::Scenario now = scn;
                    if (scn.later_has_xs)
                        now.xs = scn.later_xs;
                    if (scn.later_has_snap)
                        now.snap = scn.later_snap;
                    now.actions.clear();
                    shown = now.snap, shown_xs = now.xs;
                    acnh::LiveLabSet(live, now);
                }
            }
            for (const acnh::lab::Step& st : scn.steps)
                if (scn.Due(st.ms, ms)) {
                    for (const auto& [name, arg] : st.taps)
                        acnh::LiveAction(live, name.c_str(), arg);
                    acnh::lab::Scenario now = scn;
                    now.snap = st.snap;
                    now.xs = st.xs;
                    now.actions = st.actions;
                    shown = now.snap, shown_xs = now.xs;
                    g_host.now = st.f64;
                    acnh::LiveLabSet(live, now);
                }
            acnh::lab::AdvanceMs(scn.step_ms);
            acnh::LiveSample(live, api);
            acnh::LiveTick(live, api);
            if (scn.loads)
                loads.Tick();
            hand_over();
        }
        for (int n = 0; n < 1000 && hand_over(); ++n) {
            g_host.out = seeded;
            acnh::LiveSample(live, api);
            acnh::LiveTick(live, api);
        }
        for (int k = 0; k < scn.gap; ++k) {
            if (k == 0) {
                acnh::lab::Scenario now = scn;
                now.snap = shown, now.xs = shown_xs;
                for (const std::string& part : scn.gap_parts)
                    acnh::lab::Unread(part, now.snap, now.xs);
                now.actions.clear();
                acnh::LiveLabSet(live, now);
            }
            g_host.out = seeded;
            acnh::lab::AdvanceMs(scn.step_ms);
            acnh::LiveSample(live, api);
            acnh::LiveTick(live, api);
        }
        // WHY: render.py --pics reads <id>.pics.txt ("key<TAB>file", file = int w, int h, RGBA rows) before its art2.exe pictures; art2.exe has no map code, so every map/ key goes through MapLoadImage here as on the Thor (01006F8002326000.cpp)
        {
            std::string index;
            int n = 0;
            std::string land = std::to_string(shown_xs.hotel_state) + (shown_xs.houses_ok ? "h" : "-");
            for (const auto* part : {&shown.land_making, &shown.structures, &shown.field_blocks, &shown_xs.npc_houses})
                land.append(part->begin(), part->end()) += '|';
            std::vector<std::string> keys = manifest_keys;
            for (const auto& [k, v] : g_host.out)
                if (const auto* t = std::get_if<std::string>(&v); t && t->starts_with("module:acnh/map/"))
                    keys.push_back(*t);
            for (const std::string& key : keys) {
                if (index.find(key + '\t') != std::string::npos)
                    continue;
                const std::string fn =
                    "pic-" + std::to_string(std::hash<std::string>{}(key + '\t' + land) & 0xffffffffffull) + ".bin";
                if (std::filesystem::exists(out_dir + "/" + fn)) {
                    index += key + '\t' + fn + '\n';
                    continue;
                }
                acnh::Image img;
                if (!acnh::MapLoadImage(romfs, std::string_view{key}.substr(12), img) || img.w <= 0 || img.h <= 0)
                    continue;
                ++n;
                std::ofstream b(out_dir + "/" + fn, std::ios::binary);
                const int32_t wh[2] = {img.w, img.h};
                b.write(reinterpret_cast<const char*>(wh), sizeof wh);
                b.write(reinterpret_cast<const char*>(img.rgba.data()), static_cast<std::streamsize>(img.rgba.size()));
                index += key + '\t' + fn + '\n';
            }
            std::ofstream(out_dir + "/" + scn.id + ".pics.txt", std::ios::binary) << index;
        }
        acnh::LiveDestroy(live);
        g_host.scn = nullptr;
        for (const std::string& what : g_host.twice) {
            std::printf("LAB %s BAD %s\n", scn.id.c_str(), what.c_str());
            ++bad;
        }
        if (ticks == 0) {
            std::printf("LAB %s BAD the row ran no tick\n", scn.id.c_str());
            ++bad;
        }
        for (const std::string& what : scn.NeverRan((ticks - 1) * scn.step_ms)) {
            std::printf("LAB %s BAD %s\n", scn.id.c_str(), what.c_str());
            ++bad;
        }
        if (g_host.out.contains("lab.once.i") || g_host.out.contains("lab.once.f") || g_host.out.contains("lab.once.t") ||
            g_host.out.contains("lab.once.a")) {
            std::printf("LAB %s BAD a value sent once is still there after the next tick\n", scn.id.c_str());
            ++bad;
        }
        if (const auto ok = scn.force.find("acnh.build_ok"); ok != scn.force.end() && ok->second == "0") {
            // WHY: with another game version the module makes no Live and sends only what its Sample does (01006F8002326000.cpp)
            std::erase_if(g_host.out, [&](const auto& x) { return !seeded.contains(x.first) && !scn.force.contains(x.first); });
            g_host.out["clock.night"] = int64_t{0};
        }
        if (const auto at = g_host.out.find("kf.at"); at != g_host.out.end() && at->second != decltype(at->second){int64_t{0}}) {
            std::printf("LAB %s BAD the kept flags were not all handed over\n", scn.id.c_str());
            ++bad;
        }
        if (const auto stop = scn.force.find("module_error"); stop != scn.force.end() && stop->second != "0") {
            // WHY: a module that threw is shut down and sends nothing more; the runtime sends these four itself (mod_module_host.cpp:599-607, :627-633)
            g_host.out.clear();
            g_host.out["module_ready"] = int64_t{0};
            g_host.out["module_error"] = int64_t{1};
            g_host.out["build_match"] = int64_t{0};
            const auto text = scn.force.find("module_error_message");
            g_host.out["module_error_message"] = text != scn.force.end() ? text->second : std::string{"The dual-screen module threw during execution."};
        }
        std::ofstream o(out_dir + "/" + scn.id + ".values.json", std::ios::binary);
        o << Json(g_host.out);
        const auto pg = g_host.out.find("ui.pg");
        std::printf("LAB %s pg=%lld binds=%zu ms=%lld\n", scn.id.c_str(),
                    pg != g_host.out.end() && std::holds_alternative<int64_t>(pg->second)
                        ? static_cast<long long>(std::get<int64_t>(pg->second))
                        : -1LL,
                    g_host.out.size(),
                    static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                               std::chrono::steady_clock::now() - ts)
                                               .count()));
        std::fflush(stdout);
    }
    std::printf("LAB done %d scenarios, %d bad, %lld ms\n", argc - 3, bad,
                static_cast<long long>(
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0)
                        .count()));
    return bad ? 1 : 0;
}
