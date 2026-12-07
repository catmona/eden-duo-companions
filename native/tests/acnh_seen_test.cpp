// SPDX-License-Identifier: GPL-3.0-or-later
// "A save was ever read" (acnh_seen.h): it flips once, survives a restart through the kept number, never resets.
// Build: clang++ -std=c++20 -I native/modules native/tests/acnh_seen_test.cpp

#include <cstdio>

#include "acnh_seen.h"
#include "acnh_turnip_book.h"

using acnh::seen::Seen;

static int fails = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                    \
            ++fails;                                                                                                   \
        }                                                                                                              \
    } while (0)

// what the manifest does: the kept flag copies boot.ever whenever it differs, after the load
static int64_t flag = 0;
static void Save(const Seen& s) {
    if (s.loaded && (s.Ever() ? 1 : 0) != flag)
        flag = s.Ever() ? 1 : 0;
}

int main() {
    // first ever start: nothing kept
    Seen a;
    CHECK(!a.First()); // not loaded yet: no first-boot flash
    CHECK(a.Load(flag) == 0);
    CHECK(a.First());
    a.See(false);
    CHECK(a.First());
    Save(a);
    CHECK(flag == 0);
    a.See(true); // a save is read: flips once
    CHECK(!a.First() && a.Ever());
    Save(a);
    CHECK(flag == 1);
    a.See(false); // later ticks do not undo it
    CHECK(a.Ever());
    // restart of the app: the module is new, the flag was kept
    Seen b;
    CHECK(!b.First());
    CHECK(b.Load(flag) == 0);
    CHECK(!b.First() && b.Ever()); // no first-boot page, no save read yet in this run
    Save(b);
    CHECK(flag == 1);
    // a save read before the kept number came in is not lost
    flag = 0;
    Seen c;
    c.See(true);
    c.Load(flag);
    CHECK(!c.First() && c.Ever());
    Save(c);
    CHECK(flag == 1);
    // the kept chain: the turnip book's last slot hands over to this one, and this one ends the chain
    CHECK(acnh::turnips::Book::FirstSlot + acnh::turnips::Book::Flags == acnh::seen::Slot);
    {
        acnh::turnips::Book book;
        int next = 0;
        for (int slot = acnh::turnips::Book::FirstSlot; slot < acnh::seen::Slot; slot = next) {
            next = book.Load(slot, 0);
            if (next == 0)
                next = acnh::seen::Slot; // Publisher::KeptIn
        }
        CHECK(next == acnh::seen::Slot);
        Seen d; // slot 363 arrives with 0 (never seen) and with 1 (seen): the chain ends either way
        CHECK(d.Load(0) == 0 && d.loaded && d.First());
        Seen e;
        CHECK(e.Load(1) == 0 && e.loaded && !e.First() && e.Ever());
    }
    std::printf(fails ? "FAILED %d\n" : "PASS\n", fails);
    return fails != 0;
}
