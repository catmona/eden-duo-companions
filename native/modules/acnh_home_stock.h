// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace acnh {

class HomeStock {
public:
    struct Kind {
        uint16_t id = 0xFFFE;
        int count = 0, slots = 0;
        size_t first = 0;
    };

    template <class Items, class Look>
    void Update(const Items& chest, uint64_t mark, Look look) {
        if (known && mark == seen && chest.size() == size)
            return;
        known = true, seen = mark, size = chest.size();
        held.clear();
        size_t at = 0;
        for (const auto& it : chest) {
            ++at;
            if (it.Empty())
                continue;
            const auto [key, n] = look(it);
            Kind& k = held.try_emplace(key, Kind{it.id, 0, 0, at}).first->second;
            k.count += n;
            ++k.slots;
        }
    }
    int Of(uint32_t key) const {
        const auto f = held.find(key);
        return f == held.end() ? 0 : f->second.count;
    }
    Kind Most() const {
        Kind most;
        for (const auto& [key, k] : held)
            if (k.slots > most.slots || (k.slots == most.slots && k.first < most.first))
                most = k;
        return most;
    }

private:
    std::unordered_map<uint32_t, Kind> held;
    uint64_t seen = 0;
    size_t size = 0;
    bool known = false;
};

}
