#include "acnh_map_pin.h"

#include <cstdio>

using namespace acnh;
static int fails = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); ++fails; } } while (0)

int main() {
    Image im{3, 1};
    im.rgba = {0x7f, 0xd8, 0xc1, 255, 9, 9, 9, 0, 100, 160, 60, 255};
    Image dk = im;
    NightIsland(im);
    CHECK(im.rgba[0] == 0x3a && im.rgba[1] == 0x5a && im.rgba[2] == 0x9a && im.rgba[3] == 255);
    CHECK(im.rgba[4] == 9 && im.rgba[7] == 0);
    CHECK(im.rgba[8] == 55 && im.rgba[9] == 99 && im.rgba[10] == 51);
    NightIsland(dk, 2);
    CHECK(dk.rgba[0] == 0x26 && dk.rgba[1] == 0x46 && dk.rgba[2] == 0x5a);
    std::printf(fails ? "acnh_map_pin_test FAIL %d\n" : "acnh_map_pin_test PASS\n", fails);
    return fails ? 1 : 0;
}
