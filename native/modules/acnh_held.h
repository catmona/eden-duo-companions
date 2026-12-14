// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: the personal save keeps the held tool at personal+0x12C0 (ToolPack.Tool.ItemName, 8 bytes); its class comes from ItemParam.ItemKind (CRC32 of an ItemKind label, "Kind_Axe" or "Axe")
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace acnh::held {

enum Tool : int { None = 0, Rod = 1, Net = 2, Shovel = 3, Axe = 4, Can = 5, Other = 6 };

/// The item id of the 8 bytes at personal+ToolItem: 0 for an empty hand (id 0xFFFE or 0).
constexpr uint16_t ItemId(const uint8_t* personal, size_t size, uint32_t tool_off = 0x12C0) {
    if (!personal || size < tool_off + 8)
        return 0;
    const uint16_t id = static_cast<uint16_t>(personal[tool_off] | personal[tool_off + 1] << 8);
    return id == 0xFFFE ? 0 : id;
}

/// ItemKind label ("Kind_Net" or "Net") of a held item -> the tool class. An unknown kind is "other".
constexpr int ClassifyKind(std::string_view label) {
    if (label.starts_with("Kind_"))
        label.remove_prefix(5);
    if (label.starts_with("FishingRod"))
        return Rod;
    if (label.starts_with("Net"))
        return Net;
    if (label.starts_with("Shovel"))
        return Shovel;
    if (label.starts_with("Axe"))
        return Axe;
    if (label.starts_with("Watering") || label.starts_with("Jouro"))
        return Can;
    return Other;
}

/// id 0 -> None; else the class of the label `kind_label(id)` returns (empty label = unknown = Other).
template <class LabelOf> inline int ToolClass(uint16_t id, LabelOf&& kind_label) {
    if (id == 0)
        return None;
    return ClassifyKind(kind_label(id));
}

}
