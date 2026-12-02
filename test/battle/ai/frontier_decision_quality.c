#include "global.h"
#include "battle.h"
#include "battle_ai_main.h"
#include "event_data.h"
#include "random.h"
#include "test/battle.h"
#include "constants/battle_frontier.h"

#define QUALITY_FLAGS (AI_FLAG_BASIC_TRAINER | AI_FLAG_SMART_DYNAMAX)

u32 gFrontierQualityFixtureSeed;

static void InitDecisionQualityFixture(u32 seed)
{
    gFrontierQualityFixtureSeed = seed;
    RNGSeed(LocalRandomSeed(seed));
    AI_FLAGS(QUALITY_FLAGS);
    VarSet(VAR_FRONTIER_AI_LEVEL, FRONTIER_AI_LEVEL_NORMAL);
    gBattleTestRunnerState->data.recordedBattle.battleFlags |= BATTLE_TYPE_BATTLE_TOWER;
}

AI_SINGLE_BATTLE_TEST("Frontier decision quality: Darkrai survives Close Combat on its sash")
{
    GIVEN {
        InitDecisionQualityFixture(0xD401);
        PLAYER(SPECIES_INFERNAPE) { Level(50); Speed(190); Attack(250); MaxHP(300); Moves(MOVE_CLOSE_COMBAT); }
        OPPONENT(SPECIES_DARKRAI) { Level(50); Speed(150); Defense(60); SpAttack(100); Item(ITEM_FOCUS_SASH); Moves(MOVE_DARK_PULSE, MOVE_HYPNOSIS, MOVE_NASTY_PLOT, MOVE_FOCUS_BLAST); DynamaxLevel(10); }
        OPPONENT(SPECIES_GENGAR) { Level(50); Speed(100); Moves(MOVE_SHADOW_BALL); DynamaxLevel(10); }
    } WHEN {
        TURN { MOVE(player, MOVE_CLOSE_COMBAT); }
        TURN { MOVE(player, MOVE_CLOSE_COMBAT); }
    } THEN {
        EXPECT_EQ(GetMonData(&GetBattlerParty(B_BATTLER_1)[0], MON_DATA_HP), 0);
        Test_MgbaPrintf("QUALITY END %d turns%d HP%d/%d", gBattleOutcome, gBattleResults.battleTurnCounter, gBattleMons[B_BATTLER_0].hp, gBattleMons[B_BATTLER_1].hp);
    }
}

AI_SINGLE_BATTLE_TEST("Frontier decision quality: Zamazenta faces observed Spectral Thief")
{
    GIVEN {
        InitDecisionQualityFixture(0xD402);
        PLAYER(SPECIES_MARSHADOW) { Level(50); Speed(180); Attack(115); Defense(200); MaxHP(240); Moves(MOVE_SPECTRAL_THIEF); }
        OPPONENT(SPECIES_ZAMAZENTA_HERO) { Level(50); Speed(110); Attack(100); Defense(170); MaxHP(260); Ability(ABILITY_DAUNTLESS_SHIELD); Item(ITEM_RUSTED_SHIELD); Moves(MOVE_IRON_DEFENSE, MOVE_BODY_PRESS, MOVE_IRON_HEAD, MOVE_CRUNCH); }
    } WHEN {
        TURN { MOVE(player, MOVE_SPECTRAL_THIEF); EXPECT_MOVE(opponent, MOVE_IRON_HEAD); }
        TURN { MOVE(player, MOVE_SPECTRAL_THIEF); }
        TURN { MOVE(player, MOVE_SPECTRAL_THIEF); }
        TURN { MOVE(player, MOVE_SPECTRAL_THIEF); }
        TURN { MOVE(player, MOVE_SPECTRAL_THIEF); }
    } THEN {
        EXPECT_EQ(gBattleOutcome, B_OUTCOME_WON);
        Test_MgbaPrintf("QUALITY END %d turns%d HP%d/%d stages%d/%d", gBattleOutcome, gBattleResults.battleTurnCounter, gBattleMons[B_BATTLER_0].hp, gBattleMons[B_BATTLER_1].hp, gBattleMons[B_BATTLER_0].statStages[STAT_DEF], gBattleMons[B_BATTLER_1].statStages[STAT_DEF]);
    }
}

AI_SINGLE_BATTLE_TEST("Frontier decision quality: Max Guard competes with a damaging slot")
{
    GIVEN {
        InitDecisionQualityFixture(0xD403);
        // The immune foe and fixed damage give Max Guard a chance to be selected.
        PLAYER(SPECIES_DUSKNOIR) { Level(50); Speed(70); MaxHP(360); Moves(MOVE_DRAGON_RAGE); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); Speed(60); Attack(80); Defense(140); HP(60); MaxHP(180); Moves(MOVE_TACKLE, MOVE_TOXIC, MOVE_RECOVER, MOVE_SWORDS_DANCE); DynamaxLevel(10); }
    } WHEN {
        TURN { MOVE(player, MOVE_DRAGON_RAGE); }
        TURN { MOVE(player, MOVE_DRAGON_RAGE); }
        TURN { MOVE(player, MOVE_DRAGON_RAGE); }
    } THEN {
        EXPECT_GE(gBattleResults.battleTurnCounter, 2);
        Test_MgbaPrintf("QUALITY END %d turns%d HP%d/%d", gBattleOutcome, gBattleResults.battleTurnCounter, gBattleMons[B_BATTLER_0].hp, gBattleMons[B_BATTLER_1].hp);
    }
}

AI_SINGLE_BATTLE_TEST("Frontier decision quality: Protect trades a turn for poison damage")
{
    GIVEN {
        InitDecisionQualityFixture(0xD404);
        PLAYER(SPECIES_WOBBUFFET) { Level(50); Speed(90); Attack(85); Defense(150); HP(300); MaxHP(300); Status1(STATUS1_TOXIC_POISON); Moves(MOVE_TACKLE); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); Speed(60); Attack(75); Defense(150); HP(150); MaxHP(150); Moves(MOVE_TACKLE, MOVE_PROTECT); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); }
        TURN { MOVE(player, MOVE_TACKLE); }
        TURN { MOVE(player, MOVE_TACKLE); }
        TURN { MOVE(player, MOVE_TACKLE); }
    } THEN {
        Test_MgbaPrintf("QUALITY END %d turns%d HP%d/%d", gBattleOutcome, gBattleResults.battleTurnCounter, gBattleMons[B_BATTLER_0].hp, gBattleMons[B_BATTLER_1].hp);
    }
}
