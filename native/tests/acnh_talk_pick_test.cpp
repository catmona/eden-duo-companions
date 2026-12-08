// SPDX-License-Identifier: GPL-3.0-or-later
// Which partner a group talk's card is about (acnh_talk.h PickTalkPartner): the speaker when marked, else the kept
// one, else the nearest. Build: clang++ -std=c++20 -I native/modules native/tests/acnh_talk_pick_test.cpp native/modules/acnh_talk.cpp

#include <cstdio>
#include <vector>

#include "acnh_talk.h"

using acnh::PickTalkPartner;
using acnh::TalkCand;

static int fails = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                    \
            ++fails;                                                                                                   \
        }                                                                                                              \
    } while (0)

static int Pick(const std::vector<TalkCand>& v, std::string_view keep) {
    return PickTalkPartner(v.data(), v.size(), keep);
}

int main() {
    // nobody
    CHECK(Pick({}, "") == -1);
    CHECK(Pick({{"a", 5, false, false}}, "") == -1);
    CHECK(Pick({{"a", 70, true, true}}, "") == -1); // past reach
    // single talk: that one
    CHECK(Pick({{"pgn00", 9.8f, true, true}}, "") == 0);
    CHECK(Pick({{"pgn00", 12.6f, true, false}}, "pgn00") == 0);
    // group, nobody marked: the kept one stays even when the other is nearer (no jump on a pause)
    std::vector<TalkCand> g = {{"ket", 10, true, false}, {"cra", 20, true, false}};
    CHECK(Pick(g, "") == 0);       // nearest
    CHECK(Pick(g, "cra") == 1);    // kept
    // the speaker changes: the card follows, whoever was kept
    g = {{"ket", 10, true, false}, {"cra", 20, true, true}};
    CHECK(Pick(g, "ket") == 1);
    g = {{"ket", 10, true, true}, {"cra", 20, true, false}};
    CHECK(Pick(g, "cra") == 0);
    // two marked: the nearer
    g = {{"ket", 18, true, true}, {"cra", 12, true, true}};
    CHECK(Pick(g, "ket") == 1);
    // the kept one left its talk state: fall to the nearest talky one
    g = {{"ket", 10, false, false}, {"cra", 20, true, false}, {"mir", 15, true, false}};
    CHECK(Pick(g, "ket") == 2);
    if (!fails)
        std::printf("acnh_talk_pick_test ok\n");
    return fails ? 1 : 0;
}
