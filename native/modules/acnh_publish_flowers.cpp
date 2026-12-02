// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing: the flowers page of the Collection (acnh_flowers.h). The plants come from
// the island scan of the checklist (chk_field), so nothing is read here.

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <string>
#include <string_view>

#include "acnh_lang.h"

namespace acnh {

using namespace pub;

namespace {
struct Word {
    const char *key, *en, *de;
};
constexpr Word Colours[] = {{"red", "Red", "Rot"},          {"white", "White", "Weiß"},    {"yellow", "Yellow", "Gelb"},
                            {"pink", "Pink", "Rosa"},       {"orange", "Orange", "Orange"}, {"purple", "Purple", "Lila"},
                            {"black", "Black", "Schwarz"},  {"blue", "Blue", "Blau"},      {"green", "Green", "Grün"},
                            {"gold", "Gold", "Gold"}};
} // namespace

void Publisher::BuildFlowers() {
    if (lang < 0)
        return;
    const int64_t ms = static_cast<int64_t>(live::NowMs());
    const bool still = flow_seen == 0 || ms - flow_seen > 1500; // another page was on the screen
    flow_seen = ms;
    const bool de = static_cast<Lang>(lang) == Lang::EUde;
    // a scan that failed keeps the last good count; before the first good one there are no numbers
    flow_ok = flow_ok || (xs.field_ok && chk_field_rev == xs.field_rev);
    uint64_t key = Mix(static_cast<uint64_t>(flow_sp) << 8 | static_cast<uint64_t>(flow_ok), static_cast<uint64_t>(lang));
    key = MixBytes(key, &chk_field.island, sizeof chk_field.island);
    if (key != o_flow.key || still) {
        flow_page.Set(flow_sp, flow_ok, chk_field.island, de, ms, still);
        o_flow.key = key;
    } else if (!flow_moves) {
        return;
    }
    flow_moves = flow_page.Moving(ms); // when this turns false, the values at rest are still written below
    flow_page.Facts(ms);
    o_flow.ints = flow_page.ints;
    o_flow.texts = flow_page.texts;
    for (auto& [name, value] : o_flow.texts)
        if (std::string_view{name}.ends_with(".name"))
            for (const Word& w : Colours)
                if (value == w.key) {
                    value = de ? w.de : w.en;
                    break;
                }
}

} // namespace acnh
