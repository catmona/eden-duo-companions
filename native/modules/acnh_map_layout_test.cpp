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
constexpr double Walk = 2.0;
constexpr double Slack = 8.0;

constexpr float Gap = static_cast<float>(84 / Ppw);
constexpr float Most = static_cast<float>(kPinBadge.half / Ppw);
constexpr double Nudge = Most + 0.01;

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
            NudgeApart(b, Most);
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
        std::vector<Badge> b{{"eel", 300.f, 950.f, 1}};
        for (Badge& x : b) {
            const auto at = PinOnMap(x.x, x.z, kPinBadge);
            x.x = static_cast<float>(at[0]), x.z = static_cast<float>(at[1]);
        }
        const auto want = PinOnMap(300, 950, kPinBadge);
        NudgeApart(b, Most);
        CHECK(std::abs(b[0].x - want[0]) * kZoomPpu <= 2 &&
              std::abs(b[0].z - want[1]) * kZoomPpu <= 2);
    }
    {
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
            NudgeApart(b, Most);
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
        std::vector<Badge> b;
        std::vector<float> raw;
        for (int i = 0; i < 30; ++i) {
            b.clear();
            for (int k = 0; k < 10; ++k)
                b.push_back(
                    {std::string("st") + static_cast<char>('a' + k), 560.f + k * 20.f, 700.f, 1});
            NudgeApart(b, Most);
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
        const std::array<double, 2> kid = PinOnMap(610, 600, kPinBadge);
        double worst = 0;
        const size_t steps = Line(430, 600, 790, 600).size();
        for (size_t i = 0; i < steps; ++i) {
            std::vector<Badge> b{{"kid", static_cast<float>(kid[0]), static_cast<float>(kid[1]), 1}};
            NudgeApart(b, Most);
            worst = std::max(worst, Moved({b[0].x, b[0].z}, kid));
        }
        std::printf("approach: the badge stood up to %.1f world units off its villager (bound %.1f)\n",
                    worst, Nudge);
        CHECK(worst <= Nudge);
    }
    {
        double worst = 0;
        int jumps = 0;
        std::map<std::string, std::array<double, 2>> last, raw_last;
        const auto path = Line(560, 660, 800, 668);
        for (size_t i = 0; i < path.size(); ++i) {
            std::vector<Badge> b{{"lop", 680.f, 664.f, 1},
                                 {"moe", static_cast<float>(path[i][0]), static_cast<float>(path[i][1]), 1}};
            std::map<std::string, std::array<double, 2>> raw;
            for (const Badge& x : b)
                raw[x.label] = {x.x, x.z};
            NudgeApart(b, Most);
            for (const Badge& x : b) {
                worst = std::max(worst, Moved({x.x, x.z}, raw[x.label]));
                if (i)
                    jumps += Moved({x.x, x.z}, last[x.label]) > 1.5 * Moved(raw[x.label], raw_last[x.label]) + Slack;
                last[x.label] = {x.x, x.z};
            }
            raw_last = raw;
        }
        std::printf("pass by: a badge stood up to %.1f world units off its villager (bound %.1f), %d jumps\n",
                    worst, Nudge, jumps);
        CHECK(worst <= Nudge);
        CHECK(jumps == 0);
    }
    {
        const SelView mid = ResSelView(700, 640, 1);
        CHECK(std::abs(mid.PxX(700) - 395.5) < 0.5 && std::abs(mid.PxY(640) - 533) < 0.5 && std::abs(mid.ppw - 747.0 / 664) < 1e-6);
        const SelView left = ResSelView(329.9, 802, 1);
        CHECK(std::abs(left.PxX(329.9) - 325.6) < 0.5);
        for (const int ev : {0, 1, 2, 3}) {
            const double top = kMapTopPx + HomeMapDy(ev), l = kMapX0Px + 18, r = kMapX0Px + kMapWPx - 18;
            const double t = top + 18, b = std::min(top + kMapHPx, BarTopPx(ev)) - 18;
            for (const double pw : {200.0, 316.0})
                for (const double x : {30.0, 200.0, 395.0, 760.0})
                    for (const double y : {top + 40, top + 400, b - 20, b + 10}) {
                        const auto at = PlateSpotPx(x, y, y - 100, pw, ev);
                        const double pt = at[1] - kPlateHPx / 2, pb = pt + kPlateHPx + kPlateShadowPx;
                        CHECK(at[0] - pw / 2 >= l - 1e-9 && at[0] + pw / 2 <= r + 1e-9 && pt >= t - 1e-9 && pb <= b + 1e-9);
                        if (y + kPlateGapPx >= t && y + kPlateGapPx + kPlateHPx + kPlateShadowPx <= b)
                            CHECK(std::abs(pt - (y + kPlateGapPx)) < 1e-9);
                        if (y + kPlateGapPx + kPlateHPx + kPlateShadowPx > b && y - 100 - kPlateGapPx - kPlateHPx - kPlateShadowPx >= t)
                            CHECK(std::abs(pb - (y - 100 - kPlateGapPx)) < 1e-9);
                        if (x - pw / 2 >= l && x + pw / 2 <= r)
                            CHECK(at[0] == x);
                    }
        }
    }
    {
        const std::vector<std::array<double, 5>> low{{300, 505, 340, 560, 3}}, deep{{300, 505, 340, 700, 3}};
        const auto a = PlateSpotPx(395, 500, 400, 200, 1, low, true);
        CHECK(a[0] == 395 && a[1] == 566 + kPlateHPx / 2);
        const auto b = PlateSpotPx(395, 500, 400, 200, 1, low, false);
        CHECK(b[0] == 447 && b[1] == 506 + kPlateHPx / 2);
        const auto c = PlateSpotPx(395, 500, 400, 200, 1, deep, true);
        CHECK(c[0] == 447 && c[1] == 506 + kPlateHPx / 2);
        const auto d = PlateSpotPx(395, 500, 400, 200, 1, {}, true);
        CHECK(d[0] == 395 && d[1] == 506 + kPlateHPx / 2);
    }
    std::printf(fails ? "acnh_map_layout_test FAIL %d\n" : "acnh_map_layout_test PASS\n", fails);
    return fails ? 1 : 0;
}
