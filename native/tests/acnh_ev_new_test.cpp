// SPDX-License-Identifier: GPL-3.0-or-later
// Home's event list: which event is new (acnh_ev_new.h), so its icon breathes (ev.new.ms).
// Build: clang++ -std=c++20 -I native/modules native/tests/acnh_ev_new_test.cpp

#include <cstdio>

#include "acnh_ev_new.h"

using acnh::ev_new::NewLead;
using acnh::ev_new::None;

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

int main() {
    {
        NewLead n;
        CHECK(n.Step({"7:", "2:spn"}, true, 100) == None); // first read: nothing is new
        CHECK(n.Step({"7:", "2:spn"}, true, 200) == None);
        CHECK(n.Step({"4:", "7:", "2:spn"}, true, 300) == 300); // Celeste arrives on top: new
        CHECK(n.Step({"4:", "7:", "2:spn"}, true, 400) == 300); // the stamp stays while she leads
        CHECK(n.Step({"7:", "2:spn"}, true, 500) == None);      // she leaves
        CHECK(n.Step({"2:spn"}, true, 600) ==
              None); // an event already listed rises to the top: not new
    }
    {
        NewLead n;
        CHECK(n.Step({"", "7:", "2:dmy"}, true, 100) == None); // weather on top at the first read
        CHECK(n.Step({"7:", "2:dmy"}, true, 200) == None); // weather gone: the museum was listed
        CHECK(n.Step({"2:dmy"}, true, 300) == None);       // Daisy Mae below it, listed too
    }
    {
        NewLead n;
        CHECK(n.Step({""}, true, 100) == None);       // the place bar alone
        CHECK(n.Step({"", "8:"}, true, 200) == None); // a new event under the place bar: not on top
        CHECK(n.Step({"8:"}, true, 300) == None);     // ... then it rises: already listed
        CHECK(n.Step({}, false, 400) == None);        // the waiting list is not a read
        CHECK(n.Step({"8:"}, true, 500) == None);     // so the airport was never forgotten
        CHECK(n.Step({}, true, 600) == None);         // a true read without it: forgotten
        CHECK(n.Step({"8:"}, true, 700) == 700);      // back another time: new again
    }
    {
        NewLead n;
        CHECK(n.Step({"5:"}, false, 100) == None); // no clock yet: no read, nothing seeded
        CHECK(n.Step({"5:"}, true, 200) == None);  // the first true read seeds it
    }
    if (fails)
        return 1;
    std::printf("acnh_ev_new_test: ok\n");
    return 0;
}
