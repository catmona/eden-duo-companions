#include "acnh_event_card.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace acnh::evcard;
static int fails = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__);                             \
            ++fails;                                                                               \
        }                                                                                          \
    } while (0)

namespace {
struct Line {
    int icon = 0;
    std::string text;
    bool pair = false;
    int form = 0;
    std::string sub;
    int got = 0, all = 0;
};

void KeyFollowsProgress() {
    const std::vector<Line> one{{11, "Parts found", false, 2, {}, 1, 5}};
    const std::vector<Line> three{{11, "Parts found", false, 2, {}, 3, 5}};
    CHECK(LinesKey(one) != LinesKey(three));
    const std::vector<Line> mon{{0, "In 7 days", false, 1, "Thursday", 12, 24}};
    const std::vector<Line> tue{{0, "In 7 days", false, 1, "Tuesday", 12, 22}};
    CHECK(LinesKey(mon) != LinesKey(tue));
}

void KeyFollowsPanel() {
    CHECK(PanelKey(true) != PanelKey(false));
}

void TapNeverOpensMoment() {
    CHECK(!KeepsMoment(true));
    CHECK(KeepsMoment(false));
}

void FortuneRowsKeepHeight() {
    for (const int t : {3, 5, 6, 7})
        CHECK(RowHeight(t, true) == RowHeight(t, false));
    CHECK(RowHeight(1, true) == 96);
}

void WorldTalkKeepsRole() {
    CHECK(!VisitorRows(false, true, false));
    CHECK(VisitorRows(false, true, true));
    CHECK(VisitorRows(true, false, false));
}

void ClockTagMatchesDateTag() {
    CHECK(RowHeight(10, true) == RowHeight(8, true));
    CHECK(RowHeight(10, false) == RowHeight(8, false));
    CHECK(ClockTag(5, false).top == "AM" && ClockTag(5, false).big == "5");
    CHECK(ClockTag(12, false).top == "PM" && ClockTag(12, false).big == "12");
    CHECK(ClockTag(0, false).top == "AM" && ClockTag(0, false).big == "12");
    CHECK(ClockTag(18, false).top == "PM" && ClockTag(18, false).big == "6");
    CHECK(ClockTag(18, true).top == "Uhr" && ClockTag(18, true).big == "18");
}

void DotsStayOnPlate() {
    CHECK(DotsFit(8));
    CHECK(!DotsFit(9));
}
}

int main() {
    KeyFollowsProgress();
    KeyFollowsPanel();
    TapNeverOpensMoment();
    FortuneRowsKeepHeight();
    WorldTalkKeepsRole();
    ClockTagMatchesDateTag();
    DotsStayOnPlate();
    std::printf("acnh_event_card_test %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
