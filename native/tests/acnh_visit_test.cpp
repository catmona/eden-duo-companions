// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>

#include "acnh_visit.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

using namespace acnh::visit;

int main() {
    CHECK(Of("gulB").where == Where::Beach && Of("gul").where == Where::Beach);
    CHECK(Of("gstA").where == Where::Night && Of("cmlB").where == Where::Island);
    CHECK(Of("bey").where == Where::Island && Of("chy").where == Where::Island);
    CHECK(Of("slo").where == Where::Plaza && Of("zzz").where == Where::Unknown && Of("").where == Where::Unknown);

    CHECK(!Gone("skk", 5) && !Gone("skk", 21) && Gone("skk", 22) && Gone("slo", 0) && Gone("slo", 4));
    CHECK(!Gone("boc", 11) && Gone("boc", 12) && Gone("boc", 4));
    CHECK(!Gone("bey", 4) && !Gone("gul", 23) && !Gone("gulB", 4));
    CHECK(!Gone("gstA", 10) && !Gone("gstA", 20) && !Gone("gstA", 4));
    for (int h = 0; h < 24; ++h)
        CHECK(!Gone("cml", h) && !Gone("hgc", h) && !Gone("ows", h) && !Gone("zzz", h));
    CHECK(Of("gstA").from == 20 && Of("gstA").until == 5);
    CHECK(Of("cml").until == -1 && Of("hgc").until == -1 && Of("ows").until == -1);

    CHECK(Here("boc", 0, 5) && Here("boc", 0, 11) && !Here("boc", 0, 12) && !Here("boc", 0, 2));
    for (int d = 1; d < 7; ++d)
        CHECK(!Here("boc", d, 8));
    CHECK(Here("skk", 3, 21) && !Here("skk", 3, 22) && !Here("slo", 3, 2) && Here("gulB", 3, 2) && Here("cml", 0, 23));
    std::printf("acnh visit: %s\n", fails ? "FAIL" : "all checks passed");
    return fails ? 1 : 0;
}
