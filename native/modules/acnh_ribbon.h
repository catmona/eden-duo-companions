// SPDX-License-Identifier: GPL-3.0-or-later
// Home's island ribbon (v5, slice home): the picture key, its width and the ink of the name over it.
// The ribbon builder replaces acnh_ribbon.cpp whole (colours, presets); the interface stays:
//   text rib.src  the ribbon picture key (module:acnh/ui/v5/ribbon?...), a RibbonCanvasW x RibbonH canvas
//                 with the ribbon centred, its width fitted to the name
//   int  rib.w    the ribbon's own width in px
//   int  rib.ink  0 = the name in INK 3a2b18 (yellow ribbon), 1 = in cream fffbe9
#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace acnh {

inline constexpr int RibbonH = 118;
inline constexpr int RibbonCanvasW = 720;
inline constexpr const char* RibbonYellow = "ffec4c"; ///< the default ribbon colour (the game's map banner)

/// the default key (page-0 preload): a mid-length name
std::string RibbonDefaultKey();

/// publishes rib.src / rib.w / rib.ink for the island name `island`, `name_w10` = its width at text_scale 10
void PublishRibbon(const std::string& island, int name_w10,
                   const std::function<void(const char*, const std::string&)>& text,
                   const std::function<void(const char*, int64_t)>& integer);

} // namespace acnh
