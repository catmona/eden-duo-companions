// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace acnh {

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
