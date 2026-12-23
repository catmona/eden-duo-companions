// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include <set>
#include <string>

#include "acnh_visit_done.h"

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

static bool With(const char* who, const std::set<std::string>& on) {
    return acnh::visit::Done(who, [&](const char* f) { return on.contains(f) ? 1 : 0; });
}

int main() {
    CHECK(!With("gul", {"JohnnyQuestStartFlag"}));
    CHECK(With("gul", {"JohnnyQuestStartFlag", "JohnnyQuestFinishFlag"}));
    CHECK(!With("gulB", {"GulBQuestStartFlag"}));
    CHECK(With("gul", {"JohnnyQuestStartFlag", "JohnnyAnotherPlayerClearFlag"}));
    CHECK(With("gulB", {"GulBQuestStartFlag", "GulBAnotherPlayerClearFlag"}));
    CHECK(!With("gulB", {"JohnnyAnotherPlayerClearFlag"}) && !With("gul", {"GulBAnotherPlayerClearFlag"}));
    CHECK(!With("gulB", {"JohnnyQuestFinishFlag"}));
    CHECK(With("gulB", {"GulBQuestFinishFlag"}));
    CHECK(!With("gstA", {"GstQuestStartFlag"}));
    CHECK(With("gstA", {"GstQuestClearFlag"}));
    CHECK(!With("fox", {"FoxTalkTodayFlag"}));
    CHECK(With("fox", {"FoxTalkTodayFlag", "FoxBuyTodayFlag"}));
    CHECK(!With("cml", {"RollanTalkTodayFlag"}));
    CHECK(!With("cml", {"RollanTalkTodayFlag", "RollanBuyWallpaperCount"}));
    CHECK(With("cml", {"RollanBuyLargeCount"}) && With("cml", {"RollanBuyMediumCount"}) && With("cml", {"RollanBuySmallCount"}));
    CHECK(With("skk", {"SkkTalkTodayFlag"}));
    CHECK(With("tkkA", {"TkkTalkToday"}));
    CHECK(!With("ows", {"OwsTalkedToday"}));
    CHECK(acnh::visit::Mask([](const char*) { return 0; }) == 0);
    CHECK(acnh::visit::Mask([](const char* f) { return std::string{f} == "FoxBuyTodayFlag" ? 1 : 0; }) == 1);
    std::printf(fails ? "FAIL %d\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
