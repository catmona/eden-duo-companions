// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_turnip_page.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace acnh::turnips {

namespace {

constexpr int Step = 91;
constexpr int MinBar = 12, MinRange = 20;
constexpr int TallRange = 110;
constexpr int64_t EaseMs = 520, SpringDelay = 120, SpringMs = 800;

std::string Grouped(int64_t v, bool de) {
    std::string s = std::to_string(std::llabs(v));
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3)
        s.insert(static_cast<size_t>(i), 1, de ? '.' : ',');
    return (v < 0 ? "-" : "") + s;
}

std::string Back(const std::string& s, int digit, int h) {
    if (s.empty())
        return {};
    int w = 8;
    for (const char c : s)
        w += c == '-' ? digit * 2 / 3 : digit;
    return "module:acnh/ui/turn/back?w=100&h=" + std::to_string(h) + "&p=" + std::to_string(std::min(w, 100)) +
           "&c=fdfbeb";
}

}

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

    std::array<int, 12> known{};
    for (size_t i = 0; static_cast<int>(i) <= in.now; ++i)
        known[i] = in.price[i];
    const Forecast f = Predict(in.buy, known, in.last);
    to = {};
    has_price = std::any_of(known.begin(), known.end(), [](int p) { return p > 0; });
    fits = f.ok;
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
    to.top = std::clamp(static_cast<int>(std::ceil(most * 1.1 / 30.0)) * 30, 120, 750);
    to.sell = static_cast<double>(price_now(in)) * in.Held();
    to.profit = in.buy > 0 ? static_cast<double>(price_now(in) - in.buy) * in.Held() : 0;
}

std::string Page::HelpNoPrice(bool de) {
    return de ? "Nepp und Schlepp nennen von Montag bis Samstag jeden Morgen und jeden Nachmittag einen neuen Preis. Jeder Preis bekommt hier einen Balken."
              : "Timmy and Tommy name a new price every morning and every afternoon from Monday to Saturday. Each price gets a bar here.";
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
    const int High = has_price ? TallHigh : ShortHigh;
    const auto px = [&](double bells) {
        return static_cast<int>(std::lround(std::clamp(bells / v.top, 0.0, 1.0) * High));
    };

    T("turn.week", in.week);
    T("turn.buy", in.buy > 0 ? Grouped(in.buy, in.de) : "");
    I("turn.hasbuy", in.buy > 0);
    I("turn.line", -px(in.buy));
    const int line = -px(in.buy);
    const auto lift = [&](int y, int tall) { return in.buy > 0 && y - tall < line + 2 && y > line - 2 ? line - 6 : y; };
    for (int i = 0; i < 4; ++i)
        T(at("ax", i, ""), std::to_string(std::lround(to.top) * i / 3));

    const double x = static_cast<double>(ms - start - SpringDelay) / SpringMs;
    const double spring = fresh < 0 || x >= 1 ? 1 : x <= 0 ? 0 : 1 - std::exp(-6 * x) * std::cos(9 * x);
    int cur_h = 0;
    std::string cur;
    bool coming = false, ahead = false;
    for (int i = 0; i < 12; ++i) {
        const auto n = static_cast<size_t>(i);
        const int p = in.price[n];
        const bool now = i == in.now, out = i <= in.now && p > 0, old = out && !now;
        if (now && out) {
            cur_h = std::max(px(p * spring), MinBar);
            cur = std::to_string(std::lround(p * std::min(spring, 1.0)));
        }
        const int h = old ? std::max(px(p), MinBar) : 0;
        const std::string s = old ? std::to_string(p) : "";
        I(at("b", i, ".h"), h);
        I(at("b", i, ".y"), -h);
        I(at("b", i, ".ly"), lift(-h, 22));
        T(at("b", i, ".s"), s);
        T(at("b", i, ".k"), Back(s, 19, 36));

        const bool later = i > in.now && p > 0;
        coming = coming || later;
        const int th = later ? std::max(px(p), MinBar) : 0;
        const std::string ts = later ? std::to_string(p) : "";
        I(at("t", i, ".h"), th);
        I(at("t", i, ".y"), -th);
        I(at("t", i, ".ly"), lift(-th, 22));
        T(at("t", i, ".s"), ts);
        T(at("t", i, ".k"), Back(ts, 19, 36));

        const bool range = has_price && v.hi[n] > 0;
        const int top = range ? std::max(px(v.hi[n]), MinRange) : 0;
        const int low = range ? std::clamp(px(v.lo[n]), 0, top - MinRange) : 0;
        const bool tall = top - low > TallRange;
        const std::string lo = std::to_string(std::lround(v.lo[n])), hi = std::to_string(std::lround(v.hi[n]));
        const std::string both = !range || tall ? "" : lo == hi ? lo : lo + "-" + hi;
        T(at("r", i, ".v5"), !range ? "" : lo == hi ? lo : lo + "-" + hi);
        I(at("r", i, ".on"), range);
        ahead = ahead || range;
        I(at("r", i, ".h"), top - low);
        I(at("r", i, ".lo"), -low);
        I(at("r", i, ".hi"), -top);
        I(at("r", i, ".ly"), lift(-top, 22));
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
    I("turn.cur.ly", lift(-cur_h, 28));
    T("turn.cur.s", cur);
    T("turn.cur.k", Back(cur, 23, 42));
    I("turn.later", coming);
    if (!has_price)
        help = HelpNoPrice(in.de);
    else {
        help = ahead ? (in.de ? "Zuerst stehen die Preise, die Nepp und Schlepp diese Woche bezahlt haben. Die Balken danach gehen vom niedrigsten bis zum höchsten Preis, der noch kommen kann."
                              : "First come the prices Timmy and Tommy paid this week. The bars after them go from the lowest to the highest price that can still come.")
                     : (in.de ? "Jeder Balken ist ein Preis von Nepp und Schlepp in dieser Woche." : "Each bar is a price Timmy and Tommy paid this week.");
        if (in.buy > 0)
            help += in.de ? " Über der gestrichelten Linie bekommst du mehr, als deine Rüben gekostet haben." : " Above the dashed line you earn more than your turnips cost.";
        if (coming)
            help += in.de ? " „Echte Preise“ zeigt, was wirklich kommt." : " \"True prices\" shows what will really come.";
    }
    for (int d = 0; d < 6; ++d)
        I(at("day", d, ""), in.now >= 0 && in.now / 2 == d);

    for (int c = 0; c < 4; ++c) {
        constexpr Pattern Order[] = {LargeSpike, SmallSpike, Fluctuating, Decreasing};
        const double p = v.percent[static_cast<size_t>(Order[c])];
        I(at("p", c, ".st"), p > 50 ? 1 : p < 1 ? 2 : 0);
        T(at("p", c, ".s"), std::to_string(std::lround(p)) + (in.de ? " %" : "%"));
    }

    const bool price = in.now >= 0 && in.price[static_cast<size_t>(in.now)] > 0;
    I("turn.say", in.now < 0 ? 1 : !price ? 2 : in.Held() <= 0 ? 3 : 0);
    T("turn.own", "x " + Grouped(in.Held(), in.de));
    T("turn.sell", Grouped(std::llround(v.sell), in.de));
    const int64_t gain = std::llround(v.profit);
    I("turn.gain", in.buy <= 0 || gain == 0 ? 0 : gain > 0 ? 1 : 2);
    T("turn.profit", in.buy <= 0 ? "-" : (gain > 0 ? "+" : "") + Grouped(gain, in.de));
    V5(v);
}

void Page::V5(const Values& v) {
    const auto I = [&](std::string n, int64_t x) { ints.emplace_back(std::move(n), x); };
    const auto T = [&](std::string n, std::string x) { texts.emplace_back(std::move(n), std::move(x)); };
    const auto wide = [&](const std::string& s, int scale) {
        return in.width ? in.width(s, scale) : static_cast<int>(s.size()) * scale * 6 / 2;
    };
    const bool de = in.de;
    I("turn.wk", has_price ? 1 : 0);
    T("turn.v5.note", in.buy > 0 ? (de ? "Gestrichelt: Daisy Maes Preis, " : "Dashed line: Daisy Mae's price, ") + Grouped(in.buy, de)
                      : has_price ? ""
                                  : (de ? "Preise ab Mo. vormittags" : "prices from Mon. AM"));

    static const char* const En[4] = {"Up and down", "Big spike", "Falling", "Small spike"};
    static const char* const De[4] = {"Auf und ab", "Gro\xc3\x9f" "er Sprung", "Fallend", "Kleiner Sprung"};
    std::array<int, 4> rank{0, 1, 2, 3};
    std::stable_sort(rank.begin(), rank.end(),
                     [&](int a, int b) { return to.percent[static_cast<size_t>(a)] > to.percent[static_cast<size_t>(b)]; });
    double total = 0;
    for (const double p : v.percent)
        total += std::max(p, 0.0);
    const bool known = (in.last >= 0 || has_price) && (fits || !has_price);
    int x = 0, last = known ? 0 : -1;
    std::string under;
    std::array<int, 4> w{};
    for (size_t k = 0; k < 4 && known; ++k) {
        const double p = std::max(v.percent[static_cast<size_t>(rank[k])], 0.0);
        w[k] = total > 0 ? static_cast<int>(std::lround(p / total * OddsW)) : 0;
        if (w[k] > 0)
            last = static_cast<int>(k);
    }
    if (known) {
        int sum = 0;
        for (size_t k = 0; k < 4; ++k)
            sum += w[k];
        w[static_cast<size_t>(last)] += OddsW - sum;
    }
    for (size_t k = 0; k < 4; ++k) {
        const auto pat = static_cast<size_t>(rank[k]);
        const std::string s = std::string{de ? De[pat] : En[pat]} + " " +
                              std::to_string(std::lround(to.percent[pat])) + (de ? " %" : "%");
        const bool fits = known && w[k] >= wide(s, 3) + OddsPad;
        const auto at = [&](const char* part) { return "turn.o." + std::to_string(k) + part; };
        const int a = k == 0 ? 18 : 0, b = static_cast<int>(k) == last ? 18 : 0;
        I(at(".x"), x + a);
        I(at(".w"), std::max(w[k] - a - b, 0));
        I(at(".lx"), x + 14);
        T(at(".s"), fits ? s : "");
        if (known && !fits && w[k] > 0 && to.percent[pat] > 0)
            under = under.empty() ? s : under + ", " + s;
        x += w[k];
    }
    I("turn.o.last", last);
    for (int r = 0; r < 4; ++r)
        I("turn.o.e" + std::to_string(r), r == last ? 1 : 0);
    I("turn.o.known", known ? 1 : 0);
    I("turn.o.unk", known ? 0 : 1);
    if (!known && has_price) {
        int best = -1;
        for (int i = 0; i <= in.now && i < 12; ++i)
            if (in.price[static_cast<size_t>(i)] > 0 && (best < 0 || in.price[static_cast<size_t>(i)] > in.price[static_cast<size_t>(best)]))
                best = i;
        if (best >= 0) {
            static const char* const DEn[6] = {"Mon.", "Tue.", "Wed.", "Thu.", "Fri.", "Sat."};
            static const char* const DDe[6] = {"Mo.", "Di.", "Mi.", "Do.", "Fr.", "Sa."};
            const int bp = in.price[static_cast<size_t>(best)], gain = bp - in.buy;
            under = (de ? "Bester Preis bisher: " : "Best price so far: ") + Grouped(bp, de) + ", " +
                    (de ? DDe[best / 2] : DEn[best / 2]) + " " + (best % 2 == 0 ? (de ? "vorm." : "AM") : (de ? "nachm." : "PM"));
            if (best == in.now)
                under = de ? "Der Preis heute ist bisher der beste der Woche" : "Today's price is the week's best so far";
            if (in.buy > 0 && gain != 0)
                under += std::string{" ("} + (gain > 0 ? "+" : "") + Grouped(gain, de) +
                         (de ? " pro R\xc3\xbc" "be gegenüber Daisy Mae)" : " a turnip on Daisy Mae's)");
        }
    }
    T("turn.o.under", under);
    const std::string tops = in.buy > 0 ? Grouped(in.buy, de) : "";
    T("turn.o.unk.s", known ? "" : has_price ? (tops.empty() ? (de ? "Kein Muster passt zu diesen Preisen: verkaufe, wenn er steigt" : "No pattern fits these prices: sell when the price climbs")
                                                             : (de ? "Kein Muster passt: verkaufe ü" "ber Daisy Maes " + tops : "No pattern fits: sell above Daisy Mae's " + tops))
                                   : de ? "Die Chancen kommen mit dem ersten Preis am Montag"
                                        : "The odds come with Monday's first price");
    static const char* const EnLow[4] = {"up and down", "big spike", "falling", "small spike"};
    const std::string after = in.last >= 0 ? std::string{de ? De[in.last] : EnLow[in.last]} : "";
    T("turn.o.say", has_price && !fits ? (de ? "Muster dieser Woche" : "This week's pattern")
                    : in.last >= 0 ? (de ? "Muster dieser Woche, nach letzter Woche: " + after + (has_price ? " und den Preisen bisher" : "")
                                       : "This week's pattern, after last week's " + after + (has_price ? " and the prices so far" : ""))
                    : has_price ? (de ? "Muster dieser Woche, nach den Preisen bisher"
                                      : "This week's pattern, from the prices so far")
                                : (de ? "Muster dieser Woche" : "This week's pattern"));

    // WHY: critic 12-20 (D1): the price card read as a label over a value; it is one line beside the turnip
    std::string head, value, tail;
    if (in.now < 0) {
        const bool gone = in.hour >= 12 || in.hour < 5;
        value = gone          ? (de ? "Daisy Mae kommt nä" "chsten Sonntag" : "Daisy Mae is back next Sunday")
                : in.buy <= 0 ? (de ? "Daisy Mae verkauft bis 12 Uhr" : "Daisy Mae sells till noon")
                              : Grouped(in.buy, de) + (de ? " bei Daisy Mae bis 12 Uhr" : " from Daisy Mae till noon");
    } else {
        const int p = in.price[static_cast<size_t>(in.now)];
        value = p <= 0 ? (de ? "Noch kein Preis heute" : "No price yet today")
                : in.now % 2 == 1 && in.close == 0 ? (de ? "Laden zu, letzter Preis " : "Shop closed, last price ") + Grouped(p, de)
                       : Grouped(p, de) + std::string(in.now % 2 == 0 ? (de ? " pro Stü" "ck bis 12 Uhr" : " each till noon")
                                         : in.close > 0    ? (de ? " pro Stü" "ck bis " + std::to_string(in.close) + " Uhr"
                                                                 : " each till " + std::to_string(in.close - 12) + " PM")
                                                           : (de ? " pro Stü" "ck am Nachmittag" : " each this afternoon"));
    }
    I("turn.f.sun", in.now < 0 ? 1 : 0);
    T("turn.f.a", head);
    T("turn.f.b", value);
    T("turn.f.c", tail);
    I("turn.f.bw", wide(value, 6));
    T("turn.f.spoil", in.spoil);
    // WHY: the save keeps this week's turnips only; past weeks are the turnip book's
    static const char* const DayEn[6] = {"Mon.", "Tue.", "Wed.", "Thu.", "Fri.", "Sat."};
    static const char* const DayDe[6] = {"Mo.", "Di.", "Mi.", "Do.", "Fr.", "Sa."};
    int64_t made_all = 0;
    const int held = in.Held();
    const size_t rows = std::min<size_t>(in.past.size(), 3);
    const int now_p = in.now >= 0 ? in.price[static_cast<size_t>(in.now)] : 0;
    for (size_t j = 0; j < 3; ++j) {
        const std::string n = std::to_string(j);
        std::string line, made;
        const bool past = j < rows;
        if (past) {
            const PastWeek& p = in.past[j];
            const std::string at = p.buy > 0 ? (de ? " zu " : " at ") + Grouped(p.buy, de) : "";
            line = p.week + ": ";
            if (p.count <= 0) {
                line += de ? "keine gekauft" : "none bought";
                if (p.buy > 0)
                    line += de ? ", Daisy Mae nahm " + Grouped(p.buy, de) : ", Daisy Mae asked " + Grouped(p.buy, de);
            } else {
                line += Grouped(p.count, de) + (de ? " gekauft" : " bought") + at;
                if (p.best > 0 && p.half >= 0 && p.half < 12) {
                    const std::string when = std::string{de ? DayDe[p.half / 2] : DayEn[p.half / 2]} + " " +
                                             (p.half % 2 == 0 ? (de ? "vorm." : "AM") : (de ? "nachm." : "PM"));
                    line += (de ? ", verkauft zu " : ", sold at ") + Grouped(p.best, de) + (de ? " am " : " on ") + when;
                } else {
                    line += de ? ", kein Verkauf gesehen" : ", no sale seen";
                }
            }
            const bool sold = p.best > 0;
            made = !sold ? "" : (p.profit > 0 ? "+" : "") + Grouped(p.profit, de);
            if (sold)
                made_all += p.profit;
        }
        I("turn.past.r" + n, past ? 1 : 0);
        T("turn.past.w" + n, "");
        T("turn.past.s" + n, line);
        T("turn.past.p" + n, made);
    }
    const int64_t gain = static_cast<int64_t>(now_p - in.buy) * held;
    const std::string count = Grouped(held, de);
    T("turn.f.held", held <= 0 ? ""
                     : now_p > 0 && in.buy > 0 ? count + (de ? " · jetzt " : " · now ") + (gain > 0 ? "+" : "") + Grouped(gain, de)
                     : count + (de ? " Rü" "ben" : " turnips"));
    I("turn.f.has", held > 0 ? 1 : 0);
    I("turn.f.gain", held > 0 && now_p > 0 && in.buy > 0 ? (gain >= 0 ? 1 : 2) : 0);
    I("turn.past.none", rows == 0 ? 1 : 0);
    int sold_weeks = 0;
    for (size_t j = 0; j < rows; ++j)
        sold_weeks += in.past[j].best > 0 ? 1 : 0;
    I("turn.past.up", sold_weeks > 0 && made_all >= 0 ? 1 : 0);
    I("turn.past.dn", sold_weeks > 0 && made_all < 0 ? 1 : 0);
    const std::string weeks = std::to_string(rows) + (de ? (rows == 1 ? " Woche" : " Wochen") : rows == 1 ? " week" : " weeks");
    T("turn.past.t", sold_weeks == 0 ? "" : (made_all > 0 ? "+" : "") + Grouped(made_all, de) + (de ? " Sternis in " : " Bells in ") + weeks);
    T("turn.past.a", rows > 0 ? "" : de ? "Noch keine vergangenen Wochen" : "No past weeks yet");
    T("turn.past.b", "");
    T("turn.past.h", de ? "Vergangene Wochen" : "Past weeks");
    I("turn.past.nar", !de ? 1 : 0);
    I("turn.past.wide", !de ? 0 : 1);
    T("turn.v5.h", de ? "Diese Woche" : "This week");
    T("turn.v5.daisy", in.buy > 0 ? (de ? "Daisy Maes Preis: " : "Daisy Mae's price: ") + Grouped(in.buy, de) : "");
    T("turn.f.sh", held > 0 ? (de ? "Deine Rü" "ben" : "Your turnips")
                   : in.stored == 0 ? std::string{}
                                    : (de ? "Keine Rüben dabei" : "No turnips with you"));
}

}
