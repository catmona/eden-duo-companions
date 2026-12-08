// SPDX-License-Identifier: GPL-3.0-or-later
// Takes the kept flags over after a start. The module cannot read flags at runtime 18 and an action's argument is a
// constant in the manifest, so a flag's value comes bit by bit: `kf.at` names the slot wanted, the manifest answers in
// the same tick with one kf_bit per set bit and then kf_next (build-v3/keptflags.py holds the other half).
#pragma once

#include <cstdint>
#include <string_view>

namespace acnh {

struct KeptFlags {
    static constexpr int Bits = 51;
    int at = 1;        ///< slot wanted, 0 = all are in
    int64_t bits = 0;  ///< what came for it in this tick
    int shown = 0;     ///< slot the manifest answers for

    /// Every tick, before the publish: an answer that did not end with kf_next is dropped.
    int Show() {
        bits = 0;
        return shown = at;
    }
    /// The actions kf_*. `take(slot, value)` gives the value to its owner and returns the next slot, 0 = done.
    template <class Take>
    bool Action(std::string_view n, int64_t a, Take&& take) {
        if (!at || shown != at) // late, or twice in one tick
            return true;
        if (n == "kf_bit") {
            if (a >= 0 && a < Bits)
                bits |= int64_t{1} << a;
        } else if (n == "kf_next") {
            at = take(at, bits);
            bits = 0;
            shown = 0;
        }
        return true;
    }
};

} // namespace acnh
