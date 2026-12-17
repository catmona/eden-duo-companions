#include "acnh_map_layout.h"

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
    const double cx = (kFrameX0 + kFrameX1) / 2, cz = (kFrameZ0 + kFrameZ1) / 2;
    const double left = kFrameX0, right = kFrameX1, top = kFrameZ0, bottom = kFrameZ1;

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

    const double g = EdgeUnits(kGlowHalfPx), a = EdgeUnits(kArrowInsetPx);
    const auto near = [](double u, double v) { return std::fabs(u - v) < 0.01; };
    CHECK(l.side == kEdgeLeft && near(l.tgx, left + g) && near(l.tgz, cz) &&
          near(l.tax, left + a) && near(l.taz, cz));
    CHECK(r.side == kEdgeRight && near(r.tgx, right - g) && near(r.tax, right - a) &&
          near(r.taz, cz));
    CHECK(t.side == kEdgeTop && near(t.tgz, top + g) && near(t.tgx, cx) && near(t.taz, top + a));
    CHECK(b.side == kEdgeBottom && near(b.tgz, bottom - g) && near(b.taz, bottom - a));
    CHECK(c.side == kCornerTL && near(c.tgx, left + g) && near(c.tgz, top + g) &&
          near(c.tax, left + a) && near(c.taz, top + a));
    CHECK(c2.side == kCornerBR && near(c2.tgx, right - g) && near(c2.tgz, bottom - g));
    CHECK(l.dir == 8 && r.dir == 0 && t.dir == 4 && b.dir == 12 && c.dir == 6 && c2.dir == 13);
    const SwimPin end = Settle(left - 60, top + 20);
    CHECK(end.side == kEdgeLeft && near(end.tgz, top + g));
    CHECK(near(l.gx, l.tgx) && near(l.gz, l.tgz));

    CHECK(Settle(left - 30, cz).far == 0 && Settle(left - 140, cz).far == 1 &&
          Settle(left - 400, cz).far == 2);
    CHECK(kEdgeArrowScale[0] == 1.0f && kEdgeArrowScale[1] < kEdgeArrowScale[0] &&
          kEdgeArrowScale[2] < kEdgeArrowScale[1] && kEdgeArrowScale[2] >= 0.5f);
    CHECK(kEdgeGlowAlpha[1] < kEdgeGlowAlpha[0] && kEdgeGlowAlpha[2] < kEdgeGlowAlpha[1] &&
          kEdgeGlowAlpha[2] >= 0.4f);
    SwimPin fb = Settle(left - kFar1, cz);
    for (int i = 0; i < 30; ++i) {
        fb.Update(left - kFar1 + (i % 2 ? 5 : -5), cz, kWaterSwim, 5000 + 100 * i);
        CHECK(fb.far == 0);
    }

    SwimPin gl = Settle(left - 60, cz);
    gl.Update(left - 60, cz - 200, kWaterSwim, 3100);
    CHECK(gl.gz < cz && gl.gz > cz - 200 && near(cz - gl.gz, kMarkerGlide * 0.1));
    for (uint64_t t2 = 3200; t2 <= 5000; t2 += 100)
        gl.Update(left - 60, cz - 200, kWaterSwim, t2);
    CHECK(near(gl.gz, cz - 200));

    const auto hs = PlayerHomeSpot(left - 60, top - 60), on = PlayerHomeSpot(cx, top + 10);
    CHECK(near(hs[0], left + kPinPlayer.half / kHomePpu) && near(hs[1], top + kPinPlayer.up / kHomePpu));
    CHECK(near(on[0], cx) && near(on[1], top + kPinPlayer.up / kHomePpu) && top < kZoomZ0 - 100);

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
