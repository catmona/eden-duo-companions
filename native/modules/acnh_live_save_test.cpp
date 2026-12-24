// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#include "acnh_live_save.h"
#include "acnh_page_read.h"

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

namespace {
constexpr uint64_t T0 = 10000, Gap = hold::SaveGapMs;

live::LiveSnapshot Read() {
    live::LiveSnapshot s;
    s.save_ok = s.personal_ok = true;
    s.main_dat = 0x1000, s.personal_at = 0x2000, s.player_no = 0;
    s.home = 1;
    s.wallet = 500, s.miles = 700, s.bank = 900;
    s.house_level = 3, s.house_loan = 40, s.house_paid = 60, s.chest_cap = 80, s.wish = 2;
    s.pockets_ok = true, s.pocket_slots = 30, s.pockets[4].id = 2632;
    s.flags_ok = true, s.event_flags[7] = 1;
    s.kabu_ok = true, s.kabu_sun = 95, s.kabu[3] = 88, s.kabu_pat = 2;
    s.cranny_ok = true, s.stock_cranny[2][1].id = 11;
    s.stock_ok = true, s.stock_redd[0].id = 12;
    s.donated_ok = true, s.donated = {5, 6};
    s.chest.resize(3), s.chest[1].id = 2570, s.chest_hash = 99;
    return s;
}
live::LiveSnapshot Failed() {
    live::LiveSnapshot s;
    s.save_ok = s.personal_ok = true;
    s.main_dat = 0x1000, s.personal_at = 0x2000, s.player_no = 0;
    s.home = 1;
    return s;
}

void ShortFailureKeepsEveryValue() {
    hold::SaveValues h;
    auto s = Read();
    h.Step(s, T0);
    CHECK(s.wallet == 500 && s.pocket_slots == 30);
    s = Failed();
    h.Step(s, T0 + Gap);
    CHECK(s.wallet == 500 && s.miles == 700 && s.bank == 900 && s.wish == 2);
    CHECK(s.house_level == 3 && s.house_loan == 40 && s.house_paid == 60 && s.chest_cap == 80);
    CHECK(s.pockets_ok && s.pocket_slots == 30 && s.pockets[4].id == 2632);
    CHECK(s.flags_ok && s.event_flags[7] == 1);
    CHECK(s.kabu_ok && s.kabu_sun == 95 && s.kabu[3] == 88 && s.kabu_pat == 2);
    CHECK(s.cranny_ok && s.stock_cranny[2][1].id == 11 && s.stock_ok && s.stock_redd[0].id == 12);
    CHECK(s.donated_ok && s.donated.size() == 2);
}

void TheHouseIsHeldOnlyAtHome() {
    for (const int home : {-1, 0}) {
        hold::SaveValues h;
        auto s = Read();
        h.Step(s, T0);
        s = Failed();
        s.home = home;
        h.Step(s, T0 + 16);
        CHECK(s.house_level == -1 && s.house_loan == -1 && s.house_paid == -1 && s.wallet == 500 && s.chest_cap == 80);
        s = Failed();
        h.Step(s, T0 + 32);
        CHECK(s.house_level == -1 && s.house_loan == -1 && s.house_paid == -1);
    }
}

void LongFailureIsUnread() {
    hold::SaveValues h;
    auto s = Read();
    h.Step(s, T0);
    s = Failed();
    h.Step(s, T0 + Gap + 1);
    CHECK(s.wallet == -1 && s.miles == -1 && s.bank == -1 && s.house_level == -1 && s.chest_cap == -1);
    CHECK(!s.pockets_ok && s.pocket_slots == 0 && !s.flags_ok && !s.kabu_ok && !s.cranny_ok && !s.stock_ok && !s.donated_ok);
    s = Read();
    s.wallet = 499;
    h.Step(s, T0 + Gap + 50);
    CHECK(s.wallet == 499);
}

void FreshReadsWinAndZeroIsRead() {
    hold::SaveValues h;
    auto s = Read();
    h.Step(s, T0);
    s = Read();
    s.wallet = 0, s.pockets[4].id = 0xFFFE;
    h.Step(s, T0 + 16);
    CHECK(s.wallet == 0 && s.pockets[4].Empty());
    s = Failed();
    h.Step(s, T0 + 32);
    CHECK(s.wallet == 0 && s.pockets[4].Empty());
}

void AnotherPlayerOrNoSaveDropsThem() {
    for (int k = 0; k < 4; ++k) {
        hold::SaveValues h;
        auto s = Read();
        h.Step(s, T0);
        s = Failed();
        if (k == 0)
            s.player_no = 1;
        else if (k == 1)
            s.main_dat = 0x3000;
        else if (k == 2)
            s.personal_at = 0x3000;
        else
            s.save_ok = s.personal_ok = false;
        h.Step(s, T0 + 16);
        CHECK(s.wallet == -1 && s.pocket_slots == 0 && !s.kabu_ok);
    }
}

void SlowValuesHoldToo() {
    hold::ExtraValues h;
    auto s = Read();
    live::ExtraSnapshot x;
    x.rating[live::ExtraSnapshot::REvalUnlock] = 1, x.rating[live::ExtraSnapshot::RStars] = 4;
    x.rating_ok = true;
    x.collect_ok = true, x.collect_bits = {1, 2};
    h.Step(s, x, T0);
    live::ExtraSnapshot y;
    h.Step(s, y, T0 + Gap);
    CHECK(y.rating[live::ExtraSnapshot::RStars] == 4 && y.collect_ok && y.collect_bits.size() == 2);
    live::ExtraSnapshot z;
    h.Step(s, z, T0 + Gap + 1);
    CHECK(z.rating[live::ExtraSnapshot::RStars] < 0 && !z.collect_ok);
}

void ARatingLeftInPlaceIsNotAFreshOne() {
    hold::ExtraValues h;
    auto s = Read();
    live::ExtraSnapshot x;
    const auto step = [&](bool read, uint64_t now) {
        x.rating_ok = read;
        h.Step(s, x, now);
        return x.rating[live::ExtraSnapshot::RStars];
    };
    x.rating[live::ExtraSnapshot::REvalUnlock] = 1, x.rating[live::ExtraSnapshot::RStars] = 4;
    CHECK(step(true, T0) == 4);
    CHECK(step(false, T0 + Gap) == 4);
    CHECK(step(false, T0 + Gap + 1) < 0);
    x.rating[live::ExtraSnapshot::REvalUnlock] = 1, x.rating[live::ExtraSnapshot::RStars] = 4;
    CHECK(step(true, T0 + 1000) == 4);
    s.main_dat += 0x100;
    CHECK(step(false, T0 + 1016) < 0);
}

void AnUnreadPlaceKeepsTheLastOne() {
    hold::Last<std::string> h;
    const auto step = [&](const char* name, uint64_t now, bool source = true) {
        live::LiveSnapshot s;
        s.stage_name = name;
        hold::KeepStage(h, s, source, now);
        return std::pair{s.stage_name, s.stage_ok};
    };
    CHECK(step("", T0) == std::pair(std::string{}, false));
    CHECK(step("PlayerHouse0", T0) == std::pair(std::string{"PlayerHouse0"}, true));
    CHECK(step("", T0 + hold::StageGapMs) == std::pair(std::string{"PlayerHouse0"}, true));
    CHECK(step("", T0 + hold::StageGapMs + 1) == std::pair(std::string{"PlayerHouse0"}, false));
    CHECK(step("MainField", T0 + 2000) == std::pair(std::string{"MainField"}, true));
    CHECK(step("Title", T0 + 2016) == std::pair(std::string{"Title"}, true));
    CHECK(step("", T0 + 2032, false) == std::pair(std::string{}, false));
    CHECK(step("", T0 + 2048) == std::pair(std::string{}, false));
}

void TheRecipesHoldToo() {
    hold::SaveValues h;
    auto s = Failed();
    s.recipes_ok = true, s.recipe_collect[3] = 9;
    h.Step(s, T0);
    s = Failed();
    h.Step(s, T0 + Gap);
    CHECK(s.recipes_ok && s.recipe_collect[3] == 9);
    s = Failed();
    h.Step(s, T0 + Gap + 1);
    CHECK(!s.recipes_ok);
}

void TheStorageHoldsToo() {
    hold::SaveValues h;
    auto s = Read();
    h.Step(s, T0);
    CHECK(!s.held);
    s = Failed();
    h.Step(s, T0 + Gap);
    CHECK(s.chest.size() == 3 && s.chest[1].id == 2570 && s.chest_hash == 99 && s.held);
    s = Failed();
    h.Step(s, T0 + Gap + 1);
    CHECK(s.chest.empty() && s.chest_hash == 0);
    s = Read();
    h.Step(s, T0 + 2000);
    s = Failed();
    s.player_no = 1;
    h.Step(s, T0 + 2016);
    CHECK(s.chest.empty() && s.chest_hash == 0);
}

void AStorageNobodyAsksForIsNotAFailedRead() {
    hold::SaveValues h;
    auto s = Read();
    h.Step(s, T0);
    s = Read();
    s.chest.clear(), s.chest_hash = 0, s.storage_idle = true;
    h.Step(s, T0 + 16);
    CHECK(!s.held && s.chest.empty());
    s.storage_idle = false;
    h.Step(s, T0 + 32);
    CHECK(!s.held && s.chest.empty());
}

void AShortGapKeepsTheWholeSave() {
    hold::SaveGap h;
    auto s = Read();
    s.island_name = u"Marlowe", s.stage_name = "MainField", s.h = 10;
    CHECK(&h.Step(s, T0) == &s && !s.save_held);
    live::LiveSnapshot gone;
    gone.stage_name = "PlayerHouse0", gone.h = 11;
    const live::LiveSnapshot& a = h.Step(gone, T0 + Gap);
    CHECK(a.save_ok && a.personal_ok && a.save_held && a.wallet == 500 && a.island_name == u"Marlowe");
    CHECK(a.stage_name == "PlayerHouse0" && a.h == 11 && !gone.save_ok);
    CHECK(!h.Step(gone, T0 + Gap + 1).save_ok);
    s = Read();
    s.wallet = 1;
    CHECK(h.Step(s, T0 + 1000).wallet == 1);
    gone.stage_name = "Title";
    CHECK(!h.Step(gone, T0 + 1016).save_ok);
    gone.stage_name = "MainField";
    CHECK(!h.Step(gone, T0 + 1032).save_ok);
}

live::LiveSnapshot Gone(const char* stage = "MainField") {
    live::LiveSnapshot s;
    s.stage_name = stage, s.player_no = 0;
    return s;
}
live::LiveSnapshot At(const char* stage) {
    auto s = Read();
    s.stage_name = stage, s.save_at = 0x1000, s.land_id = 77, s.main_base = 0x8000;
    s.player_ok = s.camera_ok = s.phone_ok = s.scene_ok = s.free = true;
    s.player.name = "cDemoSitSpeak", s.camera.name = "cNormalTalk", s.phone.name = "Closed";
    return s;
}

void AHeldValueIsNoNewRead() {
    hold::Shown h;
    hold::ExtraValues extra;
    auto s = At("MainField");
    s.tool_ok = true, s.tool_id = 42;
    live::ExtraSnapshot x;
    x.rating[live::ExtraSnapshot::RStars] = 4, x.rating_ok = true;
    x.collect_ok = true, x.collect_bits = {1, 2};
    x.place[0] = 3;
    extra.Step(h.Step(s, T0), x, T0);
    CHECK(!s.held && !x.held);
    for (uint64_t ms = 16; ms <= Gap; ms += 16) {
        auto gone = Gone();
        gone.main_base = 0x8000;
        extra.Undo(x);
        x.rating_ok = x.collect_ok = false, x.place[0] = -1;
        const auto& a = h.Step(gone, T0 + ms);
        extra.Step(a, x, T0 + ms);
        CHECK(a.held && a.save_held && a.wallet == 500 && a.tool_ok && x.held && x.rating_ok && x.collect_ok && x.place[0] == 3);
    }
    auto part = Failed();
    part.stage_name = "MainField", part.main_base = 0x8000;
    extra.Undo(x);
    x.rating_ok = x.collect_ok = false, x.place[0] = -1;
    const auto& b = h.Step(part, T0 + Gap + 1);
    extra.Step(b, x, T0 + Gap + 1);
    CHECK(b.wallet == -1 && !b.tool_ok && !b.kabu_ok && !b.pockets_ok && !b.held);
    CHECK(!x.held && !x.rating_ok && !x.collect_ok && x.place[0] == -1 && x.rating[live::ExtraSnapshot::RStars] < 0);
}

void AnUndoneValueIsUnread() {
    hold::ExtraValues h;
    auto s = Read();
    live::ExtraSnapshot x;
    x.recipes = 9, x.houses_ok = true, x.npc_houses.resize(2);
    h.Step(s, x, T0);
    h.Undo(x);
    CHECK(x.recipes == 9 && x.houses_ok);
    x.recipes = -1, x.houses_ok = false, x.npc_houses.clear();
    h.Step(s, x, T0 + 16);
    CHECK(x.recipes == 9 && x.houses_ok && x.npc_houses.size() == 2 && x.held);
    h.Undo(x);
    CHECK(x.recipes == -1 && !x.houses_ok && !x.held);
    h.Step(s, x, T0 + Gap + 1);
    CHECK(x.recipes == -1 && !x.houses_ok && !x.held);
}

void AnotherSaveEndsTheGapAtOnce() {
    for (int k = 0; k < 8; ++k) {
        hold::Shown h;
        auto s = At("MainField");
        h.Step(s, T0);
        auto gone = Gone();
        gone.main_base = 0x8000;
        CHECK(h.Step(gone, T0 + 16).save_held);
        gone = Gone(k == 5 ? "Title" : "MainField");
        gone.main_base = 0x8000;
        if (k == 0)
            gone.save_at = 0x9000;
        else if (k == 1)
            gone.player_no = 1;
        else if (k == 2)
            gone.land_id = 78;
        else if (k == 3)
            gone.personal_at = 0x9000;
        else if (k == 4)
            gone.game_gone = true;
        else if (k == 6)
            gone.main_base = 0x18000;
        else if (k == 7)
            gone.save_at = 0x1000, gone.player_no = 0, gone.land_id = 77;
        const auto& a = h.Step(gone, T0 + 32);
        CHECK(a.save_ok == (k == 7) && (a.wallet == 500) == (k == 7) && a.save_held == (k == 7));
        gone = Gone();
        gone.main_base = 0x8000;
        CHECK(h.Step(gone, T0 + 48).save_ok == (k == 7));
    }
}

void AnUnreadPartOfTheKeyIsNotForgotten() {
    for (int gap = 0; gap < 2; ++gap) {
        hold::Shown h;
        auto s = At("MainField");
        h.Step(s, T0);
        s = At("MainField");
        s.land_id = 0, s.player_no = -1;
        h.Step(s, T0 + 16);
        auto other = gap ? Gone() : Failed();
        other.stage_name = "MainField", other.main_base = 0x8000, other.land_id = 78;
        CHECK(h.Step(other, T0 + 32).wallet == -1);
    }
}

void AClosingGameHoldsNothing() {
    hold::Shown h;
    auto s = At("IdrOffice01");
    h.Step(s, T0);
    live::LiveSnapshot off;
    off.game_gone = true;
    const auto& a = h.Step(off, T0 + 16);
    CHECK(&a == &off && a.stage_name.empty() && !a.save_ok && !a.player_ok && !a.phone_ok && !a.held);
    live::LiveSnapshot none;
    CHECK(h.Step(none, T0 + 32).stage_name.empty());
}

void ThePlaceHoldsWhatIsDoneThere() {
    hold::Shown h;
    auto s = At("IdrOffice01");
    h.Step(s, T0);
    s = At("IdrOffice01");
    s.player_ok = s.camera_ok = s.phone_ok = false, s.player = {}, s.camera = {}, s.phone = {}, s.stage_name.clear();
    const live::Now read{s};
    const auto& a = h.Step(s, T0 + hold::SceneGapMs);
    CHECK(a.held && a.player_ok && a.camera_ok && a.phone_ok && a.SceneKnown() && a.player.name == "cDemoSitSpeak");
    CHECK(a.stage_name == "IdrOffice01" && a.stage_ok);
    CHECK(read.stage_name.empty() && !read.player_ok && !read.camera_ok && !read.phone_ok);
    s = At("IdrOffice01");
    s.player_ok = false, s.player = {};
    CHECK(!h.Step(s, T0 + hold::SceneGapMs + 1).player_ok && !s.SceneKnown());
    s = At("IdrOffice01");
    h.Step(s, T0 + 1000);
    s = At("MainField");
    s.player_ok = s.camera_ok = false, s.player = {}, s.camera = {};
    CHECK(!h.Step(s, T0 + 1016).player_ok && !s.camera_ok && s.stage_name == "MainField" && s.stage_ok);
    s = At("IdrOffice01");
    h.Step(s, T0 + 2000);
    s = At("IdrOffice01");
    s.player_ok = s.camera_ok = false, s.player = {}, s.camera = {}, s.player_gone = true;
    CHECK(!h.Step(s, T0 + 2016).player_ok && s.SceneKnown());
}

void AnOldPlaceIsHeldForAsLongAsItsNameStays() {
    hold::Shown h;
    auto s = At("MainField");
    h.Step(s, T0);
    CHECK(!s.held);
    for (const uint64_t ms : {hold::StageGapMs, hold::StageGapMs + 1, hold::StageGapMs * 20}) {
        s = At("MainField");
        s.stage_name.clear();
        h.Step(s, T0 + ms);
        CHECK(s.held && s.stage_name == "MainField" && s.stage_ok == (ms == hold::StageGapMs));
    }
    s = At("IdrMarket01");
    h.Step(s, T0 + 20000);
    CHECK(!s.held && s.stage_ok);
}

void APageWithNothingReadStaysAway() {
    const live::LiveSnapshot none = Failed();
    CHECK(!page_read::Cranny(none) && !page_read::Office(none) && !page_read::Savings(none));
    for (int id = page_read::NookStop; id <= page_read::Label; ++id)
        CHECK(!page_read::ShopTalk(id, none, -1));
    CHECK(!page_read::ShopTalk(page_read::AbleSisters, none, -1));
    CHECK(page_read::ShopTalk(0, none, -1));
    CHECK(page_read::ShopTalk(page_read::NookStop, none, 0));
}

void APageWithOneValueShows() {
    auto s = Failed();
    s.wallet = 0;
    CHECK(page_read::Cranny(s) && page_read::Office(s) && page_read::Savings(s));
    CHECK(page_read::ShopTalk(page_read::DaisyMae, s, -1) && page_read::ShopTalk(page_read::Kicks, s, -1));
    CHECK(!page_read::ShopTalk(page_read::Cj, s, -1) && !page_read::ShopTalk(page_read::Label, s, -1));
    s = Failed();
    s.house_level = 5, s.house_loan = 100;
    CHECK(page_read::Office(s) && !page_read::Savings(s));
    s = Failed();
    s.miles = 0;
    CHECK(page_read::Savings(s) && !page_read::Office(s) && page_read::ShopTalk(page_read::NookStop, s, -1));
    s = Failed();
    s.pocket_slots = 20;
    CHECK(page_read::Cranny(s) && page_read::ShopTalk(page_read::Flick, s, -1) && !page_read::ShopTalk(page_read::Redd, s, -1));
}
}

int main() {
    ShortFailureKeepsEveryValue();
    TheHouseIsHeldOnlyAtHome();
    LongFailureIsUnread();
    FreshReadsWinAndZeroIsRead();
    AnotherPlayerOrNoSaveDropsThem();
    SlowValuesHoldToo();
    ARatingLeftInPlaceIsNotAFreshOne();
    AnUnreadPlaceKeepsTheLastOne();
    TheRecipesHoldToo();
    TheStorageHoldsToo();
    AStorageNobodyAsksForIsNotAFailedRead();
    AShortGapKeepsTheWholeSave();
    AHeldValueIsNoNewRead();
    AnUndoneValueIsUnread();
    AnotherSaveEndsTheGapAtOnce();
    AnUnreadPartOfTheKeyIsNotForgotten();
    AClosingGameHoldsNothing();
    ThePlaceHoldsWhatIsDoneThere();
    AnOldPlaceIsHeldForAsLongAsItsNameStays();
    APageWithNothingReadStaysAway();
    APageWithOneValueShows();
    std::printf(fails ? "%d checks failed\n" : "acnh_live_save_test: all passed\n", fails);
    return fails != 0;
}
