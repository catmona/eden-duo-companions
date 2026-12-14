// Host test for acnh_map_pin.h PinOffIcons and NightIsland (map13): cl /std:c++20 /EHsc acnh_map_pin_test.cpp
#include "acnh_map_pin.h"

#include <cstdio>

using namespace acnh;
static int fails = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); ++fails; } } while (0)

int main() {
    const double hp = kPinPlayer.half / kZoomPpu, up = kPinPlayer.up / kZoomPpu;
    // a house 40 x 30 world units at (600, 500)
    const std::vector<std::array<float, 4>> house{{600.f, 500.f, 20.f, 15.f}};
    // r4 device: the tip just below the house (the player at the door) covered it; the map12 rule looked only at the tip
    auto at = PinOffIcons(605, 516, house, kPinPlayer);
    CHECK(at[1] <= 485.0 && at[0] == 605); // up onto the roof (16 + 15 up is shorter than 33 + 38 sideways)
    // the tip inside the house: the roof
    at = PinOffIcons(600, 500, house, kPinPlayer);
    CHECK(at[1] <= 485.0 && at[1] > 484.0);
    // far enough below the house: the pin's head stays under it, nothing moves
    at = PinOffIcons(600, 516 + up, house, kPinPlayer);
    CHECK(at[0] == 600 && at[1] == 516 + up);
    // well beside it: nothing moves
    at = PinOffIcons(600 + 20 + hp + 1, 500, house, kPinPlayer);
    CHECK(at[0] == 600 + 20 + hp + 1 && at[1] == 500);
    // deep below the house's bottom (the head only grazes it) at its edge: sideways is shorter than the roof
    at = PinOffIcons(600 + 20 + hp - 2, 515 + up - 5, house, kPinPlayer);
    CHECK(at[1] == 515 + up - 5 && at[0] > 600 + 20 + hp);
    // a second house on the roof spot: the pin goes beside, clear of both
    const std::vector<std::array<float, 4>> two{{600.f, 500.f, 20.f, 15.f}, {600.f, 440.f, 20.f, 15.f}};
    at = PinOffIcons(600, 516, two, kPinPlayer);
    for (const auto& b : two)
        CHECK(!(std::abs(at[0] - b[0]) < b[2] + hp && at[1] > b[1] - b[3] && at[1] - up < b[1] + b[3]));
    // no icons: the spot as it is
    at = PinOffIcons(1, 2, {}, kPinPlayer);
    CHECK(at[0] == 1 && at[1] == 2);
    // the night shade: the island's water takes the page's night sea (home14), land dims, blue the least;
    // see-through pixels stay as they are
    Image im{3, 1};
    im.rgba = {0x7f, 0xd8, 0xc1, 255, 9, 9, 9, 0, 100, 160, 60, 255};
    Image dk = im;
    NightIsland(im);
    CHECK(im.rgba[0] == 0x3a && im.rgba[1] == 0x5a && im.rgba[2] == 0x9a && im.rgba[3] == 255);
    CHECK(im.rgba[4] == 9 && im.rgba[7] == 0);
    CHECK(im.rgba[8] == 55 && im.rgba[9] == 99 && im.rgba[10] == 51);
    // the dark look: its own deep sea under the island
    NightIsland(dk, 2);
    CHECK(dk.rgba[0] == 0x26 && dk.rgba[1] == 0x46 && dk.rgba[2] == 0x5a);
    std::printf(fails ? "acnh_map_pin_test FAIL %d\n" : "acnh_map_pin_test PASS\n", fails);
    return fails ? 1 : 0;
}
