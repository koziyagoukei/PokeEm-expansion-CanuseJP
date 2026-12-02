#include "global.h"
#include "battle.h"
#include "battle_ai_main.h"
#include "event_data.h"
#include "random.h"
#include "test/battle.h"
#include "constants/battle_frontier.h"

// The validation runner expands the turn record and accepts early victories.
#if MAX_TURNS >= 30

extern u32 gFrontierQualityFixtureSeed;

enum ValidationCard
{
    SASH,
    FAST_SASH,
    ORDINARY_KO,
    UNSEEN_SWITCH,
    PRIORITY,
    BULK,
    LAST_MON,
    PARALYSIS,
    TRICK_ROOM,
    TAILWIND,
    SPEED_BOOST,
    THEFT,
    UNREVEALED_THEFT,
    SWITCHING_THEFT,
    OTHER_DEFENSE_BOOST,
    ONLY_SETUP,
    CAPPED_THIEF,
    STAT_RESET,
    STAT_REVERSAL,
    STALL,
    CARD_COUNT,
};

#define SEEDS_PER_CARD 8

AI_SINGLE_BATTLE_TEST("Frontier quality validation: paired singles campaign")
{
    u32 id = 0;
    for (u32 n = 0; n < CARD_COUNT * SEEDS_PER_CARD; n++)
        PARAMETRIZE { id = n; }

    enum ValidationCard card = id / SEEDS_PER_CARD;
    u32 seed = id % SEEDS_PER_CARD;
    GIVEN {
        gFrontierQualityFixtureSeed = 60000 + id;
        Test_MgbaPrintf("VALIDATION BEGIN %d %d", card, seed);
        RNGSeed(LocalRandomSeed(0xD401 + seed));
        AI_FLAGS(AI_FLAG_BASIC_TRAINER | AI_FLAG_SMART_DYNAMAX);
        VarSet(VAR_FRONTIER_AI_LEVEL, FRONTIER_AI_LEVEL_NORMAL);
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= BATTLE_TYPE_BATTLE_TOWER;

        if (card < THEFT)
        {
            PLAYER(SPECIES_INFERNAPE) {
                Level(50); Speed(190); Attack(card == BULK ? 105 : 250); HP(card == ORDINARY_KO ? 60 : (card == SASH || card == LAST_MON) ? 136 : 300);
                MaxHP(300);
                Moves(MOVE_CLOSE_COMBAT, MOVE_FLAMETHROWER, MOVE_TRICK_ROOM, MOVE_TAILWIND);
            }
            if (card == UNSEEN_SWITCH)
                PLAYER(SPECIES_TERRAKION) {
                    Level(50); Speed(195); Attack(180); Defense(230); SpDefense(220); HP(900); MaxHP(900);
                    Moves(MOVE_CLOSE_COMBAT, MOVE_ROCK_SLIDE);
                }
            OPPONENT(SPECIES_DARKRAI) {
                Level(50); Speed((card == FAST_SASH || card == ORDINARY_KO) ? 230 : 150); Defense(card == BULK ? 110 : 60);
                SpAttack(100); Item(ITEM_FOCUS_SASH); DynamaxLevel(10);
                if (card == PARALYSIS)
                    Status1(STATUS1_PARALYSIS);
                Ability(card == SPEED_BOOST ? ABILITY_SPEED_BOOST : ABILITY_BAD_DREAMS);
                Moves(card == PRIORITY ? MOVE_SUCKER_PUNCH : MOVE_DARK_PULSE, MOVE_HYPNOSIS,
                      MOVE_NASTY_PLOT, MOVE_FOCUS_BLAST);
            }
            if (card != LAST_MON)
                OPPONENT(SPECIES_DRAGONITE) {
                    Level(50); Speed(210); HP(180); MaxHP(180); Attack(165);
                    Moves(MOVE_DRAGON_CLAW, card == SASH ? MOVE_EXTREME_SPEED : MOVE_AQUA_TAIL); DynamaxLevel(10);
                }
        }
        else if (card == STALL)
        {
            PLAYER(SPECIES_WOBBUFFET) { Level(50); Speed(60); Moves(MOVE_SPLASH); }
            OPPONENT(SPECIES_WYNAUT) { Level(50); Speed(50); Moves(MOVE_SPLASH); }
        }
        else
        {
            PLAYER(SPECIES_MARSHADOW) {
                Level(50); Speed(180); Attack(115); Defense(200); HP(card == SWITCHING_THEFT ? 900 : 480); MaxHP(card == SWITCHING_THEFT ? 900 : 480);
                Moves(MOVE_SPECTRAL_THIEF, MOVE_SHADOW_PUNCH, MOVE_HAZE,
                      card == CAPPED_THIEF ? MOVE_IRON_DEFENSE : MOVE_TOPSY_TURVY);
            }
            if (card == SWITCHING_THEFT)
                PLAYER(SPECIES_INFERNAPE) {
                    Level(50); Speed(180); Attack(110); Defense(200); HP(card == SWITCHING_THEFT ? 900 : 480); MaxHP(card == SWITCHING_THEFT ? 900 : 480);
                    Moves(MOVE_FLAME_WHEEL);
                }

            if (card == OTHER_DEFENSE_BOOST)
                OPPONENT(SPECIES_KOMMO_O) {
                    Level(50); Speed(110); Attack(100); Defense(170); HP(260); MaxHP(260);
                    Moves(MOVE_BULK_UP, MOVE_BODY_PRESS, MOVE_IRON_HEAD, MOVE_CRUNCH);
                }
            else
                OPPONENT(SPECIES_ZAMAZENTA_HERO) {
                    Level(50); Speed(110); Attack(100); Defense(170); HP(260); MaxHP(260);
                    Ability(ABILITY_DAUNTLESS_SHIELD); Item(ITEM_RUSTED_SHIELD);
                    Moves(MOVE_IRON_DEFENSE, MOVE_BODY_PRESS,
                          card == ONLY_SETUP ? MOVE_TACKLE : MOVE_IRON_HEAD,
                          card == ONLY_SETUP ? MOVE_QUICK_ATTACK : MOVE_CRUNCH);
                }
        }
    } WHEN {
        for (u32 turn = 0; turn < min(MAX_TURNS, 30); turn++)
        {
            TURN {
                if (card == UNSEEN_SWITCH && turn == 1)
                    SWITCH(player, 1);
                else if (card == SWITCHING_THEFT && turn == 2)
                    SWITCH(player, 1);
                else if (card == SWITCHING_THEFT && turn == 4)
                    SWITCH(player, 0);
                else if (card < THEFT)
                {
                    if (turn == 0 && card == TRICK_ROOM)
                        MOVE(player, MOVE_TRICK_ROOM);
                    else if (turn == 0 && card == TAILWIND)
                        MOVE(player, MOVE_TAILWIND);
                    else if (turn >= 3)
                        MOVE(player, moveSlot: 1);
                    else
                        MOVE(player, MOVE_CLOSE_COMBAT);
                }
                else if (card == CAPPED_THIEF && (turn < 3 || turn >= 28))
                    MOVE(player, MOVE_IRON_DEFENSE);
                else if (card == UNREVEALED_THEFT || (card != STALL && turn >= 8))
                    MOVE(player, moveSlot: 1);
                else if (card == STAT_RESET)
                    MOVE(player, moveSlot: turn % 2 == 1 ? 2 : 1);
                else if (card == STAT_REVERSAL)
                    MOVE(player, moveSlot: turn % 2 == 1 ? 3 : 1);
                else
                    MOVE(player, moveSlot: 0);
            }
        }
    } THEN {
        Test_MgbaPrintf("VALIDATION END %d %d outcome%d turns%d HP%d/%d",
            card, seed, gBattleOutcome, gBattleResults.battleTurnCounter,
            gBattleMons[B_BATTLER_0].hp, gBattleMons[B_BATTLER_1].hp);
        gFrontierQualityFixtureSeed = 0;
    }
}

AI_SINGLE_BATTLE_TEST("Frontier quality control: Dynamax buys a useful action")
{
    bool32 knockout;
    PARAMETRIZE { knockout = FALSE; }
    PARAMETRIZE { knockout = TRUE; }

    GIVEN {
        RNGSeed(LocalRandomSeed(0xD4C0));
        AI_FLAGS(AI_FLAG_BASIC_TRAINER | AI_FLAG_SMART_DYNAMAX);
        VarSet(VAR_FRONTIER_AI_LEVEL, FRONTIER_AI_LEVEL_NORMAL);
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= BATTLE_TYPE_BATTLE_TOWER;
        PLAYER(SPECIES_SNORLAX) {
            Level(50); HP(knockout ? 35 : 200); MaxHP(200); Defense(120);
            Speed(knockout ? 20 : 100); Moves(MOVE_DRAGON_RAGE);
        }
        OPPONENT(SPECIES_WOBBUFFET) {
            Level(50); HP(30); MaxHP(140); Attack(140);
            Speed(knockout ? 100 : 20); Moves(MOVE_TACKLE); DynamaxLevel(10);
        }
        OPPONENT(SPECIES_GENGAR) { Level(50); Speed(100); Moves(MOVE_SHADOW_BALL); DynamaxLevel(10); }
    } WHEN {
        TURN {
            MOVE(player, MOVE_DRAGON_RAGE);
            EXPECT_MOVE(opponent, MOVE_TACKLE, gimmick: GIMMICK_DYNAMAX);
        }
    } THEN {
        if (knockout)
            EXPECT_EQ(gBattleOutcome, B_OUTCOME_LOST);
        else
            EXPECT_GT(gBattleMons[B_BATTLER_1].hp, 0);
    }
}

#endif
