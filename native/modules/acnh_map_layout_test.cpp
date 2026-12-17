#include "acnh_map_layout.h"

#include <cstdio>
#include <string>

using namespace acnh;
static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__);                             \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

namespace {
struct Badge {
    std::string label;
    float x, z;
    int cat;
};
constexpr double Ppw = kZoomPpu;
constexpr uint64_t Dt = 33;
constexpr double Walk = 2.0;
constexpr double Slack = 8.0;
const std::vector<std::array<float, 4>> Icons{
    {600.f, 500.f, 26.25f, 22.5f}, {800.f, 500.f, 40.f, 40.f}, {680.f, 640.f, 26.25f, 22.5f}};

MapRow Row() {
    MapRow r;
    r.fixed_gap = static_cast<float>(56 / Ppw);
    r.icons = Icons;
    r.icon_gap = static_cast<float>(29 / Ppw);
    r.icon_up = static_cast<float>(34 / Ppw);
    return r;
}
constexpr float Gap = static_cast<float>(84 / Ppw);

double Moved(const std::array<double, 2>& a, const std::array<double, 2>& b) {
    return std::hypot(a[0] - b[0], a[1] - b[1]);
}

int PinWalk(std::vector<std::array<double, 2>> path, double& worst, int& off) {
    std::array<double, 2> last{}, raw_last{};
    int bad = 0;
    for (size_t i = 0; i < path.size(); ++i) {
        const auto at = PlayerPinSpot(path[i][0], path[i][1]);
        const auto spot = PinOnMap(path[i][0], path[i][1], kPinPlayer);
        off += std::abs(at[0] - spot[0]) * kZoomPpu > 2 || std::abs(at[1] - spot[1]) * kZoomPpu > 2;
        if (i) {
            const double allowed = 1.5 * Moved(path[i], raw_last) + Slack;
            worst = std::max(worst, Moved(at, last) - allowed);
            bad += Moved(at, last) > allowed;
        }
        last = at, raw_last = path[i];
    }
    return bad;
}

std::vector<std::array<double, 2>> Line(double x0, double z0, double x1, double z1) {
    std::vector<std::array<double, 2>> p;
    const int n = static_cast<int>(std::hypot(x1 - x0, z1 - z0) / Walk);
    for (int i = 0; i <= n; ++i)
        p.push_back({x0 + (x1 - x0) * i / n, z0 + (z1 - z0) * i / n});
    return p;
}
} // namespace

int main() {
    {
        double worst = 0;
        int off = 0;
        int bad = PinWalk(Line(450, 520, 950, 520), worst, off);
        bad += PinWalk(Line(610, 380, 610, 700), worst, off);
        bad += PinWalk(Line(520, 600, 880, 440), worst, off);
        bad += PinWalk(Line(700, 470, 500, 470), worst, off);
        auto around = Line(540, 560, 660, 560);
        for (const auto& q : Line(660, 560, 660, 430))
            around.push_back(q);
        for (const auto& q : Line(660, 430, 540, 430))
            around.push_back(q);
        for (const auto& q : Line(540, 430, 540, 560))
            around.push_back(q);
        bad += PinWalk(around, worst, off);
        std::printf("pin (decision: the pin is PinOnMap of the true spot): %d jumps over the "
                    "bound, worst %.1f world units over, %d samples off its spot\n",
                    bad, worst, off);
        CHECK(bad == 0);
        CHECK(off == 0);
    }
    {
        const auto at = PlayerPinSpot(300, 900);
        const auto want = PinOnMap(300, 900, kPinPlayer);
        CHECK(std::abs(at[0] - want[0]) * kZoomPpu <= 2 &&
              std::abs(at[1] - want[1]) * kZoomPpu <= 2);
        const auto first = PlayerPinSpot(612, 530);
        int moved = 0;
        for (int i = 1; i < 90; ++i)
            moved += PlayerPinSpot(612, 530) != first;
        CHECK(moved == 0);
        const auto spot0 = PinOnMap(612, 530, kPinPlayer);
        CHECK(std::abs(first[0] - spot0[0]) * kZoomPpu <= 2 &&
              std::abs(first[1] - spot0[1]) * kZoomPpu <= 2);
        std::array<double, 2> far{};
        for (int i = 0; i < 60; ++i)
            far = PlayerPinSpot(300 + i * Walk, 900);
        const auto spot = PinOnMap(300 + 59 * Walk, 900, kPinPlayer);
        CHECK(std::abs(far[0] - spot[0]) * kZoomPpu <= 2 &&
              std::abs(far[1] - spot[1]) * kZoomPpu <= 2);
    }
    {
        MapRow r = Row();
        std::map<std::string, std::array<double, 2>> last, raw_last, still;
        std::map<std::string, std::vector<int>> rows;
        int bad = 0;
        double worst = 0;
        const int n = 260;
        for (int i = 0; i <= n + 45; ++i) {
            const int k = std::min(i, n);
            std::vector<Badge> b{{"ant", static_cast<float>(420 + k * Walk), 560.f, 1},
                                 {"bea", static_cast<float>(940 - k * Walk), 566.f, 1},
                                 {"cub", 700.f, 572.f, 1},
                                 {"dee", static_cast<float>(660 + k * 0.5 * Walk),
                                  static_cast<float>(700 - k * 0.5 * Walk), 1}};
            std::map<std::string, std::array<double, 2>> raw;
            for (const Badge& x : b)
                raw[x.label] = {x.x, x.z};
            SideBySide(r, b, Gap, 1000 + i * Dt);
            for (const Badge& x : b) {
                const std::array<double, 2> at{x.x, x.z};
                if (i) {
                    const double allowed = 1.5 * Moved(raw[x.label], raw_last[x.label]) + Slack;
                    worst = std::max(worst, Moved(at, last[x.label]) - allowed);
                    bad += Moved(at, last[x.label]) > allowed;
                }
                rows[x.label].push_back(
                    static_cast<int>(std::lround((x.z - raw[x.label][1]) / Gap)));
                last[x.label] = at;
            }
            raw_last = raw;
            if (i == n + 30)
                for (const Badge& x : b)
                    still[x.label] = {x.x, x.z};
            if (i == n + 45)
                for (const Badge& x : b)
                    CHECK(still[x.label] == (std::array<double, 2>{x.x, x.z}));
        }
        int flips = 0;
        for (const auto& [l, v] : rows)
            for (size_t i = 1; i < v.size(); ++i)
                flips += v[i] != v[i - 1];
        std::printf(
            "badges: %d jumps over the bound, worst %.1f world units over, %d row changes\n", bad,
            worst, flips);
        CHECK(bad == 0);
        CHECK(flips <= 2);
    }
    {
        MapRow r = Row();
        std::vector<Badge> b{{"eel", 300.f, 950.f, 1}};
        for (Badge& x : b) {
            const auto at = PinOnMap(x.x, x.z, kPinBadge);
            x.x = static_cast<float>(at[0]), x.z = static_cast<float>(at[1]);
        }
        const auto want = PinOnMap(300, 950, kPinBadge);
        SideBySide(r, b, Gap, 1000);
        CHECK(std::abs(b[0].x - want[0]) * kZoomPpu <= 2 &&
              std::abs(b[0].z - want[1]) * kZoomPpu <= 2);
    }
    {
        MapRow r = Row();
        r.icons.clear();
        std::map<std::string, std::array<double, 2>> last, raw_last;
        std::map<std::string, std::vector<int>> rows;
        int bad = 0;
        for (int i = 0; i <= 120; ++i) {
            std::vector<Badge> b;
            for (int k = 0; k < 10; ++k)
                b.push_back({std::string(1, static_cast<char>('a' + k)),
                             static_cast<float>(260 + k * 95 + (k % 2 ? 1 : -1) * i * 0.5 * Walk),
                             static_cast<float>(800 + (k % 3) * 6), 1});
            std::map<std::string, std::array<double, 2>> raw;
            for (const Badge& x : b)
                raw[x.label] = {x.x, x.z};
            SideBySide(r, b, Gap, 1000 + i * Dt);
            for (const Badge& x : b) {
                if (i)
                    bad += Moved({x.x, x.z}, last[x.label]) >
                           1.5 * Moved(raw[x.label], raw_last[x.label]) + Slack;
                rows[x.label].push_back(
                    static_cast<int>(std::lround((x.z - raw[x.label][1]) / Gap)));
                last[x.label] = {x.x, x.z};
            }
            raw_last = raw;
        }
        int flips = 0;
        for (const auto& [l, v] : rows)
            for (size_t i = 1; i < v.size(); ++i)
                flips += v[i] != v[i - 1];
        std::printf("crowd: %d jumps over the bound, %d row changes\n", bad, flips);
        CHECK(bad == 0);
        CHECK(flips <= 10);
    }
    {
        const auto sp = PickSpot({{500.f, 890.f}}, 200.f, 1240.f, 600.f, 1200.f, 600.f, 2.f * Gap);
        std::printf("pick: x %.1f ok %d\n", sp.x, sp.ok);
        CHECK(sp.ok && sp.x == 500.f);
    }
    {
        MapRow r = Row();
        r.icons.clear();
        for (int k = 0; k < 16; ++k)
            r.fixed.emplace_back(120.f + k * 80.f, 800.f);
        std::vector<Badge> b;
        for (int i = 0; i < 40; ++i) {
            if (i == 10)
                r.fixed.resize(12);
            b = {{"fox", 500.f, 800.f, 1}};
            SideBySide(r, b, Gap, 1000 + i * Dt);
        }
        std::printf("row: fox at %.1f %.1f\n", b[0].x, b[0].z);
        CHECK(std::abs(b[0].z - (800.f - Gap)) < 0.5f);
    }
    {
        MapRow r = Row();
        r.icons.clear();
        uint64_t now = 1000;
        std::vector<Badge> b;
        for (int i = 0; i <= 10; ++i, now += Dt) {
            b = {{"gnu", 300.f, 950.f, 1}};
            SideBySide(r, b, Gap, now);
        }
        const float was = b[0].x;
        b = {{"hen", 300.f, 950.f, 1}};
        SideBySide(r, b, Gap, now);
        now += Dt;
        b = {{"gnu", 300.f, 950.f, 1}, {"hen", 300.f, 950.f, 1}};
        SideBySide(r, b, Gap, now);
        std::printf("back: gnu moved %.1f\n", std::abs(b[0].x - was));
        CHECK(std::abs(b[0].x - was) <= kMarkerGlide * 2 * Dt / 1000.f + 1.f);
    }
    {
        MapRow r = Row();
        r.icons.clear();
        std::vector<Badge> b;
        std::vector<float> raw;
        for (int i = 0; i < 30; ++i) {
            b.clear();
            for (int k = 0; k < 10; ++k)
                b.push_back(
                    {std::string("st") + static_cast<char>('a' + k), 560.f + k * 20.f, 700.f, 1});
            SideBySide(r, b, Gap, 1000 + i * Dt);
        }
        int far = 0;
        for (size_t k = 0; k < b.size(); ++k)
            far += std::abs(b[k].x - (560.f + k * 20.f)) >= 2 * Gap &&
                   std::abs(b[k].z - 700.f) < Gap / 2;
        std::printf("street: %d of 10 badges over two badges from their resident on its row\n",
                    far);
        CHECK(far == 0);
    }
    {
        MapRow r = Row();
        r.icons.clear();
        for (int row = -2; row <= 2; ++row)
            for (int k = 0; k < 18; ++k)
                r.fixed.emplace_back(120.f + k * 70.f, 700.f + row * Gap);
        std::vector<Badge> b;
        for (int i = 0; i < 30; ++i) {
            b = {{"ivy", 610.f, 700.f, 1}};
            SideBySide(r, b, Gap, 1000 + i * Dt);
        }
        std::printf("boxed in: ivy at %.1f %.1f\n", b[0].x, b[0].z);
        CHECK(std::abs(b[0].x - 610.f) < 0.5f && std::abs(b[0].z - 700.f) < 0.5f);
    }
    std::printf(fails ? "acnh_map_layout_test FAIL %d\n" : "acnh_map_layout_test PASS\n", fails);
    return fails ? 1 : 0;
}
