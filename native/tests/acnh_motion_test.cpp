// SPDX-License-Identifier: GPL-3.0-or-later
// The game's motion curves (acnh_motion.h) at their bflan frames.
// Build: clang++ -std=c++20 -I native/modules native/tests/acnh_motion_test.cpp

#include <cstdio>

#include "acnh_motion.h"
#include "acnh_press.h"

using namespace acnh::motion;

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

static double F(int frame) {
    return frame * FrameMs;
}

template <std::size_t N>
static void Row(const char* name, const Key (&k)[N]) {
    std::printf("%-10s", name);
    for (int t : {0, 33, 67, 100, 133, 167, 200, 233, 267, 300})
        std::printf(" %4d", Curve(k, t));
    std::printf("\n");
}

int main() {
    // press: 1, 0.9, 0.962, 1 over 4 frames, never above 1
    CHECK(Curve(PressCurve, F(0)) == 1000);
    CHECK(Curve(PressCurve, F(1)) == 900);
    CHECK(Curve(PressCurve, F(2)) == 962);
    CHECK(Curve(PressCurve, F(3)) == 1000);
    CHECK(Curve(PressCurve, F(1) / 2) == 950);
    for (int t = 0; t <= 400; ++t)
        CHECK(Curve(PressCurve, t) >= 900 && Curve(PressCurve, t) <= 1000);
    CHECK(PressCurveMs == 100);
    CHECK(acnh::press::DownMs == 133);
    CHECK(acnh::press::Dip(0) == 1000 && acnh::press::Dip(33) == Curve(PressCurve, 33) &&
          acnh::press::Dip(67) == Curve(PressCurve, 67) && acnh::press::Dip(100) == 1000);

    // the press ring: grows to 1.2 by frame 2, fades out by frame 8
    CHECK(Curve(RingScaleCurve, F(0)) == 1000 && Curve(RingScaleCurve, F(2)) == 1200 &&
          Curve(RingScaleCurve, F(8)) == 1200);
    CHECK(Curve(RingAlphaCurve, F(0)) == 400 && Curve(RingAlphaCurve, F(2)) == 400 &&
          Curve(RingAlphaCurve, F(5)) == 200 && Curve(RingAlphaCurve, F(8)) == 0);
    for (int t = 0; t <= 400; ++t)
        CHECK(Curve(PressCurve, t) == 1000 || Curve(RingAlphaCurve, t) <= RingMaxAlpha);
    CHECK(RingCurveMs == 267);

    // pop in: 0.95 -> 1.02 at frame 5 -> 1 at frame 8; alpha snaps on at frame 1
    CHECK(Curve(PopInCurve, F(0)) == 950);
    CHECK(Curve(PopInCurve, F(5)) == 1020);
    CHECK(Curve(PopInCurve, F(8)) == 1000);
    CHECK(Curve(PopInCurve, -50) == 950 && Curve(PopInCurve, 5000) == 1000);
    int top = 0;
    for (int t = 0; t <= 300; ++t)
        top = std::max(top, Curve(PopInCurve, t));
    CHECK(top == 1020);
    CHECK(Curve(PopInAlphaCurve, F(0)) == 0 && Curve(PopInAlphaCurve, F(1)) == 1000 &&
          Curve(PopInAlphaCurve, F(4)) == 1000);
    CHECK(PopInCurveMs == 267);

    // close: holds 2 frames, then fades while growing to 1.04 by frame 8 (no shrink)
    CHECK(Curve(CloseCurve, F(0)) == 1000 && Curve(CloseCurve, F(2)) == 1000);
    CHECK(Curve(CloseCurve, F(5)) == 1020 && Curve(CloseCurve, F(8)) == 1040);
    CHECK(Curve(CloseAlphaCurve, F(1)) == 1000 && Curve(CloseAlphaCurve, F(2)) == 1000 &&
          Curve(CloseAlphaCurve, F(5)) == 500 && Curve(CloseAlphaCurve, F(8)) == 0);
    for (int t = 0; t <= 300; ++t)
        CHECK(Curve(CloseCurve, t) >= 1000 && Curve(CloseCurve, t) <= 1040);
    CHECK(CloseCurveMs == 267);

    // mark pop: 0.5 -> 1.3 (frame 3) -> 0.9 (frame 6) -> 1 (frame 8)
    CHECK(Curve(MarkPopCurve, F(0)) == 500);
    CHECK(Curve(MarkPopCurve, F(3)) == 1300);
    CHECK(Curve(MarkPopCurve, F(6)) == 900);
    CHECK(Curve(MarkPopCurve, F(8)) == 1000);
    int hi = 0, lo = 2000;
    for (int t = 100; t <= 300; ++t) {
        hi = std::max(hi, Curve(MarkPopCurve, t));
        lo = std::min(lo, Curve(MarkPopCurve, t));
    }
    CHECK(hi == 1300 && lo == 900);
    CHECK(Curve(MarkPopAlphaCurve, F(0)) == 0 && Curve(MarkPopAlphaCurve, F(1)) == 1000);
    CHECK(MarkPopCurveMs == 267);

    // a tap's published values (acnh_publish.cpp: press_key, press_key + ".r", press_key + ".a")
    CHECK(acnh::press::RingScale(0) == 1000 && acnh::press::RingScale(67) == 1200 &&
          acnh::press::RingScale(200) == 1200);
    CHECK(acnh::press::RingAlpha(0) == 3 && acnh::press::RingAlpha(67) == 3 &&
          acnh::press::RingAlpha(167) == 2 && acnh::press::RingAlpha(267) == 0);
    for (uint64_t t = 0; t < 140; ++t)
        CHECK(acnh::press::RingAlpha(t) * 1000 <= RingMaxAlpha * acnh::press::RingSteps);
    std::printf("tap ms     dip  ring alpha(of %d)\n", acnh::press::RingSteps);
    for (uint64_t t : {0, 33, 67, 100, 133, 167, 200, 233, 267})
        std::printf("%4d     %4d  %4d  %d\n", static_cast<int>(t), acnh::press::Dip(t),
                    acnh::press::RingScale(t), acnh::press::RingAlpha(t));

    std::printf("ms        %4d %4d %4d %4d %4d %4d %4d %4d %4d %4d\n", 0, 33, 67, 100, 133, 167,
                200, 233, 267, 300);
    Row("press", PressCurve);
    Row("ring", RingScaleCurve);
    Row("ring.a", RingAlphaCurve);
    Row("popin", PopInCurve);
    Row("popin.a", PopInAlphaCurve);
    Row("close", CloseCurve);
    Row("close.a", CloseAlphaCurve);
    Row("mark", MarkPopCurve);
    Row("mark.a", MarkPopAlphaCurve);
    if (fails)
        return 1;
    std::printf("acnh_motion_test ok\n");
    return 0;
}
