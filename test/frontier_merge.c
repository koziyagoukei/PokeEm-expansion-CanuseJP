#include "global.h"
#include "battle.h"
#include "battle_factory.h"
#include "battle_frontier.h"
#include "battle_tower.h"
#include "event_data.h"
#include "pokemon.h"
#include "string_util.h"
#include "constants/abilities.h"
#include "constants/battle_factory.h"
#include "constants/battle_frontier.h"
#include "constants/battle_frontier_mons.h"
#include "constants/battle_tent.h"
#include "constants/battle_tent_mons.h"
#include "test/test.h"

TEST("Frontier generator preserves packed IVs and a custom nickname")
{
    static const struct TrainerMon fmon = {
        .species = SPECIES_CHARIZARD,
        .moves = {MOVE_FLAMETHROWER, MOVE_AIR_SLASH, MOVE_HIDDEN_POWER, MOVE_ROOST},
        .iv = TRAINER_PARTY_IVS(31, 30, 31, 30, 31, 30),
        .nature = NATURE_MODEST,
        .ability = ABILITY_SOLAR_POWER,
        .nickname = COMPOUND_STRING("{JPN}テスト"),
        .dynamaxLevel = 10,
        .shouldUseDynamax = FALSE,
    };
    struct FacilityMonGenerator generator = {
        .facilityMonList = &fmon,
        .partyLevel = 50,
        .otId = 0x12345678,
    };
    struct Pokemon *mon = &gParties[B_TRAINER_OPPONENT_A][0];
    u8 nickname[POKEMON_NAME_BUFFER_SIZE];

    CreateFacilityMon(mon, &generator, 0);
    EXPECT_EQ(GetMonData(mon, MON_DATA_IVS), fmon.iv);
    EXPECT_EQ(GetMonAbility(mon), ABILITY_SOLAR_POWER);
    EXPECT_EQ(GetNature(mon), NATURE_MODEST);
    EXPECT_EQ(GetMonData(mon, MON_DATA_DYNAMAX_LEVEL), BLOCK_AI_DYNAMAX);
    EXPECT_EQ(GetMonData(mon, MON_DATA_TERA_TYPE), TYPE_MYSTERY);
    GetMonData(mon, MON_DATA_NICKNAME, nickname);
    EXPECT_EQ(StringCompare(nickname, fmon.nickname), 0);
}

TEST("Slateport Factory generation keeps fixed-level rentals and ignores stale draft IDs")
{
    VarSet(VAR_FRONTIER_FACILITY, FRONTIER_FACILITY_FACTORY);
    VarSet(VAR_FRONTIER_BATTLE_MODE, FRONTIER_MODE_SINGLES);
    gSaveBlock2Ptr->frontier.lvlMode = FRONTIER_LVL_TENT;
    CreateMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_CHARIZARD, 100, 0, OTID_STRUCT_PLAYER_ID);

    struct FacilityMonGenerator generator = GetFacilityMonGenerator(0xFFFF);
    EXPECT_EQ((u32)generator.partyLevel, TENT_MIN_LEVEL);
    EXPECT_EQ((u32)generator.fixedIV, 0);
    for (u32 i = 0; i < ARRAY_COUNT(gSaveBlock2Ptr->frontier.rentalMons); i++)
        gSaveBlock2Ptr->frontier.rentalMons[i].monId = 0xFFFF;

    FactoryGenerateInitialRentalMons();
    for (u32 i = 0; i < ARRAY_COUNT(gSaveBlock2Ptr->frontier.rentalMons); i++)
    {
        u16 id = gSaveBlock2Ptr->frontier.rentalMons[i].monId;
        EXPECT_LT(id, NUM_SLATEPORT_TENT_MONS);
        for (u32 j = 0; j < i; j++)
            EXPECT_NE(id, gSaveBlock2Ptr->frontier.rentalMons[j].monId);
    }
}

TEST("Factory full-pool opponent excludes species from active rentals")
{
    VarSet(VAR_FRONTIER_FACILITY, FRONTIER_FACILITY_FACTORY);
    VarSet(VAR_FRONTIER_BATTLE_MODE, FRONTIER_MODE_SINGLES);
    gSaveBlock2Ptr->frontier.lvlMode = FRONTIER_LVL_50;
    gSaveBlock2Ptr->frontier.curChallengeBattleNum = 0;
    for (u32 i = 0; i < ARRAY_COUNT(gSaveBlock2Ptr->frontier.rentalMons); i++)
        gSaveBlock2Ptr->frontier.rentalMons[i].monId = i;

    gSpecialVar_0x8004 = BATTLE_FACTORY_FUNC_GENERATE_OPPONENT_MONS;
    CallBattleFactoryFunction();
    for (u32 i = 0; i < FRONTIER_PARTY_SIZE; i++)
    {
        u16 id = gFrontierTempParty[i];
        EXPECT_LT(id, NUM_FRONTIER_MONS);
        EXPECT_NE(gBattleFrontierMons[id].species, SPECIES_UNOWN);
        for (u32 j = 0; j < ARRAY_COUNT(gSaveBlock2Ptr->frontier.rentalMons); j++)
            EXPECT_NE(gBattleFrontierMons[id].species, gBattleFrontierMons[j].species);
        for (u32 j = 0; j < i; j++)
            EXPECT_NE(gBattleFrontierMons[id].species, gBattleFrontierMons[gFrontierTempParty[j]].species);
    }
}
