#include "global.h"
#include "battle.h"
#include "battle_controllers.h"
#include "battle_frontier.h"
#include "frontier_dynamax_suitability.h"
#include "malloc.h"
#include "test/test.h"
#include "constants/battle_frontier.h"
#include "constants/battle_frontier_mons.h"

TEST("Frontier Dynamax suitability: profiles cover valid IDs and fail closed on invalid IDs")
{
    for (u32 set = 0; set < NUM_FRONTIER_MONS; set++)
    {
        u16 value = GetFrontierDynamaxProfile(set);
        EXPECT((value & 0x0FFF) != FRONTIER_DYNAMAX_PROFILE_UNKNOWN);
        EXPECT_EQ(value >> 14, 0);
    }
    EXPECT(GetFrontierDynamaxProfile(FRONTIER_MON_KINGDRA_1) != GetFrontierDynamaxProfile(FRONTIER_MON_KINGDRA_2));
    EXPECT_EQ(GetFrontierDynamaxProfile(NUM_FRONTIER_MONS), FRONTIER_DYNAMAX_PROFILE_UNKNOWN);
    EXPECT_EQ(GetFrontierDynamaxProfile(FRONTIER_DYNAMAX_SET_UNKNOWN), FRONTIER_DYNAMAX_PROFILE_UNKNOWN);
    EXPECT_EQ(GetFrontierDynamaxProfile(UINT32_MAX), FRONTIER_DYNAMAX_PROFILE_UNKNOWN);
}

TEST("Frontier Dynamax suitability: only registered Tower singles slots can supply a profile")
{
    static const struct TrainerMon unknown = {.species = SPECIES_KINGDRA};
    struct Pokemon *party = gParties[B_TRAINER_OPPONENT_A];
    u32 tower = BATTLE_TYPE_TRAINER | BATTLE_TYPE_BATTLE_TOWER;
    gBattleTypeFlags = tower;
    gBattlersCount = 2;
    gBattlerPositions[B_BATTLER_0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[B_BATTLER_1] = B_POSITION_OPPONENT_LEFT;
    gBattlerBattleController[B_BATTLER_0] = BATTLE_CONTROLLER_PLAYER;
    gBattlerBattleController[B_BATTLER_1] = BATTLE_CONTROLLER_OPPONENT;
    gBattleScripting.specialTrainerBattleType = FACILITY_BATTLE_TOWER;
    gBattleStruct = AllocZeroed(sizeof(*gBattleStruct));
    FillFrontierTrainerParty(0);
    CreateFacilityMon(&gBattleFrontierMons[FRONTIER_MON_KINGDRA_1], 50, 31, 1234, 0, &party[0]);
    CreateFacilityMon(&gBattleFrontierMons[FRONTIER_MON_KINGDRA_2], 50, 31, 1234, 0, &party[1]);
    CreateFacilityMon(&unknown, 50, 31, 1234, 0, &party[2]);
    EXPECT_EQ(GetFrontierAIDynamaxSetId(B_BATTLER_1, 0), FRONTIER_MON_KINGDRA_1);
    EXPECT_EQ(GetFrontierAIDynamaxSetId(B_BATTLER_1, 1), FRONTIER_MON_KINGDRA_2);
    EXPECT_EQ(GetFrontierAIDynamaxSetId(B_BATTLER_1, 2), FRONTIER_DYNAMAX_SET_UNKNOWN);
    EXPECT_EQ(GetFrontierAIDynamaxSetId(B_BATTLER_0, 0), FRONTIER_DYNAMAX_SET_UNKNOWN);
    EXPECT_EQ(GetFrontierAIDynamaxSetId(B_BATTLER_1, FRONTIER_PARTY_SIZE), FRONTIER_DYNAMAX_SET_UNKNOWN);
    gBattleTypeFlags = tower | BATTLE_TYPE_DOUBLE;
    EXPECT_EQ(GetFrontierAIDynamaxSetId(B_BATTLER_1, 0), FRONTIER_DYNAMAX_SET_UNKNOWN);
    gBattleTypeFlags = tower | BATTLE_TYPE_LINK;
    EXPECT_EQ(GetFrontierAIDynamaxSetId(B_BATTLER_1, 0), FRONTIER_DYNAMAX_SET_UNKNOWN);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    EXPECT_EQ(GetFrontierAIDynamaxSetId(B_BATTLER_1, 0), FRONTIER_DYNAMAX_SET_UNKNOWN);
    FillFrontierTrainerParty(0);
    FREE_AND_SET_NULL(gBattleStruct);
    gBattleTypeFlags = 0;
    gBattlersCount = 0;
    gBattlerBattleController[B_BATTLER_0] = BATTLE_CONTROLLER_NONE;
    gBattlerBattleController[B_BATTLER_1] = BATTLE_CONTROLLER_NONE;
}
