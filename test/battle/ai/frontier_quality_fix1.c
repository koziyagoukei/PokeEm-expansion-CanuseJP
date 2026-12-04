#include "global.h"
#include "battle.h"
#include "battle_ai_main.h"
#include "event_data.h"
#include "random.h"
#include "test/battle.h"
#include "constants/battle_frontier.h"

#if MAX_TURNS >= 30

extern u32 gFrontierQualityFixtureSeed;

static void StartQualityTrial(u32 traceId, u32 seed)
{
    gFrontierQualityFixtureSeed = traceId;
    RNGSeed(LocalRandomSeed(seed));
    AI_FLAGS(AI_FLAG_BASIC_TRAINER | AI_FLAG_SMART_DYNAMAX);
    VarSet(VAR_FRONTIER_AI_LEVEL, FRONTIER_AI_LEVEL_NORMAL);
    gBattleTestRunnerState->data.recordedBattle.battleFlags |= BATTLE_TYPE_BATTLE_TOWER;
}

AI_SINGLE_BATTLE_TEST("Frontier fix1 B: theft and a change of attack")
{
    u32 card = 0;
    for (u32 n = 0; n < 72; n++)
        PARAMETRIZE { card = n; }
    u32 seed = card % 4, policy = card / 24;
    u32 hp = 70 + (card / 4 % 6) * 25;

    GIVEN {
        StartQualityTrial(61000 + card, 0xB411 + seed);
        Test_MgbaPrintf("VALIDATION BEGIN %d %d", 20 + card / 4, seed);
        PLAYER(SPECIES_MARSHADOW) {
            Level(50); HP(hp); MaxHP(195); Speed(policy == 2 ? 130 : 177);
            Moves(MOVE_SPECTRAL_THIEF, MOVE_CLOSE_COMBAT, MOVE_SHADOW_SNEAK, MOVE_BULK_UP);
        }
        OPPONENT(SPECIES_ZAMAZENTA_HERO) {
            Level(50); Speed(151); Ability(ABILITY_DAUNTLESS_SHIELD); Item(ITEM_RUSTED_SHIELD);
            Moves(MOVE_IRON_DEFENSE, MOVE_BODY_PRESS, MOVE_IRON_HEAD, MOVE_CRUNCH);
        }
    } WHEN {
        for (u32 turn = 0; turn < 30; turn++)
        {
            TURN {
                if (turn == 0 || (policy != 1 && turn < 8))
                    MOVE(player, MOVE_SPECTRAL_THIEF);
                else if (policy == 1 && turn < 6)
                    MOVE(player, MOVE_CLOSE_COMBAT);
                else
                    MOVE(player, MOVE_SHADOW_SNEAK);
            }
        }
    } THEN {
        Test_MgbaPrintf("VALIDATION END %d %d outcome%d turns%d HP%d/%d",
            20 + card / 4, seed, gBattleOutcome, gBattleResults.battleTurnCounter,
            gBattleMons[B_BATTLER_0].hp, gBattleMons[B_BATTLER_1].hp);
        gFrontierQualityFixtureSeed = 0;
    }
}

AI_SINGLE_BATTLE_TEST("Frontier fix1 C: damaging alternatives to Max Guard")
{
    u32 card = 0;
    for (u32 n = 0; n < 16; n++)
        PARAMETRIZE { card = n; }
    u32 seed = card % 4, scenario = card / 4;

    GIVEN {
        StartQualityTrial(62000 + card, 0xC411 + seed);
        Test_MgbaPrintf("VALIDATION BEGIN %d %d", 32 + scenario, seed);
        PLAYER(SPECIES_REGISTEEL) {
            Level(50); Speed(75); HP(scenario == 0 || scenario == 3 ? 32 : 100); MaxHP(160); Defense(125);
            Moves(MOVE_DRAGON_RAGE, MOVE_EARTHQUAKE);
            if (scenario == 2)
                DynamaxLevel(10);
        }
        OPPONENT(SPECIES_SNORLAX) {
            Level(50); Speed(60); Attack(180); HP(60); MaxHP(180);
            if (scenario != 3)
                DynamaxLevel(10);
            Moves(MOVE_TACKLE, MOVE_RECOVER, MOVE_SWORDS_DANCE, MOVE_PROTECT);
        }
    } WHEN {
        for (u32 turn = 0; turn < 5; turn++)
        {
            TURN {
                if (scenario == 2 && turn == 1)
                    MOVE(player, MOVE_EARTHQUAKE, gimmick: GIMMICK_DYNAMAX);
                else
                    MOVE(player, MOVE_DRAGON_RAGE);
            }
        }
    } THEN {
        Test_MgbaPrintf("VALIDATION END %d %d outcome%d turns%d HP%d/%d",
            32 + scenario, seed, gBattleOutcome, gBattleResults.battleTurnCounter,
            gBattleMons[B_BATTLER_0].hp, gBattleMons[B_BATTLER_1].hp);
        gFrontierQualityFixtureSeed = 0;
    }
}

AI_SINGLE_BATTLE_TEST("Frontier fix1 A: priority attack loses priority on Dynamax")
{
    enum Move attack = MOVE_SUCKER_PUNCH;
    PARAMETRIZE { attack = MOVE_SUCKER_PUNCH; }
    PARAMETRIZE { attack = MOVE_QUICK_ATTACK; }

    GIVEN {
        StartQualityTrial(63000, 0xD401);
        PLAYER(SPECIES_INFERNAPE) {
            Level(50); Speed(190); Attack(250); HP(136); MaxHP(300); Moves(MOVE_CLOSE_COMBAT);
        }
        OPPONENT(SPECIES_DARKRAI) {
            Level(50); Speed(150); Defense(60); Attack(140); SpAttack(100);
            Item(ITEM_FOCUS_SASH); DynamaxLevel(10);
            Moves(attack, MOVE_HYPNOSIS, MOVE_NASTY_PLOT, MOVE_FOCUS_BLAST);
        }
        OPPONENT(SPECIES_GENGAR) { Level(50); Speed(100); Moves(MOVE_SHADOW_BALL); DynamaxLevel(10); }
    } WHEN {
        TURN { MOVE(player, MOVE_CLOSE_COMBAT); }
        TURN { MOVE(player, MOVE_CLOSE_COMBAT); }
    } THEN {
        EXPECT_EQ(GetMonData(&GetBattlerParty(B_BATTLER_1)[0], MON_DATA_HP), 0);
        gFrontierQualityFixtureSeed = 0;
    }
}

AI_SINGLE_BATTLE_TEST("Frontier fix3 A: exhausted neutral move cannot justify withholding Dynamax")
{
    u32 hp = 78;
    PARAMETRIZE { hp = 78; }
    PARAMETRIZE { hp = 85; }
    PARAMETRIZE { hp = 92; }

    GIVEN {
        // The validation harness forces Nasty Plot on the first turn only.
        StartQualityTrial(64700 + (hp - 78) / 7, 0xD5C1);
        PLAYER(SPECIES_INFERNAPE) {
            Level(50); Speed(190); Attack(156); SpDefense(100); HP(hp); MaxHP(150);
            Ability(ABILITY_BLAZE);
            MovesWithPP({MOVE_STRENGTH, 1}, {MOVE_REVENGE, 20});
        }
        OPPONENT(SPECIES_DARKRAI) {
            Level(50); Speed(175); Defense(100); SpAttack(145); HP(56);
            Item(ITEM_FOCUS_SASH); DynamaxLevel(10);
            Moves(MOVE_DARK_PULSE, MOVE_NASTY_PLOT);
        }
        OPPONENT(SPECIES_MAGIKARP) {
            Level(50); Speed(105); Defense(60); HP(1); MaxHP(20); Moves(MOVE_SPLASH);
        }
    } WHEN {
        TURN { MOVE(player, MOVE_STRENGTH); }
        TURN {
            MOVE(player, MOVE_REVENGE);
            EXPECT_MOVE(opponent, MOVE_DARK_PULSE, gimmick: GIMMICK_DYNAMAX);
        }
    } THEN {
        EXPECT_EQ(gBattleOutcome, B_OUTCOME_LOST);
        gFrontierQualityFixtureSeed = 0;
    }
}

#endif
