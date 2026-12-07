// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_turnips.h"

#include <algorithm>
#include <cmath>

namespace acnh::turnips {
namespace {

// the game computes with 32-bit floats and rounds up with + 0.99999
constexpr double Slack = 2e-5;
constexpr int PerOne = 1000; // steps of the rate grid per 1.0
constexpr int Grid = 1000;   // a falling rate never passes 0.95

struct Span {
    double a = 0, b = 0;
};

int Ceil(double v) {
    return static_cast<int>(std::ceil(v - Slack * 100));
}
int CeilUp(double v) {
    return static_cast<int>(std::ceil(v + Slack * 100));
}

/// share of a uniform draw from `of` that falls into `in`
double Share(Span in, Span of) {
    const double w = std::min(in.b, of.b) - std::max(in.a, of.a);
    return w <= 0 ? 0 : std::min(1.0, w / (of.b - of.a));
}

/// A rate that falls from half-day to half-day: its density on the grid, and its exact bounds.
struct Falling {
    std::array<double, Grid> p{};
    Span s;
    void Start(Span of) {
        s = of;
        for (int i = 0; i < Grid; ++i)
            p[i] = Share({double(i) / PerOne, double(i + 1) / PerOne}, of);
    }
    void Step(Span by, bool density) { // by: how much it falls
        s = {s.a - by.b, s.b - by.a};
        if (!density)
            return;
        std::array<double, Grid + 1> sum{};
        for (int i = 0; i < Grid; ++i)
            sum[i + 1] = sum[i] + p[i];
        const int lo = static_cast<int>(std::lround(by.a * PerOne));
        const int hi = static_cast<int>(std::lround(by.b * PerOne));
        for (int i = 0; i < Grid; ++i)
            p[i] = (sum[std::min(i + hi + 1, Grid)] - sum[std::min(i + lo, Grid)]) / (hi - lo + 1);
    }
    double See(Span r) { // keeps what fits the price, returns how likely that was
        s = {std::max(s.a, r.a), std::min(s.b, r.b)};
        if (s.a > s.b)
            return 0;
        double all = 0;
        for (int i = 0; i < Grid; ++i) {
            p[i] *= Share({double(i) / PerOne, double(i + 1) / PerOne}, r) > 0
                        ? Share(r, {double(i) / PerOne, double(i + 1) / PerOne})
                        : 0;
            all += p[i];
        }
        // the grid is coarser than the bounds: a fit at the very edge keeps a small weight
        if (all < 1e-9) {
            p.fill(0);
            p[std::clamp(static_cast<int>(s.a * PerOne), 0, Grid - 1)] = 1;
            return 1e-9;
        }
        for (auto& v : p)
            v /= all;
        return all;
    }
};

struct Week {
    double buy;
    const std::array<int, 12>& price;
    int last = -1; ///< last known half-day
    double weight = 1;
    std::array<int, 12> lo{}, hi{};

    Week(int b, const std::array<int, 12>& p) : buy(b), price(p) {
        for (int i = 0; i < 12; ++i)
            if (p[i] > 0)
                last = i;
    }
    Span Rate(int v) const { // the rates that give this price
        return {(v - 1) / buy - Slack, v / buy + Slack};
    }
    void Free(int i, Span of) { // a rate drawn on its own
        if (price[i] > 0) {
            const Span r = Rate(price[i]);
            weight *= r.b < of.a || r.a > of.b ? 0 : std::max(Share(r, of), 1e-9);
        }
        lo[i] = Ceil(of.a * buy);
        hi[i] = CeilUp(of.b * buy);
    }
    void Fall(int from, int n, Span start, Span by) {
        Falling f;
        for (int k = 0; k < n && weight > 0; ++k) {
            const int i = from + k;
            if (k == 0)
                f.Start(start);
            else
                f.Step(by, i <= last);
            lo[i] = Ceil(f.s.a * buy);
            hi[i] = CeilUp(f.s.b * buy);
            if (price[i] > 0)
                weight *= f.See(Rate(price[i]));
        }
    }
    /// small spike: a top rate t, and one half-day before and after it drawn from 1.4 .. t, each
    /// one Bell lower than rounded
    void Top(int i) {
        constexpr int N = 600;
        Span t{1.4, 2.0};
        if (price[i + 1] > 0) {
            const Span r = Rate(price[i + 1]);
            t = {std::max(t.a, r.a), std::min(t.b, r.b)};
        }
        bool can = true;
        for (int side : {i, i + 2})
            if (price[side] > 0) {
                const Span r = Rate(price[side] + 1);
                can = can && r.b >= 1.4 - Slack;
                t.a = std::max(t.a, r.a);
            }
        if (!can || t.a > t.b) {
            weight = 0;
            return;
        }
        double fit = 0;
        for (int k = 0; k < N; ++k) {
            const double v = t.a + (t.b - t.a) * (k + 0.5) / N;
            double q = 1;
            for (int side : {i, i + 2})
                if (price[side] > 0)
                    q *= Share(Rate(price[side] + 1), {1.4 - Slack, v + Slack});
            fit += q / N;
        }
        weight *= std::max(fit * (t.b - t.a) / 0.6, 1e-9);
        lo[i] = lo[i + 2] = Ceil(1.4 * buy) - 1;
        hi[i] = hi[i + 2] = CeilUp(t.b * buy) - 1;
        lo[i + 1] = Ceil(t.a * buy);
        hi[i + 1] = CeilUp(t.b * buy);
    }
};

// the odds of a pattern over many weeks (the fixed point of the game's week-to-week table)
constexpr double Odds[4] = {0.3463, 0.2474, 0.1476, 0.2587};

void Percents(const std::array<double, 4>& w, std::array<int, 4>& out) {
    const double all = w[0] + w[1] + w[2] + w[3];
    std::array<double, 4> rest{};
    int sum = 0;
    for (int k = 0; k < 4; ++k) {
        const double v = w[k] / all * 100;
        out[k] = static_cast<int>(v);
        rest[k] = v - out[k];
        if (w[k] > 0 && out[k] < 1) {
            out[k] = 1;
            rest[k] = -1;
        }
        sum += out[k];
    }
    for (; sum < 100; ++sum) {
        const auto k = std::max_element(rest.begin(), rest.end()) - rest.begin();
        ++out[k];
        rest[k] -= 1;
    }
    for (; sum > 100; --sum)
        --*std::max_element(out.begin(), out.end());
}

} // namespace

const std::array<int, 4>& Transition(int last) {
    // rows: last week Fluctuating, LargeSpike, Decreasing, SmallSpike; columns by Pattern
    static const std::array<int, 4> Table[4] = {{20, 30, 15, 35}, {50, 5, 20, 25}, {25, 45, 5, 25}, {45, 25, 15, 15}};
    return Table[std::clamp(last, 0, 3)];
}

Forecast Predict(int buy, const std::array<int, 12>& price, int last) {
    Forecast f;
    std::array<double, 4> w{};
    std::array<double, 4> odds{Odds[0], Odds[1], Odds[2], Odds[3]};
    if (last >= 0 && last <= 3)
        for (int k = 0; k < 4; ++k)
            odds[static_cast<size_t>(k)] = Transition(last)[static_cast<size_t>(k)] / 100.0;
    f.lo.fill(1 << 20);
    if (buy > 0) {
        const auto add = [&](int pattern, double prior, const Week& k) {
            const double v = prior * k.weight;
            if (v <= 0)
                return;
            w[pattern] += v * odds[static_cast<size_t>(pattern)];
            for (int i = 0; i < 12; ++i) {
                f.lo[i] = std::min(f.lo[i], k.lo[i]);
                f.hi[i] = std::max(f.hi[i], k.hi[i]);
            }
        };
        constexpr Span High{0.9, 1.4}, Low{0.4, 0.9}, Start{0.85, 0.9}, Drop{0.03, 0.05};
        for (int d1 = 2; d1 <= 3; ++d1)
            for (int h1 = 0; h1 <= 6; ++h1)
                for (int h3 = 0; h3 <= 6 - h1; ++h3) {
                    Week k(buy, price);
                    int i = 0;
                    const auto high = [&](int n) {
                        for (; n > 0; --n)
                            k.Free(i++, High);
                    };
                    const auto fall = [&](int n) {
                        k.Fall(i, n, {0.6, 0.8}, {0.04, 0.10});
                        i += n;
                    };
                    high(h1);
                    fall(d1);
                    high(7 - h1 - h3);
                    fall(5 - d1);
                    high(h3);
                    add(Fluctuating, 1.0 / 14 / (7 - h1), k);
                }
        for (int top = 1; top <= 7; ++top) { // half-days before the prices rise
            Week k(buy, price);
            k.Fall(0, top, Start, Drop);
            int i = top;
            for (const Span& s : {High, Span{1.4, 2.0}, Span{2.0, 6.0}, Span{1.4, 2.0}, High})
                k.Free(i++, s);
            while (i < 12)
                k.Free(i++, Low);
            add(LargeSpike, 1.0 / 7, k);
        }
        {
            Week k(buy, price);
            k.Fall(0, 12, Start, Drop);
            add(Decreasing, 1, k);
        }
        for (int top = 0; top <= 7; ++top) {
            Week k(buy, price);
            k.Fall(0, top, Low, Drop);
            k.Free(top, High);
            k.Free(top + 1, High);
            k.Top(top + 2);
            k.Fall(top + 5, 7 - top, Low, Drop);
            add(SmallSpike, 1.0 / 8, k);
        }
    }
    f.ok = w[0] + w[1] + w[2] + w[3] > 0;
    if (!f.ok) {
        w = odds;
        f.lo.fill(0);
        f.hi.fill(0);
    }
    Percents(w, f.percent);
    return f;
}

} // namespace acnh::turnips
