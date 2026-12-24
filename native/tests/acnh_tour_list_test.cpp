// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_tour_list.h"

#include <cstdio>

using namespace acnh::tourlist;

namespace {
int fails = 0;

void Check(bool ok, const char* what, int line) {
    if (!ok)
        ++fails, std::printf("line %d: %s\n", line, what);
}
#define CHECK(x) Check((x), #x, __LINE__)

Kind Of(int names, int per, int height = 52) {
    Kind k;
    k.all = names;
    for (int left = names; left > 0 && k.height.size() < 36; left -= per)
        k.height.push_back(height), k.names.push_back(std::min(left, per));
    return k;
}

int Shown(const Kind (&k)[3], const Fill& f) {
    return NamesIn(k[0], f.rows[0]) + NamesIn(k[1], f.rows[1]) + NamesIn(k[2], f.rows[2]);
}
}

int main() {
    Sizes map{.room = 881, .pool = 36};
    const auto under = [](const Kind (&k)[3]) {
        return [&k](int i, int rows) { return NamesIn(k[i], rows) < k[i].all ? 38 : 0; };
    };

    for (int a = 0; a <= 26; ++a)
        for (int b = 0; b <= 26; b += 2)
            for (int c = 0; c <= 22; c += 3)
                for (const int below : {0, 24, 48}) {
                    const Kind k[3] = {Of(a, 2), Of(b, 2, 74), Of(c, 2)};
                    Sizes z = map;
                    z.below = below;
                    const Fill f = Fit(k, z, under(k));
                    const int shown = Shown(k, f), rows = f.rows[0] + f.rows[1] + f.rows[2];
                    if (f.tall > z.room || rows * 2 > z.pool || f.gap < z.gap_min || f.gap > z.gap_max || (a && !f.rows[0]) || (b && !f.rows[1]) || (c && !f.rows[2]))
                        CHECK(!"a page that does not fit");
                    if (shown < a + b + c && z.room - f.tall > 52 && rows * 2 < z.pool)
                        CHECK(!"a row's height is free while a name is hidden");
                }

    const Kind two[3] = {{}, Of(26, 2), Of(23, 2)};
    Sizes tight = map;
    tight.below = 48;
    const Fill f = Fit(two, tight, under(two));
    CHECK(Shown(two, f) == 16 && f.rows[1] == 5 && f.rows[2] == 3);

    const Kind three_fish[3] = {Of(13, 2, 64), Of(3, 2), Of(7, 2)};
    const Fill e = Fit(three_fish, map, under(three_fish));
    CHECK(NamesIn(three_fish[1], e.rows[1]) == 3);

    const Kind few[3] = {Of(2, 2), {}, Of(3, 2)};
    const Fill g = Fit(few, map, under(few));
    CHECK(g.gap == 18 && g.tall == (72 + 52) + 31 + (72 + 52 + 18 + 52));

    Sizes side{.room = 839, .pool = 36, .per = 1, .side = true};
    const Kind three[3] = {Of(15, 1), Of(13, 1), Of(9, 1)};
    const Fill h = Fit(three, side, under(three));
    CHECK(h.rows[0] == 11 && h.rows[1] == 11 && h.rows[2] == 9 && h.gap == 15);
    CHECK(h.tall <= side.room);

    const Kind none[3] = {};
    side.below = 48;
    CHECK(Fit(none, side, under(none)).tall == 48);

    std::printf(fails ? "%d FAILED\n" : "acnh_tour_list_test ok\n", fails);
    return fails ? 1 : 0;
}
