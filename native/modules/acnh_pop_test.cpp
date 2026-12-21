#include "acnh_pop.h"

#include <cstdio>

using namespace acnh::pop;
static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__);                             \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

static int Get(const Panels& p, uint64_t now, const char* key, int none) {
    for (const auto& [k, v] : p.Values(now))
        if (k == key)
            return static_cast<int>(v);
    return none;
}

int main() {
    const int ts[] = {0, 33, 67, 100, 133, 167, 200, 267};
    const int open[] = {950, 964, 978, 992, 1006, 1020, 1013, 1000};
    const int close[] = {1000, 1000, 1000, 1007, 1013, 1020, 1027, 1040};
    for (int i = 0; i < 8; ++i) {
        std::printf("t=%3d ms open %d close %d\n", ts[i], Open(ts[i]), Close(ts[i]));
        CHECK(Open(ts[i]) == open[i]);
        CHECK(Close(ts[i]) == close[i]);
    }
    for (int t = 0; t < 400; ++t) {
        CHECK(Open(t) >= 950 && Open(t) <= 1020);
        CHECK(Close(t) >= 1000 && Close(t) <= 1040);
    }
    Panels p;
    p.See("catch", false, 1000, false);
    CHECK(p.Values(1000).empty());
    p.See("catch", true, 2000, false);
    CHECK(Get(p, 2000, "op.catch", 0) == 950 && Get(p, 2000, "op.catch.d", 0) == -50);
    CHECK(Get(p, 2167, "op.catch", 0) == 1020 && Get(p, 2167, "op.catch.d", 0) == 20);
    CHECK(p.Values(2000 + acnh::motion::PopInCurveMs).empty());
    p.See("catch", true, 2100, false);
    CHECK(Get(p, 2167, "op.catch", 0) == 1020);
    p.See("catch", false, 3000, false);
    CHECK(Get(p, 3000, "op.catch", 0) == 1000 && Get(p, 3200, "op.catch", 0) == 1027);
    CHECK(Get(p, 3266, "op.catch", 0) >= 1039);
    CHECK(p.Values(3000 + acnh::motion::CloseCurveMs).empty());
    p.See("catch", true, 4000, true);
    CHECK(p.Values(4000).empty());
    Panels q;
    q.See("sold", true, 500, false);
    CHECK(q.Values(500).empty());
    q.Flip("f3", true, 700);
    CHECK(Get(q, 700, "op.f3", 0) == 950);
    q.Flip("f3", true, 750);
    CHECK(Get(q, 867, "op.f3", 0) == 1020);
    q.Flip("f3", false, 900);
    CHECK(Get(q, 1100, "op.f3", 0) >= 1027 && Get(q, 1100, "op.f3", 0) <= 1031);
    Panels r;
    r.See("c", false, 0, false);
    r.See("c", true, 10000, false);
    r.See("c", false, 10267, false);
    const int mid = Get(r, 10467, "op.c", 0);
    CHECK(mid == 1027);
    r.See("c", true, 10467, false);
    std::printf("reopen mid-close: %d before, %d at the reopen, %d at +167, %d at +266\n", mid,
                Get(r, 10467, "op.c", 0), Get(r, 10634, "op.c", 0), Get(r, 10733, "op.c", 0));
    CHECK(Get(r, 10467, "op.c", 0) == mid);
    for (uint64_t t = 10467; t < 10467 + acnh::motion::PopInCurveMs; ++t) {
        const int a = Get(r, t, "op.c", 0), b = Get(r, t + 1, "op.c", 1000);
        CHECK(a - b <= 3 && b - a <= 3);
        CHECK(a >= 950 && a <= 1040);
    }
    CHECK(r.Values(10467 + acnh::motion::PopInCurveMs).empty());
    r.See("c", false, 20000, false);
    r.See("c", true, 20100, false);
    const int mo = Get(r, 20100, "op.c", 0);
    CHECK(mo == 1007);
    const int before_close = Get(r, 20199, "op.c", 0);
    r.See("c", false, 20200, false);
    const int at_close = Get(r, 20200, "op.c", 0);
    std::printf("close mid-open: %d before, %d at the close\n", before_close, at_close);
    CHECK(at_close - before_close <= 2 && before_close - at_close <= 2);
    for (uint64_t t = 20200; t < 20200 + acnh::motion::CloseCurveMs; ++t) {
        const int a = Get(r, t, "op.c", 0), b = Get(r, t + 1, "op.c", 1040);
        CHECK(a - b <= 3 && b - a <= 3);
    }
    CHECK(acnh::motion::LandMs == 300 && acnh::motion::SettleCurveMs == 100 && acnh::motion::EnterMs == 768);
    const auto land = [](double t, const char* k, int none) {
        for (const auto& [n, v] : Land(t))
            if (n == k)
                return static_cast<int>(v);
        return none;
    };
    CHECK(Land(-1).empty() && Land(acnh::motion::EnterMs).empty() && land(300, "pg.rock", -1) == -1);
    CHECK(land(0, "pg.en.0", 0) == 950 && land(300, "pg.en.0", 0) == 950 && land(467, "pg.en.0", 0) == 1020 &&
          land(567, "pg.en.0", 0) == 1000);
    CHECK(land(367, "pg.en.1", 0) == 950 && land(534, "pg.en.1", 0) == 1020 && land(667, "pg.en.3", 0) == 1020);
    CHECK(land(767, "pg.en.3", 0) == 1000 && land(0, "pg.en.4", -1) == -1);
    for (int t = 0; t < acnh::motion::EnterMs; ++t)
        for (const char* k : {"pg.en.0", "pg.en.1", "pg.en.2", "pg.en.3"})
            CHECK(land(t, k, 0) >= 950 && land(t, k, 0) <= 1020);
    CHECK(land(300, "pg.pop", 0) == 950 && land(467, "pg.pop", 0) == 1020 && land(567, "pg.pop", 0) == 1000);
    CHECK(acnh::motion::Settle(1, 0) == 0 && acnh::motion::Settle(1, 33.4) == 2 && acnh::motion::Settle(-1, 33.4) == -2 && acnh::motion::Settle(1, 67) == 1 &&
          acnh::motion::Settle(1, 100) == 0 && acnh::motion::Settle(-1, 1000) == 0);
    for (int t = -50; t < 200; ++t)
        CHECK(acnh::motion::Settle(1, t) >= 0 && acnh::motion::Settle(1, t) <= 2);
    {
        const int len = acnh::motion::CloseCurveMs;
        CHECK(CloseHoldMs == 67);
        CHECK(!Gates(true, 0, len).shown && Gates(true, 0, len).gate);
        CHECK(Gates(true, 34, len).shown && Gates(true, 34, len).gate);
        CHECK(!Gates(false, 0, len).shown && Gates(false, 0, len).gate);
        CHECK(Gates(false, 0, 0).shown && Gates(false, 0, 0).gate);
        CHECK(Gates(false, 0, 66).shown && Gates(false, 0, 66).gate);
        CHECK(Gates(false, 0, 68).shown && !Gates(false, 0, 68).gate);
        CHECK(Gates(false, 0, len - 1).shown && !Gates(false, 0, len - 1).gate);
        CHECK(!Gates(false, 0, len).shown && Gates(false, 0, len).gate);
        bool gate = true;
        int flips = 0;
        for (int t = 0; t < 600; ++t) {
            const SnapFade g = t < 200 ? Gates(true, t, len) : Gates(false, 0, t - 200);
            flips += g.gate != gate;
            CHECK(g.gate || g.shown);
            gate = g.gate;
        }
        std::printf("sheet gate flips over an open and a close: %d (the close only: down, then up once gone)\n", flips);
        CHECK(flips == 2);
    }
    {
        const int64_t day = 20261221, t0 = 5 * 3600000;
        CHECK(Stamp(day, t0) == day * StampDay + t0 && Stamp(0, t0) == 0 && Unstamp(0, t0) == 0);
        const int64_t off = Unstamp(day, t0);
        CHECK(off < 0);
        CHECK((off - (StampDay - 1)) / StampDay != day);
        CHECK(off == -(day * StampDay + t0));
    }
    {
        const int64_t g = acnh::motion::GrowMs;
        CHECK(UnderGrow(true, -10000, 0) && !UnderGrow(false, -10000, 0));
        CHECK(UnderGrow(false, 1000, 1000) && UnderGrow(false, 1000, 1000 + g - 1) && !UnderGrow(false, 1000, 1000 + g));
        CHECK(UnderGrow(true, 1000, 1000 + g));
        const int s = acnh::motion::SectionMs;
        CHECK(Under(false, 1000, 1000 + s - 1, s) && !Under(false, 1000, 1000 + s, s) && Under(true, 1000, 5000, s));
    }
    std::printf("%s (%d)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
