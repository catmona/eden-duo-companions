// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace acnh {

/// What the home storage holds, counted by StackKey once for each storage that was read.
class HomeStock {
public:
    /// `look(item)` gives {StackKey, count}; it runs for each stored item only when the storage changed.
    template <class Items, class Look>
    void Update(const Items& chest, uint64_t mark, Look look) {
        if (known && mark == seen && chest.size() == size)
            return;
        known = true, seen = mark, size = chest.size();
        held.clear();
        for (const auto& it : chest)
            if (!it.Empty()) {
                const auto [key, n] = look(it);
                held[key] += n;
            }
    }
    int Of(uint32_t key) const {
        const auto f = held.find(key);
        return f == held.end() ? 0 : f->second;
    }

private:
    std::unordered_map<uint32_t, int> held;
    uint64_t seen = 0;
    size_t size = 0;
    bool known = false;
};

}
