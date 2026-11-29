#include "global.h"
#include "battle.h"
#include "battle_ai_frontier.h"
#include "battle_controllers.h"
#include "battle_frontier.h"
#include "event_data.h"
#include "malloc.h"
#include "test/test.h"
#include "constants/battle_frontier.h"
#include "constants/battle_frontier_mons.h"
#include "constants/frontier_role_tags.h"

TEST("Frontier role tags: Set IDs identify independent masks with safe fallbacks")
{
    EXPECT_EQ(Test_GetFrontierRoleTagsForSet(FRONTIER_MON_PELIPPER_1), FRONTIER_ROLE_PIVOT | FRONTIER_ROLE_WEATHER_SETTER);
    EXPECT_EQ(Test_GetFrontierRoleTagsForSet(FRONTIER_MON_PELIPPER_3), FRONTIER_ROLE_HAZARD_REMOVER | FRONTIER_ROLE_WEATHER_SETTER);
    EXPECT(Test_GetFrontierRoleTagsForSet(FRONTIER_MON_DITTO_1) & FRONTIER_ROLE_DYNAMAX_AVOID);
    EXPECT(!(Test_GetFrontierRoleTagsForSet(FRONTIER_MON_DITTO_2) & FRONTIER_ROLE_DYNAMAX_AVOID));
    EXPECT_EQ(Test_GetFrontierRoleTagsForSet(FRONTIER_MON_BEEDRILL_2), FRONTIER_ROLE_NONE);
    EXPECT_EQ(Test_GetFrontierRoleTagsForSet(NUM_FRONTIER_MONS), FRONTIER_ROLE_NONE);
    EXPECT_EQ(Test_GetFrontierRoleTagsForSet(UINT32_MAX), FRONTIER_ROLE_NONE);
}

TEST("Frontier role tags: Battle Tower AI can look up only its own registered party")
{
    static const struct TrainerMon otherTableEntry = {.species = SPECIES_PELIPPER};
    struct Pokemon *party = gParties[B_TRAINER_OPPONENT_A];
    u32 battleFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_BATTLE_TOWER;
    gBattleTypeFlags = battleFlags;
    gBattleScripting.specialTrainerBattleType = FACILITY_BATTLE_TOWER;
    gBattlersCount = 2;
    gBattlerPositions[B_BATTLER_0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[B_BATTLER_1] = B_POSITION_OPPONENT_LEFT;
    gBattlerBattleController[B_BATTLER_0] = BATTLE_CONTROLLER_PLAYER;
    gBattlerBattleController[B_BATTLER_1] = BATTLE_CONTROLLER_OPPONENT;
    gBattleStruct = AllocZeroed(sizeof(*gBattleStruct));
    FillFrontierTrainerParty(0);

    CreateFacilityMon(&gBattleFrontierMons[FRONTIER_MON_PELIPPER_1], 50, 31, 1234, 0, &party[0]);
    CreateFacilityMon(&gBattleFrontierMons[FRONTIER_MON_PELIPPER_3], 50, 31, 1234, 0, &party[1]);
    CreateFacilityMon(&otherTableEntry, 50, 31, 1234, 0, &party[2]);
    MarkFrontierOpponentPartyGimmicks();
    EXPECT_EQ(GetFrontierAIRoleTags(B_BATTLER_1, 0), FRONTIER_ROLE_PIVOT | FRONTIER_ROLE_WEATHER_SETTER);
    EXPECT_EQ(GetFrontierAIRoleTags(B_BATTLER_1, 1), FRONTIER_ROLE_HAZARD_REMOVER | FRONTIER_ROLE_WEATHER_SETTER);
    EXPECT_EQ(GetFrontierAIRoleTags(B_BATTLER_1, 2), FRONTIER_ROLE_NONE);
    EXPECT_EQ(GetFrontierAIRoleTags(B_BATTLER_1, 3), FRONTIER_ROLE_NONE);
    EXPECT_EQ(GetFrontierAIRoleTags(B_BATTLER_1, PARTY_SIZE), FRONTIER_ROLE_NONE);
    EXPECT_EQ(GetFrontierAIRoleTags(B_BATTLER_0, 0), FRONTIER_ROLE_NONE);
    EXPECT_EQ(GetFrontierAIRoleTags(B_BATTLER_3, 0), FRONTIER_ROLE_NONE);

    gBattleScripting.specialTrainerBattleType = FACILITY_BATTLE_PIKE_SINGLE;
    EXPECT_EQ(GetFrontierAIRoleTags(B_BATTLER_1, 0), FRONTIER_ROLE_NONE);
    gBattleScripting.specialTrainerBattleType = FACILITY_BATTLE_TOWER;
    gBattleTypeFlags = battleFlags | BATTLE_TYPE_RECORDED;
    EXPECT_EQ(GetFrontierAIRoleTags(B_BATTLER_1, 0), FRONTIER_ROLE_NONE);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    MarkFrontierOpponentPartyGimmicks();
    gBattleTypeFlags = battleFlags;
    EXPECT_EQ(GetFrontierAIRoleTags(B_BATTLER_1, 0), FRONTIER_ROLE_NONE);

    FillFrontierTrainerParty(0);
    FREE_AND_SET_NULL(gBattleStruct);
    gBattleTypeFlags = 0;
    gBattlersCount = 0;
    gBattlerBattleController[B_BATTLER_0] = BATTLE_CONTROLLER_NONE;
    gBattlerBattleController[B_BATTLER_1] = BATTLE_CONTROLLER_NONE;
}

TEST("Frontier role Dynamax: reserves only a viable ace in a public opening in normal Tower singles")
{
    struct Pokemon *party = gParties[B_TRAINER_OPPONENT_A];
    const u32 tower = BATTLE_TYPE_TRAINER | BATTLE_TYPE_BATTLE_TOWER;
    u32 previousDifficulty = VarGet(VAR_FRONTIER_AI_LEVEL);
    gBattleTypeFlags = tower;
    VarSet(VAR_FRONTIER_AI_LEVEL, FRONTIER_AI_LEVEL_NORMAL);
    gBattleScripting.specialTrainerBattleType = FACILITY_BATTLE_TOWER;
    gBattlersCount = 2;
    gBattlerPositions[B_BATTLER_0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[B_BATTLER_1] = B_POSITION_OPPONENT_LEFT;
    gBattlerBattleController[B_BATTLER_0] = BATTLE_CONTROLLER_PLAYER;
    gBattlerBattleController[B_BATTLER_1] = BATTLE_CONTROLLER_OPPONENT;
    gBattlerPartyIndexes[B_BATTLER_0] = 0;
    gBattlerPartyIndexes[B_BATTLER_1] = 0;
    gBattleStruct = AllocZeroed(sizeof(*gBattleStruct));
    FillFrontierTrainerParty(0);
    CreateFacilityMon(&gBattleFrontierMons[FRONTIER_MON_GENGAR_2], 50, 31, 1234, 0, &party[0]);
    CreateFacilityMon(&gBattleFrontierMons[FRONTIER_MON_CHARIZARD_3], 50, 31, 1234, 0, &party[1]);
    MarkFrontierOpponentPartyGimmicks();

    struct BattlePokemon *user = &gBattleMons[B_BATTLER_1];
    struct BattlePokemon *target = &gBattleMons[B_BATTLER_0];
    *user = (struct BattlePokemon){.species = SPECIES_GENGAR, .hp = 100, .maxHP = 100};
    *target = (struct BattlePokemon){.species = SPECIES_SNORLAX, .hp = 200, .maxHP = 200};
    EXPECT(!Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_SLUDGE_WAVE));
    target->volatiles.rechargeTimer = 1;
    EXPECT(Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_SLUDGE_WAVE));
    EXPECT(!Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_FLASH_CANNON));
    EXPECT(!Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_SLUDGE_BOMB));
    // Unrevealed moves, items and stats cannot alter the reservation vote.
    target->moves[1] = MOVE_EARTHQUAKE;
    target->item = ITEM_FOCUS_SASH;
    target->spDefense = 600;
    EXPECT(Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_SLUDGE_WAVE));
    target->volatiles.substitute = TRUE;
    EXPECT(!Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_SLUDGE_WAVE));
    target->volatiles.substitute = FALSE;
    user->hp = 74;
    EXPECT(!Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_SLUDGE_WAVE));
    user->hp = 100;

    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    EXPECT(!Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_SLUDGE_WAVE));
    gBattleTypeFlags = tower | BATTLE_TYPE_DOUBLE;
    EXPECT(!Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_SLUDGE_WAVE));
    gBattleTypeFlags = tower | BATTLE_TYPE_LINK;
    EXPECT(!Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_SLUDGE_WAVE));
    gBattleTypeFlags = tower | BATTLE_TYPE_RECORDED;
    EXPECT(!Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_SLUDGE_WAVE));
    gBattleTypeFlags = tower;
    VarSet(VAR_FRONTIER_AI_LEVEL, FRONTIER_AI_LEVEL_HARD);
    EXPECT(!Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_SLUDGE_WAVE));
    VarSet(VAR_FRONTIER_AI_LEVEL, FRONTIER_AI_LEVEL_NORMAL);

    gBattleStruct->gimmick.activeGimmick[B_TRAINER_OPPONENT_A][1] = GIMMICK_TERA;
    EXPECT(!Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_SLUDGE_WAVE));
    gBattleStruct->gimmick.activeGimmick[B_TRAINER_OPPONENT_A][1] = GIMMICK_NONE;
    const u32 zero = 0;
    SetMonData(&party[1], MON_DATA_HP, &zero);
    EXPECT(!Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_SLUDGE_WAVE));
    CreateFacilityMon(&gBattleFrontierMons[FRONTIER_MON_BEEDRILL_2], 50, 31, 1234, 0, &party[0]);
    CreateFacilityMon(&gBattleFrontierMons[FRONTIER_MON_CHARIZARD_3], 50, 31, 1234, 0, &party[1]);
    MarkFrontierOpponentPartyGimmicks();
    EXPECT(!Test_FrontierAI_ShouldReserveDynamax(B_BATTLER_1, B_BATTLER_0, MOVE_SLUDGE_WAVE));

    *user = (struct BattlePokemon){0};
    *target = (struct BattlePokemon){0};
    FillFrontierTrainerParty(0);
    FREE_AND_SET_NULL(gBattleStruct);
    gBattleTypeFlags = 0;
    gBattleScripting.specialTrainerBattleType = 0;
    gBattlersCount = 0;
    gBattlerBattleController[B_BATTLER_0] = BATTLE_CONTROLLER_NONE;
    gBattlerBattleController[B_BATTLER_1] = BATTLE_CONTROLLER_NONE;
    VarSet(VAR_FRONTIER_AI_LEVEL, previousDifficulty);
}
