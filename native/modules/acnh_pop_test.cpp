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
    CHECK(Get(q, 1100, "op.f3", 0) == 1027);
    std::printf("%s (%d)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
