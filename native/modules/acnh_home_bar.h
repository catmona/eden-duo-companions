// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cmath>
#include <cstdint>

#include "acnh_map_layout.h"
#include "acnh_motion.h"

namespace acnh::home_bar {

struct Frame {
    int n = 0;
    int on = 0;
    int dy = 0;
    int rows = 0;
    int sink = 0;
};

class Bar {
public:
    bool Close(uint64_t now) {
        if (!Taps(now))
            return false;
        closed_ = true;
        closed_sig_ = sig_;
        tap_ = now;
        open_ = 0;
        Move(now + motion::BarCloseLeadMs, HomeMapDy(0), now);
        return true;
    }

    bool Taps(uint64_t now) const {
        if (rows_ <= 0 || closed_ || tap_)
            return false;
        return !open_ || now - open_ >= static_cast<uint64_t>(motion::BarRiseLeadMs + motion::BarFadeMs / 2);
    }

    Frame Step(uint64_t now, int rows, uint64_t sig) {
        rows_ = rows;
        sig_ = sig;
        if (rows <= 0) {
            tap_ = open_ = move_ = 0;
            dy_ = HomeMapDy(0);
            has_dy_ = true;
            return {0, 0, dy_, 0, 0};
        }
        if (closed_ && sig != closed_sig_) {
            closed_ = false;
            tap_ = 0;
            open_ = now;
            Move(now, HomeMapDy(rows), now);
        }
        const int rest = HomeMapDy(closed_ ? 0 : rows);
        if (!has_dy_) {
            dy_ = rest;
            has_dy_ = true;
        }
        if (move_ && to_ != rest)
            to_ = rest;
        dy_ = move_ ? At(now) : rest;
        Frame f{rows, 1, dy_, rows, 0};
        if (tap_) {
            const uint64_t t = now - tap_;
            constexpr uint64_t lead = motion::BarCloseLeadMs;
            f.on = t < lead ? 1 : 0;
            if (t >= lead + motion::BarFadeMs) {
                tap_ = 0;
                f.n = f.rows = 0;
            } else if (t >= lead) {
                f.sink = Sink(static_cast<double>(t - lead));
            }
        } else if (closed_) {
            f.n = f.on = f.rows = 0;
        } else if (open_) {
            const uint64_t t = now - open_;
            if (t < static_cast<uint64_t>(motion::BarRiseLeadMs)) {
                f.on = 0;
                f.sink = motion::BarSinkPx;
            } else if (t < static_cast<uint64_t>(motion::BarRiseLeadMs + motion::BarFadeMs)) {
                f.sink = motion::BarSinkPx - Sink(static_cast<double>(t - motion::BarRiseLeadMs));
            } else {
                open_ = 0;
            }
        }
        return f;
    }

    bool Closed() const {
        return closed_;
    }

private:
    static int Sink(double t) {
        return static_cast<int>(std::lround(motion::BarSinkPx * motion::EaseInOut(t / motion::BarFadeMs)));
    }

    void Move(uint64_t start, int to, uint64_t now) {
        from_ = move_ ? At(now) : dy_;
        to_ = to;
        move_ = start;
    }

    int At(uint64_t now) {
        if (now < move_)
            return from_;
        const double t = static_cast<double>(now - move_);
        if (t < motion::MapLandMs)
            return from_ + static_cast<int>(std::lround((to_ - from_) * motion::Curve(motion::MapLandCurve, t) / 1000.0));
        move_ = 0;
        return to_;
    }

    bool closed_ = false, has_dy_ = false;
    uint64_t closed_sig_ = 0, sig_ = 0, tap_ = 0, open_ = 0, move_ = 0;
    int rows_ = 0, dy_ = 0, from_ = 0, to_ = 0;
};

} // namespace acnh::home_bar
