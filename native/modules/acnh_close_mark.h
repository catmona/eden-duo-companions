// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "acnh_motion.h"

namespace acnh::close_mark {

inline constexpr bool Leaving(bool closed, uint64_t now, uint64_t closed_at) {
    return closed && now - closed_at < static_cast<uint64_t>(motion::UiFromMs);
}

}
