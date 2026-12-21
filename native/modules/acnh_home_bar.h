// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cmath>
#include <cstdint>

#include "acnh_map_layout.h"
#include "acnh_motion.h"
#include "acnh_press.h"

namespace acnh::home_bar {

struct Frame {
    int n = 0;
    int on = 0;
    int dy = 0;
    int rows = 0;
};

class Bar {
public:
    bool Close(uint64_t now) {
        if (rows_ <= 0 || closed_)
            return false;
        closed_ = true;
        closed_sig_ = sig_;
        tap_ = now;
        open_ = 0;
        Move(now + press::DownMs + motion::MapLeadMs, HomeMapDy(0), now);
        return true;
    }

    Frame Step(uint64_t now, int rows, uint64_t sig) {
        rows_ = rows;
        sig_ = sig;
        if (rows <= 0) {
            closed_ = false;
            tap_ = open_ = move_ = 0;
            dy_ = HomeMapDy(0);
            has_dy_ = true;
            return {0, 0, dy_, 0};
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
        if (!move_)
            dy_ = rest;
        else
            dy_ = At(now);
        Frame f{rows, 1, dy_, closed_ ? 0 : rows};
        if (tap_) {
            const uint64_t t = now - tap_;
            f.on = t < press::DownMs ? 1 : 0;
            f.n = t < press::DownMs + motion::BarFadeMs ? rows : 0;
            if (t >= press::DownMs + motion::BarFadeMs)
                tap_ = 0;
        } else if (closed_) {
            f.n = f.on = 0;
        } else if (open_) {
            if (now - open_ < static_cast<uint64_t>(motion::MapDropMs - motion::MapLeadMs))
                f.on = 0;
            else
                open_ = 0;
        }
        return f;
    }

    bool Closed() const {
        return closed_;
    }

private:
    void Move(uint64_t start, int to, uint64_t now) {
        from_ = move_ ? At(now) : dy_;
        to_ = to;
        move_ = start;
    }

    int At(uint64_t now) {
        if (now < move_)
            return from_;
        const double t = static_cast<double>(now - move_);
        if (t < motion::MapDropMs)
            return from_ + static_cast<int>(
                               std::lround((to_ - from_) * motion::EaseOut(t / motion::MapDropMs)));
        if (t < motion::MapDropMs + motion::SettleCurveMs)
            return to_ + motion::Settle(to_ > from_ ? 1 : -1, t - motion::MapDropMs);
        move_ = 0;
        return to_;
    }

    bool closed_ = false, has_dy_ = false;
    uint64_t closed_sig_ = 0, sig_ = 0, tap_ = 0, open_ = 0, move_ = 0;
    int rows_ = 0, dy_ = 0, from_ = 0, to_ = 0;
};

} // namespace acnh::home_bar
