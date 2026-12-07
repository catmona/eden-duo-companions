// SPDX-License-Identifier: GPL-3.0-or-later
#include "acnh_ribbon.h"

#include <algorithm>

namespace acnh {
namespace {
// the face fits the name at text_scale 7 (44 px type) with 40 px a side, 240 at least, in 40 px steps so a
// handful of keys cover every name; the two ends add 2 x 44 px
int FaceWidth(int name_w10) {
    const int name7 = name_w10 * 7 / 10;
    const int face = std::max(240, (name7 + 80 + 39) / 40 * 40);
    return std::min(face, RibbonCanvasW - 88);
}
std::string Key(int face) {
    return "module:acnh/ui/v5/ribbon?w=" + std::to_string(face) + "&c=" + RibbonYellow;
}
} // namespace

std::string RibbonDefaultKey() { return Key(400); }

void PublishRibbon(const std::string& island, int name_w10,
                   const std::function<void(const char*, const std::string&)>& text,
                   const std::function<void(const char*, int64_t)>& integer) {
    const int face = island.empty() ? 400 : FaceWidth(name_w10);
    text("rib.src", Key(face));
    integer("rib.w", face + 88);
    integer("rib.ink", 0);
}

} // namespace acnh
