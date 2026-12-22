#include "acnh_press.h"

#include <cstdio>

using namespace acnh::press;
static int fails = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); ++fails; } } while (0)

int main() {
    CHECK(Key("ui_open", 3) == "p.2c3n");
    CHECK(Key("pr_f", 121000) == "p.d8vm");
    CHECK(Key("bag_sel", -1) == "p.9v3e");
    CHECK(Key("cal_date", 1) == "p.y0wx");
    CHECK(Dip(0) == 1000);
    CHECK(Dip(33) >= 900 && Dip(33) <= 903);
    CHECK(Dip(34) <= 902);
    CHECK(Dip(67) >= 960 && Dip(67) <= 963);
    CHECK(Dip(100) == 1000);
    CHECK(Dip(500) == 1000);
    for (uint64_t t = 0; t < 200; ++t)
        CHECK(Dip(t) >= 900 && Dip(t) <= 1000);
    for (uint64_t t = 0; t < 200; ++t)
        CHECK(Dip(t, "bag_sel") == Dip(t) && Dip(t, "ui_open") == Dip(t));
    CHECK(Dip(0, "ev_bar_close") == 670 && Dip(133, "ev_bar_close") >= 999 && Dip(134, "ev_bar_close") == 1000);
    CHECK(Dip(33, "ev_bar_close") <= 722 && Dip(67, "ev_bar_close") <= 836 && Dip(100, "ev_bar_close") <= 948);
    for (uint64_t t = 0; t < 300; ++t)
        CHECK(RingAlpha(t, "bag_sel") == RingAlpha(t) && RingAlpha(t, "ev_bar_close") == 0);
    const Flag f = FlagArg(3 * 100000 + 3 * 10000 + 22 + 1000);
    CHECK(f.group == 3 && f.value == 22 && f.nav && f.page);
    const Flag g = FlagArg(0 * 100000 + 0 + (-1) + 1000);
    CHECK(g.group == 0 && g.value == -1 && !g.nav && !g.page);
    CHECK(PageChange("ui_open", 25) && PageChange("shop_close", 0) && PageChange("coll_open", 1));
    CHECK(PageChange("pr_f", 20000 + 1000) && !PageChange("pr_f", 10000 + 1000));
    CHECK(!PageChange("bag_sel", 3) && !PageChange("cal_date", 1) && !PageChange("sold_close", 0) &&
          !PageChange("v5_clock", 0));
    CHECK(LandStamp("ui_open", 3, 5, false) && LandStamp("ui_open", 4, 5, false) && LandStamp("ui_open", 22, 5, false));
    CHECK(LandStamp("note_open", 0, 5, false) && LandStamp("cal_open", 0, 5, false) && LandStamp("coll_open", 1, 5, false));
    CHECK(LandStamp("pr_f", 4 * 100000 + 3 * 10000 + 1000, 5, false));
    CHECK(!LandStamp("ui_open", 5, 3, false) && !LandStamp("ui_open", 25, 2, false));
    CHECK(!LandStamp("coll_close", 0, 2, false) && !LandStamp("cal_close", 0, 5, false) && !LandStamp("cpedia_close", 0, 5, false));
    CHECK(!LandStamp("shop_close", 0, 5, false) && !LandStamp("pg2_close", 0, 5, false) && !LandStamp("m2_close", 0, 5, false));
    CHECK(!LandStamp("pr_f", 2 * 10000 + 1000, 5, false) && !LandStamp("pr_f", 3 * 100000 + 1001, 5, false));
    CHECK(!LandStamp("ui_open", 3, 3, false) && !LandStamp("ui_open", 23, 3, false));
    CHECK(!LandStamp("note_open", 0, 5, true) && !LandStamp("cal_open", 0, 5, true) && !LandStamp("coll_open", 1, 2, true));
    CHECK(!LandStamp("bag_sel", 3, 2, false) && !LandStamp("v5_clock", 0, 5, false));
    std::printf("%s (%d)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
