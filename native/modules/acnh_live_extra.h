// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// WHY: each value has its own pinned code (XPin*), a mismatch closes only that part: Critterpedia PlayerOther.ItemCollectBit; Nook Miles+ x5 task = IsFivePoint 0x269f560 = BonusDaily && (BonusVDaily || flag == uid), BonusVDaily[512] at personal 0x12728; special visitors list 0x24aa590: Celeste 0x27d6104, Daisy Mae 0x27d4428, Harvey 0x27d6250, K.K. 0x27d4550 (Celeste and Harvey drop on a K.K. day); Map Land.NpcHouseList main.dat 0x481D20 and flags HotelBuilt / HotelConstruction
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "acnh_live.h"

namespace acnh::live {

struct ExtraSnapshot {
    // WHY: PlayerOther.ItemCollectBit (personal 0x49938, 0x754 bytes): bit (id & 7) of byte id >> 3 = item ever collected; the Critterpedia shows a sea creature when its bit is set, whatever DiveFishCollection holds
    bool collect_ok = false;
    std::vector<uint8_t> collect_bits;
    bool Collected(uint16_t id) const {
        return collect_ok && (id >> 3) < collect_bits.size() &&
               (collect_bits[id >> 3] >> (id & 7) & 1);
    }

    bool nmp_ok = false;
    std::array<uint8_t, 512> bonus_v{}; ///< BonusVDaily
    int five_quest = -1;                ///< DailyQuestFivePointQuest flag value (65535 = none)

    bool visitors_ok = false;
    std::vector<std::string> visitors; ///< NPC labels: "ows" Celeste, "boc" Daisy Mae, "spn" Harvey
    bool held = false;
    bool online_ok = true;
    bool online = false;
    /// players in the online session, the host included: u8 [[[main+0x527d558]]+0x476], the count the pocket
    /// menu refuses on (0x307c33c, acnh_bag_pins.inc:47); read only while `online`, else -1 (unread shows nothing)
    int online_players = -1;
    /// K.K. inputs: Land.EventFlag u16[640] (main.dat 0x22ED00, save handle +0xe75f0),
    /// Land.EventFlagTemp u16[128] (main.dat 0x5785A0, save handle +0x205208 = 0x2643000's node),
    /// and per island player (AccountTable 0x1E34C0 + 0x48 p, AccountUid != 0) the player flag
    /// TotakekeLiveCount (personal 0xC280 + 2 uid) and Player.BirthdayLiveDate (personal 0x36A1A:
    /// u16 y, u8 m, u8 d). kk_ok = all of them read (every used account's personal found).
    bool kk_ok = false;
    std::vector<uint16_t> kk_land, kk_temp;
    struct KkPlayer {
        int no = -1, count = -1, y = 0, m = 0, d = 0;
    };
    std::vector<KkPlayer> kk_players;

    bool houses_ok = false;
    std::vector<uint8_t> npc_houses; ///< main.dat Land.NpcHouseList.HouseList (0x481D20, 0xBD10)
    uint32_t houses_rev = 0;         ///< bumps when npc_houses changes (the map's cache key)
    int hotel_state = -1;            ///< 0 none, 1 HotelConstruction, 2 HotelBuilt (Land flags)
    /// renovation flags of the Map app's name rule (0x2a60460, acnh_map.h FacilityFlags): Land
    /// EventFlag values of OfficeConstruction1, MarketConstruction2, MuseumConstruction1/2/3 (-1
    /// not read)
    int office_construction1 = -1, market_construction2 = -1;
    int museum_construction[3] = {-1, -1, -1};
    // WHY: land flags RegulationType2 and RegulationType3 say that Early Bird or Night Owl is in effect
    int early_bird = -1, night_owl = -1;
    /// map page residents (mapzoom lane): the island's players = Land.PlayerVillagerAccountTable
    /// entries with a non-zero AccountUid (main.dat 0x1e34c0 + 0x48 k), name from that entry's
    /// PlayerId, PastDaysFromMade (personal.dat 0x1352e) from the player's loaded personal data
    /// (-1 = not found). The Map app lists them oldest first (sort 0x256b370).
    struct MapPlayer {
        int no = -1;
        std::u16string name;
        int days = -1;
        /// the CharaMake look bytes (P::Look) for the Residents face icon (icon/player/<hex>)
        std::array<uint8_t, P::LookSize> look{};
        bool look_ok = false;
    };
    std::vector<MapPlayer> players;
    /// the other players walking on this island (A106): name, look and position; no game reader yet, the lab sets it
    struct OtherPlayer {
        std::u16string name;
        std::array<uint8_t, P::LookSize> look{};
        bool look_ok = false;
        float x = 0, z = 0;
    };
    std::vector<OtherPlayer> others;
    /// facility stages for the map name plates (0x2ff51a8): Land.Shop.ShopLevel,
    /// ShopTailor.TailorLevel, Museum.MuseumLevel, CampSite.CampSiteLevel (-1 = not read)
    int shop_level_map = -1, tailor_level = -1, museum_level = -1, camp_level = -1;

    int home = -1;
    bool field_ok = false;             ///< the last read was whole and is the player's own island
    std::vector<uint8_t> field;        ///< main.dat 0x22F500, acnh_field.h LayerSize
    uint32_t field_rev = 0;            ///< bumps with every attempt, also a failed one
    int field_y = 0, field_m = 0, field_d = 0; ///< the game day its daily things were made for
    uint32_t land_id = 0;

    // WHY: today's player flags (EventFlagsPlayerParam): GetEmoticonTodayFlag, RcoGotLoginBonusToday, IsGetMessageBottle, SkkTalkTodayFlag, SkkPurchaseToday, BalloonShootCountToday, UsedCoinStone, RcoMachineDailyLoginDays (the Nook Stop's login-day count)
    enum Daily { React, Stop, BottleGot, KicksTalk, KicksBuy, Balloon, Money, LoginDays, DailyCount };
    std::array<int, DailyCount> daily = {-1, -1, -1, -1, -1, -1, -1, -1};
    /// per villager slot: did this player talk to them today (their memory of this player:
    /// TalkCountToday and its three places)
    std::array<int, 10> talked = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    /// per villager slot (NHSE GSaveMemory / Villager2): their memory of this player's Friendship
    /// (EventFlagsNpcMemoryParam 10, 0..255), and MoveType bit 2 (villager +0x1267a: packed up to move away)
    std::array<int, 10> friendship = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    std::array<int, 10> moving = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    /// per villager slot: their memory GotRecipeorMaterial (EventFlagsNpcMemoryParam 60, "got a DIY
    /// recipe or material from them", a day flag): 1 they handed this player one today
    std::array<int, 10> gave = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    /// residents whose memory says this player got a recipe or material from them today
    /// (GotRecipeorMaterial, a day flag)
    int recipes = -1;
    /// Land.EventFlag: the Roost is open, Kapp'n sails, Katrina has moved in, the tailor is built,
    /// Gulliver's parts asked for today (JohnnyRequirePartsNum), hotel rooms unlocked
    /// (HotelUnlockNormalRoomNumber, 0..8); Harv's plaza: the state of the donation for each stand, 0 to 2
    /// (Katrina's too), and whether the plaza is there (CommuneExpanded)
    enum Place { Roost, Pier, Katrina, Tailor, JohnnyNeed, HotelRooms, StandTtl, StandSkk, StandCml, StandAlp, StandFox, StandSlo, Plaza, PlaceCount };
    std::array<int, PlaceCount> place = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    /// the place is open; a stand on Harv's island is there once its donation is through
    bool There(int k) const {
        return k == Katrina || (k >= StandTtl && k <= StandSlo) ? place[static_cast<size_t>(k)] == 2 : place[static_cast<size_t>(k)] > 0;
    }
    /// Isabelle's island rating, Land.EventFlag values (-1 not read; shared note acnh-island-rating-flags):
    /// IslandEvaluationUnlock, IslandEvaluationClearTkkLive, SzaIslandEvaluationBeforeLife / BeforeNatural (last
    /// points), BeforeDevelopment (elements), TodayRankUpdate, Improvement{Life,Natural,Develop}Today, and
    /// ReputaionMyIsland (the island's stars)
    enum Rate { REvalUnlock, RClearKK, RLife, RNature, RDev, RToday, RUpLife, RUpNature, RUpDev, RStars, RateCount };
    bool rating_ok = false;
    std::array<int, RateCount> rating = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    /// Land EventFlag RcoUnlockBridgeSlopePlus2: the Pro Construction License (2 more bridges and inclines), -1 not read
    int bridge_plus2 = -1;
};

class ExtraReader {
public:
    struct Need {
        bool book = false, today = false, map = false;
        bool daily = false; ///< checklist facts

        void Leave(ExtraSnapshot& x) const {
            x.collect_ok = x.collect_ok && book;
            x.nmp_ok = x.nmp_ok && today;
            x.visitors_ok = x.visitors_ok && today;
            x.houses_ok = x.houses_ok && map;
            x.rating_ok = x.rating_ok && map;
            if (!today)
                x.visitors.clear();
        }
    };
    /// `s` = this sample's main snapshot (personal address, phone state, game weekday).
    void Sample(const Guest& g, const LiveSnapshot& s, const Need& need, ExtraSnapshot& out);
    /// Reads the island's items when the last attempt is `every_ms` ago; true = there was one.
    bool SampleField(const Guest& g, const LiveSnapshot& s, uint64_t every_ms, ExtraSnapshot& out);

    /// EventFlags*Param UniqueIDs the reader needs (looked up by the publisher from the tables).
    int flag_five_quest = -1;   ///< player DailyQuestFivePointQuest
    int land_spn_visit = -1;    ///< land SpnVisitMainField
    int land_global_event = -1; ///< land TodayGlobalEventId
    int land_hotel_built = -1;  ///< land HotelBuilt
    int land_hotel_work = -1;   ///< land HotelConstruction
    int flag_kk_count = -1;     ///< player TotakekeLiveCount
    int land_office_c1 = -1,
        land_market_c2 = -1;             ///< land OfficeConstruction1 / MarketConstruction2
    int land_museum_c[3] = {-1, -1, -1}; ///< land MuseumConstruction1/2/3
    int land_early_bird = -1, land_night_owl = -1;
    std::array<int, ExtraSnapshot::DailyCount> flag_daily = {-1, -1, -1, -1, -1, -1, -1, -1};
    std::array<int, ExtraSnapshot::PlaceCount> land_place = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    std::array<int, ExtraSnapshot::RateCount> land_rating = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    int land_bridge_plus2 = -1; ///< land RcoUnlockBridgeSlopePlus2

private:
    bool Resolve(const Guest& g);
    void CheckPins(const Guest& g);
    void Forget(ExtraSnapshot& out);
    /// The save manager, its set of save objects and the main.dat bytes of the running game.
    bool MainDat(const Guest& g, uint64_t& mgr, uint64_t& set, uint64_t& data) const;
    bool resolved = false, pins_read = false;
    uint64_t main_base = 0, main_size = 0;
    uint32_t dead = 0; ///< parts whose pins did not match
    uint64_t houses_ms = 0, houses_source = 0, field_ms = 0;
    std::vector<uint8_t> houses_buf; ///< reused for each houses refresh
    uint64_t daily_ms = 0;
    uint64_t slow_save = 0, slow_personal = 0;
    uint32_t slow_land = 0;
    int slow_player = -1;

    uint64_t save_mgr = 0, session = 0;
};

}
