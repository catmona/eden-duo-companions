// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_turnip_page.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace acnh::turnips {

namespace {

// The chart on the page (page_turn.py has the same numbers): its height and the width of a half-day.
constexpr int High = 420, Step = 91;
constexpr int MinBar = 12, MinRange = 20; ///< lower ones would lose their round corners
constexpr int TallRange = 110;            ///< from here both numbers stand at their own end
constexpr int64_t EaseMs = 520, SpringDelay = 120, SpringMs = 800;

std::string Grouped(int64_t v, bool de) {
    std::string s = std::to_string(std::llabs(v));
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3)
        s.insert(static_cast<size_t>(i), 1, de ? '.' : ',');
    return (v < 0 ? "-" : "") + s;
}

/// The card-coloured field behind a number, so that no grid line runs through it. Every picture is
/// 100 px wide, the field in its middle is as wide as the number.
std::string Back(const std::string& s, int digit, int h) {
    if (s.empty())
        return {};
    int w = 8;
    for (const char c : s)
        w += c == '-' ? digit * 2 / 3 : digit;
    return "module:acnh/ui/turn/back?w=100&h=" + std::to_string(h) + "&p=" + std::to_string(std::min(w, 100)) +
           "&c=fdfbeb";
}

} // namespace

Page::Values Page::At(int64_t ms) const {
    const double x = std::clamp(static_cast<double>(ms - start) / EaseMs, 0.0, 1.0);
    if (!moves || x >= 1)
        return to;
    const double k = 1 - std::pow(1 - x, 3);
    const auto mid = [k](double a, double b) { return a + (b - a) * k; };
    Values v = to;
    for (size_t i = 0; i < 12; ++i)
        if (from.hi[i] > 0 && to.hi[i] > 0) {
            v.lo[i] = mid(from.lo[i], to.lo[i]);
            v.hi[i] = mid(from.hi[i], to.hi[i]);
        }
    for (size_t i = 0; i < 4; ++i)
        v.percent[i] = mid(from.percent[i], to.percent[i]);
    v.sell = mid(from.sell, to.sell);
    v.profit = mid(from.profit, to.profit);
    v.top = mid(from.top, to.top);
    return v;
}

bool Page::Moving(int64_t ms) const {
    return moves && ms < start + SpringDelay + SpringMs;
}

void Page::Set(const PageInput& next, int64_t ms, bool still) {
    const auto price_now = [](const PageInput& p) { return p.now >= 0 ? p.price[static_cast<size_t>(p.now)] : 0; };
    from = At(ms);
    const bool news = price_now(next) > 0 && (next.now != in.now || price_now(next) != price_now(in));
    in = next;
    start = ms;
    moves = !still;
    fresh = moves && news ? in.now : -1;

    std::array<int, 12> known{}; // all the forecast ever gets
    for (size_t i = 0; static_cast<int>(i) <= in.now; ++i)
        known[i] = in.price[i];
    const Forecast f = Predict(in.buy, known);
    to = {};
    int most = in.buy;
    for (size_t i = 0; i < 12; ++i) {
        most = std::max(most, known[i]);
        if (static_cast<int>(i) < in.now || known[i] > 0 || f.hi[i] <= 0)
            continue;
        to.lo[i] = f.lo[i];
        to.hi[i] = f.hi[i];
        most = std::max(most, f.hi[i]);
    }
    for (size_t i = 0; i < 4; ++i)
        to.percent[i] = f.percent[i];
    to.top = most > 600 ? 750 : 600;
    to.sell = static_cast<double>(price_now(in)) * in.owned;
    to.profit = in.buy > 0 ? static_cast<double>(price_now(in) - in.buy) * in.owned : 0;
}

void Page::Facts(int64_t ms) {
    ints.clear();
    texts.clear();
    const auto I = [&](std::string n, int64_t v) { ints.emplace_back(std::move(n), v); };
    const auto T = [&](std::string n, std::string v) { texts.emplace_back(std::move(n), std::move(v)); };
    const auto at = [](const char* what, int i, const char* part) {
        return std::string{"turn."} + what + "." + std::to_string(i) + part;
    };
    const Values v = At(ms);
    const auto px = [&](double bells) {
        return static_cast<int>(std::lround(std::clamp(bells / v.top, 0.0, 1.0) * High));
    };

    T("turn.week", in.week);
    T("turn.buy", in.buy > 0 ? Grouped(in.buy, in.de) : "");
    I("turn.hasbuy", in.buy > 0);
    I("turn.line", -px(in.buy));
    for (int i = 0; i < 4; ++i)
        T(at("ax", i, ""), std::to_string(std::lround(to.top) * i / 3));

    const double x = static_cast<double>(ms - start - SpringDelay) / SpringMs;
    const double spring = fresh < 0 || x >= 1 ? 1 : x <= 0 ? 0 : 1 - std::exp(-6 * x) * std::cos(9 * x);
    int cur_h = 0;
    std::string cur;
    bool coming = false;
    for (int i = 0; i < 12; ++i) {
        const auto n = static_cast<size_t>(i);
        const int p = in.price[n];
        // a price that is out; the one of now has its own widgets, in orange and with a bigger number
        const bool now = i == in.now, out = i <= in.now && p > 0, old = out && !now;
        if (now && out) {
            cur_h = std::max(px(p * spring), MinBar);
            cur = std::to_string(std::lround(p * std::min(spring, 1.0)));
        }
        const int h = old ? std::max(px(p), MinBar) : 0;
        const std::string s = old ? std::to_string(p) : "";
        I(at("b", i, ".h"), h);
        I(at("b", i, ".y"), -h);
        T(at("b", i, ".s"), s);
        T(at("b", i, ".k"), Back(s, 19, 36));

        // the price still to come, for "True prices" alone
        const bool later = i > in.now && p > 0;
        coming = coming || later;
        const int th = later ? std::max(px(p), MinBar) : 0;
        const std::string ts = later ? std::to_string(p) : "";
        I(at("t", i, ".h"), th);
        I(at("t", i, ".y"), -th);
        T(at("t", i, ".s"), ts);
        T(at("t", i, ".k"), Back(ts, 19, 36));

        // the range the forecast leaves
        const bool range = v.hi[n] > 0;
        const int top = range ? std::max(px(v.hi[n]), MinRange) : 0;
        const int low = range ? std::clamp(px(v.lo[n]), 0, top - MinRange) : 0;
        const bool tall = top - low > TallRange;
        const std::string lo = std::to_string(std::lround(v.lo[n])), hi = std::to_string(std::lround(v.hi[n]));
        const std::string both = !range || tall ? "" : lo == hi ? lo : lo + "-" + hi;
        I(at("r", i, ".on"), range);
        I(at("r", i, ".h"), top - low);
        I(at("r", i, ".lo"), -low);
        I(at("r", i, ".hi"), -top);
        T(at("r", i, ".a"), tall ? hi : "");
        T(at("r", i, ".b"), tall ? lo : "");
        T(at("r", i, ".s"), both);
        T(at("r", i, ".ak"), tall ? Back(hi, 16, 30) : Back(both, 14, 30));
        T(at("r", i, ".bk"), tall ? Back(lo, 16, 30) : "");
        I(at("ap", i, ""), now);
    }
    I("turn.cur", cur_h > 0);
    I("turn.cur.x", std::max(in.now, 0) * Step);
    I("turn.cur.h", cur_h);
    I("turn.cur.y", -cur_h);
    T("turn.cur.s", cur);
    T("turn.cur.k", Back(cur, 23, 42));
    I("turn.later", coming);
    for (int d = 0; d < 6; ++d)
        I(at("day", d, ""), in.now >= 0 && in.now / 2 == d);

    // the four cards: 1 = more likely than the rest together, 2 = cannot come any more
    for (int c = 0; c < 4; ++c) {
        constexpr Pattern Order[] = {LargeSpike, SmallSpike, Fluctuating, Decreasing};
        const double p = v.percent[static_cast<size_t>(Order[c])];
        I(at("p", c, ".st"), p > 50 ? 1 : p < 1 ? 2 : 0);
        T(at("p", c, ".s"), std::to_string(std::lround(p)) + (in.de ? " %" : "%"));
    }

    // the sell card: the numbers, or one line that says why there are none
    const bool price = in.now >= 0 && in.price[static_cast<size_t>(in.now)] > 0;
    I("turn.say", in.now < 0 ? 1 : !price ? 2 : in.owned <= 0 ? 3 : 0);
    T("turn.own", "x " + Grouped(in.owned, in.de));
    T("turn.sell", Grouped(std::llround(v.sell), in.de));
    const int64_t gain = std::llround(v.profit);
    I("turn.gain", in.buy <= 0 || gain == 0 ? 0 : gain > 0 ? 1 : 2);
    T("turn.profit", in.buy <= 0 ? "-" : (gain > 0 ? "+" : "") + Grouped(gain, in.de));
}

} // namespace acnh::turnips
