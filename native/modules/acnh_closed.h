// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace acnh {

/// Screens of one family that can be there together (the shop you stand in and the person you talk to in it).
/// Island puts every one that is there away; each stays away until the player has left it, and a new one opens.
struct ClosedPages {
    uint32_t here = 0;
    uint32_t shut = 0;

    void Step(uint32_t ids) {
        here = ids;
        shut &= ids;
    }

    void Close() {
        shut |= here;
    }

    bool Is(int id) const {
        return (shut >> id) & 1;
    }
};

} // namespace acnh
