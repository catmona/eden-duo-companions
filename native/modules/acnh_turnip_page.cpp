// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_turnip_page.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace acnh::turnips {

namespace {

// The chart on the page (page_turn.py has the same numbers): its height and the width of a half-day.
constexpr int Step = 91;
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
    // the scale follows the week (b06 turnips 4: 0-600 left bars under 165 in the bottom quarter): the highest
    // price or range end with a tenth of air, up to whole 30s so the three grid steps stay round tens (pages13,
    // r4 turnips: a 141 peak drew under a 300 top, its upper two thirds empty; now 180)
    to.top = std::clamp(static_cast<int>(std::ceil(most * 1.1 / 30.0)) * 30, 120, 750);
    to.sell = static_cast<double>(price_now(in)) * in.Held();
    to.profit = in.buy > 0 ? static_cast<double>(price_now(in) - in.buy) * in.Held() : 0;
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
    // a number that would sit on Daisy Mae's dashed line goes just above it (b06 turnips 2: the line struck "79"
    // and "72"): y is the number's bottom over the chart's floor, tall its height, the line 4 px high at line
    const int line = -px(in.buy);
    const auto lift = [&](int y, int tall) { return in.buy > 0 && y - tall < line + 2 && y > line - 2 ? line - 6 : y; };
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
        I(at("b", i, ".ly"), lift(-h, 22));
        T(at("b", i, ".s"), s);
        T(at("b", i, ".k"), Back(s, 19, 36));

        // the price still to come, for "True prices" alone
        const bool later = i > in.now && p > 0;
        coming = coming || later;
        const int th = later ? std::max(px(p), MinBar) : 0;
        const std::string ts = later ? std::to_string(p) : "";
        I(at("t", i, ".h"), th);
        I(at("t", i, ".y"), -th);
        I(at("t", i, ".ly"), lift(-th, 22)); // owner pick Dec 8: the ghost bar's number clears the dashed line too
        T(at("t", i, ".s"), ts);
        T(at("t", i, ".k"), Back(ts, 19, 36));

        // the range the forecast leaves
        const bool range = has_price && v.hi[n] > 0;
        const int top = range ? std::max(px(v.hi[n]), MinRange) : 0;
        const int low = range ? std::clamp(px(v.lo[n]), 0, top - MinRange) : 0;
        const bool tall = top - low > TallRange;
        const std::string lo = std::to_string(std::lround(v.lo[n])), hi = std::to_string(std::lround(v.hi[n]));
        const std::string both = !range || tall ? "" : lo == hi ? lo : lo + "-" + hi;
        // v5: every forecast bar says its range, so it never reads as a price that is out (PAGESA6 T3)
        T(at("r", i, ".v5"), !range ? "" : lo == hi ? lo : lo + "-" + hi);
        I(at("r", i, ".on"), range);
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
    // the ribbon's note names the dashed line (the label in the chart sat on the bars; PAGESA6 T1, T2)
    T("turn.v5.note", in.buy > 0 ? (de ? "Gestrichelt: Daisy Maes Preis, " : "Dashed line: Daisy Mae's price, ") + Grouped(in.buy, de)
                      : has_price ? ""
                                  : (de ? "Preise ab Mo. vormittags" : "prices from Mon. AM"));

    // the odds bar: the four patterns, likeliest first, each as wide as its share
    static const char* const En[4] = {"Up and down", "Big spike", "Falling", "Small spike"};
    static const char* const De[4] = {"Auf und ab", "Gro\xc3\x9f" "er Sprung", "Fallend", "Kleiner Sprung"};
    std::array<int, 4> rank{0, 1, 2, 3};
    std::stable_sort(rank.begin(), rank.end(),
                     [&](int a, int b) { return to.percent[static_cast<size_t>(a)] > to.percent[static_cast<size_t>(b)]; });
    double total = 0;
    for (const double p : v.percent)
        total += std::max(p, 0.0);
    // known odds: last week's pattern was seen (the game's table row), or prices of this week are out. Prices that
    // fit none of the four patterns leave Predict with the long-run odds alone: those are not "from the prices so
    // far", so the bar says what happened instead of showing them (b06 turnips 1)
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
        w[static_cast<size_t>(last)] += OddsW - sum; // rounding: the bar always ends at its right end
    }
    for (size_t k = 0; k < 4; ++k) {
        const auto pat = static_cast<size_t>(rank[k]);
        const std::string s = std::string{de ? De[pat] : En[pat]} + " " +
                              std::to_string(std::lround(to.percent[pat])) + (de ? " %" : "%");
        const bool fits = known && w[k] >= wide(s, 3) + OddsPad;
        const auto at = [&](const char* part) { return "turn.o." + std::to_string(k) + part; };
        // the ends are round pictures 18 px wide: the flat part leaves them out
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
    for (int r = 0; r < 4; ++r) // the round end of the last segment
        I("turn.o.e" + std::to_string(r), r == last ? 1 : 0);
    I("turn.o.known", known ? 1 : 0);
    I("turn.o.unk", known ? 0 : 1);
    // prices that fit no pattern leave no odds: the line under the bar gives the week's best price so far
    // and what it pays over Daisy Mae's (b06 turnips 3: two lines said the same non-answer over an empty band)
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
            if (best == in.now) // pages13 (r4 turnips: 141 said three times): today's price is the best, said once in the fact card
                under = de ? "Der Preis heute ist der beste der Woche" : "Today's price is the week's best so far";
            if (in.buy > 0 && gain != 0)
                under += std::string{" ("} + (gain > 0 ? "+" : "") + Grouped(gain, de) +
                         (de ? " pro R\xc3\xbc" "be zu Daisy Mae)" : " a turnip on Daisy Mae's)");
        }
    }
    T("turn.o.under", under);
    // no odds made up: before a price is out and without last week's pattern the bar says so
    // pages14 (r5 turnips: "so no odds" was a label without a fact): with no odds the band says what to do instead
    const std::string tops = in.buy > 0 ? Grouped(in.buy, de) : "";
    T("turn.o.unk.s", known ? "" : has_price ? (tops.empty() ? (de ? "Kein Muster passt zu diesen Preisen: verkauf, wenn er steigt" : "No pattern fits these prices: sell when the price climbs")
                                                             : (de ? "Kein Muster passt: verkauf Ã¼" "ber Daisy Maes " + tops : "No pattern fits: sell above Daisy Mae's " + tops))
                                   : de ? "Muster der letzten Woche noch nicht gesehen: Chancen ab n\xc3\xa4" "chster Woche"
                                        : "Last week's pattern not seen yet: odds from next week");
    static const char* const EnLow[4] = {"up and down", "big spike", "falling", "small spike"};
    const std::string after = in.last >= 0 ? std::string{de ? De[in.last] : EnLow[in.last]} : "";
    T("turn.o.say", has_price && !fits ? (de ? "Muster dieser Woche" : "This week's pattern")
                    : in.last >= 0 ? (de ? "Muster dieser Woche, nach letzter Woche: " + after + (has_price ? " und den Preisen bisher" : "")
                                       : "This week's pattern, after last week's " + after + (has_price ? " and the prices so far" : ""))
                    : has_price ? (de ? "Muster dieser Woche, nach den Preisen bisher (letzte Woche nicht gesehen)"
                                      : "This week's pattern, from the prices so far (last week not seen)")
                                : (de ? "Muster dieser Woche" : "This week's pattern"));

    // the first fact card: Daisy Mae on Sunday, Nook's Cranny's buy price on the other days
    std::string head, value, tail;
    if (in.now < 0) {
        head = de ? "Daisy Mae heute" : "Daisy Mae today";
        value = in.buy > 0 ? Grouped(in.buy, de) + (de ? " pro St\xc3\xbc" "ck" : " each") : "-";
        tail = in.hour >= 12 || in.hour < 5 ? (de ? "bis n\xc3\xa4" "chsten Sonntag weg" : "gone till next Sunday")
                                           : (de ? "bis 12 Uhr" : "till noon");
    } else {
        const int p = in.price[static_cast<size_t>(in.now)];
        head = de ? "Nooks Laden zahlt heute" : "Nook's Cranny pays today";
        value = p > 0 ? Grouped(p, de) + (de ? " pro St\xc3\xbc" "ck" : " each") : "-";
        tail = p <= 0 ? (de ? "noch kein Preis" : "no price yet")
                      : in.now % 2 == 0 ? (de ? "bis 12 Uhr" : "till noon") : (de ? "bis 22 Uhr" : "till 10 PM");
    }
    I("turn.f.sun", in.now < 0 ? 1 : 0);
    T("turn.f.a", head);
    T("turn.f.b", value);
    T("turn.f.c", tail);
    I("turn.f.bw", wide(value, 6));
    T("turn.f.spoil", in.spoil);
    // past weeks: the turnip book's (the save keeps this week only); empty until a week the book saw has ended
    static const char* const DayEn[6] = {"Mon.", "Tue.", "Wed.", "Thu.", "Fri.", "Sat."};
    static const char* const DayDe[6] = {"Mo.", "Di.", "Mi.", "Do.", "Fr.", "Sa."};
    int64_t made_all = 0;
    // owner pick (Dec 8, LOST-REPORT ASK row 3): the v4 sell fields come back as this week's row, first in the
    // card: the turnips in the pockets and in storage at home (save11c C6: the save's ItemChest, read on every
    // page), what they bring at today's price (the game's price) and the profit over Daisy Mae's price (the
    // game's, not a price paid elsewhere); the past weeks follow in the two rows under it
    const int held = in.Held();
    const bool here = in.buy > 0 || held > 0;
    const size_t off = here ? 1 : 0;
    const size_t rows = std::min<size_t>(in.past.size(), 3 - off);
    const int now_p = in.now >= 0 ? in.price[static_cast<size_t>(in.now)] : 0;
    for (size_t j = 0; j < 3; ++j) {
        const std::string n = std::to_string(j);
        std::string line, made;
        const bool past = j >= off && j - off < rows;
        if (past) {
            const PastWeek& p = in.past[j - off];
            const std::string at = p.buy > 0 ? (de ? " zu " : " at ") + Grouped(p.buy, de) : "";
            if (p.count <= 0) {
                // pages14 (r5 M14: "none bought (Daisy Mae: 97)" read stale): a plain sentence of what that week was
                line = de ? "keine gekauft" : "You bought none";
                if (p.buy > 0)
                    line += de ? ", Daisy Mae nahm " + Grouped(p.buy, de) : ", Daisy Mae asked " + Grouped(p.buy, de);
            } else {
                line = Grouped(p.count, de) + (de ? " gekauft" : " bought") + at;
                if (p.best > 0 && p.half >= 0 && p.half < 12) {
                    const std::string when = std::string{de ? DayDe[p.half / 2] : DayEn[p.half / 2]} + " " +
                                             (p.half % 2 == 0 ? (de ? "vorm." : "AM") : (de ? "nachm." : "PM"));
                    line += (de ? ", verkauft zu " : ", sold at ") + Grouped(p.best, de) + (de ? " am " : " on ") + when;
                } else {
                    line += de ? ", kein Verkauf gesehen" : ", no sale seen";
                }
            }
            const bool sold = p.best > 0;
            made = !sold ? "" : (p.profit > 0 ? "+" : "") + Grouped(p.profit, de); // pages13: no stray "-" (A85)
            if (sold)
                made_all += p.profit;
        }
        if (here && j == 0) {
            // where they are: the pockets, storage, or both (storage unread: the pockets alone, said as such)
            const std::string own =
                in.stored > 0 && in.owned > 0
                    ? Grouped(in.owned, de) + (de ? " dabei + " : " with you + ") + Grouped(in.stored, de) + (de ? " gelagert" : " in storage")
                : in.stored > 0 ? Grouped(in.stored, de) + (de ? " gelagert" : " in storage")
                                : Grouped(in.owned, de) + (de ? " in den Taschen" : " in your pockets");
            if (held <= 0)
                line = in.stored == 0 ? (de ? "Keine Rüben dabei oder gelagert" : "No turnips with you or in storage")
                                      : (de ? "Keine Rüben dabei" : "No turnips with you");
            else if (in.now < 0)
                line = own + (de ? ", Verkauf ab Montag" : ", sell from Monday on");
            else if (now_p <= 0)
                line = own + (de ? ", noch kein Preis" : ", no price yet");
            else
                line = own + (de ? ", jetzt " : ", sell now ") + Grouped(static_cast<int64_t>(now_p) * held, de);
            const int64_t gain = static_cast<int64_t>(now_p - in.buy) * held;
            made = held > 0 && now_p > 0 && in.buy > 0 ? (gain > 0 ? "+" : "") + Grouped(gain, de) : "";
        }
        // pages13b (r4 turnips: a one-row card under a tall card): with no past week yet the two rows under "Now" say
        // when Daisy Mae comes and what becomes of this week, so the card holds three rows as it does with history
        std::string wk = past ? in.past[j - off].week : here && j == 0 ? (rows > 0 ? (de ? "Diese Woche" : "This week") : (de ? "Jetzt" : "Now")) : "";
        const bool tip = here && rows == 0 && j > 0;
        if (tip && j == 1) {
            wk = de ? "Sonntag" : "Sunday";
            line = de ? "Daisy Mae verkauft Rüben, 5 - 12 Uhr" : "Daisy Mae sells turnips, 5 AM - noon";
        } else if (tip) {
            wk = de ? "Danach" : "After";
            line = de ? "Diese Woche bleibt hier stehen" : "This week stays here when it ends";
        }
        I("turn.past.r" + n, past || (here && j == 0) || tip ? 1 : 0);
        T("turn.past.w" + n, wk);
        T("turn.past.s" + n, line);
        T("turn.past.p" + n, made);
    }
    I("turn.past.none", rows == 0 && !here ? 1 : 0);
    // pages13 (r4 turnips: "0 in 1 week" unclear): the Bells the past weeks made, said as Bells, only when a sale was seen
    int sold_weeks = 0;
    for (size_t j = 0; j < rows; ++j)
        sold_weeks += in.past[j].best > 0 ? 1 : 0;
    I("turn.past.up", sold_weeks > 0 && made_all >= 0 ? 1 : 0);
    I("turn.past.dn", sold_weeks > 0 && made_all < 0 ? 1 : 0);
    const std::string weeks = std::to_string(rows) + (de ? (rows == 1 ? " Woche" : " Wochen") : rows == 1 ? " week" : " weeks");
    T("turn.past.t", sold_weeks == 0 ? "" : (made_all > 0 ? "+" : "") + Grouped(made_all, de) + (de ? " Sternis in " : " Bells in ") + weeks);
    T("turn.past.a", rows > 0 || here ? "" : de ? "Noch keine vergangenen Wochen" : "No past weeks yet");
    T("turn.past.b", rows > 0 ? "" : here ? (de ? "Wenn die Woche endet, bleibt sie hier stehen." : "When the week ends, it stays here.")
                                         : de ? "Ab dieser Woche merkt sich die App, was du kaufst und verkaufst."
                                              : "From this week on, what you buy and sell is kept here.");
    // pages13 (r4 turnips: a "This week" row under "Past weeks"; the row is the owner's pick, LOST-REPORT ASK row 3)
    // and its pill fits the words (r4: about 420 px for "Past weeks"): turn.past.nar picks the 264 px pill
    // pages14 (r5 section 3 item 1: the device has a past week, so it drew "Week by week"): the card is your
    // turnips first, this week then the weeks before, so its pill says so whether or not a past week is kept
    T("turn.past.h", here ? (de ? "Deine RÃ¼" "ben" : "Your turnips")
                          : (de ? "Vergangene Wochen" : "Past weeks"));
    I("turn.past.nar", !de || (here && rows == 0) ? 1 : 0);
    I("turn.past.wide", !de || (here && rows == 0) ? 0 : 1);
    T("turn.v5.h", de ? "Diese Woche" : "This week");
    T("turn.v5.daisy", in.buy > 0 ? (de ? "Daisy Maes Preis: " : "Daisy Mae's price: ") + Grouped(in.buy, de) : "");
    T("turn.f.sh", de ? "Sie verderben" : "They spoil");
}

} // namespace acnh::turnips
