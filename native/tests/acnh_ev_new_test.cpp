// SPDX-License-Identifier: GPL-3.0-or-later
// Build: clang++ -std=c++20 -I native/modules native/tests/acnh_ev_new_test.cpp

#include <cstdio>

#include "acnh_ev_new.h"
#include "acnh_motion.h"

using acnh::ev_new::Complete;
using acnh::ev_new::Key;
using acnh::ev_new::NewLead;
using acnh::ev_new::None;
using acnh::ev_new::Reads;

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

static Reads All() {
    Reads r;
    r.clock = r.plaza = r.extra = r.kk = r.residents = true;
    return r;
}

static void PlazaVisitorUnreadForAMomentIsNotForgotten() {
    NewLead n;
    Reads with_gul = All(), plaza_unread = All();
    plaza_unread.plaza = false;
    CHECK(n.Step({"2:gul", "7:"}, Complete(with_gul), 100) == None);
    CHECK(n.Step({"7:"}, Complete(plaza_unread), 200) == None);
    CHECK(n.Step({"2:gul", "7:"}, Complete(with_gul), 300) == None);
}

static void KkUnreadIsNotAReadOfTheList() {
    NewLead n;
    Reads kk_read = All(), kk_unread = All();
    kk_unread.kk = false;
    CHECK(n.Step({"5:", "7:"}, Complete(kk_read), 100) == None);
    CHECK(n.Step({"2:spn", "7:"}, Complete(kk_unread), 200) == None);
    CHECK(n.Step({"5:", "7:"}, Complete(kk_read), 300) == None);
}

static void EveryOtherPartialReadIsNotComplete() {
    Reads r = All();
    CHECK(Complete(r));
    r.online = true;
    CHECK(!Complete(r));
    r = All();
    r.away = true;
    CHECK(!Complete(r));
    r = All();
    r.place = true;
    CHECK(!Complete(r));
    r = All();
    r.extra = false;
    CHECK(!Complete(r));
    r = All();
    r.clock = false;
    CHECK(!Complete(r));
}

static void NewEventOnTopBreathesAndListedRisingDoesNot() {
    NewLead n;
    CHECK(n.Step({"7:", "2:spn"}, true, 100) == None);
    CHECK(n.Step({"7:", "2:spn"}, true, 200) == None);
    CHECK(n.Step({"4:", "7:", "2:spn"}, true, 300) == 300);
    CHECK(n.Step({"4:", "7:", "2:spn"}, true, 400) == 300);
    CHECK(n.Step({"7:", "2:spn"}, true, 500) == None);
    CHECK(n.Step({"2:spn"}, true, 600) == None);
}

static void StatusRowOnTopAtFirstReadSeedsTheEventsBelow() {
    NewLead n;
    CHECK(n.Step({"", "7:", "2:dmy"}, true, 100) == None);
    CHECK(n.Step({"7:", "2:dmy"}, true, 200) == None);
    CHECK(n.Step({"2:dmy"}, true, 300) == None);
}

static void LeftEventIsForgottenAndNewWhenBack() {
    NewLead n;
    CHECK(n.Step({""}, true, 100) == None);
    CHECK(n.Step({"", "4:"}, true, 200) == None);
    CHECK(n.Step({"4:"}, true, 300) == None);
    CHECK(n.Step({}, false, 400) == None);
    CHECK(n.Step({"4:"}, true, 500) == None);
    CHECK(n.Step({}, true, 600) == None);
    CHECK(n.Step({"4:"}, true, 700) == 700);
}

static void PartialReadNeitherAddsNorForgets() {
    NewLead n;
    CHECK(n.Step({"2:spn", "7:"}, true, 100) == None);
    CHECK(n.Step({"7:"}, false, 200) == None);
    CHECK(n.Step({"2:spn", "7:"}, true, 300) == None);
    CHECK(n.Step({"7:"}, false, 400) == None);
    CHECK(n.Step({"2:spn", "7:"}, true, 500) == None);
    CHECK(n.Step({"4:", "2:spn", "7:"}, false, 600) == None);
    CHECK(n.Step({"4:", "2:spn", "7:"}, true, 700) == 700);
}

static void NoClockNoSeed() {
    NewLead n;
    CHECK(n.Step({"5:"}, false, 100) == None);
    CHECK(n.Step({"5:"}, true, 200) == None);
}

static void StatusRowIsNeverAnEvent() {
    NewLead n;
    CHECK(n.Step({"7:"}, true, 100) == None);
    CHECK(n.Step({"", "7:"}, true, 200) == None);
    CHECK(n.Step({"7:"}, true, 300) == None);
}

static void BreatheEndsAndNeverComesBackOnTheSameRow() {
    constexpr int64_t Day = 100000000;
    NewLead n;
    CHECK(n.Step({"7:"}, true, 100) == None);
    CHECK(n.Step({"4:", "7:"}, true, 200) == 200);
    CHECK(n.Step({"4:", "7:"}, true, 200 + acnh::motion::BreatheMs - 1) == 200);
    CHECK(n.Step({"4:", "7:"}, true, 200 + acnh::motion::BreatheMs) == None);
    CHECK(n.Step({"4:", "7:"}, true, 200 + Day) == None);
    CHECK(n.Step({"4:", "7:"}, false, 200 + 2 * Day) == None);
}

static void ResidentUnreadIsNotARead() {
    Reads r = All();
    r.residents = false;
    CHECK(!Complete(r));
    NewLead n;
    Reads lost = All();
    lost.residents = false;
    CHECK(n.Step({"9:", "7:"}, Complete(All()), 100) == None);
    CHECK(n.Step({"7:"}, Complete(lost), 200) == None);
    CHECK(n.Step({"9:", "7:"}, Complete(All()), 300) == None);
}

static void KatrinaOnlyByTalkIsStatus() {
    CHECK(Key(10, "", true).empty());
    CHECK(Key(10, "", false) == "10:");
    CHECK(Key(2, "spn", false) == "2:spn");
    CHECK(Key(8, "", false).empty() && Key(11, "", false).empty() && Key(12, "", false).empty());
    NewLead n;
    CHECK(n.Step({"7:"}, true, 100) == None);
    CHECK(n.Step({Key(10, "", true), "7:"}, true, 200) == None);
    CHECK(n.Step({"7:"}, true, 300) == None);
    CHECK(n.Step({Key(10, "", true), "7:"}, true, 400) == None);
}

static void BreatheAcrossTheWrapChangesItsKey() {
    const int64_t w = 100000000;
    const int64_t t = 6 * w - 10000;
    NewLead n;
    n.Step({"7:"}, true, t - 100);
    CHECK(n.Step({"4:", "7:"}, true, t) == t);
    CHECK(n.Key(t + 5000) != 0);
    CHECK(n.Key(t + 5000) != n.Key(t + 15000));
    CHECK(n.Key(t + 15000) == n.Key(t + 20000));
    CHECK(n.Key(t + acnh::motion::BreatheMs) == 0);
}

static void AClosedBarComesBackForNewEventsOnly() {
    acnh::ev_new::Arrivals a;
    a.Step({"7:", "2:spn"}, 100);
    const uint64_t closed = a.n;
    a.Step({"", "7:", "2:spn"}, 100);
    CHECK(a.n == closed);
    a.Step({"7:"}, 100);
    CHECK(a.n == closed);
    a.Step({"7:", "2:spn", ""}, 100);
    CHECK(a.n == closed);
    a.Step({"4:", "7:"}, 100);
    CHECK(a.n == closed + 1);
    a.Step({"4:", "7:"}, 0);
    a.Step({"4:", "7:"}, 100);
    CHECK(a.n == closed + 1);
    a.Step({"7:"}, 101);
    CHECK(a.n > closed + 1);
}

int main() {
    AClosedBarComesBackForNewEventsOnly();
    StatusRowIsNeverAnEvent();
    PlazaVisitorUnreadForAMomentIsNotForgotten();
    KkUnreadIsNotAReadOfTheList();
    EveryOtherPartialReadIsNotComplete();
    NewEventOnTopBreathesAndListedRisingDoesNot();
    StatusRowOnTopAtFirstReadSeedsTheEventsBelow();
    LeftEventIsForgottenAndNewWhenBack();
    PartialReadNeitherAddsNorForgets();
    NoClockNoSeed();
    BreatheEndsAndNeverComesBackOnTheSameRow();
    ResidentUnreadIsNotARead();
    KatrinaOnlyByTalkIsStatus();
    BreatheAcrossTheWrapChangesItsKey();
    if (fails)
        return 1;
    std::printf("acnh_ev_new_test: ok\n");
    return 0;
}
