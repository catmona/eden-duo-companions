// SPDX-License-Identifier: GPL-3.0-or-later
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
        CHECK(n.Step({"7:", "2:spn"}, true, 100) == None);
        CHECK(n.Step({"7:", "2:spn"}, true, 200) == None);
        CHECK(n.Step({"4:", "7:", "2:spn"}, true, 300) == 300);
        CHECK(n.Step({"4:", "7:", "2:spn"}, true, 400) == 300);
        CHECK(n.Step({"7:", "2:spn"}, true, 500) == None);
        CHECK(n.Step({"2:spn"}, true, 600) == None);
    }
    {
        NewLead n;
        CHECK(n.Step({"", "7:", "2:dmy"}, true, 100) == None);
        CHECK(n.Step({"7:", "2:dmy"}, true, 200) == None);
        CHECK(n.Step({"2:dmy"}, true, 300) == None);
    }
    {
        NewLead n;
        CHECK(n.Step({""}, true, 100) == None);
        CHECK(n.Step({"", "8:"}, true, 200) == None);
        CHECK(n.Step({"8:"}, true, 300) == None);
        CHECK(n.Step({}, false, 400) == None);
        CHECK(n.Step({"8:"}, true, 500) == None);
        CHECK(n.Step({}, true, 600) == None);
        CHECK(n.Step({"8:"}, true, 700) == 700);
    }
    {
        NewLead n;
        CHECK(n.Step({"2:spn", "7:"}, true, 100) == None);
        CHECK(n.Step({"7:"}, false, 200) == None);
        CHECK(n.Step({"2:spn", "7:"}, true, 300) == None);
        CHECK(n.Step({"7:"}, false, 400) == None);
        CHECK(n.Step({"2:spn", "7:"}, true, 500) == None);
        CHECK(n.Step({"4:", "2:spn", "7:"}, false, 600) == None);
        CHECK(n.Step({"4:", "2:spn", "7:"}, true, 700) == 700);
    }
    {
        NewLead n;
        CHECK(n.Step({"5:"}, false, 100) == None);
        CHECK(n.Step({"5:"}, true, 200) == None);
    }
    if (fails)
        return 1;
    std::printf("acnh_ev_new_test: ok\n");
    return 0;
}
