#include "global.h"
#include "test/battle.h"
#include "battle_ai_main.h"
#include "battle_ai_switch.h"
#include "battle_ai_util.h"
#include "battle_setup.h"
#include "event_data.h"
#include "constants/battle_frontier.h"

void GetShouldSwitchMoveData(struct SwitchAiContext *switchContext);

static u64 GetTowerFlags(u32 level)
{
    u32 oldFlags = gBattleTypeFlags;
    u16 oldLevel = VarGet(VAR_FRONTIER_AI_LEVEL);
    u16 oldTrainer = TRAINER_BATTLE_PARAM.opponentA;
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_BATTLE_TOWER;
    TRAINER_BATTLE_PARAM.opponentA = 1;
    VarSet(VAR_FRONTIER_AI_LEVEL, level);
    u64 flags = Test_GetAiFlags(1, B_BATTLER_1);
    VarSet(VAR_FRONTIER_AI_LEVEL, oldLevel);
    gBattleTypeFlags = oldFlags;
    TRAINER_BATTLE_PARAM.opponentA = oldTrainer;
    return flags;
}

AI_SINGLE_BATTLE_TEST("Frontier omniscience: hidden attacks, priority, status, item and ability by difficulty")
{
    u32 level;
    PARAMETRIZE { level = FRONTIER_AI_LEVEL_NORMAL; }
    PARAMETRIZE { level = FRONTIER_AI_LEVEL_HARD; }
    PARAMETRIZE { level = FRONTIER_AI_LEVEL_STRONGEST; }

    GIVEN {
        u64 flags = GetTowerFlags(level);
        EXPECT_EQ(!!(flags & AI_FLAG_OMNISCIENT), level == FRONTIER_AI_LEVEL_STRONGEST);
        EXPECT_EQ(!!(flags & AI_FLAG_PREDICT_MOVE), level == FRONTIER_AI_LEVEL_STRONGEST);
        AI_FLAGS(flags);
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= BATTLE_TYPE_BATTLE_TOWER;
        PLAYER(SPECIES_ROTOM) { Ability(ABILITY_LEVITATE); Item(ITEM_LIFE_ORB); Speed(30); Moves(MOVE_CELEBRATE, MOVE_EARTHQUAKE, MOVE_QUICK_ATTACK, MOVE_RECOVER); }
        OPPONENT(SPECIES_AMPHAROS) { Speed(200); HP(200); MaxHP(200); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); EXPECT_MOVE(opponent, MOVE_CELEBRATE); }
    } THEN {
        bool32 omniscient = level == FRONTIER_AI_LEVEL_STRONGEST;
        const enum Move *moves = GetMovesArray(B_BATTLER_0);
        EXPECT_EQ(moves[1], omniscient ? MOVE_EARTHQUAKE : MOVE_NONE);
        EXPECT_EQ(moves[2], omniscient ? MOVE_QUICK_ATTACK : MOVE_NONE);
        EXPECT_EQ(moves[3], omniscient ? MOVE_RECOVER : MOVE_NONE);
        EXPECT_EQ(gAiLogicData->effectiveness[B_BATTLER_0][B_BATTLER_1][1], omniscient ? Q_4_12(2.0) : 0);
        EXPECT_EQ(gAiLogicData->holdEffects[B_BATTLER_0], omniscient ? HOLD_EFFECT_LIFE_ORB : HOLD_EFFECT_NONE);
        if (omniscient)
        {
            EXPECT_EQ(gAiLogicData->abilities[B_BATTLER_0], ABILITY_LEVITATE);
            EXPECT(!AI_IsFaster(B_BATTLER_1, B_BATTLER_0, MOVE_CELEBRATE, moves[2], CONSIDER_PRIORITY));
            // Disabling use of the prediction must leave the legal moves and their damage available.
            gAiLogicData->predictingMove = FALSE;
            EXPECT_EQ(GetPredictedMove(B_BATTLER_1, B_BATTLER_0, gAiLogicData), MOVE_NONE);
            EXPECT_EQ(GetMovesArray(B_BATTLER_0)[1], MOVE_EARTHQUAKE);
            EXPECT_GT(gAiLogicData->simulatedDmg[B_BATTLER_0][B_BATTLER_1][1].median, 0);
        }
    }
}

AI_SINGLE_BATTLE_TEST("Frontier omniscience: simulation uses live Transform slots and restores battle state")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_BASIC_TRAINER | AI_FLAG_OMNISCIENT | AI_FLAG_FRONTIER_EXPERT);
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= BATTLE_TYPE_BATTLE_TOWER;
        PLAYER(SPECIES_DITTO) { Speed(200); HP(400); MaxHP(400); Moves(MOVE_TRANSFORM); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(10); HP(400); MaxHP(400); Ability(ABILITY_TELEPATHY); Moves(MOVE_CELEBRATE, MOVE_DRAGON_RAGE); }
    } WHEN {
        TURN { MOVE(player, MOVE_TRANSFORM); }
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        EXPECT_EQ(GetMovesArray(B_BATTLER_0)[1], MOVE_DRAGON_RAGE);
        EXPECT_EQ(gAiLogicData->simulatedDmg[B_BATTLER_0][B_BATTLER_1][1].median, 40);
        EXPECT_EQ(gBattleMons[B_BATTLER_0].ability, ABILITY_TELEPATHY);
        EXPECT(!gAiThinkingStruct->saved[B_BATTLER_0].saved);
        SaveBattlerData(B_BATTLER_0);
        SetBattlerData(B_BATTLER_0);
        EXPECT_EQ(gBattleMons[B_BATTLER_0].ability, ABILITY_TELEPATHY);
        RestoreBattlerData(B_BATTLER_0);
        EXPECT(!gAiThinkingStruct->saved[B_BATTLER_0].saved);
    }
}

AI_SINGLE_BATTLE_TEST("Frontier omniscience: damage probes keep changed items and abilities")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_BASIC_TRAINER | AI_FLAG_OMNISCIENT | AI_FLAG_FRONTIER_EXPERT);
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= BATTLE_TYPE_BATTLE_TOWER;
        PLAYER(SPECIES_WOBBUFFET) { Moves(MOVE_CELEBRATE, MOVE_DRAGON_RAGE, MOVE_RECOVER); }
        OPPONENT(SPECIES_WOBBUFFET) { HP(35); MaxHP(200); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); EXPECT_MOVE(opponent, MOVE_CELEBRATE); }
    } THEN {
        struct BattlePokemon *mon = &gBattleMons[B_BATTLER_0];
        mon->item = ITEM_CHOICE_SCARF;
        mon->ability = ABILITY_LEVITATE;
        SetBattlerAiData(B_BATTLER_0, gAiLogicData);
        SaveBattlerData(B_BATTLER_0);
        SetBattlerData(B_BATTLER_0);
        EXPECT_EQ(mon->item, ITEM_CHOICE_SCARF);
        EXPECT_EQ(mon->ability, ABILITY_LEVITATE);
        RestoreBattlerData(B_BATTLER_0);
        EXPECT_EQ(mon->item, ITEM_CHOICE_SCARF);
        EXPECT_EQ(mon->ability, ABILITY_LEVITATE);
    }
}

AI_SINGLE_BATTLE_TEST("Frontier omniscience: damage projection uses the real type behind Illusion")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_BASIC_TRAINER | AI_FLAG_OMNISCIENT | AI_FLAG_FRONTIER_EXPERT);
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= BATTLE_TYPE_BATTLE_TOWER;
        PLAYER(SPECIES_ZOROARK) { Speed(100); Ability(ABILITY_ILLUSION); Moves(MOVE_PROTECT); }
        PLAYER(SPECIES_MACHAMP) { Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(10); Moves(MOVE_BRICK_BREAK); }
    } WHEN {
        TURN { MOVE(player, MOVE_PROTECT); EXPECT_MOVE(opponent, MOVE_BRICK_BREAK); }
    } THEN {
        EXPECT_EQ(GetIllusionMonSpecies(B_BATTLER_0), SPECIES_MACHAMP);
        EXPECT_EQ(gAiLogicData->effectiveness[B_BATTLER_1][B_BATTLER_0][0], Q_4_12(2.0));
        EXPECT_EQ(gBattleMons[B_BATTLER_0].types[0], TYPE_DARK);
    }
}

AI_SINGLE_BATTLE_TEST("Frontier omniscience: survival checks use the attacker's current PP and restrictions")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_BASIC_TRAINER | AI_FLAG_OMNISCIENT | AI_FLAG_FRONTIER_EXPERT);
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= BATTLE_TYPE_BATTLE_TOWER;
        PLAYER(SPECIES_WOBBUFFET) { Moves(MOVE_CELEBRATE, MOVE_DRAGON_RAGE, MOVE_RECOVER); }
        OPPONENT(SPECIES_WOBBUFFET) { HP(35); MaxHP(200); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); EXPECT_MOVE(opponent, MOVE_CELEBRATE); }
    } THEN {
        struct BattlePokemon *mon = &gBattleMons[B_BATTLER_0];
        // The defender's empty second slot must not filter the attacker's second slot.
        EXPECT(CanTargetFaintAiWithMod(B_BATTLER_0, B_BATTLER_1, 0, 0));
        mon->item = ITEM_CHOICE_SCARF;
        gBattleStruct->choicedMove[B_BATTLER_0] = MOVE_CELEBRATE;
        SetBattlerAiData(B_BATTLER_0, gAiLogicData);
        EXPECT(IsMoveUnusable(MOVESLOT_1, mon->moves[1], gAiLogicData->moveLimitations[B_BATTLER_0]));
        mon->item = ITEM_NONE;
        // Before losing the last PP, the hidden move is still a legal threat.
        mon->pp[1] = 1;
        SetBattlerAiData(B_BATTLER_0, gAiLogicData);
        EXPECT(!IsMoveUnusable(MOVESLOT_1, mon->moves[1], gAiLogicData->moveLimitations[B_BATTLER_0]));
        mon->pp[1] = 0;
        mon->volatiles.tauntTimer = 2;
        SetBattlerAiData(B_BATTLER_0, gAiLogicData);
        EXPECT_EQ(gAiLogicData->holdEffects[B_BATTLER_0], HOLD_EFFECT_NONE);
        EXPECT(IsMoveUnusable(MOVESLOT_1, mon->moves[1], gAiLogicData->moveLimitations[B_BATTLER_0]));
        EXPECT(IsMoveUnusable(MOVESLOT_2, mon->moves[2], gAiLogicData->moveLimitations[B_BATTLER_0]));
        CalcBattlerAiMovesData(gAiLogicData, B_BATTLER_0, B_BATTLER_1, AI_GetWeather(), gFieldTimers.terrain);
        EXPECT(!CanTargetFaintAiWithMod(B_BATTLER_0, B_BATTLER_1, 0, 0));
    }
}

AI_SINGLE_BATTLE_TEST("Frontier omniscience: switch-in snapshots use the new battler and its hold effect")
{
    enum Item item;
    enum HoldEffect effect;
    PARAMETRIZE { item = ITEM_QUICK_CLAW; effect = HOLD_EFFECT_QUICK_CLAW; }
    PARAMETRIZE { item = ITEM_CUSTAP_BERRY; effect = HOLD_EFFECT_CUSTAP_BERRY; }
    PARAMETRIZE { item = ITEM_LAGGING_TAIL; effect = HOLD_EFFECT_LAGGING_TAIL; }

    GIVEN {
        AI_FLAGS(AI_FLAG_BASIC_TRAINER | AI_FLAG_OMNISCIENT | AI_FLAG_FRONTIER_EXPERT);
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= BATTLE_TYPE_BATTLE_TOWER;
        PLAYER(SPECIES_WOBBUFFET) { Speed(100); Moves(MOVE_CELEBRATE, MOVE_DRAGON_RAGE); }
        PLAYER(SPECIES_ROTOM) { Speed(125); Ability(ABILITY_LEVITATE); Item(item); Moves(MOVE_CELEBRATE, MOVE_THUNDERBOLT); }
        OPPONENT(SPECIES_SNORLAX) { Speed(50); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { SWITCH(player, 1); EXPECT_MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, MOVE_CELEBRATE); EXPECT_MOVE(opponent, MOVE_CELEBRATE); }
    } THEN {
        EXPECT_EQ(GetMovesArray(B_BATTLER_0)[1], MOVE_THUNDERBOLT);
        EXPECT_EQ(gAiLogicData->abilities[B_BATTLER_0], ABILITY_LEVITATE);
        EXPECT_EQ(gAiLogicData->holdEffects[B_BATTLER_0], effect);
        EXPECT_EQ(AI_IsFaster(B_BATTLER_1, B_BATTLER_0, MOVE_CELEBRATE, MOVE_CELEBRATE, CONSIDER_PRIORITY),
                  effect == HOLD_EFFECT_LAGGING_TAIL);
    }
}

AI_SINGLE_BATTLE_TEST("Frontier omniscience: switching sees a hidden priority KO after an immune attack")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_BASIC_TRAINER | AI_FLAG_OMNISCIENT | AI_FLAG_FRONTIER_EXPERT);
        gBattleTestRunnerState->data.recordedBattle.battleFlags |= BATTLE_TYPE_BATTLE_TOWER;
        PLAYER(SPECIES_PIKACHU) { Attack(400); Moves(MOVE_CELEBRATE, MOVE_SHADOW_CLAW, MOVE_QUICK_ATTACK); }
        OPPONENT(SPECIES_SNORLAX) { HP(30); MaxHP(200); Defense(25); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); EXPECT_MOVE(opponent, MOVE_CELEBRATE); }
    } THEN {
        struct SwitchAiContext context = { .battler = B_BATTLER_1, .opposingBattler = B_BATTLER_0 };
        GetShouldSwitchMoveData(&context);
        EXPECT(context.battlerGetsOHKOd);
    }
}
