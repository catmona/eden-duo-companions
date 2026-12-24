// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#include "acnh_bag.h"
#include "acnh_catalog.h"
#include "acnh_live.h"
#include "acnh_pins.h"
#include "acnh_test_world.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace acnh;

namespace {
using BagPin = CodePin;
#include "acnh_bag_pins.inc"

uint64_t clock_ms = 100000;
constexpr uint64_t Main = 0x80000000, MainSize = 0x6000000;
constexpr uint64_t Per = 0x100000000, Actor = 0x110000000, Hands = 0x111000000, Comp = 0x112000000;
constexpr uint64_t RecPtr = 0x113000000, Rec = 0x114000000, Masks = 0x115000000;

std::vector<uint64_t> refused;
int refuse_batch = 0;
std::function<void(const EdenDsmodWriteOp&)> before_write;

EdenDsmodBool WriteBatch(void* u, const EdenDsmodWriteOp* ops, uint32_t n) {
    World& w = *static_cast<World*>(u);
    if (refuse_batch > 0 && --refuse_batch == 0)
        return false;
    if (before_write)
        before_write(ops[0]);
    for (uint32_t i = 0; i < n; ++i)
        for (const uint64_t at : refused)
            if (ops[i].address == at)
                return false;
    for (uint32_t i = 0; i < n; ++i) {
        std::vector<uint8_t> now(ops[i].size);
        if (!w.Read(ops[i].address, now.data(), now.size()) ||
            (ops[i].expect && std::memcmp(now.data(), ops[i].expect, now.size()) != 0))
            return false;
    }
    for (uint32_t i = 0; i < n; ++i)
        w.Put(ops[i].address, ops[i].value, ops[i].size);
    ++w.writes;
    return true;
}

const BagPin* const Pins[] = {
    &PinBagSwap,     &PinBagSwapFav, &PinToolSet,      &PinToolSetIndex, &PinHoldBits,
    &PinItemRow,     &PinOutfitRow,  &PinOutfitClass,  &PinOutfitClass2, &PinEffItem,
    &PinWrapColor,   &PinToolComp,   &PinCompSetItem,  &PinEquipNet,     &PinNetRec,
    &PinReqOverride, &PinHoldCmd,    &PinHoldDispatch, &PinHoldF2,       &PinHoldF1,
    &PinKindOk,      &PinHandTool,   &PinSession,      &PinSessionMode,  &PinCycleRec,
    &PinCycleStart,  &PinCycleTake,  &PinCyclePoll,    &PinPadCycle,     &PinPocketSlot,
    &PinPocketVt,    &PinPocketSm,   &PinPocketCursor, &PinPocketCmd};

constexpr bag::Item8 Net{0x54, 0x08, 0, 0, 0, 0, 0, 0}, Rod{0x55, 0x08, 0, 0, 0, 0, 0, 0},
    OldRod{0x56, 0x08, 0, 0, 0, 0, 0, 0};
constexpr uint64_t Tables = 0x120000000;
constexpr uint32_t RodClass = 2, NetClass = 3;
alignas(Catalog) unsigned char catalog_bytes[sizeof(Catalog)];

struct Game {
    World w;
    EdenDsmodHostApi host{};
    live::Guest g{host};
    bag::Writer writer;

    explicit Game(bool tools = false) : writer{tools ? reinterpret_cast<Catalog*>(catalog_bytes) : nullptr} {
        host.userdata = &w;
        host.main_base = Main, host.main_size = MainSize;
        host.read_memory = WorldRead;
        host.publish_i64 = WorldI64;
        EdenDsmodHostWriteApi api{};
        api.userdata = &w;
        api.write_batch = WriteBatch;
        writer.SetWriteApi(api);
        for (const BagPin* p : Pins)
            w.Put(Main + p->offset, p->words.data(), p->words.size() * 4);
        const auto global = [&](const BagPin& p, size_t a, size_t b, uint64_t v) {
            w.Set(PinData(g, p, a, b), v);
        };
        global(PinHoldF2, 127, 128, 1);
        global(PinHoldF2, 138, 140, Masks);
        w.Set(Masks + 8, uint64_t{0});
        global(PinSession, 0, 1, 0);
        global(PinCycleRec, 4, 6, RecPtr);
        w.Set(RecPtr, Rec);
        global(PinNetRec, 8, 9, 0);
        w.Set(Rec, uint64_t{0});
        w.Set(Rec + 0x13d4, uint32_t{0x00010001});
        w.Set(Actor + 0x298, Hands);
        w.Set(Hands + 0x1480, Comp);
        for (int i = 0; i < 20; ++i) {
            w.Put(Per + bag::ItemPocket + i * 8, bag::EmptyItem.data(), 8);
            w.Put(Per + bag::ItemBag + i * 8, bag::EmptyItem.data(), 8);
            w.Set(Per + bag::ItemPocket + bag::HolderFav + i, bag::NoFav);
            w.Set(Per + bag::ItemBag + bag::HolderFav + i, bag::NoFav);
        }
        w.Set(Per + bag::ItemPocket + bag::HolderCount, uint32_t{20});
        w.Set(Per + bag::ItemBag + bag::HolderCount, uint32_t{20});
        w.Put(Per + bag::ItemPocket, Net.data(), 8);
        w.Put(Per + bag::ItemPocket + 8, Rod.data(), 8);
        w.Put(Per + bag::ToolItem, Net.data(), 8);
        w.Set(Per + bag::ToolLink, uint16_t{0});
        w.Put(Comp + bag::CompItem, Net.data(), 8);
        if (tools)
            TwoRods();
    }

    uint64_t Rows(uint64_t at, uint32_t n) {
        w.Set(at, n);
        w.Set(at + 4, uint32_t{8});
        w.Set(at + 8, uint32_t{1});
        for (uint32_t i = 0; i < n; ++i)
            w.Set(at + 0x14 + i * 8, 0x14 + i * 8);
        return at + 0x14;
    }
    void Words(uint64_t at, std::initializer_list<uint16_t> list) {
        w.Set(at, static_cast<uint32_t>(list.size()));
        w.Set(at + 8, at + 0x40);
        uint64_t to = at + 0x40;
        for (const uint16_t v : list)
            w.Set(to, v), to += 2;
    }
    void TwoRods() {
        const auto at = [&](const BagPin& p, size_t a, size_t b) { return PinData(g, p, a, b); };
        w.Set(Masks + 8, uint64_t{2});
        for (int i = 0; i < 20; ++i)
            for (const BagPin* p : {&PinWrapColor, &PinEffItem})
                w.Set(at(*p, p == &PinWrapColor ? 5 : 29, p == &PinWrapColor ? 6 : 30) + i * 4, uint32_t{0});
        for (int i = 0; i < 4; ++i)
            w.Set(at(PinEffItem, 46, 47) + i * 4, uint32_t{0});
        const uint64_t items = Tables, item_rows = Rows(Tables + 0x1000, 3), kinds = Tables + 0x2000;
        const uint64_t outfits = Tables + 0x3000, info = Tables + 0x4000, info_rows = Rows(Tables + 0x5000, 3);
        w.Set(at(PinItemRow, 0, 2), Tables + 0x6000);
        w.Set(Tables + 0x6000, items);
        w.Set(items + 0x1f8, uint16_t{0x854});
        w.Set(items + 0x1d8, uint32_t{3});
        w.Set(items + 0x1e0, Tables + 0x7000);
        w.Set(info + 0x1b0, uint32_t{3});
        w.Set(info + 0x1b8, Tables + 0x8000);
        w.Set(info + 0x1c0, int32_t{3});
        for (int i = 0; i < 3; ++i) {
            w.Set(Tables + 0x7000 + i * 8, item_rows + i * 8);
            w.Set(Tables + 0x8000 + i * 8, info_rows + i * 8);
        }
        Words(kinds, {1, 1, 1});
        Words(outfits, {1, 2, 2});
        w.Set(at(PinHoldCmd, 92, 93), kinds);
        w.Set(at(PinOutfitRow, 24, 25), outfits);
        w.Set(at(PinOutfitClass, 0, 1), info);
        Words(at(PinOutfitClass2, 0, 1), {0, NetClass, RodClass});
        w.Put(Per + bag::ItemPocket + 16, OldRod.data(), 8);
    }

    static live::LiveSnapshot Outside() {
        live::LiveSnapshot s;
        s.save_ok = s.personal_ok = true;
        s.personal_at = Per, s.actor_at = Actor, s.player_no = 0;
        s.stage_name = "MainField", s.stage_ok = true;
        s.scene_ok = s.phone_ok = s.player_ok = s.camera_ok = true;
        s.player = {0, "cWait"}, s.camera = {0, "cNormalField"}, s.phone = {0, "cIdle"};
        s.free = true;
        return s;
    }
    static live::LiveSnapshot Held() {
        live::LiveSnapshot s = Outside();
        s.stage_name.clear();
        s.scene_id = -1;
        return s;
    }

    void Tick(const live::LiveSnapshot& s, uint64_t ms = 16) {
        clock_ms += ms;
        writer.Sample(host, g, live::Now{s}, 0, true, false);
    }
    bool Do(const char* name, int64_t arg = 0) {
        bool handled = false;
        const bool ok = writer.Action(name, arg, handled);
        CHECK(handled);
        return ok;
    }
    bool Presses() {
        if (!writer.DriveBusy())
            return false;
        for (const char* b : {"a", "b", "x", "zl", "up", "down", "left", "right", "l", "r"})
            if (w.i64[std::string{"pdrv."} + b])
                return true;
        return false;
    }
    uint32_t Request() {
        return w.Get<uint32_t>(Rec + 0x4e0);
    }
    bag::Item8 Pocket(int slot, uint64_t per = Per) {
        return w.Get<bag::Item8>(per + bag::ItemPocket + slot * 8);
    }
    bag::Item8 Hand() {
        return w.Get<bag::Item8>(Comp + bag::CompItem);
    }
};

void AReadPlaceLetsThePlayerChangeTools() {
    Game a;
    a.Tick(Game::Outside());
    CHECK(a.w.i64["equip.can"] == 1 && a.w.i64["equip.drive"] == 1);
    CHECK(a.Do("bag_unequip"));
    for (int i = 0; i < 8; ++i)
        a.Tick(Game::Outside());
    CHECK(a.writer.DriveBusy() && a.Request() == 1 && a.w.writes == 1);
    Game b;
    b.Tick(Game::Outside());
    CHECK(b.Do("bag_equip", 1));
    b.Tick(Game::Outside());
    CHECK(b.writer.DriveBusy());
}

void AHeldPlaceRefusesTools() {
    Game a;
    a.Tick(Game::Held());
    CHECK(a.w.i64["equip.can"] == 0 && a.w.i64["equip.drive"] == 0);
    CHECK(!a.Do("bag_unequip"));
    CHECK(!a.Do("bag_equip", 1));
    CHECK(!a.Do("bag_drop_0", 100));
    for (int i = 0; i < 8; ++i)
        a.Tick(Game::Held());
    CHECK(!a.writer.DriveBusy() && a.w.writes == 0 && a.Request() == 0 && a.Hand() == Net);
}

void AQueuedRequestIsRefusedWhenThePlaceIsNotRead() {
    for (const char* name : {"bag_unequip", "bag_equip"}) {
        Game a;
        a.Tick(Game::Outside());
        CHECK(a.Do(name, 1));
        for (int i = 0; i < 8; ++i)
            a.Tick(Game::Held());
        CHECK(!a.writer.DriveBusy() && a.w.writes == 0 && a.Request() == 0 && a.Hand() == Net);
    }
}

struct Lost {
    const char* what;
    bool wait;
    void (*make)(Game&, live::LiveSnapshot&);
};
constexpr uint64_t OtherPer = 0x130000000, OtherActor = 0x140000000, OtherTable = 0x150000000;
void Valid(Game& a, bool on) {
    a.w.Set(Rec + 0x13d4, on ? uint32_t{0x00010001} : uint32_t{0});
}
void OtherSave(Game& a, live::LiveSnapshot& s) {
    for (uint64_t at = 0; at < 0x1000; at += 8)
        for (const uint64_t part : {bag::ItemBag, bag::ItemPocket, bag::ToolItem})
            a.w.Set(OtherPer + part + at, a.w.At(Per + part + at, false) ? a.w.Get<uint64_t>(Per + part + at) : 0);
    s.personal_at = OtherPer;
}
const Lost Losses[] = {
    {"place", false, [](Game&, live::LiveSnapshot& s) { s.stage_name.clear(); }},
    {"actor", false, [](Game&, live::LiveSnapshot& s) { s.actor_at = 0; }},
    {"other actor", false, [](Game&, live::LiveSnapshot& s) { s.actor_at = OtherActor; }},
    {"save", true, [](Game&, live::LiveSnapshot& s) { s.save_ok = s.personal_ok = false, s.personal_at = 0; }},
    {"record", true, [](Game& a, live::LiveSnapshot&) { Valid(a, false); }},
    {"player number", true, [](Game&, live::LiveSnapshot& s) { s.player_no = -1; }},
};

void ADriveThatLosesAReadCleansUp() {
    for (const Lost& l : Losses)
        for (const bool rods : {false, true})
            for (int ticks = 4; ticks <= 7; ++ticks)
                for (const int gap : {1, 40}) {
                    const int before = fails;
                    Game a{rods};
                    a.Tick(Game::Outside());
                    CHECK(rods ? a.Do("bag_equip", 2) : a.Do("bag_unequip"));
                    for (int i = 0; i < ticks; ++i)
                        a.Tick(Game::Outside());
                    CHECK(a.writer.DriveBusy() && a.Request() == (rods ? RodClass : 1));
                    CHECK(!rods || (a.Pocket(1) == OldRod && a.Pocket(2) == Rod));
                    bool pressed = false;
                    for (int i = 0; i < gap; ++i) {
                        auto s = Game::Outside();
                        l.make(a, s);
                        a.Tick(s, gap > 1 ? 500 : 16);
                        pressed = pressed || a.Presses();
                        if (!l.wait)
                            CHECK(!a.writer.DriveBusy() && a.Request() == 0);
                    }
                    Valid(a, true);
                    for (int i = 0; i < 8; ++i) {
                        a.Tick(Game::Outside());
                        pressed = pressed || a.Presses();
                    }
                    CHECK(!pressed && !a.writer.DriveBusy() && a.Request() == 0 && a.Hand() == Net);
                    CHECK(a.Pocket(1) == Rod && (!rods || a.Pocket(2) == OldRod));
                    if (fails != before)
                        std::printf("  with the %s unread for %d ticks, rods=%d, after %d ticks: busy=%d request=%u pressed=%d\n",
                                    l.what, gap, rods, ticks, a.writer.DriveBusy(), a.Request(), pressed);
                }
}

void ARecordThatCannotBeWrittenKeepsTheSwap() {
    Game a{true};
    a.Tick(Game::Outside());
    CHECK(a.Do("bag_equip", 2));
    for (int i = 0; i < 5; ++i)
        a.Tick(Game::Outside());
    a.w.broken = {Rec + 0x4e0};
    for (int i = 0; i < 65; ++i)
        a.Tick(Game::Outside(), 500);
    a.w.broken.clear();
    CHECK(!a.writer.DriveBusy());
    CHECK((a.Request() == 0) == (a.Pocket(1) == Rod));
}

void ATimedOutPressTakesTheRequestBackFirst() {
    constexpr bag::Item8 Shell{0x77, 0x07, 0, 0, 0, 0, 0, 0};
    Game a{true};
    a.Tick(Game::Outside());
    CHECK(a.Do("bag_equip", 2));
    for (int i = 0; i < 5; ++i)
        a.Tick(Game::Outside());
    CHECK(a.Request() == RodClass && a.Pocket(2) == Rod);
    a.w.Put(Per + bag::ItemPocket + 16, Shell.data(), 8);
    int ticks = 0;
    while (ticks < 1200 && a.Request())
        a.Tick(Game::Outside()), ++ticks;
    CHECK(ticks < 1200 && a.writer.DriveBusy());
}

void AnEndlessGapEndsTheDrive() {
    for (const Lost& l : Losses) {
        if (!l.wait)
            continue;
        const bool pockets = std::string_view{l.what} != "save";
        Game a{true};
        a.Tick(Game::Outside());
        CHECK(a.Do("bag_equip", 2));
        for (int i = 0; i < 5; ++i)
            a.Tick(Game::Outside());
        CHECK(a.Request() == RodClass && a.Pocket(1) == OldRod);
        int ticks = 0;
        while (ticks < 200 && a.writer.DriveBusy()) {
            auto s = Game::Outside();
            l.make(a, s);
            a.Tick(s, 500);
            ++ticks;
        }
        CHECK(ticks >= 55 && ticks <= 65);
        CHECK(a.Request() == (pockets ? 0 : RodClass));
        CHECK(a.Pocket(1) == (pockets ? Rod : OldRod) && a.Pocket(2) == (pockets ? OldRod : Rod));
        Valid(a, true);
        for (int i = 0; i < 4; ++i)
            a.Tick(Game::Outside());
        CHECK(a.w.i64["bag.can_write"] == 1 && !a.Presses() && a.Do("bag_move", 0 * 64 + 5));
    }
}

void ARequestGoesFirstWhenTheSwapCannotBeUndone() {
    constexpr bag::Item8 Shell{0x77, 0x07, 0, 0, 0, 0, 0, 0};
    for (const bool back : {true, false}) {
        Game a{true};
        a.Tick(Game::Outside());
        CHECK(a.Do("bag_equip", 2));
        for (int i = 0; i < 5; ++i)
            a.Tick(Game::Outside());
        CHECK(a.Request() == RodClass && a.Pocket(1) == OldRod && a.Pocket(2) == Rod);
        a.w.Put(Per + bag::ItemPocket + 16, Shell.data(), 8);
        a.Tick(Game::Held());
        CHECK(a.writer.DriveBusy() && a.Request() == 0 && a.Pocket(1) == OldRod);
        if (back)
            a.w.Put(Per + bag::ItemPocket + 16, Rod.data(), 8);
        for (int i = 0; i < (back ? 2 : 70); ++i)
            a.Tick(Game::Held(), 500);
        CHECK(!a.writer.DriveBusy() && a.Request() == 0);
        CHECK(back ? a.Pocket(1) == Rod && a.Pocket(2) == OldRod : a.Pocket(1) == OldRod && a.Pocket(2) == Shell);
    }
}

void OneFailedReadOfTheCodeKeepsTheTools() {
    for (const BagPin* p : Pins) {
        Game a;
        a.w.broken = {Main + p->offset};
        a.Tick(Game::Outside());
        CHECK(a.w.i64["equip.can"] == 0);
        a.w.broken.clear();
        a.Tick(Game::Outside());
        if (!a.w.i64["equip.can"]) {
            std::printf("FAIL the code at %s could not be read in the first tick: tool changes stay off\n", p->name);
            ++fails;
        }
    }
    Game b;
    b.w.Set(Main + Pins[0]->offset, uint32_t{0});
    for (int i = 0; i < 3; ++i)
        b.Tick(Game::Outside());
    CHECK(b.w.i64["equip.can"] == 0);
}

void End(bag::Writer& w) {
    std::destroy_at(&w);
    std::construct_at(&w, nullptr);
}

void AReloadTakesTheDriveBack() {
    for (const bool rods : {false, true})
        for (const bool unread : {false, true}) {
            Game a{rods};
            a.Tick(Game::Outside());
            CHECK(rods ? a.Do("bag_equip", 2) : a.Do("bag_unequip"));
            for (int i = 0; i < 5; ++i)
                a.Tick(Game::Outside());
            CHECK(a.writer.DriveBusy() && a.Request() != 0);
            if (unread) {
                auto s = Game::Outside();
                s.save_ok = s.personal_ok = false, s.personal_at = 0;
                a.Tick(s);
            }
            const int writes = a.w.writes;
            End(a.writer);
            if (unread)
                CHECK(a.w.writes == writes && a.Request() != 0);
            else
                CHECK(a.Request() == 0 && a.Pocket(1) == Rod && (!rods || a.Pocket(2) == OldRod) && a.Hand() == Net);
        }
    Game idle;
    idle.Tick(Game::Outside());
    End(idle.writer);
    CHECK(idle.w.writes == 0);
}

void Hold(Game& a, bag::Item8 item, int slot) {
    a.w.Put(Per + bag::ToolItem, item.data(), 8);
    a.w.Set(Per + bag::ToolLink, static_cast<uint16_t>(slot << 8));
    a.w.Put(Comp + bag::CompItem, item.data(), 8);
}

bool ToolInItsSlot(Game& a) {
    return a.Pocket(a.w.Get<uint16_t>(Per + bag::ToolLink) >> 8) == a.w.Get<bag::Item8>(Per + bag::ToolItem);
}

int CountRods(Game& a) {
    int n = 0;
    for (int i = 0; i < 20; ++i)
        n += (a.Pocket(i) == Rod) + (a.Pocket(i) == OldRod);
    return n;
}

Game& Swapped(Game& a) {
    a.Tick(Game::Outside());
    CHECK(a.Do("bag_equip", 2));
    for (int i = 0; i < 5; ++i)
        a.Tick(Game::Outside());
    CHECK(a.Request() == RodClass && a.Pocket(1) == OldRod && a.Pocket(2) == Rod);
    return a;
}

void AToolTakenDuringTheUndoKeepsItsSlot() {
    enum Way { Cancelled, TimedOut, Ended, Unread, Ways };
    static const char* const What[Ways] = {"cancelled", "timed out", "module gone", "record unread to the end"};
    enum When { FirstRead = 1, SecondRead = 2, Write = 3 };
    for (int way = 0; way < Ways; ++way)
        for (const int when : {FirstRead, SecondRead, Write})
            for (const int later : {0, 1, 2, -1}) {
                if ((way == TimedOut && when == FirstRead) || (way == Unread && when == SecondRead))
                    continue;
                Game a{true};
                Swapped(a);
                int reads = 0, clear_at = -1, tick = 0;
                const auto take = [&] {
                    clear_at = tick;
                    a.w.Set(Rec + 0x4e0, uint32_t{0});
                    if (later == 0)
                        Hold(a, OldRod, 1);
                };
                a.w.before_read = [&](uint64_t at) {
                    if (at == Rec + 0x4e0 && clear_at < 0 && ++reads == when)
                        take();
                };
                before_write = [&](const EdenDsmodWriteOp& op) {
                    if (op.address == Rec + 0x4e0 && clear_at < 0 && when == Write)
                        take();
                };
                if (way == Unread)
                    Valid(a, false);
                if (way == Ended)
                    End(a.writer);
                for (; tick < 2500 && (a.writer.DriveBusy() || (later > 0 && clear_at >= 0 && tick <= clear_at + later)); ++tick) {
                    if (later > 0 && clear_at >= 0 && tick == clear_at + later)
                        Hold(a, OldRod, 1);
                    reads = 0;
                    a.Tick(way == Cancelled ? Game::Held() : Game::Outside(), way == Unread ? 500 : 16);
                }
                a.w.before_read = nullptr, before_write = nullptr;
                const bool back = a.Pocket(1) == Rod && a.Pocket(2) == OldRod, stays = a.Pocket(1) == OldRod && a.Pocket(2) == Rod;
                const bool may_stay = later == -1 || (way == Ended && later != 0);
                if (clear_at < 0 || a.writer.DriveBusy() || a.Request() || !ToolInItsSlot(a) || CountRods(a) != 2 || !(back || (may_stay && stays)) ||
                    (later == -1 && !stays)) {
                    std::printf("FAIL %s, the game clears the request at %s %d and links the tool %d ticks later: cleared=%d busy=%d request=%u, %s, the linked slot holds %s\n", What[way],
                                when == Write ? "write" : "read", when == Write ? 1 : when, later, clear_at >= 0, a.writer.DriveBusy(), a.Request(),
                                back ? "swapped back" : "left swapped", ToolInItsSlot(a) ? "the tool" : "another item");
                    ++fails;
                }
            }
}

void AToolPutAwayAfterTheTakeIsNotWaitedFor() {
    Game a{true};
    Swapped(a);
    a.w.Set(Rec + 0x4e0, uint32_t{0});
    Hold(a, OldRod, 1);
    a.w.before_read = [&, n = 0](uint64_t at) mutable {
        if (at == Rec + 0x4e0 && n++ == 0)
            Hold(a, Net, 0);
    };
    int ticks = 0;
    for (; ticks < 400 && a.writer.DriveBusy(); ++ticks) {
        a.Tick(Game::Outside());
        CHECK(ToolInItsSlot(a));
    }
    CHECK(ticks < 400 && a.Pocket(1) == Rod && a.Pocket(2) == OldRod);
    for (int i = 0; i < 300; ++i)
        a.Tick(Game::Outside());
    CHECK(a.Hand() == Net && ToolInItsSlot(a));
}

struct Change {
    const char* what;
    const char* name;
    int slot;
    uint32_t request;
};
const Change Changes[] = {{"swap", "bag_equip", 2, RodClass}, {"no swap", "bag_equip", 1, RodClass}, {"put away", "bag_unequip", 0, 1}};

void AChangeThatNeverLinksEndsSoon() {
    for (const Change& c : Changes)
        for (const bool cancel : {false, true}) {
            Game a{true};
            a.Tick(Game::Outside());
            CHECK(a.Do(c.name, c.slot));
            for (int i = 0; i < 5; ++i)
                a.Tick(Game::Outside());
            CHECK(a.Request() == c.request);
            a.w.Set(Rec + 0x4e0, uint32_t{0});
            int ticks = 0;
            for (; ticks < 2500 && a.writer.DriveBusy(); ++ticks)
                a.Tick(cancel ? Game::Held() : Game::Outside());
            const int least = 180, most = cancel ? 200 : 400;
            // WHY: the game may still link the slot it was given, so without a link the two tools stay exchanged in the pockets
            const bool exchanged = a.Pocket(1) == OldRod && a.Pocket(2) == Rod, kept = a.Pocket(1) == Rod && a.Pocket(2) == OldRod;
            if (ticks < least || ticks > most || a.Hand() != Net || !ToolInItsSlot(a) || CountRods(a) != 2 || !(c.slot == 2 ? exchanged : kept)) {
                std::printf("FAIL %s, the game never links, cancelled=%d: busy for %d ticks, hand %s\n", c.what, cancel, ticks, a.Hand() == Net ? "as before" : "changed");
                ++fails;
            }
        }
}

void ACancelledChangeWaitsForItsLink() {
    for (const Change& c : Changes) {
        Game a{true};
        a.Tick(Game::Outside());
        CHECK(a.Do(c.name, c.slot));
        for (int i = 0; i < 5; ++i)
            a.Tick(Game::Outside());
        a.w.Set(Rec + 0x4e0, uint32_t{0});
        a.Tick(Game::Held());
        a.Tick(Game::Outside());
        const bool waits = a.writer.DriveBusy(), refused_move = !waits || !a.Do("bag_move", 1 * 64 + 5);
        if (c.request == 1) {
            Hold(a, bag::EmptyItem, 0xff);
        } else {
            Hold(a, a.Pocket(1), 1);
        }
        for (int i = 0; i < 3; ++i)
            a.Tick(Game::Outside());
        if (!waits || !refused_move || a.writer.DriveBusy() || a.Pocket(1) != Rod || a.Pocket(2) != OldRod || (c.request != 1 && !ToolInItsSlot(a))) {
            std::printf("FAIL %s, cancelled before the link: waits=%d, busy after the link=%d\n", c.what, waits, a.writer.DriveBusy());
            ++fails;
        }
    }
}

void AMoveChecksTheHeldTool() {
    for (const bool torn : {false, true}) {
        Game a{true};
        a.Tick(Game::Outside());
        CHECK(a.Do("bag_move", 1 * 64 + 5));
        a.w.before_read = [&, done = false](uint64_t at) mutable {
            if (at == (torn ? Per + bag::ToolLink : Rec + 0x4e0) && !std::exchange(done, true))
                Hold(a, Rod, 1);
        };
        a.Tick(Game::Outside());
        a.w.before_read = nullptr;
        CHECK(ToolInItsSlot(a) && CountRods(a) == 2);
    }
}

void AFirstSwapChecksTheHeldTool() {
    for (int at_tick = 0; at_tick < 6; ++at_tick) {
        Game a{true};
        a.Tick(Game::Outside());
        CHECK(a.Do("bag_equip", 2));
        for (int i = 0; i < 8; ++i) {
            a.w.before_read = [&](uint64_t at) {
                if (at == Rec + 0x4e0 && i == at_tick && a.Hand() == Net)
                    Hold(a, Rod, a.Pocket(1) == Rod ? 1 : 2);
            };
            a.Tick(Game::Outside());
            a.w.before_read = nullptr;
            CHECK(ToolInItsSlot(a) && CountRods(a) == 2);
        }
        CHECK(a.Hand() == Rod);
    }
}

void ADirectEquipChecksTheSlot() {
    Game a{true};
    a.w.Set(Rec + 0x4e0, uint32_t{9});
    a.Tick(Game::Outside());
    CHECK(a.Do("bag_equip", 1));
    a.w.before_read = [&, done = false](uint64_t at) mutable {
        if (at == Rec + 0x4e0 && !std::exchange(done, true))
            a.w.Put(Per + bag::ItemPocket + 8, bag::EmptyItem.data(), 8);
    };
    a.Tick(Game::Outside());
    a.w.before_read = nullptr;
    CHECK(!a.writer.DriveBusy() && ToolInItsSlot(a) && a.Hand() == Net);
    Game b{true};
    b.w.Set(Rec + 0x4e0, uint32_t{9});
    b.Tick(Game::Outside());
    CHECK(b.Do("bag_equip", 1));
    b.Tick(Game::Outside());
    CHECK(!b.writer.DriveBusy() && ToolInItsSlot(b) && b.Hand() == Rod);
}

void PocketsThatChangeDuringTheReadAreNotUsed() {
    Game a{true};
    a.Tick(Game::Outside());
    CHECK(a.Do("bag_move", 1 * 64 + 5));
    a.w.before_read = [&, n = 0](uint64_t at) mutable {
        if (at == Per + bag::ItemBag && ++n == 2)
            a.w.Put(Per + bag::ItemPocket + 8, bag::EmptyItem.data(), 8);
    };
    const int writes = a.w.writes;
    a.Tick(Game::Outside());
    a.w.before_read = nullptr;
    CHECK(a.w.writes == writes && a.Pocket(1) == bag::EmptyItem && a.Pocket(5) == bag::EmptyItem);
}

void AnotherTableKeepsBothAtTheEnd() {
    Game a{true};
    a.Tick(Game::Outside());
    CHECK(a.Do("bag_equip", 2));
    for (int i = 0; i < 5; ++i)
        a.Tick(Game::Outside());
    a.w.Set(OtherTable + 0x13d4, uint32_t{0});
    a.w.Set(RecPtr, OtherTable);
    const int writes = a.w.writes;
    int ticks = 0;
    while (ticks < 200 && a.writer.DriveBusy())
        a.Tick(Game::Outside(), 500), ++ticks;
    CHECK(ticks >= 55 && ticks <= 65 && a.w.writes == writes);
    CHECK(a.Request() == RodClass && a.Pocket(1) == OldRod && a.Pocket(2) == Rod);
}

void ARefusedSwapBackIsTriedAgain() {
    for (const int batch : {1, 2}) {
        Game a{true};
        a.Tick(Game::Outside());
        CHECK(a.Do("bag_equip", 2));
        for (int i = 0; i < 5; ++i)
            a.Tick(Game::Outside());
        Valid(a, false);
        refuse_batch = batch;
        for (int i = 0; i < 70; ++i)
            a.Tick(Game::Outside(), 500);
        CHECK(!a.writer.DriveBusy() && refuse_batch == 0 && a.Request() == 0);
        CHECK(a.Pocket(1) == Rod && a.Pocket(2) == OldRod);
        Game b{true};
        b.Tick(Game::Outside());
        CHECK(b.Do("bag_equip", 2));
        for (int i = 0; i < 5; ++i)
            b.Tick(Game::Outside());
        refuse_batch = batch;
        End(b.writer);
        CHECK(refuse_batch == 0 && b.Request() == 0 && b.Pocket(1) == Rod && b.Pocket(2) == OldRod);
    }
}

void ARequestThatRefusesTheWriteKeepsTheSwap() {
    for (const bool ends : {false, true}) {
        Game a{true};
        a.Tick(Game::Outside());
        CHECK(a.Do("bag_equip", 2));
        for (int i = 0; i < 5; ++i)
            a.Tick(Game::Outside());
        refused = {Rec + 0x4e0};
        if (ends)
            End(a.writer);
        for (int i = 0; i < 75; ++i)
            a.Tick(Game::Held(), 500);
        refused.clear();
        CHECK(!a.writer.DriveBusy() && a.Request() == RodClass && a.Pocket(1) == OldRod && a.Pocket(2) == Rod);
    }
}

void AnotherPlayersSaveIsNotTouched() {
    constexpr uint64_t Next = Rec + 0x13f0;
    for (const bool rods : {false, true})
    for (const int no : {0, 1}) {
        Game a{rods};
        a.w.Set(Next, uint64_t{0});
        a.w.Set(Next + 0x4e0, uint32_t{0});
        a.w.Set(Next + 0x13d4, uint32_t{0x00010001});
        a.Tick(Game::Outside());
        CHECK(rods ? a.Do("bag_equip", 2) : a.Do("bag_unequip"));
        for (int i = 0; i < 5; ++i)
            a.Tick(Game::Outside());
        const uint32_t request = a.Request();
        CHECK(a.writer.DriveBusy() && request != 0);
        auto s = Game::Outside();
        OtherSave(a, s);
        s.player_no = no;
        const int writes = a.w.writes;
        for (int i = 0; i < 4; ++i)
            a.Tick(s);
        CHECK(!a.writer.DriveBusy() && a.Request() == request && a.w.writes == writes);
        CHECK(!rods || (a.Pocket(1, OtherPer) == OldRod && a.Pocket(2, OtherPer) == Rod));
    }
}

void AnotherRecordDropsTheOldRequest() {
    constexpr uint64_t Next = Rec + 0x13f0;
    for (const bool same_table : {true, false}) {
        Game a{true};
        a.Tick(Game::Outside());
        CHECK(a.Do("bag_equip", 2));
        for (int i = 0; i < 5; ++i)
            a.Tick(Game::Outside());
        CHECK(a.writer.DriveBusy() && a.Request() == RodClass);
        for (const uint64_t rec : {Next, OtherTable}) {
            a.w.Set(rec, uint64_t{0});
            a.w.Set(rec + 0x4e0, uint32_t{RodClass});
            a.w.Set(rec + 0x13d4, uint32_t{0x00010001});
        }
        auto s = Game::Outside();
        if (same_table)
            s.player_no = 1;
        else
            a.w.Set(RecPtr, OtherTable);
        for (int i = 0; i < 4; ++i)
            a.Tick(s);
        CHECK(!a.writer.DriveBusy() && a.Request() == (same_table ? 0 : RodClass));
        CHECK(a.w.Get<uint32_t>((same_table ? Next : OtherTable) + 0x4e0) == RodClass);
        CHECK(a.Pocket(1) == Rod && a.Pocket(2) == OldRod);
    }
}

void ARunningDriveStopsAndUndoesItsRequest() {
    for (int ticks = 4; ticks <= 7; ++ticks) {
        Game a;
        a.Tick(Game::Outside());
        CHECK(a.Do("bag_unequip"));
        for (int i = 0; i < ticks; ++i)
            a.Tick(Game::Outside());
        CHECK(a.writer.DriveBusy());
        a.Tick(Game::Held());
        CHECK(!a.writer.DriveBusy() && a.Request() == 0 && a.Hand() == Net);
        const int writes = a.w.writes;
        for (int i = 0; i < 8; ++i)
            a.Tick(Game::Held());
        CHECK(!a.writer.DriveBusy() && !a.Presses() && a.w.writes == writes);
    }
}

void ARunningMenuDriveStops() {
    Game a;
    a.Tick(Game::Outside());
    CHECK(a.Do("bag_equip", 1));
    bool pressed = false;
    for (int i = 0; i < 8; ++i) {
        a.Tick(Game::Outside());
        pressed = pressed || a.Presses();
    }
    CHECK(pressed && a.writer.DriveBusy());
    for (int i = 0; i < 300; ++i) {
        a.Tick(Game::Held());
        CHECK(!a.writer.DriveBusy() && !a.Presses());
    }
    CHECK(a.w.writes == 0);
}

void NoWriteWhenAGateIsUnread() {
    struct Unread {
        const char* what;
        void (*make)(live::LiveSnapshot&);
    };
    const Unread parts[] = {
        {"save", [](live::LiveSnapshot& s) { s.save_ok = s.personal_ok = false, s.personal_at = 0; }},
        {"actor", [](live::LiveSnapshot& s) { s.actor_at = 0; }},
        {"player", [](live::LiveSnapshot& s) { s.player_ok = false, s.loading = true, s.free = false; }},
        {"camera", [](live::LiveSnapshot& s) { s.camera_ok = false, s.free = false; }},
        {"phone", [](live::LiveSnapshot& s) { s.phone_ok = false; }},
        {"player number", [](live::LiveSnapshot& s) { s.player_no = -1; }},
    };
    for (const Unread& u : parts)
        for (const char* name : {"bag_unequip", "bag_equip", "bag_move"}) {
            Game a;
            a.Tick(Game::Outside());
            CHECK(a.Do(name, 1));
            live::LiveSnapshot s = Game::Outside();
            u.make(s);
            for (int i = 0; i < 8; ++i)
                a.Tick(s);
            if (a.writer.DriveBusy() || a.w.writes) {
                std::printf("FAIL %s with the %s unread: busy=%d writes=%d\n", name, u.what,
                            a.writer.DriveBusy(), a.w.writes);
                ++fails;
            }
        }
}
}

namespace acnh {
const Bcsv* Catalog::Table(std::string_view name) {
    static const Bcsv info = [] {
        Bcsv t;
        const uint32_t key = bag::OutfitStorageKey;
        std::vector<uint8_t> b{3, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0};
        for (int i = 0; i < 4; ++i)
            b.push_back(static_cast<uint8_t>(key >> i * 8));
        b.insert(b.end(), {0, 0, 0, 0, 0, 2, 0, 2, 0, 2});
        CHECK(t.Parse(b));
        return t;
    }();
    return name == "ItemOutfitInfo" ? &info : nullptr;
}
namespace live {
uint64_t NowMs() {
    return clock_ms;
}
bool Guest::Read(uint64_t at, void* out, size_t n) const {
    return at && n && host.read_memory(host.userdata, at, out, n) != 0;
}
}
}

int main() {
    AReadPlaceLetsThePlayerChangeTools();
    AHeldPlaceRefusesTools();
    AQueuedRequestIsRefusedWhenThePlaceIsNotRead();
    ARunningDriveStopsAndUndoesItsRequest();
    ADriveThatLosesAReadCleansUp();
    AnEndlessGapEndsTheDrive();
    ARecordThatCannotBeWrittenKeepsTheSwap();
    ATimedOutPressTakesTheRequestBackFirst();
    ARequestGoesFirstWhenTheSwapCannotBeUndone();
    OneFailedReadOfTheCodeKeepsTheTools();
    AReloadTakesTheDriveBack();
    AToolTakenDuringTheUndoKeepsItsSlot();
    AToolPutAwayAfterTheTakeIsNotWaitedFor();
    AChangeThatNeverLinksEndsSoon();
    ACancelledChangeWaitsForItsLink();
    AMoveChecksTheHeldTool();
    AFirstSwapChecksTheHeldTool();
    ADirectEquipChecksTheSlot();
    PocketsThatChangeDuringTheReadAreNotUsed();
    AnotherTableKeepsBothAtTheEnd();
    ARefusedSwapBackIsTriedAgain();
    ARequestThatRefusesTheWriteKeepsTheSwap();
    AnotherPlayersSaveIsNotTouched();
    AnotherRecordDropsTheOldRequest();
    ARunningMenuDriveStops();
    NoWriteWhenAGateIsUnread();
    std::printf(fails ? "%d checks failed\n" : "acnh_bag_live_test: all passed\n", fails);
    return fails != 0;
}
