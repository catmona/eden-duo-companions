// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// How a flower's icon is toned on the flowers page. Plain pixels, so the host test draws with the same rule.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace acnh::flowers {

/// `fade`: the island does not have it, pale and nearly grey (on the night themes 75 % opaque: 4.2:1 on black, was 42 %, 2.6:1). On the night themes the greys move together and up, so a
/// black flower is as faint as a white one; and a flower in colour gets a thin light rim, the same for every colour.
inline void Tone(uint8_t* px, int w, int h, bool fade, bool night) {
    if (fade) {
        for (uint8_t* p = px; p != px + 4 * w * h; p += 4) {
            const double grey = p[0] * 0.213 + p[1] * 0.715 + p[2] * 0.072;
            for (int i = 0; i < 3; ++i) {
                const double v = p[i] * 0.25 + grey * 0.75;
                p[i] = static_cast<uint8_t>(std::lround(night ? 150 + v * 0.3 : v * 0.62));
            }
            // by day a darker grey at 55 %: at 30 % the white, yellow and gold tiles vanished into the cream card (b05)
            p[3] = static_cast<uint8_t>(p[3] * (night ? 0.75 : 0.55));
        }
        return;
    }
    if (!night)
        return;
    const double r = w * 2.4 / 84;
    const int n = static_cast<int>(std::ceil(r));
    const std::vector<uint8_t> in(px, px + 4 * w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = px + 4 * (y * w + x);
            if (p[3] == 255)
                continue;
            double rim = 0;
            for (int v = std::max(0, y - n); v <= std::min(h - 1, y + n); ++v)
                for (int u = std::max(0, x - n); u <= std::min(w - 1, x + n); ++u)
                    rim = std::max(rim, in[4 * (v * w + u) + 3] * std::clamp(r + 0.5 - std::hypot(u - x, v - y), 0.0, 1.0));
            const double a = p[3] / 255.0, b = rim / 255 * 0.85 * (1 - a), all = a + b;
            if (all <= 0)
                continue;
            constexpr double Light[] = {236, 230, 208};
            for (int i = 0; i < 3; ++i)
                p[i] = static_cast<uint8_t>(std::lround((p[i] * a + Light[i] * b) / all));
            p[3] = static_cast<uint8_t>(std::lround(all * 255));
        }
}

} // namespace acnh::flowers
