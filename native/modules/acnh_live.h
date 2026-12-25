// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: 3.0.3 main roots: SaveDataMgr 0x6e19d8 (mgr+0x10 set; set[0] or, with mgr+0x453 bit 0, set+0x130 = GSaveMain; vtable slot 2 0x260bd28 = main.dat, slot 7 0x260bd50 = field-handle tree); GetPersonal 0x25f9208; player no 0x679ad4; TimeMgr 0xef9754, CalendarTime at +0x4060; language 0x280720c into folder table 0x1adf0b0; position 0x241b3c0, x,y,z at +0xc; phone app table 0x2e59d30, order 0x2e5d6dc, install rule 0x2e5a0e0, frames 0x2e5b21c, home seq [[0x2b0c0a0]+0x90] (vtable 0x2e5a5c0, count +0x228, list +0x230, cursor +0x308, page +0x30c, pages +0x2b4); state machines 0x2b74c10 / 0x2287068 / 0x80499c, names 0x3dbb0d8; save layouts are the Smmh 655400_655362 schema (romfs System/Smmh)
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "acnh_config.h"
#include "acnh_home_island.h"
#include "acnh_live_hold.h"
#include "acnh_stage.h"
#include "core/mods/dsmod_module_abi.h"

namespace acnh::live {

namespace M {
inline constexpr uint32_t Size = 0x9B0E90;
inline constexpr uint32_t Villager = 0x120, VillagerStride = 0x13230, VillagerCount = 10;
inline constexpr uint32_t VillagerBirthDate = 0x12674; // WHY: Animal.BirthDate GSaveDate {u16 y,u8 m,d}
inline constexpr uint32_t LandId = 0x1E34D0;
inline constexpr uint32_t IslandName = 0x1E393C;       // WHY: Land.LandId.Name char16[10]
inline constexpr uint32_t Weather = 0x1E3700;          // WHY: Land.Weather
inline constexpr uint32_t WeatherToday = Weather + 0xC, WeatherArea = Weather + 0x14;
inline constexpr uint32_t LandMaking = 0x30AB00, LandMakingSize = 112u * 96u * 0xEu;
inline constexpr uint32_t Structures = 0x32F700, StructureSize = 47u * 0x14u;
inline constexpr uint32_t FieldBlocks = 0x32FAAC, FieldBlockSize = 0x90;
inline constexpr uint32_t ShopKabu = 0x490770; // WHY: KaburibaKabuka, ShopKabuka[14], Pattern
// WHY: Land.Shop stocks, found by save diffing (NHSE names none): 8-byte item records in the game's order; Nook Shopping's daily selection (10, new at 5 AM), Leif's stall (10), Redd's boat (4 works of art then 2 furniture; a forgery is its own item id)
inline constexpr uint32_t StockCatalog = 0x4907B4, StockCatalogN = 10;
inline constexpr uint32_t StockLeif = 0x490B38, StockLeifN = 10;
inline constexpr uint32_t StockRedd = 0x490C38, StockReddN = 6;
// WHY: the Able Sisters' racks of the day, Land.Shop 0x48DA60 (tailor block 0x48DA30), found by decoding two saves: 9 or 10 clothing records, then 0xFFFE
inline constexpr uint32_t StockTailor = 0x48DA60, StockTailorN = 10;
// WHY: Nook's Cranny's shelf: seven arrays of 22 records, 0x200 apart, one per weekday (Sunday first, tested by save decode only): 4 furniture, 6 flower bags, 4 walls, 4 floors, an umbrella, wrapping paper, a wet suit, a balloon or party item; rolled once a week
inline constexpr uint32_t StockCranny = 0x48EF48, StockCrannyStride = 0x200, StockCrannyN = 22, StockCrannyDays = 7;
inline constexpr uint32_t Museum = 0x491220;   // WHY: MuseumLevel, Date[1024], Item[1024]
inline constexpr uint32_t MuseumItems = 0x492224, MuseumCount = 1024;
inline constexpr uint32_t VisitorNpc = 0x494624; // WHY: s32[7]
// WHY: GSavePlayerHouseList (NHSE MainSaveOffsets30 0x110 + 0x33cad0), one PlayerHouse2 (0x28A28) per player: HouseLevel u32 (+0, 1 tent .. 8 basement), Loan EncryptedInt32 (+0x10, Bells still owed), loans paid in all EncryptedInt32 (+0x18)
inline constexpr uint32_t PlayerHouses = 0x33CBE0, PlayerHouseStride = 0x28A28;
}
namespace P {
inline constexpr uint32_t Size = 0x74A40;
inline constexpr uint32_t PlayerId = 0xC248;    // WHY: LandId (+4 name), BaseId (+0x20 name)
inline constexpr uint32_t EventFlag = 0xC280;   // WHY: Player.EventFlag.Flags.ValueArray u16[2048]
inline constexpr uint32_t LifeSupport = 0xD280; // WHY: FlagsDaily u16[512] ...
inline constexpr uint32_t EntryDaily = 0xD680, RewardDaily = 0xDA80, BonusDaily = 0xDEC0;
inline constexpr uint32_t DailyOrder = 0xE0C4; // WHY: u16[8], name unresolved (LEAD)
inline constexpr uint32_t MilesNow = 0x12718, MilesTotal = 0x12720;
// WHY: CharaMake look u8[12] (Smmh field e93442c6): hair style, hair colour, eye type, eye colour, nose, mouth, cheek type, cheek colour, skin colour, as the LPlayerIcon loader 0x301f5c0 and its colour setter 0x301ff40 read them (bytes 9-11 unused)
inline constexpr uint32_t ToolItem = 0x12C0; // WHY: ToolPack.Tool.ItemName (8 B): the held tool
// WHY: the worn clothing, 8-byte items before the ToolPack (decrypted release-1220a save and the worn-1220 logcat: +0x9e8 tops, +0x1298 bottoms, +0x12a0 socks, +0x12a8 shoes; the others empty there); a custom design record sits between +0x9e8 and +0x1298
inline constexpr uint32_t WornSlots[8] = {0x9D8, 0x9E0, 0x9E8, 0x1298, 0x12A0, 0x12A8, 0x12B0, 0x12B8};
inline constexpr uint32_t Look = 0x1E28, LookSize = 12;
inline constexpr uint32_t JpegSize = 0x13550, Jpeg = 0x13554, JpegMax = 0x23000;
inline constexpr uint32_t ProfileBirthday = 0x36598, ProfileFruit = 0x3659C, ProfileStamp = 0x3660C;
inline constexpr uint32_t ItemBag = 0x37BF0, ItemPocket = 0x37CA8; // WHY: Item[20] + u32 count each
inline constexpr uint32_t BagFav = 0x37C94, PocketFav = 0x37D4C;   // WHY: s8[20] `_7c3cae33` each
inline constexpr uint32_t Wallet = 0x37D60, ExpandBaggage = 0x37D68;
inline constexpr uint32_t Chest = 0x37D6C, ChestCount = 9000;
inline constexpr uint32_t ChestOpen = Chest + ChestCount * 8; // WHY: u32: the storage capacity the house gives, not the slots in use
inline constexpr uint32_t Savings = 0x6527C;
inline constexpr uint32_t RecipeCollect = 0x6528C, RecipeMade = 0x6538C, RecipeNew = 0x6548C,
                          RecipeFav = 0x6558C;
inline constexpr uint32_t Fish = 0x67BA0, Insect = 0x67C76,
                          Dive = 0x67D4C; // WHY: u16 ids + flags + count
}

struct Item {
    uint16_t id = 0xFFFE;
    uint8_t sys = 0, add = 0;
    uint32_t free = 0;
    int8_t fav = -1; ///< favourite order (s8 per slot after each holder; -1 = none; LIVE-checked)
    bool Empty() const {
        return id == 0xFFFE;
    }
};

struct StateName {
    int id = -1;
    std::string name; ///< the machine's own state name ("cNormalField"), empty when unknown
};

struct SaveData {
    bool save_ok = false; ///< main.dat located and sane
    bool personal_ok = false;
    uint64_t main_dat = 0; ///< main.dat's bytes (a heap object) when save_ok
    int personal_slot = -1;
    int home = -1;
    std::u16string island_name, player_name;
    int hemi = -1; ///< Land.Weather.WeatherArea (0 north, 1 south: LEAD)
    struct Resident {
        bool present = false;
        uint8_t species = 0, variant = 0, personality = 0;
        bool born_ok = false; ///< BirthDate read (the Map app's resident sort key)
        uint16_t born_y = 0;
        uint8_t born_m = 0, born_d = 0;
    };
    std::array<Resident, M::VillagerCount> residents{};
    bool residents_ok = false; ///< every resident slot was read this sample (an empty slot is empty, not unread)
    std::vector<uint8_t> structures; ///< StructureList (47 x 0x14) for house positions / icons
    std::array<Item, 40> pockets{};
    int pocket_slots = 0; ///< 20 / 30 / 40 (ExpandBaggage)
    std::array<Item, 8> worn{}; ///< the worn clothing (P::WornSlots), read with the pockets; 0xFFFE empty
    uint16_t tool_id = 0xFFFE; ///< the held tool's item id (personal+0x12C0), 0xFFFE none
    bool tool_ok = false;      ///< the 8 bytes were read this sample
    int64_t wallet = -1, miles = -1, bank = -1;
    int house_level = -1;       ///< PlayerHouse.HouseLevel of the local player (1 tent .. 8 basement), -1 unread
    int64_t house_loan = -1;    ///< Bells still owed on the house loan, -1 unread
    int64_t house_paid = -1;    ///< Bells paid on all house loans so far, -1 unread
    int chest_cap = -1;         ///< storage slots the house gives (80 .. 5000), -1 unread
    std::vector<Item> chest; ///< storage (ItemChest, read only while the DIY page needs it)
    uint64_t chest_hash = 0;
    uint8_t birth_m = 0, birth_d = 0;
    uint16_t fruit = 0xFFFE;
    uint16_t reg_y = 0;
    uint8_t reg_m = 0, reg_d = 0;
    std::array<std::vector<uint16_t>, 3> caught; ///< 0 insects, 1 fish, 2 sea creatures
    std::vector<uint16_t> donated;               ///< museum donation item ids
    /// read in this sample: an empty `donated` is a fresh museum only with donated_ok, else it is unread
    bool donated_ok = false, pockets_ok = false, recipes_ok = false;
    int wish = -1; ///< wishes made today (need.wish), -1 unread
    std::array<uint8_t, 0x100> recipe_collect{}, recipe_made{}, recipe_new{}, recipe_fav{};
    std::vector<uint16_t> nmp_order;       ///< the 5 entries (u16 order table, LEAD)
    std::array<uint16_t, 512> nmp_flags{}; ///< FlagsDaily
    std::array<uint8_t, 512> nmp_reward{}, nmp_bonus{};
    uint32_t kabu_sun = 0;
    std::array<uint32_t, 14> kabu{};
    uint32_t kabu_pat = 4; ///< this week's pattern (save +0x3C: 0-3, acnh_turnips.h Pattern), above 3 = not read
    bool kabu_ok = false; ///< the last read of the turnip prices went through
    int32_t weather_today = -1;
    /// Today's visitor as the game decides it (TodayVisitor 0x27d6b0c): 0 none, 1..11 (labels
    /// from the game's table), -1 unknown. visitor_wday = the weekday index it used.
    bool visitor_ok = false;
    int visitor_today = -1, visitor_wday = -1;
    std::string visitor_label;
    /// the shops' stocks in the save (M::StockCatalog / StockLeif / StockRedd), with the today block;
    /// empty records are 0xFFFE (or 0 in Redd's unused tail)
    bool stock_ok = false;
    std::array<Item, M::StockCatalogN> stock_catalog{};
    std::array<Item, M::StockLeifN> stock_leif{};
    std::array<Item, M::StockReddN> stock_redd{};
    std::array<Item, M::StockTailorN> stock_tailor{};
    /// Nook's Cranny's shelf, one array per weekday (M::StockCranny); read with the stocks above
    bool cranny_ok = false;
    std::array<std::array<Item, M::StockCrannyN>, M::StockCrannyDays> stock_cranny{};
    std::array<uint16_t, 2048> event_flags{}; ///< Player.EventFlag ValueArray (need.phone)
    bool flags_ok = false;
    uint64_t personal_at = 0; ///< personal.dat bytes of the local player (GetPersonal)
};

struct LiveSnapshot : SaveData {
    bool save_held = false;
    bool held = false;
    bool storage_idle = false;
    bool clock_held = false;
    bool game_gone = false;
    uint64_t save_at = 0;
    uint32_t land_id = 0;
    uint64_t serial = 0;
    bool code_ok = false; ///< every pin matched
    bool clock_ok = false, lang_ok = false, pos_ok = false;
    bool phone_ok = false, player_ok = false, camera_ok = false;
    bool order_ok =
        false;        ///< the game's list orders (Map residents, Critterpedia) are the pinned code
    std::string diag; ///< why something is not ready (short, ';'-separated)
    std::string dead_pins;     ///< the pins whose words did not match (',' separated)
    uint32_t dead_domains = 0; ///< live::Domain bits closed by those pins
    uint64_t main_base = 0, main_size = 0, heap_lo = 0, heap_hi = 0;
    int64_t reloc = 0;     ///< the host's "__relocation_delta"

    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0, wday = 0; ///< wday 0 = Sunday

    std::string lang_folder; ///< "USen" ... read from the game's table

    int player_no = -1;

    float px = 0, py = 0, pz = 0;
    /// The game's current scene id (u16 at the PlayerPos pin's scene global; the position record
    /// carries the same id), -1 unread.
    int scene_id = -1;
    std::string stage_name;
    bool stage_ok = false;
    /// On a mystery tour island: the tour's MysteryTourParam UniqueID (PinTourId), else -1. An id with no row is
    /// one of the game's starter islands, picked by a fresh random number that is stored nowhere.
    int tour_id = -1;
    int tour_mo = 0, tour_h = -1;

    int bag_cursor = -1;  ///< the game's pocket menu cursor slot while it is open, else -1
    bool worn_open = false; ///< the pockets' worn panel ("Remove what?") is open: pocket menu state cLookPlayerInfo

    uint32_t island_rev = 0; ///< bumps when the terrain / structure / acre bytes change
    std::vector<uint8_t> land_making,
        field_blocks; ///< of revision island_rev (kept between samples)

    struct AppDef {
        int id = -1;
        std::string label; ///< LayoutMsg/MenuDevice label ("0006")
        std::string flag;  ///< EventFlagsPlayerParam Key that unlocks it ("" = always)
        int frame = 0;     ///< LMenuDeviceBtn_Type frame
    };
    std::vector<AppDef> app_defs;             ///< in the home grid's order (all 18)
    struct PhoneUi {
        bool ok = false; ///< the home seq exists (phone home grid built)
        int count = 0, cursor = -1, page = -1, pages = 0;
        std::vector<int> ids; ///< the game's own installed list (phone order)
    } phone_ui;
    bool phone_ui_torn = false;

    uint64_t actor_at = 0;    ///< the PlayerActor (ActorList / PlayerActorName)

    // WHY: the game's capitalisation table (CaseTable pin): u16 {lower, upper} x 188
    std::shared_ptr<const std::vector<uint16_t>> case_table;

    StateName phone, player, camera;
    /// The NPC the player is talking to, as its label ("dod" Orville, "cat07" a villager), read
    /// while the player's state is a talk (cDemoTalk); empty for none or unknown (FindTalkPartner).
    std::string talk_label;
    std::string talk_near; ///< the nearest NPC within reach: a host who shows no talk state, the next speaker
    /// Map page (need.villagers): each visible, non-hidden villager NpcActor on the island scene:
    /// its label ("flg10") and live world position (x, z), read at *(npc + 0x108) + 0x16c
    /// (ReadVillagers). Empty off the island or when the pointer is missing.
    struct Villager {
        char label[9] = {};
        float x = 0, z = 0;
    };
    std::vector<Villager> villagers;
    /// the actor list was read this sample (villagers is complete: a resident missing from it is
    /// indoors, not unread)
    bool villagers_ok = false;
    /// diagnostics build only: every NpcActor-list entry within 120 of the player, nearest first
    /// ("label d=.. fn=y|n st=state"), read whatever the player's state (FindTalkPartner probe)
    std::string talk_probe;
    bool scene_ok = false;
    bool free = false, phone_open = false, bag_open = false, loading = false;
    bool player_gone = false;
    bool PlayerKnown() const {
        return player_ok || player_gone;
    }
    bool CameraKnown() const {
        return camera_ok || player_gone;
    }
    bool SceneKnown() const {
        return PlayerKnown() && CameraKnown();
    }
};

struct Now {
    bool save_ok = false, personal_ok = false, flags_ok = false;
    uint64_t personal_at = 0, actor_at = 0;
    int player_no = -1;
    std::string stage_name;
    bool phone_ok = false, player_ok = false, camera_ok = false, scene_ok = false;
    bool free = false, phone_open = false, bag_open = false, loading = false;
    StateName phone, player, camera;
    LiveSnapshot::PhoneUi phone_ui;
    bool phone_ui_torn = false;

    Now() = default;
    explicit Now(const LiveSnapshot& s);
    bool MayPressPhone(bool menu_flag) const {
        return menu_flag && flags_ok && save_ok && personal_ok && !stage_name.empty() && player_ok &&
               !loading;
    }
};

/// Which parts a sample needs (lazy publishing).
struct Need {
    bool pockets = true, money = true, critters = false, recipes = false, today = false,
         island = true, residents = true, scene = true, profile = false, chest = false,
         phone = false, kabu = false, villagers = false, ///< kabu: the turnip prices alone
         museum = false, ///< the donation list alone (critters reads it too)
         wish = false;   ///< the one flag with today's wishes
    bool Villagers(std::string_view stage) const {
        return stage == "Title" || (villagers && (stage == "MainField" || stage::NookTour(stage)));
    }
    void Leave(LiveSnapshot& s) const;
};

inline void Need::Leave(LiveSnapshot& s) const {
    const LiveSnapshot none;
    s.storage_idle = !chest;
    if (!pockets && !money && !recipes) {
        s.pockets = none.pockets, s.pocket_slots = 0, s.worn = none.worn;
        s.wallet = -1, s.pockets_ok = false;
    }
    if (!money)
        s.miles = s.bank = s.house_loan = s.house_paid = -1, s.house_level = s.chest_cap = -1;
    if (!chest)
        s.chest.clear(), s.chest_hash = 0;
    if (!critters)
        s.caught = none.caught;
    if (!critters && !museum)
        s.donated.clear(), s.donated_ok = false;
    if (!wish)
        s.wish = -1;
    if (!recipes) {
        s.recipe_collect = s.recipe_made = s.recipe_new = s.recipe_fav = none.recipe_collect;
        s.recipes_ok = false;
    }
    if (!phone && !recipes)
        s.flags_ok = false, s.event_flags = none.event_flags;
    if (!phone)
        s.phone_ui = {}, s.phone_ui_torn = false, s.app_defs.clear();
    if (!today && !profile) {
        s.nmp_order.clear(), s.nmp_flags = none.nmp_flags, s.nmp_reward = s.nmp_bonus = none.nmp_reward;
        s.birth_m = s.birth_d = s.reg_m = s.reg_d = 0, s.reg_y = 0, s.fruit = none.fruit;
    }
    if (!today && !kabu)
        s.kabu_ok = false, s.kabu_sun = 0, s.kabu = none.kabu, s.kabu_pat = none.kabu_pat;
    if (!today) {
        s.weather_today = s.visitor_today = s.visitor_wday = -1, s.visitor_label.clear();
        s.visitor_ok = s.stock_ok = s.cranny_ok = false;
        s.stock_catalog = none.stock_catalog, s.stock_leif = none.stock_leif, s.stock_redd = none.stock_redd;
        s.stock_tailor = none.stock_tailor, s.stock_cranny = none.stock_cranny;
    }
    if (!residents && !island)
        s.residents = none.residents, s.residents_ok = false, s.structures.clear();
    if (!island)
        s.land_making.clear(), s.field_blocks.clear(), s.island_rev = 0;
    if (!scene) {
        s.phone_ok = s.player_ok = s.camera_ok = s.player_gone = s.scene_ok = false;
        s.free = s.phone_open = s.bag_open = s.loading = false;
        s.phone = s.player = s.camera = {};
        s.actor_at = 0, s.talk_label.clear(), s.talk_near.clear();
    }
    if (!pockets || !scene)
        s.bag_cursor = -1, s.worn_open = false;
    if (!Villagers(s.stage_name))
        s.villagers.clear(), s.villagers_ok = false;
}

/// Guest memory over the host API (bounded, fail-closed reads).
class Guest {
public:
    explicit Guest(const EdenDsmodHostApi& h) : host{h} {}
    bool Read(uint64_t at, void* out, size_t n) const;
    template <class T>
    bool Get(uint64_t at, T& v) const {
        return Read(at, &v, sizeof v);
    }
    bool InMain(uint64_t at, uint64_t n) const {
        return host.main_base && at >= host.main_base && host.main_size >= n &&
               at - host.main_base <= host.main_size - n;
    }
    uint64_t Base() const {
        return host.main_base;
    }
    /// The host's data-vs-text relocation delta (NCE; 0 under Dynarmic and on older runtimes).
    int64_t DataDelta() const {
        return host.get_i64 ? host.get_i64(host.userdata, "__relocation_delta", 0) : 0;
    }
    /// The guest heap as the running process laid it out (page table; NCE puts it elsewhere than
    /// Dynarmic). Diagnostics only: object pointers are checked by IsHeapPtr (39-bit, aligned),
    /// which holds under both backends.
    uint64_t HeapBegin() const {
        return host.get_heap_begin ? host.get_heap_begin(host.userdata) : 0;
    }
    uint64_t HeapEnd() const {
        return host.get_heap_end ? host.get_heap_end(host.userdata) : 0;
    }
    const EdenDsmodHostApi& host;
};

class Reader {
public:
    /// Re-resolves when the main image changes. False = nothing usable (diag says why).
    bool Resolve(const Guest& g, std::string& diag);
    /// One sample. Fills `out` (keeps island bytes between calls through `out.island_rev`).
    void Sample(const Guest& g, const Need& need, LiveSnapshot& out);
    /// The passport JPEG of the local player (timing thread, LiveSample; the asset worker only
    /// gets the copy, LivePassportJpeg).
    bool PassportJpeg(const Guest& g, std::vector<uint8_t>& jpeg);

    struct Roots {
        uint64_t save_mgr = 0;   ///< address of the SaveDataMgr pointer
        uint64_t time_mgr = 0;   ///< address of the TimeMgr pointer
        uint64_t lang = 0;       ///< address of the language object pointer
        uint64_t lang_table = 0; ///< GOT slot of the folder table
        uint64_t pno_override = 0, pno_session = 0, pno_local = 0;
        uint64_t pos_table = 0, pos_fallback = 0, pos_scene = 0, stage_name = 0;
        uint64_t tour = 0; ///< address of the mystery tour singleton pointer
        uint64_t device_mgr = 0; ///< address of the NookPhone device manager pointer
        uint64_t actor_list = 0; ///< address of the actor list manager pointer
        uint64_t save_vt_slot2 = 0, save_vt_slot7 = 0;
        uint64_t player_actor_name = 0;
        uint64_t npc_actor_name = 0; ///< NpcActor vtable slot 2 (talk partner)
        uint64_t camera_slot = 0; ///< code of the camera component accessor (vtable identity)
        uint64_t app_table = 0, app_order = 0, app_frames = 0; ///< NookPhone app tables
        uint64_t phone_root = 0;   ///< address of the UI root pointer (home seq at +0x90)
        uint64_t phone_seq_vt = 0; ///< vtable of the home seq
        uint64_t visitor_labels =
            0;                    ///< GOT slot of the visitor label table (labels at +0x38 + v*8)
        uint64_t visitor_gst = 0; ///< "gstA" (the label the game uses for visitor 4)
        uint64_t pocket_vt = 0;   ///< vtable of the pocket menu ([UI root]+0x88)
        uint64_t case_table = 0;  ///< the text writer's {lower, upper}[188] capitalisation table
    } roots;

private:
    bool CheckPins(const Guest& g, std::string& diag);
    bool SaveData(const Guest& g, uint64_t& main_dat, std::string& diag) const;
    bool PersonalData(const Guest& g, int player_no, uint64_t& personal, int& slot) const;
    int LocalPlayerNo(const Guest& g) const;
    bool ReadClock(const Guest& g, LiveSnapshot& out) const;
    bool ReadLanguage(const Guest& g, LiveSnapshot& out) const;
    bool ReadPosition(const Guest& g, int player_no, LiveSnapshot& out) const;
    void ReadScene(const Guest& g, LiveSnapshot& out);
    bool StateOf(const Guest& g, uint64_t sm, StateName& out) const;
    uint64_t FindPlayerActor(const Guest& g, std::string& why, bool& gone) const;
    uint64_t FindCamera(const Guest& g, uint64_t actor) const;
    /// The NPC in a talk state within 60 (`keep` first while it is one); `nearest`: the closest one within reach
    std::string FindTalkPartner(const Guest& g, uint64_t player, std::string_view keep, std::string* nearest,
                                std::string* probe = nullptr) const;
    /// Map page: every visible villager NpcActor's label and live position (LiveSnapshot::villagers)
    void ReadVillagers(const Guest& g, LiveSnapshot& out) const;
    mutable uint64_t villager_sig = 0, villager_log_ms = 0; ///< ReadVillagers: the visible set last logged
    /// diagnostics build only: logs who the player may be talking to ("ACNH talkscan:" lines)
    void TalkScan(const Guest& g, uint64_t player, const char* why) const;
    bool scan_talking = false, scan_again = false, scan_baseline = false; ///< TalkScan triggers
    uint64_t scan_ms = 0;
#if EDEN_ACNH_DIAGNOSTICS
    /// diagnostics build only (acnh_live_probe.cpp): "ACNH probe:" lines, every change of the
    /// stage, the player / camera / NookPhone states, the UI root's children and of every state
    /// machine in the heap (census), for the furniture / menu signal hunt
    void Probe(const Guest& g, const LiveSnapshot& out);
    std::shared_ptr<void> probe; ///< its state
#endif
    struct ClockRead {
        int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0, wday = 0;
    };
    hold::Last<ClockRead> clock_hold;
    home_island::Known home_known;
    hold::GameEnd game_end;
    bool live_ok = false;      ///< this sample's position record read (ReadPosition)
    float live_xz[2] = {};     ///< the player's live x, z from the position record
    void ReadIsland(const Guest& g, uint64_t main_dat, LiveSnapshot& out);
    void ReadPhone(const Guest& g, LiveSnapshot& out);
    void ReadVisitor(const Guest& g, LiveSnapshot& out) const;
    void ReadPocketCursor(const Guest& g, LiveSnapshot& out) const;
    std::vector<LiveSnapshot::AppDef> app_defs; ///< cached once valid
    bool app_defs_sent = false;                 ///< app_defs copied into the snapshot

    bool resolved = false, pins_read = false;
    uint32_t dead_domains = 0; ///< domains whose pins did not match
    std::string dead_pins;     ///< their names (diagnostics)
    uint64_t main_base = 0, main_size = 0;
    std::shared_ptr<const std::vector<uint16_t>> case_table; ///< read once per resolve
    mutable uint64_t save_tree = 0; ///< the save object's field-handle tree (SaveData)
    uint64_t chest_last_ms = 0, chest_source = 0;
    std::array<uint8_t, M::MuseumCount * 8> museum_buf{};
    std::vector<uint8_t> chest_buf; ///< kept across the storage refreshes

    std::vector<uint8_t> island_structures;
    std::array<std::vector<uint8_t>, 4> island_buf; ///< read buffers, kept between reads
    uint32_t island_rev = 0;
    uint64_t island_last_ms = 0, island_source = 0;
    uint32_t island_land = 0;
};

/// EncryptedInt32 (u32 enc, u16 adjust, u8 shift, u8 check) -> value; false when the check byte
/// does not match (NHSE LEAD formula, checksum validated on real saves).
bool DecodeEncryptedInt(const uint8_t* p, int64_t& value);
/// Day of week (0 = Sunday) of a Gregorian date.
int Weekday(int y, int m, int d);
/// Monotonic milliseconds.
uint64_t NowMs();
/// The same clock with its part of a millisecond, for a slide's place.
double NowMsFine();

int SceneStructure(std::string_view name);

}
