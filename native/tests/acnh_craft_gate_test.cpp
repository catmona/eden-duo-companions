// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The workbench craft screen's decision table (acnh_craft_gate.h). Compile-time: no host compiler on the build PC, so
// `clang++ -std=c++20 -fsyntax-only -I native/modules native/tests/acnh_craft_gate_test.cpp` (the NDK clang) checks it.
#include "acnh_craft_gate.h"

using acnh::CraftGate;
constexpr uint64_t D = CraftGate::DwellMs;

// one step from a fresh gate, then `later` ms on (the same states), returning the second verdict
constexpr CraftGate::Verdict Held(std::string_view p, std::string_view c, uint64_t later) {
    CraftGate g;
    g.Step(true, p, c, false, 1000);
    return g.Step(true, p, c, false, 1000 + later);
}
constexpr CraftGate::Verdict First(std::string_view p, std::string_view c) {
    CraftGate g;
    return g.Step(true, p, c, false, 1000);
}

// (cFtrWorkbenchThinking, cTalkFtrAction): the question or the list - craft only once it has held
static_assert(First("cFtrWorkbenchThinking", "cTalkFtrAction") == CraftGate::None);
static_assert(Held("cFtrWorkbenchThinking", "cTalkFtrAction", D - 1) == CraftGate::None);
static_assert(Held("cFtrWorkbenchThinking", "cTalkFtrAction", D) == CraftGate::Craft);
// (cFtrWorkbenchThinking, cItemMenu): customize, at once
static_assert(First("cFtrWorkbenchThinking", "cItemMenu") == CraftGate::Customize);
// (cFtrWorkbenchMaking / GetDemo, anything): craft, at once
static_assert(First("cFtrWorkbenchMaking", "cTalkFtrAction") == CraftGate::Craft);
static_assert(First("cFtrWorkbenchMaking", "cNormalRoom") == CraftGate::Craft);
static_assert(First("cFtrWorkbenchGetDemo", "cDemo") == CraftGate::Craft);
// wardrobe, storage, walking, other furniture: never craft
static_assert(First("cFtrDemoChangeSwitch", "cTalkFtrAction") == CraftGate::None);
static_assert(Held("cChestOperate", "cTalkFtrAction", 10 * D) == CraftGate::None);
static_assert(Held("cFtrHold", "cTalkFtrAction", 10 * D) == CraftGate::None);
static_assert(Held("cFtrRequestLockFrontForDemo", "cTalkFtrAction", 10 * D) == CraftGate::None);
static_assert(Held("cMenuWait", "cNormalRoom", 10 * D) == CraftGate::None);
static_assert(Held("cWait", "cNormalRoom", 10 * D) == CraftGate::None);
// the workbench player with another camera (walking up to it, other states): not craft
static_assert(Held("cFtrWorkbenchThinking", "cNormalRoom", 10 * D) == CraftGate::None);
static_assert(Held("cFtrWorkbenchOther", "cTalkFtrAction", 10 * D) == CraftGate::None);

// sequences
constexpr bool Quick_customize_never_shows_craft() { // question, then customize picked before the dwell, then back
    CraftGate g;
    bool craft = false;
    craft |= g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", false, 0) == CraftGate::Craft;
    craft |= g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", false, D - 100) == CraftGate::Craft;
    craft |= g.Step(true, "cFtrWorkbenchThinking", "cItemMenu", false, D + 100) == CraftGate::Craft;
    craft |= g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", false, 5 * D) == CraftGate::Craft; // back from it
    craft |= g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", false, 50 * D) == CraftGate::Craft;
    return !craft;
}
static_assert(Quick_customize_never_shows_craft());
constexpr bool Craft_after_customize_via_making() { // customize, then craft something: the craft screen comes back
    CraftGate g;
    g.Step(true, "cFtrWorkbenchThinking", "cItemMenu", false, 0);
    g.Step(true, "cFtrWorkbenchMaking", "cTalkFtrAction", false, 100);
    g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", false, 200);
    return g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", false, 200 + D) == CraftGate::Craft;
}
static_assert(Craft_after_customize_via_making());
constexpr bool Leaving_clears() { // customized, left the workbench, came back: a fresh visit
    CraftGate g;
    g.Step(true, "cFtrWorkbenchThinking", "cItemMenu", false, 0);
    g.Step(true, "cWait", "cNormalRoom", false, 100);
    g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", false, 200);
    return g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", false, 200 + D) == CraftGate::Craft;
}
static_assert(Leaving_clears());
constexpr bool Phone_or_unread_closes() {
    CraftGate g;
    g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", false, 0);
    const auto a = g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", true, D);   // phone up
    g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", false, D + 1);
    const auto b = g.Step(false, "", "", false, 2 * D);                                // states not read
    return a == CraftGate::None && b == CraftGate::None;
}
static_assert(Phone_or_unread_closes());
constexpr bool A_craft_is_one_visit() {
    CraftGate g;
    g.Step(true, "cFtrWorkbenchMaking", "cTalkFtrAction", false, 0);
    const auto gap = g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", false, 100);
    return gap == CraftGate::None && CraftGate::Visit(true, "cFtrWorkbenchThinking", false) && CraftGate::Visit(true, "cFtrWorkbenchMaking", false) &&
           !CraftGate::Visit(true, "cWait", false) && !CraftGate::Visit(true, "cFtrWorkbenchThinking", true) && !CraftGate::Visit(false, "cFtrWorkbenchThinking", false);
}
static_assert(A_craft_is_one_visit());
constexpr bool An_unread_state_keeps_the_last_word() {
    CraftGate g;
    g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", false, 0);
    const auto up = g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", false, D);
    const auto unread = g.Step(false, "", "", false, D + 600);
    const auto again = g.Step(true, "cFtrWorkbenchThinking", "cTalkFtrAction", false, D + 700);
    const auto phone = g.Step(false, "", "", true, D + 800);
    g.Step(true, "cFtrWorkbenchMaking", "cTalkFtrAction", false, D + 900);
    const auto left = g.Step(true, "cWait", "cNormalRoom", false, D + 1000);
    const auto after = g.Step(false, "", "", false, D + 1100);
    return up == CraftGate::Craft && unread == CraftGate::Craft && again == CraftGate::Craft && phone == CraftGate::None &&
           left == CraftGate::None && after == CraftGate::None;
}
static_assert(An_unread_state_keeps_the_last_word());

constexpr bool A_picked_page_stays_until_the_bench_is_left() {
    acnh::CraftPage p;
    p.Step(true, true);
    const bool up = p.Shown();
    p.Pick(5);
    const bool shut = !p.Shown();
    p.Step(false, true);
    p.Step(true, true);
    const bool still = !p.Shown();
    p.Pick(4);
    const bool back = p.Shown();
    p.Pick(5);
    p.Step(false, false);
    p.Step(true, true);
    return up && shut && still && back && p.Shown();
}
static_assert(A_picked_page_stays_until_the_bench_is_left());
constexpr bool A_second_page_picked_while_the_list_is_down_keeps_it_shut() {
    acnh::CraftPage p;
    p.Step(true, true);
    p.Pick(5);
    p.Step(false, true);
    p.Pick(2);
    p.Step(true, true);
    const bool shut = !p.Shown();
    p.Pick(4);
    return shut && p.Shown();
}
static_assert(A_second_page_picked_while_the_list_is_down_keeps_it_shut());
constexpr bool A_page_picked_before_the_list_does_not_shut_it() {
    acnh::CraftPage p;
    p.Pick(5);
    p.Step(true, true);
    return p.Shown();
}
static_assert(A_page_picked_before_the_list_does_not_shut_it());

int main() { return 0; }
