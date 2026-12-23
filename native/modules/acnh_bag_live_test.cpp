#include "acnh_bag.h"
#include "acnh_catalog.h"
#include "acnh_live.h"
#include "acnh_pins.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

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
using BagPin = CodePin;
#include "acnh_bag_pins.inc"

uint64_t clock_ms = 100000;
constexpr uint64_t Main = 0x80000000, MainSize = 0x6000000;
constexpr uint64_t Per = 0x100000000, Actor = 0x110000000, Hands = 0x111000000, Comp = 0x112000000;
constexpr uint64_t RecPtr = 0x113000000, Rec = 0x114000000, Masks = 0x115000000;

struct World {
    std::map<uint64_t, std::array<uint8_t, 0x1000>> pages;
    std::map<std::string, int64_t> i64;
    int writes = 0;

    uint8_t* At(uint64_t at, bool make) {
        const auto it = pages.find(at >> 12);
        if (it == pages.end() && !make)
            return nullptr;
        return (it == pages.end() ? pages[at >> 12] : it->second).data() + (at & 0xfff);
    }
    void Put(uint64_t at, const void* v, size_t n) {
        for (size_t i = 0; i < n; ++i)
            *At(at + i, true) = static_cast<const uint8_t*>(v)[i];
    }
    template <class T>
    void Set(uint64_t at, T v) {
        Put(at, &v, sizeof v);
    }
    bool Read(uint64_t at, void* out, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            const uint8_t* p = At(at + i, false);
            if (!p)
                return false;
            static_cast<uint8_t*>(out)[i] = *p;
        }
        return true;
    }
    template <class T>
    T Get(uint64_t at) {
        T v{};
        CHECK(Read(at, &v, sizeof v));
        return v;
    }
};

EdenDsmodBool ReadMemory(void* w, uint64_t at, void* out, size_t n) {
    return static_cast<World*>(w)->Read(at, out, n);
}
void PublishI64(void* w, const char* name, int64_t v) {
    static_cast<World*>(w)->i64[name] = v;
}
EdenDsmodBool WriteBatch(void* u, const EdenDsmodWriteOp* ops, uint32_t n) {
    World& w = *static_cast<World*>(u);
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

constexpr bag::Item8 Net{0x54, 0x08, 0, 0, 0, 0, 0, 0}, Rod{0x55, 0x08, 0, 0, 0, 0, 0, 0};

struct Game {
    World w;
    EdenDsmodHostApi host{};
    live::Guest g{host};
    bag::Writer writer{nullptr};

    Game() {
        host.userdata = &w;
        host.main_base = Main, host.main_size = MainSize;
        host.read_memory = ReadMemory;
        host.publish_i64 = PublishI64;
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
    }

    static live::LiveSnapshot Outside() {
        live::LiveSnapshot s;
        s.save_ok = s.personal_ok = true;
        s.personal_at = Per, s.actor_at = Actor, s.player_no = 0;
        s.stage_name = "MainField", s.stage_ok = s.stage_read = true;
        s.scene_ok = s.phone_ok = s.player_ok = s.camera_ok = true;
        s.player = {0, "cWait"}, s.camera = {0, "cNormalField"}, s.phone = {0, "cIdle"};
        s.free = true;
        return s;
    }
    static live::LiveSnapshot Held() {
        live::LiveSnapshot s = Outside();
        s.stage_read = false;
        return s;
    }

    void Tick(const live::LiveSnapshot& s) {
        clock_ms += 16;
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
const Bcsv* Catalog::Table(std::string_view) {
    return nullptr;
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
    ARunningMenuDriveStops();
    NoWriteWhenAGateIsUnread();
    std::printf(fails ? "%d checks failed\n" : "acnh_bag_live_test: all passed\n", fails);
    return fails != 0;
}
