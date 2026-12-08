// Host test for acnh_press.h: g++ -std=c++20 -O2 acnh_press_test.cpp && ./a.out
#include "acnh_press.h"

#include <cstdio>

using namespace acnh::press;
static int fails = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); ++fails; } } while (0)

int main() {
    // the keys patch_v5motion12a.py writes into the scale_binds (its key() gives the same four)
    CHECK(Key("ui_open", 3) == "p.2c3n");
    CHECK(Key("pr_f", 121000) == "p.d8vm");
    CHECK(Key("bag_sel", -1) == "p.9v3e");
    CHECK(Key("cal_date", 1) == "p.y0wx");
    // the dip: 1, .9, .962, 1 over 4 frames of 33 ms, then 1
    CHECK(Dip(0) == 1000);
    CHECK(Dip(33) >= 900 && Dip(33) <= 903);
    CHECK(Dip(34) <= 902);
    CHECK(Dip(67) >= 960 && Dip(67) <= 963);
    CHECK(Dip(100) == 1000);
    CHECK(Dip(500) == 1000);
    for (uint64_t t = 0; t < 200; ++t)
        CHECK(Dip(t) >= 900 && Dip(t) <= 1000);
    // a flag tap's argument
    const Flag f = FlagArg(3 * 100000 + 3 * 10000 + 22 + 1000);
    CHECK(f.group == 3 && f.value == 22 && f.nav && f.page);
    const Flag g = FlagArg(0 * 100000 + 0 + (-1) + 1000);
    CHECK(g.group == 0 && g.value == -1 && !g.nav && !g.page);
    // the page changes wait for the dip; everything else runs on the tap
    CHECK(PageChange("ui_open", 25) && PageChange("shop_close", 0) && PageChange("coll_open", 1));
    CHECK(PageChange("pr_f", 20000 + 1000) && !PageChange("pr_f", 10000 + 1000));
    CHECK(!PageChange("bag_sel", 3) && !PageChange("cal_date", 1) && !PageChange("sold_close", 0) &&
          !PageChange("v5_clock", 0));
    std::printf("%s (%d)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
