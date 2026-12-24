// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#define EDEN_ACNH_READER_ONLY 1
#include "acnh_live.cpp"
#include "acnh_live_extra.cpp"
#include "acnh_page_read.h"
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
    void Actor(const char* label, float x, float z) {
        const uint64_t mgr = Free + 0x300, comp = 0x100005000, npc = 0x100006000, at = 0x100007000;
        const uint64_t names = 0x100008000, vt = Free + 0x380, state = Free + 0x3c0;
        w.zeros.emplace_back(comp, 0x4000);
        w.Set(PinData(g, live::PinActorList, 0, 1), uint64_t{0x100009000});
        w.zeros.emplace_back(0x100009000, 0x1000);
        w.Set(uint64_t{0x100009010}, comp + 0x290);
        w.Set(uint64_t{0x100009020}, int32_t{1});
        w.Set(comp, PinData(g, live::PinActorListComp, 0, 1));
        w.Set(comp + 0x278, comp + 0x290);
        w.Set(comp + 0x48, npc);
        w.Set(comp + 0x290, mgr);
        w.Set(npc, vt);
        w.Set(vt + 0x10, Main + live::PinNpcActorName.offset);
        w.Set(npc + 0x70, at);
        w.Set(at + 0x278 + 8, int32_t{0});
        w.Set(at + 0x278 + 0x38, uint32_t{1});
        w.Set(at + 0x278 + 0x40, names);
        w.Set(names + 8, state);
        w.Put(state, "cWalk", 6);
        w.Set(npc + 0x108, at);
        w.Set(at + 0x16c, x);
        w.Set(at + 0x174, z);
        w.Put(npc + 0x3f4, label, std::strlen(label) + 1);
    }
    void State(uint64_t at, uint64_t names, uint64_t text, const char* name) {
        w.Set(at + 8, int32_t{0});
        w.Set(at + 0x38, uint32_t{1});
        w.Set(at + 0x40, names);
        w.Set(names + 8, text);
        w.Put(text, name, std::strlen(name) + 1);
    }
    void Player(const char* does, const char* camera) {
        const uint64_t comp = 0x100010000, actor = 0x100011000, holder = 0x100012000, cam_comp = 0x100013000, cam = 0x100014000;
        const uint64_t names = 0x100015000, vt = Free + 0x400, cam_vt = Free + 0x480, text = Free + 0x500, first = 0x100005290;
        w.zeros.emplace_back(comp, 0x6000);
        w.Set(uint64_t{0x100009010}, comp + 0x290);
        w.Set(uint64_t{0x100009020}, int32_t{2});
        w.Set(comp, PinData(g, live::PinActorListComp, 0, 1));
        w.Set(comp + 0x278, comp + 0x290);
        w.Set(comp + 0x48, actor);
        w.Set(comp + 0x290, first);
        w.Set(actor, vt);
        w.Set(vt + 0x10, Main + live::PinPlayerActorName.offset);
        w.Set(actor + 0x70, holder);
        w.Set(actor + 0x160, 400.f);
        w.Set(actor + 0x168, 500.f);
        State(holder + 0x278, names, text, does);
        w.Set(holder + 0x38, cam_comp + 0x38);
        w.Set(cam_comp + 0x48, actor);
        w.Set(cam_comp, cam_vt);
        w.Set(cam_vt + 0x58, Main + live::PinCameraComp.offset);
        w.Set(cam_comp + 0x298, cam);
        State(cam + 0x408, names + 0x100, text + 0x40, camera);
    }
    void TornGrid() {
        w.Set(uint64_t{0x100023100}, int32_t{99});
    }
    void Phone() {
        const uint64_t table = PinData(g, live::PinAppTable, 0, 1), order = PinData(g, live::PinAppOrder, 0, 1);
        const uint64_t frames = PinData(g, live::PinAppFrame, 3, 4), text = Free + 0x600;
        for (int k = 0; k < 18; ++k) {
            const std::string label = std::to_string(1000 + k), flag = "Flag" + std::to_string(k);
            w.Set(order + k * 4, int32_t{17 - k});
            w.Set(frames + k * 4, static_cast<float>(k));
            w.Set(table + k * 0x38, int32_t{k});
            w.Set(table + k * 0x38 + 0x10, text + k * 0x20);
            w.Set(table + k * 0x38 + 0x20, text + k * 0x20 + 0x10);
            w.Put(text + k * 0x20, label.c_str(), label.size() + 1);
            w.Put(text + k * 0x20 + 0x10, flag.c_str(), flag.size() + 1);
        }
        const uint64_t dev = 0x100020000, root = 0x100021000, seq = 0x100022000, arr = 0x100023000, menu = 0x100030000;
        w.zeros.emplace_back(dev, 0x5000);
        w.zeros.emplace_back(menu, 0x1D000);
        w.Set(PinData(g, live::PinDeviceSeq, 0, 1), dev);
        State(dev + 0x440, arr + 0x800, Free + 0xA00, "cIdle");
        w.Set(PinData(g, live::PinPhoneRoot, 0, 1), root);
        w.Set(root + 0x90, seq);
        w.Set(seq, PinData(g, live::PinPhoneSeqVt, 0, 1));
        w.Set(seq + 0x228, int32_t{2});
        w.Set(seq + 0x308, int32_t{1});
        w.Set(seq + 0x2b4, int32_t{1});
        w.Set(seq + 0x230, arr);
        for (int k = 0; k < 2; ++k) {
            w.Set(arr + k * 8, arr + 0x100 + k * 8);
            w.Set(arr + 0x100 + k * 8, int32_t{k + 3});
        }
        w.Set(root + 0x88, menu);
        w.Set(menu, PinData(g, live::PinPocketVt, 0, 1));
        w.Set(menu + 0x1c515, uint8_t{7});
        State(menu + 0x1a8, arr + 0x900, Free + 0xA40, "cLookPlayerInfo");
    }
    void Amount(uint64_t at, uint32_t value) {
        const uint32_t enc = value - 0x80E32B11u;
        const uint8_t sum = static_cast<uint8_t>(enc + (enc >> 8) + (enc >> 16) + (enc >> 24) - 0x2D);
        w.Set(at, enc);
        w.Set(at + 4, uint32_t{29} << 16 | uint32_t{sum} << 24);
    }
    void Everything() {
        Visitors();
        w.Set(Tree + 0x70 + 0x1bf240, uint64_t{live::M::VisitorNpc});
        w.Set(Tree + 0x70 + 0x1bf248, Data);
        for (int k = 0; k < 7; ++k)
            w.Set(Data + live::M::VisitorNpc + k * 4, int32_t{4});
        w.Put(PinData(g, live::PinVisitorGst, 9, 10), "gst1", 5);
        Actor("cat02", 400.f, 500.f);
        w.Put(Free + 0x3c0, "cReaction", 10);
        Player("cDemoTalk", "cItemMenu");
        Phone();
        namespace M = live::M;
        namespace P = live::P;
        for (const uint32_t at : {P::ItemBag, P::ItemPocket, P::WornSlots[0], P::WornSlots[7], P::Fish, P::Insect, P::Dive, P::Chest})
            w.Set(PersonA + at, uint16_t{2215});
        for (const uint32_t at : {0x67C75u, 0x67D4Bu, 0x67DCCu, P::RecipeCollect, P::RecipeMade + 1, P::RecipeNew + 2, P::RecipeFav + 3,
                                  P::EntryDaily + 9, P::RewardDaily + 9, P::BonusDaily + 9, P::EventFlag + 6, P::EventFlag + 430 * 2})
            w.Set(PersonA + at, uint8_t{1});
        w.Set(PersonA + P::LifeSupport + 18, uint16_t{4});
        w.Set(PersonA + P::PlayerId, uint32_t{77});
        w.Set(PersonA + P::ProfileBirthday, uint16_t{0x0503});
        w.Set(PersonA + P::ProfileStamp, uint32_t{0x0A0207E8});
        w.Set(PersonA + P::ChestOpen, uint32_t{800});
        Amount(PersonA + P::Wallet, 1234);
        Amount(PersonA + P::MilesNow, 2345);
        Amount(PersonA + P::Savings, 3456);
        w.Set(Data + M::PlayerHouses, uint32_t{3});
        Amount(Data + M::PlayerHouses + 0x10, 4567);
        Amount(Data + M::PlayerHouses + 0x18, 5678);
        for (const uint32_t at : {M::StockCatalog, M::StockLeif, M::StockRedd, M::StockTailor, M::StockCranny, M::StockCranny + 6 * M::StockCrannyStride,
                                  M::MuseumItems, M::LandMaking, M::FieldBlocks, M::Structures})
            w.Set(Data + at, uint16_t{2215});
        w.Set(Data + M::WeatherToday, int32_t{3});
        w.Set(Data + M::Villager, uint8_t{4});
        w.Set(Data + M::Villager + M::VillagerBirthDate, uint32_t{0x0A0207E8});
        for (int k = 0; k < 16; ++k)
            w.Set(Data + M::ShopKabu + k * 4, uint32_t{90} + k);
    }
    live::LiveSnapshot& Tick(int64_t ms = 16) {
        live::Need need;
        need.chest = need.today = true;
        return Tick(need, ms);
    }
    live::LiveSnapshot& Tick(const live::Need& need, int64_t ms = 16) {
        live::now_offset_ms += ms;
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

void AnotherIslandTakesTheGroundWithIt() {
    Game a;
    a.Everything();
    live::Need map, other;
    other.island = other.residents = false;
    a.Tick(map);
    CHECK(a.snap.island_rev && a.snap.land_making.size() == live::M::LandMakingSize && !a.snap.field_blocks.empty());
    a.Tick(other);
    CHECK(a.snap.island_rev && !a.snap.land_making.empty());
    a.Land(78);
    a.Tick(other);
    CHECK(!a.snap.island_rev && a.snap.land_making.empty() && a.snap.field_blocks.empty());
    a.w.broken = {Data + live::M::LandMaking};
    a.Tick(map);
    CHECK(!a.snap.island_rev && a.snap.land_making.empty() && a.snap.field_blocks.empty());
    a.w.broken.clear();
    a.Tick(map);
    CHECK(a.snap.island_rev > 1 && a.snap.land_making.size() == live::M::LandMakingSize && !a.snap.field_blocks.empty());
}

void ATourReadsItsVillagerUnderEveryTab() {
    for (int page = 1; page <= 6; ++page) {
        Game a;
        a.w.Put(Free + 0x200, "MysteryTour", 12);
        a.Actor("cat02", 400.f, 500.f);
        a.Tick(page_read::Wanted(page, false));
        const auto& s = a.Tick(page_read::Wanted(page, false));
        CHECK(s.stage_name == "MysteryTour" && s.villagers_ok);
        CHECK(s.villagers.size() == 1 && std::string_view{s.villagers[0].label} == "cat02");
        CHECK(!s.villagers.empty() && s.villagers[0].x == 400.f && s.villagers[0].z == 500.f);
    }
}

std::string Text(const live::Item& i) {
    return std::to_string(i.id) + '.' + std::to_string(i.sys) + '.' + std::to_string(i.add) + '.' + std::to_string(i.free) + '.' +
           std::to_string(i.fav);
}

std::string Text(const std::string& s) {
    return s;
}

std::string Text(const live::StateName& s) {
    return s.name;
}

template <class T>
    requires std::is_arithmetic_v<T>
std::string Text(T v) {
    return std::to_string(v);
}

template <class List>
    requires requires(const List& l) { l.empty(), Text(*l.begin()); } && (!std::is_same_v<List, std::string>)
std::string Text(const List& list) {
    std::string all;
    for (const auto& v : list)
        all += Text(v) + ',';
    return std::to_string(list.size()) + ':' + std::to_string(std::hash<std::string>{}(all));
}

std::string Read(const live::LiveSnapshot& s) {
    std::string o;
    const auto part = [&](const char* name, const auto&... v) {
        o += name;
        ((o += ' ' + Text(v)), ...);
        o += '\n';
    };
    part("pockets", s.pockets_ok, s.pocket_slots, s.pockets, s.worn, s.wallet, s.bag_cursor, s.worn_open);
    part("money", s.miles, s.bank, s.house_level, s.house_loan, s.house_paid, s.chest_cap);
    part("chest", s.storage_idle, s.chest, s.chest_hash);
    part("museum", s.donated_ok, s.donated);
    part("caught", s.caught[0], s.caught[1], s.caught[2]);
    part("recipes", s.recipes_ok, s.recipe_collect, s.recipe_made, s.recipe_new, s.recipe_fav);
    part("flags", s.flags_ok, s.event_flags, s.wish);
    part("today", s.weather_today, s.visitor_ok, s.visitor_today, s.visitor_wday, s.visitor_label);
    part("stock", s.stock_ok, s.stock_catalog, s.stock_leif, s.stock_redd, s.stock_tailor, s.cranny_ok);
    for (const auto& day : s.stock_cranny)
        part("shelf", day);
    part("kabu", s.kabu_ok, s.kabu_sun, s.kabu, s.kabu_pat);
    part("miles", s.nmp_order, s.nmp_flags, s.nmp_reward, s.nmp_bonus);
    part("person", s.birth_m, s.birth_d, s.reg_y, s.reg_m, s.reg_d, s.fruit);
    part("island", s.structures, s.land_making, s.field_blocks, s.island_rev, s.residents_ok);
    for (const auto& r : s.residents)
        part("resident", r.present, r.species, r.variant, r.personality, r.born_ok, r.born_y, r.born_m, r.born_d);
    part("scene", s.phone_ok, s.player_ok, s.camera_ok, s.player_gone, s.scene_ok, s.free, s.phone_open, s.bag_open, s.loading);
    part("states", s.phone, s.player, s.camera, s.actor_at, s.talk_label, s.talk_near);
    part("villagers", s.villagers_ok, s.villagers.size());
    for (const auto& v : s.villagers)
        part("villager", std::string{v.label}, v.x, v.z);
    part("phone", s.phone_ui.ok, s.phone_ui.ids, s.phone_ui.count, s.phone_ui.cursor, s.phone_ui.page, s.phone_ui.pages, s.phone_ui_torn);
    for (const auto& d : s.app_defs)
        part("app", d.id, d.label, d.flag, d.frame);
    return o;
}

std::string Apart(const std::string& a, const std::string& b) {
    std::string o = "\n";
    for (size_t at = 0; at < a.size();) {
        const size_t end = a.find('\n', at) + 1;
        const std::string line = a.substr(at, end - at);
        if (b.find(line) == std::string::npos)
            o += line;
        at = end;
    }
    return o;
}

void TheLabLeavesOutWhatTheReaderLeavesAlone() {
    bool live::Need::*const parts[] = {
        &live::Need::pockets, &live::Need::money, &live::Need::critters, &live::Need::recipes, &live::Need::today,
        &live::Need::island, &live::Need::residents, &live::Need::scene, &live::Need::profile, &live::Need::chest,
        &live::Need::phone, &live::Need::kabu, &live::Need::villagers, &live::Need::museum, &live::Need::wish};
    CHECK(sizeof(live::Need) == std::size(parts));
    int cut = 0;
    std::string given;
    for (const auto [alone, torn] : {std::pair{false, false}, {true, false}, {false, true}, {true, true}})
        for (const auto& part : parts) {
            live::Need all, need;
            for (const auto p : parts)
                all.*p = true, need.*p = !alone;
            need.*part = alone;
            Game whole, less;
            for (Game* a : {&whole, &less}) {
                a->Visitors();
                a->Everything();
                if (torn)
                    a->TornGrid();
                a->Tick(a == &whole ? all : need);
            }
            const std::string full = Read(whole.snap);
            need.Leave(whole.snap);
            if (Read(whole.snap) != Read(less.snap))
                std::printf("%d %zd\n%s", alone, &part - parts, Apart(Read(whole.snap), Read(less.snap)).c_str());
            CHECK(Read(whole.snap) == Read(less.snap));
            cut += full != Read(whole.snap);
            if (!alone)
                given += Apart(full, Read(live::LiveSnapshot{}));
        }
    CHECK(cut >= 40);
    for (const char* name : {"pockets", "money", "chest", "museum", "caught", "recipes", "flags", "today", "stock", "shelf", "kabu", "miles",
                             "person", "island", "resident", "scene", "states", "villager", "phone", "app"})
        CHECK(given.find(std::string{"\n"} + name + ' ') != std::string::npos);
    Game all;
    all.Everything();
    live::Need need;
    for (const auto p : parts)
        need.*p = true;
    const auto& s = all.Tick(need);
    CHECK(s.wallet == 1234 && s.miles == 2345 && s.bank == 3456 && s.house_level == 3 && s.house_loan == 4567 && s.house_paid == 5678);
    CHECK(s.bag_cursor == 7 && s.worn_open && s.talk_label == "cat02" && s.visitor_label == "gst1" && s.birth_m == 3 && s.birth_d == 5);
    CHECK(s.phone_ui.ok && s.phone_ui.ids == std::vector<int>{3, 4} && s.app_defs.size() == 18 && s.app_defs[0].label == "1017");
}

int main() {
    AGameThatStartsLateIsRead();
    OneFailedReadOfTheCodeEndsNothing();
    AClosedGameIsGone();
    OneFailedReadOfAPinKeepsTheReaders();
    AnotherIslandForgetsTheOldOne();
    AnotherPlayerIsReadAtOnce();
    AHeldClockFindsNoVisitors();
    AnotherIslandTakesTheGroundWithIt();
    ATourReadsItsVillagerUnderEveryTab();
    TheLabLeavesOutWhatTheReaderLeavesAlone();
    std::printf(fails ? "%d checks failed\n" : "acnh_live_reader_test: all passed\n", fails);
    return fails != 0;
}
