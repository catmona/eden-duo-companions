#include "acnh_live_hold.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace acnh::hold;
static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__);                             \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

namespace {
constexpr uint64_t Dt = 16;
struct V {
    char label[9] = {};
    float x = 0, z = 0;
};
V Vil(const char* l, float x, float z) {
    V v;
    std::strncpy(v.label, l, 8);
    v.x = x, v.z = z;
    return v;
}
const V* Find(const std::vector<V>& last, const char* l) {
    for (const V& v : last)
        if (std::string_view{v.label} == l)
            return &v;
    return nullptr;
}

void ActorGap() {
    std::vector<V> last;
    Seen seen;
    uint64_t t = 1000;
    for (int i = 0; i < 30; ++i, t += Dt)
        KeepLive(last, seen, {Vil("cat01", 400, 300), Vil("dog02", 600, 500)}, true, t);
    KeepLive(last, seen, {Vil("dog02", 600, 500)}, true, t);
    const V* c = Find(last, "cat01");
    CHECK(c != nullptr);
    CHECK(c && c->x == 400 && c->z == 300);
    t += Dt;
    for (int i = 0; i < 3; ++i, t += Dt)
        KeepLive(last, seen, {Vil("cat01", 401, 300), Vil("dog02", 600, 500)}, true, t);
    CHECK(Find(last, "cat01") && Find(last, "cat01")->x == 401);
    for (int i = 0; i < 60; ++i, t += Dt)
        KeepLive(last, seen, {Vil("dog02", 600, 500)}, true, t);
    CHECK(Find(last, "cat01") == nullptr);
    CHECK(Find(last, "dog02") != nullptr);
    CHECK(seen.size() == last.size());
    for (int i = 0; i < 60; ++i, t += Dt)
        KeepLive(last, seen, {}, false, t);
    CHECK(Find(last, "dog02") != nullptr);
    KeepLive(last, seen, {Vil("cat01", 900, 900)}, true, t);
    CHECK(Find(last, "cat01") && Find(last, "cat01")->x == 900);
    CHECK(Find(last, "dog02") == nullptr);
}

void ActorWalksAway() {
    std::vector<V> last;
    Seen seen;
    uint64_t t = 5000;
    float x = 300;
    for (int i = 0; i < 120; ++i, t += Dt, x += 1.5f) {
        KeepLive(last, seen, {Vil("cat01", x, 300)}, true, t);
        CHECK(Find(last, "cat01") && Find(last, "cat01")->x == x);
    }
}

void ClockGap() {
    struct Clock {
        int h = 0, mi = 0;
    };
    Last<Clock> c;
    uint64_t t = 1000;
    int flips = 0;
    bool was = true;
    for (int i = 0; i < 600; ++i, t += Dt) {
        const bool read = i % 97 != 50;
        const bool ok = c.Step(read, {21, 7}, t, ClockGapMs);
        flips += ok != was;
        was = ok;
        CHECK(!ok || (c.value.h == 21 && c.value.mi == 7));
    }
    CHECK(flips == 0);
    for (int i = 0; i < 200; ++i, t += Dt)
        was = c.Step(false, {}, t, ClockGapMs);
    CHECK(!was);
    Last<Clock> never;
    CHECK(!never.Step(false, {}, 1, ClockGapMs));
}

void ToolTornOnSwap() {
    Last<uint16_t> tool;
    uint64_t t = 1000;
    std::vector<int> shown;
    const auto step = [&](bool ok, uint16_t id) {
        shown.push_back(tool.Step(ok, id, t, ToolGapMs) ? tool.value : 0);
        t += Dt;
    };
    for (int i = 0; i < 10; ++i)
        step(true, 0x0d7f);
    step(false, 0);
    for (int i = 0; i < 10; ++i)
        step(true, 0x0d82);
    for (size_t i = 1; i < shown.size(); ++i)
        CHECK(shown[i] != 0);
    CHECK(shown.back() == 0x0d82);
    for (int i = 0; i < 60; ++i)
        step(false, 0);
    CHECK(shown.back() == 0);
}

void PhoneCursorTorn() {
    struct Grid {
        bool ok = false;
        int cursor = -1;
    };
    Last<Grid> grid;
    uint64_t t = 1000;
    std::vector<int> sel;
    const auto step = [&](bool whole, int cursor) {
        Grid g;
        if (whole)
            g = {true, cursor};
        else if (grid.Step(false, {}, t, PhoneGapMs))
            g = grid.value;
        if (whole)
            grid.Step(true, g, t, PhoneGapMs);
        sel.push_back(g.ok ? g.cursor : -1);
        t += Dt;
    };
    for (int i = 0; i < 10; ++i)
        step(true, 4);
    step(false, 0);
    for (int i = 0; i < 10; ++i)
        step(true, 5);
    for (const int c : sel)
        CHECK(c >= 0);
    CHECK(sel.back() == 5);
    for (int i = 0; i < 60; ++i)
        step(false, 0);
    CHECK(sel.back() == -1);
}

void SourceLost() {
    Last<uint16_t> tool;
    uint64_t t = 1000;
    CHECK(Held(tool, true, true, uint16_t{0x0d7f}, t, ToolGapMs));
    t += Dt;
    CHECK(!Held(tool, false, false, uint16_t{0}, t, ToolGapMs));
    t += Dt;
    CHECK(!Held(tool, true, false, uint16_t{0}, t, ToolGapMs));
    CHECK(Held(tool, true, true, uint16_t{0x0d82}, t, ToolGapMs));
    t += Dt;
    CHECK(Held(tool, true, false, uint16_t{0}, t, ToolGapMs) && tool.value == 0x0d82);
}

void LabRowGhost() {
    std::vector<V> last;
    Seen seen;
    uint64_t t = 1000;
    for (int i = 0; i < 30; ++i, t += Dt)
        KeepLive(last, seen, {Vil("cat01", 400, 300)}, true, t);
    last.clear();
    Trim(last, seen);
    t += Dt;
    KeepLive(last, seen, {Vil("dog02", 600, 500)}, false, t);
    t += Dt;
    KeepLive(last, seen, {Vil("dog02", 600, 500)}, true, t);
    CHECK(Find(last, "cat01") == nullptr);
    CHECK(seen.size() == 1);
}

void ReadOrder() {
    std::vector<V> last;
    Seen seen;
    uint64_t t = 1000;
    KeepLive(last, seen, {Vil("cat01", 1, 1), Vil("dog02", 2, 2), Vil("eel03", 3, 3)}, true, t);
    t += Dt;
    KeepLive(last, seen, {Vil("eel03", 3, 3), Vil("dog02", 2, 2)}, true, t);
    std::string order;
    for (const V& v : last)
        order += std::string{v.label} + " ";
    CHECK(order == "eel03 dog02 cat01 ");
    t += Dt;
    KeepLive(last, seen, {Vil("eel03", 3, 3), Vil("dog02", 2, 2), Vil("cat01", 1, 1)}, true, t);
    order.clear();
    for (const V& v : last)
        order += std::string{v.label} + " ";
    CHECK(order == "eel03 dog02 cat01 ");
}
} // namespace

int main() {
    ActorGap();
    ActorWalksAway();
    ClockGap();
    ToolTornOnSwap();
    PhoneCursorTorn();
    SourceLost();
    LabRowGhost();
    ReadOrder();
    if (!fails)
        std::printf("acnh_live_hold_test ok\n");
    return fails ? 1 : 0;
}
