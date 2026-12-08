#include "global.h"
#include "battle.h"
#include "battle_ai_main.h"
#include "battle_gimmick_extra.h"
#include "battle_util.h"
#include "battle_z_move.h"
#include "event_data.h"
#include "test/battle.h"
#include "constants/battle_frontier.h"

#define TOWER_FOLLOW_UP (BATTLE_TYPE_BATTLE_TOWER | RECORDED_BATTLE_Z_FOLLOW_UP)
#define INDEPENDENT_GIMMICKS (RECORDED_BATTLE_Z_FOLLOW_UP | RECORDED_BATTLE_INDEPENDENT_GIMMICKS)

static void ConfigureFollowUp(enum Gimmick gimmick)
{
    if (gimmick == GIMMICK_TERA)
        TeraType_(0, TYPE_NORMAL);
    else
        DynamaxLevel_(0, 10);
}

static void ConfigureGimmick(enum Gimmick gimmick)
{
    if (gimmick == GIMMICK_Z_MOVE)
        Item(ITEM_NORMALIUM_Z);
    else
        ConfigureFollowUp(gimmick);
}

SINGLE_BATTLE_TEST("Independent gimmicks: separate Pokemon can use all three once in any order")
{
    enum Gimmick first, second, third;
    PARAMETRIZE { first = GIMMICK_Z_MOVE; second = GIMMICK_TERA; third = GIMMICK_DYNAMAX; }
    PARAMETRIZE { first = GIMMICK_Z_MOVE; second = GIMMICK_DYNAMAX; third = GIMMICK_TERA; }
    PARAMETRIZE { first = GIMMICK_TERA; second = GIMMICK_Z_MOVE; third = GIMMICK_DYNAMAX; }
    PARAMETRIZE { first = GIMMICK_TERA; second = GIMMICK_DYNAMAX; third = GIMMICK_Z_MOVE; }
    PARAMETRIZE { first = GIMMICK_DYNAMAX; second = GIMMICK_Z_MOVE; third = GIMMICK_TERA; }
    PARAMETRIZE { first = GIMMICK_DYNAMAX; second = GIMMICK_TERA; third = GIMMICK_Z_MOVE; }

    GIVEN {
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= INDEPENDENT_GIMMICKS;
        GIVE_PLAYER_ITEM(ITEM_Z_POWER_RING, 1);
        PLAYER(SPECIES_WOBBUFFET) { ConfigureGimmick(first); }
        PLAYER(SPECIES_SNORLAX) { ConfigureGimmick(second); }
        PLAYER(SPECIES_BLISSEY) { ConfigureGimmick(third); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE, gimmick: first); }
        TURN { SWITCH(player, 1); }
        TURN { MOVE(player, MOVE_CELEBRATE, gimmick: second); }
        TURN { SWITCH(player, 2); }
        TURN { MOVE(player, MOVE_CELEBRATE, gimmick: third); }
    } THEN {
        EXPECT(IsGimmickLimitReached(B_BATTLER_0, GIMMICK_Z_MOVE));
        EXPECT(IsGimmickLimitReached(B_BATTLER_0, GIMMICK_TERA));
        EXPECT(IsGimmickLimitReached(B_BATTLER_0, GIMMICK_DYNAMAX));
        EXPECT(!IsGimmickLimitReached(B_BATTLER_0, GIMMICK_MEGA));
        EXPECT(!IsGimmickLimitReached(B_BATTLER_1, first));
    }
}

SINGLE_BATTLE_TEST("Independent gimmicks: a Pokemon cannot use both Tera and Dynamax, including after a Z-Move")
{
    enum Gimmick first, other;
    bool32 useZFirst;
    PARAMETRIZE { first = GIMMICK_TERA; other = GIMMICK_DYNAMAX; useZFirst = FALSE; }
    PARAMETRIZE { first = GIMMICK_TERA; other = GIMMICK_DYNAMAX; useZFirst = TRUE; }
    PARAMETRIZE { first = GIMMICK_DYNAMAX; other = GIMMICK_TERA; useZFirst = FALSE; }
    PARAMETRIZE { first = GIMMICK_DYNAMAX; other = GIMMICK_TERA; useZFirst = TRUE; }

    GIVEN {
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= INDEPENDENT_GIMMICKS;
        GIVE_PLAYER_ITEM(ITEM_Z_POWER_RING, 1);
        PLAYER(SPECIES_WOBBUFFET) {
            ConfigureFollowUp(first);
            if (useZFirst)
                Item(ITEM_NORMALIUM_Z);
        }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        if (useZFirst)
            TURN { MOVE(player, MOVE_CELEBRATE, gimmick: GIMMICK_Z_MOVE); }
        TURN { MOVE(player, MOVE_CELEBRATE, gimmick: first); }
        TURN { MOVE(player, MOVE_SPLASH); }
        TURN { MOVE(player, MOVE_SPLASH); }
    } THEN {
        EXPECT_EQ(GetActiveGimmick(B_BATTLER_0), first == GIMMICK_TERA ? GIMMICK_TERA : GIMMICK_NONE);
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_0, first));
        EXPECT(!IsGimmickLimitReached(B_BATTLER_0, other));
        EXPECT(!HasBattlerUsedZMoveForFollowUp(B_BATTLER_0));
        player->item = ITEM_NONE;
        gBattleTestRunnerState->data.chosenGimmick[B_TRAINER_PLAYER][0] = other;
        EXPECT(!CanActivateGimmick(B_BATTLER_0, other));
    }
}

SINGLE_BATTLE_TEST("Factory: a defeated Mega Pokemon returns to its base form before swapping")
{
    GIVEN {
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= BATTLE_TYPE_FACTORY;
        WITH_CONFIG(B_FAINTING_KEEPS_FORM, GEN_CHAMPIONS);
        PLAYER(SPECIES_WOBBUFFET) { Speed(1); }
        OPPONENT(SPECIES_VENUSAUR) { HP(1); Speed(2); Item(ITEM_VENUSAURITE); }
    } WHEN {
        TURN {
            MOVE(opponent, MOVE_CELEBRATE, gimmick: GIMMICK_MEGA);
            MOVE(player, MOVE_AERIAL_ACE);
        }
    } THEN {
        EXPECT_EQ(gBattleOutcome, B_OUTCOME_WON);
        EXPECT_EQ(opponent->species, SPECIES_VENUSAUR_MEGA);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_OPPONENT_A][0], MON_DATA_SPECIES), SPECIES_VENUSAUR);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_OPPONENT_A][0], MON_DATA_HELD_ITEM), ITEM_VENUSAURITE);
    }
}

AI_SINGLE_BATTLE_TEST("Tower Z follow-up: both sides can use their own follow-up while holding a spent Z-Crystal")
{
    enum Gimmick followUp;
    PARAMETRIZE { followUp = GIMMICK_TERA; }
    PARAMETRIZE { followUp = GIMMICK_DYNAMAX; }

    GIVEN {
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= BATTLE_TYPE_BATTLE_TOWER | INDEPENDENT_GIMMICKS;
        GIVE_PLAYER_ITEM(ITEM_Z_POWER_RING, 1);
        PLAYER(SPECIES_WOBBUFFET) { Speed(2); Item(ITEM_NORMALIUM_Z); }
        AI_FLAGS(AI_FLAG_BASIC_TRAINER);
        OPPONENT(SPECIES_WOBBUFFET) { Speed(1); Item(ITEM_NORMALIUM_Z); Moves(MOVE_QUICK_ATTACK); ConfigureFollowUp(followUp); }
    } WHEN {
        TURN {
            MOVE(player, MOVE_CELEBRATE, gimmick: GIMMICK_Z_MOVE);
            EXPECT_MOVE(opponent, MOVE_QUICK_ATTACK, gimmick: GIMMICK_Z_MOVE);
        }
        TURN {
            MOVE(player, MOVE_CELEBRATE, gimmick: followUp);
            EXPECT_MOVE(opponent, MOVE_QUICK_ATTACK, gimmick: followUp);
        }
    } SCENE {
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_ZMOVE_ACTIVATE, player);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_ZMOVE_ACTIVATE, opponent);
        if (followUp == GIMMICK_TERA)
        {
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_TERA_ACTIVATE, player);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_TERA_ACTIVATE, opponent);
        }
        else
        {
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_DYNAMAX_GROWTH, player);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_DYNAMAX_GROWTH, opponent);
        }
    } THEN {
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_0, GIMMICK_Z_MOVE));
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_0, followUp));
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_1, GIMMICK_Z_MOVE));
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_1, followUp));
        EXPECT_EQ(player->item, ITEM_NORMALIUM_Z);
    }
}

AI_SINGLE_BATTLE_TEST("Tower Z follow-up: a replacement can use either follow-up after switching or fainting")
{
    enum Gimmick followUp;
    bool32 faint, followUpUsed;
    PARAMETRIZE { followUp = GIMMICK_TERA; faint = FALSE; followUpUsed = TRUE; }
    PARAMETRIZE { followUp = GIMMICK_DYNAMAX; faint = FALSE; followUpUsed = TRUE; }
    PARAMETRIZE { followUp = GIMMICK_TERA; faint = TRUE; followUpUsed = TRUE; }
    PARAMETRIZE { followUp = GIMMICK_DYNAMAX; faint = TRUE; followUpUsed = TRUE; }
    PARAMETRIZE { followUp = GIMMICK_TERA; faint = FALSE; followUpUsed = FALSE; }

    GIVEN {
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= TOWER_FOLLOW_UP;
        GIVE_PLAYER_ITEM(ITEM_Z_POWER_RING, 1);
        PLAYER(SPECIES_WOBBUFFET) { HP(1); Speed(2); Item(ITEM_NORMALIUM_Z); }
        PLAYER(SPECIES_SNORLAX) { Speed(3); ConfigureFollowUp(followUp); }
        PLAYER(SPECIES_BLISSEY) { Speed(4); }
        AI_FLAGS(AI_FLAG_BASIC_TRAINER);
        OPPONENT(SPECIES_WOBBUFFET) { Speed(1); Moves(faint ? MOVE_DRAGON_RAGE : MOVE_SPLASH); }
    } WHEN {
        if (faint)
        {
            TURN {
                MOVE(player, MOVE_CELEBRATE, gimmick: GIMMICK_Z_MOVE);
                EXPECT_MOVE(opponent, MOVE_DRAGON_RAGE);
                SEND_OUT(player, 1);
            }
        }
        else
        {
            TURN { MOVE(player, MOVE_CELEBRATE, gimmick: GIMMICK_Z_MOVE); }
            TURN { SWITCH(player, 2); }
            TURN { SWITCH(player, 1); }
        }
        if (followUpUsed)
        {
            TURN { MOVE(player, MOVE_SPLASH, gimmick: followUp); }
        }
    } THEN {
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_0, GIMMICK_Z_MOVE));
        EXPECT_EQ(HasTrainerUsedGimmick(B_BATTLER_0, followUp), followUpUsed);
        EXPECT(!HasTrainerUsedGimmick(B_BATTLER_1, GIMMICK_Z_MOVE));

        enum Gimmick other = followUp == GIMMICK_TERA ? GIMMICK_DYNAMAX : GIMMICK_TERA;
        gBattleTestRunnerState->data.chosenGimmick[B_TRAINER_PLAYER][1] = other;
        if (followUpUsed)
        {
            u8 partyIndex = gBattlerPartyIndexes[B_BATTLER_0];
            // Check the side limit with an unused party slot and no active form.
            gBattlerPartyIndexes[B_BATTLER_0] = 2;
            gBattleTestRunnerState->data.chosenGimmick[B_TRAINER_PLAYER][2] = other;
            EXPECT(!CanActivateGimmick(B_BATTLER_0, other));
            gBattlerPartyIndexes[B_BATTLER_0] = partyIndex;
        }
        else
        {
            EXPECT(CanActivateGimmick(B_BATTLER_0, other));
            gBattleTestRunnerState->data.chosenGimmick[B_TRAINER_PLAYER][1] = followUp;
            EXPECT(CanActivateGimmick(B_BATTLER_0, followUp));
        }
    }
}

AI_SINGLE_BATTLE_TEST("Tower Z follow-up: taking Tera or Dynamax first locks both alternatives after switching")
{
    enum Gimmick first, other;
    bool32 newRules;
    PARAMETRIZE { first = GIMMICK_TERA; other = GIMMICK_DYNAMAX; newRules = TRUE; }
    PARAMETRIZE { first = GIMMICK_DYNAMAX; other = GIMMICK_TERA; newRules = TRUE; }
    PARAMETRIZE { first = GIMMICK_TERA; other = GIMMICK_DYNAMAX; newRules = FALSE; }
    PARAMETRIZE { first = GIMMICK_DYNAMAX; other = GIMMICK_TERA; newRules = FALSE; }

    GIVEN {
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= BATTLE_TYPE_BATTLE_TOWER;
        if (newRules)
            gBattleTestRunnerState->data.recordedBattle.battleFlags |= RECORDED_BATTLE_Z_FOLLOW_UP;
        GIVE_PLAYER_ITEM(ITEM_Z_POWER_RING, 1);
        PLAYER(SPECIES_WOBBUFFET) { ConfigureFollowUp(first); }
        PLAYER(SPECIES_WOBBUFFET) { Item(ITEM_NORMALIUM_Z); }
        OPPONENT(SPECIES_WOBBUFFET) { Moves(MOVE_SPLASH); }
    } WHEN {
        TURN { MOVE(player, MOVE_SPLASH, gimmick: first); }
        TURN { SWITCH(player, 1); }
    } THEN {
        EXPECT_EQ(GetActiveGimmick(B_BATTLER_0), GIMMICK_NONE);
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_0, first));
        EXPECT_EQ(CanUseZMove(B_BATTLER_0), !newRules);
        player->item = ITEM_NONE;
        gBattleTestRunnerState->data.chosenGimmick[B_TRAINER_PLAYER][1] = other;
        EXPECT_EQ(CanActivateGimmick(B_BATTLER_0, other), !newRules);
    }
}

AI_SINGLE_BATTLE_TEST("Tower Z follow-up: sleep preserves the Z-Move while an immune target consumes it")
{
    bool32 asleep;
    PARAMETRIZE { asleep = TRUE; }
    PARAMETRIZE { asleep = FALSE; }

    GIVEN {
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= TOWER_FOLLOW_UP;
        GIVE_PLAYER_ITEM(ITEM_Z_POWER_RING, 1);
        PLAYER(SPECIES_WOBBUFFET) {
            Item(ITEM_NORMALIUM_Z);
            MovesWithPP({MOVE_POUND, 1}, {MOVE_SCRATCH, 0});
            if (asleep)
                Status1(STATUS1_SLEEP_TURN(3));
        }
        OPPONENT(SPECIES_GENGAR) { Moves(MOVE_SPLASH); }
    } WHEN {
        TURN { MOVE(player, MOVE_POUND, gimmick: GIMMICK_Z_MOVE); }
    } THEN {
        EXPECT_EQ(HasTrainerUsedGimmick(B_BATTLER_0, GIMMICK_Z_MOVE), !asleep);
        EXPECT_EQ(CanUseZMove(B_BATTLER_0), asleep);
        if (asleep)
        {
            EXPECT(IsViableZMove(B_BATTLER_0, MOVE_POUND));
            EXPECT(!IsViableZMove(B_BATTLER_0, MOVE_SCRATCH));
        }
        gBattleTestRunnerState->data.chosenGimmick[B_TRAINER_PLAYER][0] = GIMMICK_TERA;
        EXPECT_EQ(CanActivateGimmick(B_BATTLER_0, GIMMICK_TERA), !asleep);
        EXPECT_EQ(GetActiveGimmick(B_BATTLER_0), GIMMICK_NONE);
    }
}

AI_SINGLE_BATTLE_TEST("Tower Z follow-up: difficulty flags allow AI to use Dynamax after its Z-Move")
{
    u16 difficulty;
    PARAMETRIZE { difficulty = FRONTIER_AI_LEVEL_NORMAL; }
    PARAMETRIZE { difficulty = FRONTIER_AI_LEVEL_HARD; }
    PARAMETRIZE { difficulty = FRONTIER_AI_LEVEL_STRONGEST; }

    GIVEN {
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= TOWER_FOLLOW_UP;
        VarSet(VAR_FRONTIER_AI_LEVEL, difficulty);
        u32 battleType = gBattleTypeFlags;
        gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_BATTLE_TOWER;
        AI_FLAGS(Test_GetAiFlags(1, B_BATTLER_1));
        gBattleTypeFlags = battleType;
        PLAYER(SPECIES_WOBBUFFET) { MaxHP(450); HP(450); Speed(1); Moves(MOVE_SPLASH); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(2); Item(ITEM_NORMALIUM_Z); DynamaxLevel(10); Moves(MOVE_QUICK_ATTACK); }
    } WHEN {
        TURN { MOVE(player, MOVE_SPLASH); EXPECT_MOVE(opponent, MOVE_QUICK_ATTACK, gimmick: GIMMICK_Z_MOVE); }
        TURN { MOVE(player, MOVE_SPLASH); EXPECT_MOVE(opponent, MOVE_QUICK_ATTACK, gimmick: GIMMICK_DYNAMAX); }
    } THEN {
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_1, GIMMICK_Z_MOVE));
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_1, GIMMICK_DYNAMAX));
    }
}


AI_SINGLE_BATTLE_TEST("Tower Z follow-up: a spent Z-Move stays spent after Dynamax ends and a Z user switches in")
{
    GIVEN {
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= TOWER_FOLLOW_UP;
        GIVE_PLAYER_ITEM(ITEM_Z_POWER_RING, 1);
        PLAYER(SPECIES_WOBBUFFET) { Item(ITEM_NORMALIUM_Z); }
        PLAYER(SPECIES_BLISSEY) { Item(ITEM_NORMALIUM_Z); }
        OPPONENT(SPECIES_WOBBUFFET) { Moves(MOVE_SPLASH); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE, gimmick: GIMMICK_Z_MOVE); }
        TURN { MOVE(player, MOVE_SPLASH, gimmick: GIMMICK_DYNAMAX); }
        TURN { MOVE(player, MOVE_SPLASH); }
        TURN { MOVE(player, MOVE_SPLASH); }
        TURN { SWITCH(player, 1); }
    } THEN {
        EXPECT_EQ(GetActiveGimmick(B_BATTLER_0), GIMMICK_NONE);
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_0, GIMMICK_Z_MOVE));
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_0, GIMMICK_DYNAMAX));
        EXPECT(!CanUseZMove(B_BATTLER_0));
        player->item = ITEM_NONE;
        gBattleTestRunnerState->data.chosenGimmick[B_TRAINER_PLAYER][1] = GIMMICK_TERA;
        EXPECT(!CanActivateGimmick(B_BATTLER_0, GIMMICK_TERA));
    }
}

TEST("Z follow-up: live battles use new rules and unmarked recordings retain old rules")
{
    u32 savedFlags = gBattleTypeFlags;
    static const u32 liveFlags[] = {
        0,
        BATTLE_TYPE_TRAINER,
        BATTLE_TYPE_TRAINER | BATTLE_TYPE_FACTORY,
        BATTLE_TYPE_TRAINER | BATTLE_TYPE_PALACE,
        BATTLE_TYPE_LINK | BATTLE_TYPE_TRAINER,
        BATTLE_TYPE_DOUBLE | BATTLE_TYPE_TRAINER,
        BATTLE_TYPE_LINK | BATTLE_TYPE_DOUBLE | BATTLE_TYPE_MULTI | BATTLE_TYPE_TRAINER,
    };
    for (u32 i = 0; i < ARRAY_COUNT(liveFlags); i++)
    {
        gBattleTypeFlags = liveFlags[i];
        EXPECT(UseZMoveFollowUpRules());
        gBattleTypeFlags |= BATTLE_TYPE_RECORDED;
        EXPECT(!UseZMoveFollowUpRules());
        gBattleTypeFlags |= RECORDED_BATTLE_Z_FOLLOW_UP;
        EXPECT(UseZMoveFollowUpRules());
    }
    gBattleTypeFlags = savedFlags;
}

MULTI_BATTLE_TEST("Z follow-up: linked partners can spend a separate trainer's remaining side allowance")
{
    GIVEN {
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= RECORDED_BATTLE_Z_FOLLOW_UP;
        GIVE_PLAYER_ITEM(ITEM_Z_POWER_RING, 1);
        PLAYER(SPECIES_WOBBUFFET) { Speed(4); Item(ITEM_NORMALIUM_Z); }
        PARTNER(SPECIES_WOBBUFFET) { Speed(2); TeraType(TYPE_NORMAL); }
        OPPONENT_A(SPECIES_WOBBUFFET) { Speed(3); Item(ITEM_NORMALIUM_Z); }
        OPPONENT_B(SPECIES_WOBBUFFET) { Speed(1); DynamaxLevel(10); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE, gimmick: GIMMICK_Z_MOVE);
            MOVE(opponentLeft, MOVE_CELEBRATE, gimmick: GIMMICK_Z_MOVE);
        }
        TURN {
            MOVE(playerRight, MOVE_CELEBRATE, gimmick: GIMMICK_TERA);
            MOVE(opponentRight, MOVE_CELEBRATE, gimmick: GIMMICK_DYNAMAX);
        }
    } SCENE {
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_ZMOVE_ACTIVATE, playerLeft);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_ZMOVE_ACTIVATE, opponentLeft);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_TERA_ACTIVATE, playerRight);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_DYNAMAX_GROWTH, opponentRight);
    } THEN {
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_2, GIMMICK_Z_MOVE));
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_3, GIMMICK_Z_MOVE));
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_0, GIMMICK_TERA));
        EXPECT(HasTrainerUsedGimmick(B_BATTLER_1, GIMMICK_DYNAMAX));
        EXPECT(IsGimmickLimitReached(B_BATTLER_0, GIMMICK_DYNAMAX));
        EXPECT(IsGimmickLimitReached(B_BATTLER_1, GIMMICK_TERA));
    }
}

DOUBLE_BATTLE_TEST("Z follow-up: a same-turn Z request cannot unlock a partner follow-up")
{
    GIVEN {
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= RECORDED_BATTLE_Z_FOLLOW_UP;
        GIVE_PLAYER_ITEM(ITEM_Z_POWER_RING, 1);
        PLAYER(SPECIES_WOBBUFFET) { Item(ITEM_NORMALIUM_Z); }
        PLAYER(SPECIES_WOBBUFFET) { TeraType(TYPE_NORMAL); }
        OPPONENT(SPECIES_WOBBUFFET);
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE, gimmick: GIMMICK_Z_MOVE);
            MOVE(playerRight, MOVE_CELEBRATE, gimmick: GIMMICK_TERA);
        }
    } THEN {
        EXPECT_NE(HasTrainerUsedGimmick(B_BATTLER_0, GIMMICK_Z_MOVE), HasTrainerUsedGimmick(B_BATTLER_0, GIMMICK_TERA));
    }
}

DOUBLE_BATTLE_TEST("Independent gimmicks: two Pokemon can use Tera and Dynamax on the same turn")
{
    bool32 independent;
    PARAMETRIZE { independent = FALSE; }
    PARAMETRIZE { independent = TRUE; }

    GIVEN {
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= independent ? INDEPENDENT_GIMMICKS : RECORDED_BATTLE_Z_FOLLOW_UP;
        PLAYER(SPECIES_WOBBUFFET) { TeraType(TYPE_NORMAL); }
        PLAYER(SPECIES_WOBBUFFET) { DynamaxLevel(10); }
        OPPONENT(SPECIES_WOBBUFFET);
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE, gimmick: GIMMICK_TERA);
            MOVE(playerRight, MOVE_CELEBRATE, gimmick: GIMMICK_DYNAMAX);
        }
    } THEN {
        if (independent)
        {
            EXPECT(HasTrainerUsedGimmick(B_BATTLER_0, GIMMICK_TERA));
            EXPECT(HasTrainerUsedGimmick(B_BATTLER_0, GIMMICK_DYNAMAX));
        }
        else
        {
            EXPECT_NE(HasTrainerUsedGimmick(B_BATTLER_0, GIMMICK_TERA), HasTrainerUsedGimmick(B_BATTLER_0, GIMMICK_DYNAMAX));
        }
        EXPECT_EQ(IsGimmickLimitReached(B_BATTLER_0, GIMMICK_Z_MOVE), !independent);
        EXPECT(IsGimmickLimitReached(B_BATTLER_2, GIMMICK_TERA));
        EXPECT(IsGimmickLimitReached(B_BATTLER_2, GIMMICK_DYNAMAX));
    }
}
