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
    const double cx = (CardFrame(1).x0 + CardFrame(1).x1) / 2,
                 cz = (CardFrame(1).z0 + CardFrame(1).z1) / 2;
    const EdgeFrame fr = CardFrame(1);
    const double left = fr.x0, right = fr.x1, top = fr.z0, bottom = fr.z1;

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

    const double a = EdgeUnits(kArrowInsetPx), ca = EdgeUnits(kCornerArrowInsetPx);
    const auto near = [](double u, double v) { return std::fabs(u - v) < 0.01; };
    const double plate = top + EdgeUnits(kRibbonPlateBottomPx - kCardTopPx),
                 tl = top + EdgeUnits(kRibbonTailBottomPx - kCardTopPx);
    CHECK(l.side == kEdgeLeft && near(l.tax, left + a) && near(l.taz, cz) && near(l.tgx, l.tax) &&
          near(l.tgz, l.taz));
    CHECK(r.side == kEdgeRight && near(r.tax, right - a) && near(r.taz, cz) && near(r.tgx, r.tax));
    CHECK(t.side == kEdgeTop && t.ribbon && near(t.taz, plate + a) && near(t.tax, cx) &&
          near(t.tgz, t.taz));
    const SwimPin tail = Settle(left + EdgeUnits(230 - kCardTopPx), top - 60);
    CHECK(tail.ribbon && near(tail.taz, tl + a) && near(tail.tgz, tail.taz));
    const SwimPin t2 = Settle(left + EdgeUnits(100), top - 60);
    CHECK(t2.side == kEdgeTop && !t2.ribbon && near(t2.taz, top + a) && near(t2.tgz, top + a) &&
          near(t2.tgx, left + EdgeUnits(100)));
    CHECK(b.side == kEdgeBottom && near(b.taz, bottom - a) && near(b.tgz, b.taz));
    CHECK(c.side == kCornerTL && near(c.tax, left + ca) && near(c.taz, top + ca) &&
          near(c.tgx, c.tax) && near(c.tgz, c.taz));
    CHECK(c2.side == kCornerBR && near(c2.tgx, right - ca) && near(c2.tgz, bottom - ca));
    CHECK(l.dir == 8 && r.dir == 0 && t.dir == 4 && b.dir == 12 && c.dir == 6 && c2.dir == 13);
    SwimPin rb = Settle(left + EdgeUnits(100), top - 60);
    for (uint64_t t4 = 3100; t4 <= 3200; t4 += 100)
        rb.Update(cx, top - 60, kWaterSwim, t4);
    CHECK(rb.gz > top && rb.gz < rb.tgz && near(rb.ArrowZ(), rb.gz));
    const SwimPin end = Settle(left - 60, top + 20);
    CHECK(end.side == kEdgeLeft && near(end.tgz, top + a) && near(end.taz, top + a));
    CHECK(near(fr.z0, kZoomZ0 + kZoomH / 2 + (kCardTopPx - kMapMidPx + 6) / kHomePpu) &&
          CardFrame(0).z0 < fr.z0);
    SwimPin dy;
    for (uint64_t t3 = 1000; t3 <= 2000; t3 += 100)
        dy.Update(left + EdgeUnits(100), top - 30, kWaterSwim, t3, CardFrame(0));
    CHECK(!dy.edge);
    CHECK(near(l.gx, l.tgx) && near(l.gz, l.tgz));

    CHECK(Settle(left - 30, cz).far == 0 && Settle(left - 140, cz).far == 1 &&
          Settle(left - 400, cz).far == 2);
    CHECK(kEdgeArrowScale[0] == 1.0f && kEdgeArrowScale[1] < kEdgeArrowScale[0] &&
          kEdgeArrowScale[2] < kEdgeArrowScale[1] && 35.0f * kEdgeArrowScale[2] >= 30.0f);
    CHECK(kEdgeGlowScale[1] < kEdgeGlowScale[0] && kEdgeGlowScale[2] < kEdgeGlowScale[1] &&
          kEdgeGlowScale[2] >= 0.6f);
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

    const auto hs = PlayerHomeSpot(left - 60, top - 60, CardFrame(1)),
               on = PlayerHomeSpot(left + EdgeUnits(100), top + 10, CardFrame(1));
    CHECK(near(hs[0], left + kPinPlayer.half / kHomePpu) &&
          near(hs[1], top + kPinPlayer.up / kHomePpu));
    CHECK(near(on[0], left + EdgeUnits(100)) && near(on[1], top + kPinPlayer.up / kHomePpu));

    const double open_x = left + EdgeUnits(100), up = kPinPlayer.up / kHomePpu;
    const auto band = PlayerHomeSpot(open_x, top + 2 * up, CardFrame(1));
    CHECK(near(band[1], top + 2 * up));
    const auto under = PlayerHomeSpot(cx, plate - 30, CardFrame(1));
    CHECK(near(under[1], plate + up));
    SwimPin past_rib;
    for (uint64_t t5 = 1000; t5 <= 2000; t5 += 100)
        past_rib.Update(cx, plate - 20, kWaterSwim, t5, CardFrame(1));
    CHECK(past_rib.edge && past_rib.ribbon);
    CHECK(near(CardFrame(1).z1, HomeZ(952, -6)) && near(CardFrame(2).z1, HomeZ(880, -42)) &&
          near(CardFrame(3).z1, HomeZ(808, -78)) && near(CardFrame(0).z1, HomeZ(1056, 47)));
    SwimPin two;
    for (uint64_t t6 = 1000; t6 <= 2000; t6 += 100)
        two.Update(cx, HomeZ(880, -42) + 20, kWaterSwim, t6, CardFrame(2));
    CHECK(two.edge && two.side == kEdgeBottom && near(two.taz, HomeZ(880, -42) - a));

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
