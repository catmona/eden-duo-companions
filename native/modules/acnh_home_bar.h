// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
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
        gate_off_ = now + motion::BarCloseLeadMs;
        leave_ = gate_off_ + motion::MapFollowMs;
        return true;
    }

    bool Taps(uint64_t now) const {
        if (rows_ <= 0 || closed_)
            return false;
        return !open_ || now - open_ >= static_cast<uint64_t>(motion::BarFadeMs / 2);
    }

    Frame Step(uint64_t now, int rows, uint64_t sig) {
        rows_ = rows;
        sig_ = sig;
        if (rows <= 0) {
            gate_off_ = leave_ = open_ = move_ = 0;
            Gate(now, !closed_);
            fade_ = closed_ ? 0.0 : 1.0;
            dy_ = HomeMapDy(0);
            has_dy_ = true;
            return {0, 0, dy_, 0, 0};
        }
        if (closed_ && sig != closed_sig_) {
            closed_ = false;
            Gate(now, true);
            gate_off_ = leave_ = 0;
            open_ = now;
            Move(now, HomeMapDy(rows));
        }
        if (gate_off_ && now >= gate_off_) {
            Gate(gate_off_, false);
            gate_off_ = 0;
        }
        if (leave_ && now >= leave_) {
            Move(leave_, HomeMapDy(0));
            leave_ = 0;
        }
        if (!has_dy_) {
            dy_ = HomeMapDy(closed_ ? 0 : rows);
            has_dy_ = true;
        }
        if (move_)
            dy_ = At(now, HomeMapDy(closed_ && !leave_ ? 0 : rows));
        else if (!leave_)
            dy_ = HomeMapDy(closed_ ? 0 : rows);
        const double shown = Shown(now);
        if (shown >= 1.0)
            open_ = 0;
        if (closed_ && !gate_off_ && shown <= 0.0)
            return {0, 0, dy_, 0, 0};
        return {rows, up_ ? 1 : 0, dy_, rows, Sink(shown)};
    }

    bool Closed() const {
        return closed_;
    }

private:
    // WHY: the runtime moves an anim group's position linearly from wherever it is when its gate flips (mod_pages.cpp UpdateGroupAnims) and eases what it draws: the sink follows the same position, so it never jumps when a close and a come-back overlap
    double Shown(uint64_t now) const {
        const double way = static_cast<double>(now - flip_) / motion::BarFadeMs;
        return std::clamp(up_ ? fade_ + way : fade_ - way, 0.0, 1.0);
    }

    void Gate(uint64_t now, bool up) {
        if (up == up_)
            return;
        fade_ = Shown(now);
        flip_ = now;
        up_ = up;
    }

    static int Sink(double shown) {
        return motion::BarSinkPx - static_cast<int>(std::lround(motion::BarSinkPx * motion::EaseInOut(shown)));
    }

    void Move(uint64_t start, int to) {
        from_ = move_ ? At(start, to_) : dy_;
        to_ = to;
        move_ = start;
    }

    int At(uint64_t now, int to) {
        to_ = to;
        const double t = static_cast<double>(now - move_);
        if (t < motion::MapLandMs)
            return from_ + static_cast<int>(std::lround((to_ - from_) * motion::Curve(motion::MapLandCurve, t) / 1000.0));
        move_ = 0;
        return to_;
    }

    bool closed_ = false, has_dy_ = false, up_ = true;
    uint64_t closed_sig_ = 0, sig_ = 0, gate_off_ = 0, leave_ = 0, open_ = 0, flip_ = 0, move_ = 0;
    double fade_ = 1.0;
    int rows_ = 0, dy_ = 0, from_ = 0, to_ = 0;
};

} // namespace acnh::home_bar
