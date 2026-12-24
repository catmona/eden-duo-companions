// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#define EDEN_ACNH_READER_ONLY 1
#include "acnh_live.cpp"
#include "acnh_live_extra.cpp"
#include "acnh_test_world.h"

using namespace acnh;

namespace {
constexpr uint64_t Main = 0x80000000, MainSize = 0x6000000, Free = Main + 0x5F00000;
constexpr uint64_t Mgr = 0x100000000, Set = 0x100001000, Obj = 0x100002000, Clock = 0x100004000;
constexpr uint64_t Tree = 0x101000000, Data = 0x110000000, PersonA = 0x120000000, PersonB = 0x121000000;
constexpr uint64_t PersonObj = 0x100003000;
constexpr uint32_t Friend = 0x5F0;

struct Game {
    World w;
    EdenDsmodHostApi host{};
    live::Guest g{host};
    live::Reader reader;
    live::ExtraReader extra;
    live::LiveSnapshot snap;
    live::ExtraSnapshot xs;
    hold::Shown shown;
    hold::ExtraValues held;

    Game() {
        live::now_held_ms = 86'400'000;
        host.userdata = &w;
        host.main_base = Main, host.main_size = MainSize;
        host.read_memory = WorldRead;
        w.zeros = {{Mgr, 0x10000}, {Tree, 0x200000}, {Data, 0x600000}, {PersonA, 0x80000}, {PersonB, 0x80000}};
        for (const CodePin* p : live::AllPins)
            w.Put(Main + p->offset, p->words.data(), p->words.size() * 4);
        for (const auto& x : live::XPins)
            w.Put(Main + x.pin->offset, x.pin->words.data(), x.pin->words.size() * 4);
        const auto global = [&](const CodePin& p, size_t a, size_t b, auto v) { w.Set(PinData(g, p, a, b), v); };
        global(live::PinSaveMgr, 0, 1, Mgr);
        w.Set(Mgr + 0x10, Set);
        w.Set(Set, Obj);
        w.Set(Obj, Free);
        w.Set(Free + 0x10, Main + live::PinSaveSlotData.offset);
        w.Set(Free + 0x38, Main + live::PinSaveSlotTree.offset);
        w.Set(Obj + 0x10, Data);
        w.Set(Obj + 0x20, Tree);
        w.Set(Tree + 0x78, Data);
        w.Set(Tree + 0x80, uint64_t{0x110});
        w.Set(Data, uint32_t{0xA0002});
        w.Set(Data + 4, uint32_t{0xA0028});
        Land(77);
        w.Set(Mgr + 0x94, uint32_t{1});
        w.Set(Mgr + 0x98, uint32_t{1});
        w.Set(Mgr + 0x9C, uint32_t{1});
        for (int k = 0; k < 2; ++k) {
            w.Set(Set + 0x60 + k * 8, PersonObj + k * 0x100);
            w.Set(PersonObj + k * 0x100 + 0x10, k ? PersonB : PersonA);
        }
        global(live::PinLocalPlayerNo, 5, 6, uint64_t{0});
        global(live::PinLocalPlayerNo, 30, 31, uint8_t{0xff});
        Player(0);
        global(live::PinPlayerPos, 26, 27, uint16_t{3});
        global(live::PinStageName, 0, 2, Free + 0x100);
        w.Set(Free + 0x108, Free + 0x200);
        w.Put(Free + 0x200, "MainField", 10);
        w.zeros.emplace_back(Free, 0x1000);
        global(live::PinClock, 0, 1, Clock);
        w.Set(Clock + 0x4060, uint64_t{2026} | uint64_t{12} << 16 | uint64_t{20} << 24 | uint64_t{10} << 32);
    }
    void Player(uint8_t no) {
        w.Set(PinData(g, live::PinLocalPlayerNo, 0, 1), no);
    }
    void Visitors() {
        w.Set(Tree + 0x70 + 0x1bf240, Data + live::M::VisitorNpc);
        w.Set(Tree + 0x70 + 0x1a0b50, Data + 0x48DA30);
        w.Set(Data + 0x48DA30, int32_t{2});
        w.Set(Tree + 0x70 + 0xe75f0, Data + 0x22ED00);
        w.Set(PinData(g, live::XPinCeleste, 0, 1), uint64_t{0});
    }
    void Land(uint32_t id) {
        w.Set(Data + 0x1E34C0 + 0x10, id);
    }
    live::LiveSnapshot& Tick(int64_t ms = 16) {
        live::now_offset_ms += ms;
        live::Need need;
        need.chest = need.today = true;
        reader.Sample(g, need, snap);
        return shown.Step(snap, live::NowMs());
    }
    void Extra(const live::LiveSnapshot& s) {
        live::ExtraReader::Need need;
        need.daily = need.map = need.today = true;
        held.Undo(xs);
        extra.Sample(g, s, need, xs);
        held.Step(s, xs, live::NowMs());
    }
};

void AGameThatStartsLateIsRead() {
    Game a;
    a.host.main_base = 0;
    a.Tick();
    CHECK(a.snap.game_gone && !a.snap.save_ok);
    a.host.main_base = Main;
    a.Tick();
    const auto& s = a.Tick();
    CHECK(a.snap.dead_pins.empty());
    CHECK(!s.game_gone && s.save_ok && s.personal_ok && s.stage_ok && s.stage_name == "MainField");
    CHECK(live::Now{a.snap}.stage_name == "MainField");
}

void OneFailedReadOfTheCodeEndsNothing() {
    Game a;
    a.Tick();
    a.w.broken = {Main + live::PinSaveSlotData.offset};
    a.Tick();
    CHECK(!a.snap.game_gone);
    a.w.broken.clear();
    for (int i = 0; i < 4; ++i)
        CHECK(!a.Tick().game_gone);
    a.w.broken = {PinData(a.g, live::PinSaveMgr, 0, 1), PinData(a.g, live::PinStageName, 0, 2),
                  PinData(a.g, live::PinClock, 0, 1)};
    const auto& s = a.Tick();
    CHECK(!a.snap.save_ok && a.snap.main_dat == 0);
    CHECK(live::Now{a.snap}.stage_name.empty());
    CHECK(s.save_ok && s.save_held && s.held && s.stage_ok && s.stage_name == "MainField" && s.clock_ok);
}

void AClosedGameIsGone() {
    Game a;
    a.Tick();
    a.w.gone = true;
    int ticks = 0;
    while (ticks < 100 && !a.Tick().game_gone)
        ++ticks;
    CHECK(ticks > 0 && ticks <= 8);
    const auto& s = a.Tick();
    CHECK(s.game_gone && !s.save_ok && !s.stage_ok && s.stage_name.empty() && !s.clock_ok && !s.held);
    a.w.gone = false;
    CHECK(!a.Tick().game_gone && a.snap.save_ok);
}

void OneFailedReadOfAPinKeepsTheReaders() {
    const auto check = [](const CodePin& pin) {
        Game a;
        a.Visitors();
        a.w.broken = {Main + pin.offset};
        a.Extra(a.Tick());
        a.w.broken.clear();
        a.Extra(a.Tick());
        const bool own = a.snap.code_ok && a.snap.dead_pins.empty() && a.snap.save_ok && a.snap.clock_ok;
        if (!own || !a.xs.visitors_ok || !a.xs.houses_ok) {
            std::printf("FAIL the code at %s could not be read in the first tick: reader %d, visitors %d, map %d\n",
                        pin.name, own, a.xs.visitors_ok, a.xs.houses_ok);
            ++fails;
        }
    };
    for (const CodePin* pin : live::AllPins)
        check(*pin);
    for (const auto& x : live::XPins)
        check(*x.pin);
    Game b;
    b.w.Set(Main + live::PinClock.offset, uint32_t{0});
    for (int i = 0; i < 3; ++i)
        b.Tick();
    CHECK(!b.snap.code_ok && !b.snap.clock_ok && b.snap.save_ok);
}

void AnotherIslandForgetsTheOldOne() {
    Game a;
    a.extra.flag_daily[0] = 5;
    a.extra.land_hotel_built = 1, a.extra.land_hotel_work = 2, a.extra.land_place[0] = 3;
    a.w.Set(Data + 0x22ED00 + 2, uint16_t{1});
    a.w.Set(Data + 0x48DA30, int32_t{2});
    a.w.Set(Data + 0x1E34C0, uint8_t{1});
    a.Extra(a.Tick());
    CHECK(a.xs.hotel_state == 2 && a.xs.shop_level_map == 2 && a.xs.players.size() == 1 && a.xs.place[0] == 0);
    a.Land(78);
    const auto& s = a.Tick();
    live::ExtraReader::Need none;
    a.held.Undo(a.xs);
    a.extra.Sample(a.g, s, none, a.xs);
    a.held.Step(s, a.xs, live::NowMs());
    CHECK(a.xs.hotel_state == -1);
    CHECK(a.xs.shop_level_map == -1 && a.xs.tailor_level == -1 && a.xs.museum_level == -1 && a.xs.camp_level == -1);
    CHECK(a.xs.players.empty());
    CHECK(a.xs.npc_houses.empty());
    CHECK(a.xs.rating[0] == -1 && a.xs.bridge_plus2 == -1 && a.xs.museum_construction[0] == -1);
    CHECK(a.xs.daily[0] == -1 && a.xs.place[0] == -1 && a.xs.talked[0] == -1 && a.xs.recipes == -1);
    a.Extra(a.Tick());
    CHECK(a.xs.hotel_state == 2 && a.xs.players.size() == 1 && a.xs.place[0] == 0);
}

void AnotherPlayerIsReadAtOnce() {
    for (const bool land : {false, true}) {
        Game a;
        a.extra.flag_daily[0] = 5;
        a.w.Set(PersonA + live::P::EventFlag + 10, uint16_t{1});
        std::array<uint8_t, 0x38> id_a{}, id_b{};
        id_a.fill(7), id_b.fill(9);
        a.w.Put(PersonA + live::P::PlayerId, id_a.data(), id_a.size());
        a.w.Put(PersonB + live::P::PlayerId, id_b.data(), id_b.size());
        const uint64_t v = Data + 0x120 + 4;
        a.w.Put(v, id_a.data(), id_a.size());
        a.w.Set(v + 0x38 + 0x0B, uint8_t{1});
        a.w.Set(v + 0x38 + 0x3C, uint8_t{1});
        a.w.Put(v + Friend, id_b.data(), id_b.size());
        a.w.Set(PersonA + live::P::Chest, uint16_t{11});
        a.w.Set(Data + 0x481D20, uint8_t{1});
        a.Extra(a.Tick());
        CHECK(a.xs.daily[0] == 1 && a.xs.talked[0] == 1 && a.xs.recipes == 1);
        CHECK(a.snap.chest.size() && a.snap.chest[0].id == 11 && a.xs.npc_houses[0] == 1);
        a.w.Set(Data + 0x481D20, uint8_t{2});
        a.w.Set(PersonA + live::P::Chest, uint16_t{12});
        if (land) {
            a.w.Set(PersonA + live::P::EventFlag + 10, uint16_t{0});
            a.w.Set(v + 0x38 + 0x0B, uint8_t{0});
            a.w.Set(v + 0x38 + 0x3C, uint8_t{0});
            a.Land(78);
        } else {
            a.Player(1);
        }
        a.Extra(a.Tick());
        CHECK(a.snap.personal_at == (land ? PersonA : PersonB));
        CHECK(a.xs.daily[0] == 0 && a.xs.talked[0] == 0 && a.xs.recipes == 0);
        CHECK(a.snap.chest.size() && a.snap.chest[0].id == (land ? 12 : 0));
        CHECK(!land || a.xs.npc_houses[0] == 2);
    }
}

void AHeldClockFindsNoVisitors() {
    Game a;
    a.Visitors();
    a.Extra(a.Tick());
    CHECK(a.xs.visitors_ok && a.xs.visitors == std::vector<std::string>{"boc"} && a.xs.online_ok);
    a.w.broken = {PinData(a.g, live::PinClock, 0, 1)};
    for (int ms = 16; ms <= 496; ms += 16) {
        const auto& s = a.Tick();
        CHECK(s.clock_ok && s.clock_held);
        a.Extra(s);
        CHECK(a.xs.visitors_ok && a.xs.held);
    }
    for (int ms = 512; ms <= 960; ms += 16) {
        const auto& s = a.Tick();
        CHECK(s.clock_ok && s.clock_held);
        a.Extra(s);
        CHECK(!a.xs.visitors_ok && a.xs.online_ok);
    }
}
}

int main() {
    AGameThatStartsLateIsRead();
    OneFailedReadOfTheCodeEndsNothing();
    AClosedGameIsGone();
    OneFailedReadOfAPinKeepsTheReaders();
    AnotherIslandForgetsTheOldOne();
    AnotherPlayerIsReadAtOnce();
    AHeldClockFindsNoVisitors();
    std::printf(fails ? "%d checks failed\n" : "acnh_live_reader_test: all passed\n", fails);
    return fails != 0;
}
