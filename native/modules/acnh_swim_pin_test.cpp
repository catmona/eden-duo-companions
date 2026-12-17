#include "acnh_map_pin.h"

#include <cstdio>

using namespace acnh;
static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__);                             \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

static SwimPin Settle(double x, double z, int water = kWaterSwim) {
    SwimPin p;
    for (uint64_t t = 1000; t <= 3000; t += 100)
        p.Update(x, z, water, t);
    return p;
}

int main() {
    const double cx = kZoomX0 + kZoomW / 2, cz = kZoomZ0 + kZoomH / 2;
    const double left = kZoomX0, right = kZoomX0 + kZoomW, top = kZoomZ0, bottom = kZoomZ0 + kZoomH;

    CHECK(!Settle(cx, cz).edge);
    const SwimPin l = Settle(left - 60, cz), r = Settle(right + 60, cz);
    const SwimPin t = Settle(cx, top - 60), b = Settle(cx, bottom + 60);
    const SwimPin c = Settle(left - 60, top - 60), c2 = Settle(right + 30, bottom + 80);
    CHECK(l.edge && l.angle == 180);
    CHECK(r.edge && r.angle == 0);
    CHECK(t.edge && t.angle == 90);
    CHECK(b.edge && b.angle == 270);
    CHECK(c.edge && c.angle == 135);
    CHECK(c2.edge && c2.angle == 290);

    SwimPin in = Settle(left + 1, cz), out = Settle(left - 40, cz);
    CHECK(!in.edge && out.edge);
    for (int i = 0; i < 40; ++i) {
        const double x = left + (i % 2 ? 5 : -5);
        in.Update(x, cz, kWaterSwim, 4000 + 100 * i);
        out.Update(x, cz, kWaterSwim, 4000 + 100 * i);
        CHECK(!in.edge);
        CHECK(out.edge);
    }
    out.Update(left + 40, cz, kWaterSwim, 9000);
    CHECK(!out.edge);

    CHECK(WaterOf("cSwim") == kWaterSwim && WaterOf("cSwimWait") == kWaterSwim &&
          WaterOf("cEnterInWater") == kWaterSwim);
    CHECK(WaterOf("cDiveMove") == kWaterDive && WaterOf("cDiveWait") == kWaterDive &&
          WaterOf("cDemoDiveSpeak") == kWaterDive);
    CHECK(WaterOf("cWait") == kWaterDry && WaterOf("") == kWaterDry);

    SwimPin d = Settle(left - 60, cz, kWaterDive);
    CHECK(d.water == kWaterDive);
    d.Update(left - 60, cz, kWaterDry, 3100);
    CHECK(d.water == kWaterDive);
    d.Update(left - 60, cz, kWaterDive, 3200);
    CHECK(d.water == kWaterDive);
    d.Update(left - 60, cz, kWaterSwim, 3300);
    d.Update(left - 60, cz, kWaterDive, 3400);
    CHECK(d.water == kWaterDive);
    for (uint64_t t = 3500; t <= 4200; t += 100)
        d.Update(left - 60, cz, kWaterSwim, t);
    CHECK(d.water == kWaterSwim);

    SwimPin w;
    w.Update(cx, cz, kWaterSwim, 100);
    CHECK(w.water == kWaterSwim);

    std::printf(fails ? "acnh_swim_pin_test FAIL %d\n" : "acnh_swim_pin_test PASS\n", fails);
    return fails ? 1 : 0;
}
