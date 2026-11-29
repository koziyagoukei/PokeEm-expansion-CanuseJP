#include "global.h"
#include "battle.h"
#include "battle_ai_main.h"
#include "battle_ai_util.h"
#include "battle_controllers.h"
#include "battle_dynamax.h"
#include "battle_gimmick.h"
#include "battle_main.h"
#include "battle_util.h"
#include "frontier_dynamax_suitability.h"
#include "gba/isagbprint.h"
#include "item.h"
#include "move.h"
#include "random.h"
#include "config/ai.h"
#include "constants/battle_frontier.h"
#include "constants/battle_frontier_mons.h"
#include "constants/battle_move_effects.h"
#include "constants/hold_effects.h"
#include "data/battle_frontier/battle_frontier_dynamax_suitability.h"

STATIC_ASSERT(ARRAY_COUNT(sFrontierDynamaxProfiles) == NUM_FRONTIER_MONS, FrontierDynamaxProfileCount);
STATIC_ASSERT(FRONTIER_DYNAMAX_AXIS_COUNT * FRONTIER_DYNAMAX_AXIS_BITS == 12, FrontierDynamaxProfilePacking);

u16 GetFrontierDynamaxProfile(u32 setId)
{
    return setId < ARRAY_COUNT(sFrontierDynamaxProfiles) ? sFrontierDynamaxProfiles[setId] : FRONTIER_DYNAMAX_PROFILE_UNKNOWN;
}

enum FrontierDynamaxSuitabilityMode FrontierAI_GetDynamaxSuitabilityMode(void)
{
    return FRONTIER_DYNAMAX_SUITABILITY;
}

static bool32 IsBenchDynamaxEligible(enum BattleTrainer trainer, u32 slot, struct Pokemon *mon)
{
    enum Species species = GetMonData(mon, MON_DATA_SPECIES_OR_EGG);
    if (species == SPECIES_NONE || species == SPECIES_EGG
     || gBattleStruct->gimmick.activeGimmick[trainer][slot] != GIMMICK_NONE
     || GetMonData(mon, MON_DATA_DYNAMAX_LEVEL) == BLOCK_AI_DYNAMAX)
        return FALSE;

    species = GET_BASE_SPECIES_ID(species);
    enum HoldEffect item = GetItemHoldEffect(GetMonData(mon, MON_DATA_HELD_ITEM));
    return species != SPECIES_ZACIAN && species != SPECIES_ZAMAZENTA && species != SPECIES_ETERNATUS
        && item != HOLD_EFFECT_MEGA_STONE && item != HOLD_EFFECT_Z_CRYSTAL;
}

static s32 ScoreDynamaxCandidate(u16 profile, u32 hp, u32 maxHP, u32 status)
{
    u32 levels[FRONTIER_DYNAMAX_AXIS_COUNT];
    for (u32 axis = 0; axis < ARRAY_COUNT(levels); axis++)
        levels[axis] = (profile >> (axis * FRONTIER_DYNAMAX_AXIS_BITS)) & 7;
    if (!levels[FRONTIER_DYNAMAX_AXIS_ATTACK] || !levels[FRONTIER_DYNAMAX_AXIS_BULK]
     || !levels[FRONTIER_DYNAMAX_AXIS_ADVANTAGE])
        return FRONTIER_DYNAMAX_SCORE_UNKNOWN;

    u32 effects = levels[FRONTIER_DYNAMAX_AXIS_EFFECTS] ? levels[FRONTIER_DYNAMAX_AXIS_EFFECTS] : 4;
    u32 score = levels[FRONTIER_DYNAMAX_AXIS_ATTACK] + levels[FRONTIER_DYNAMAX_AXIS_BULK]
              + effects + 2 * levels[FRONTIER_DYNAMAX_AXIS_ADVANTAGE];
    score = score * (50 + min(hp, maxHP) * 50 / maxHP) / 100;
    if (status & STATUS1_INCAPACITATED)
        return max(0, (s32)score - 5);
    if (status)
        return max(0, (s32)score - 2);
    return score;
}

void FrontierAI_BuildDynamaxLineup(enum BattlerId battler, struct FrontierDynamaxCandidate *lineup)
{
    enum BattlerId itemBattler = gPotentialItemEffectBattler;
    bool32 sideCanUse = FALSE;
    struct Pokemon *party = NULL;
    enum BattleTrainer trainer = B_TRAINER_OPPONENT_A;
    u32 activeSlot = 0;
    for (u32 slot = 0; slot < FRONTIER_PARTY_SIZE; slot++)
    {
        struct FrontierDynamaxCandidate *candidate = &lineup[slot];
        candidate->setId = GetFrontierAIDynamaxSetId(battler, slot);
        candidate->profile = GetFrontierDynamaxProfile(candidate->setId);
        candidate->score = FRONTIER_DYNAMAX_SCORE_UNKNOWN;
        candidate->eligible = FALSE;
        if (candidate->setId == FRONTIER_DYNAMAX_SET_UNKNOWN)
            continue;
        if (party == NULL)
        {
            party = GetBattlerParty(battler);
            trainer = GetBattlerTrainer(battler);
            activeSlot = gBattlerPartyIndexes[battler];
            sideCanUse = !HasTrainerUsedGimmick(battler, GIMMICK_DYNAMAX);
        }
        if (!sideCanUse)
            continue;

        struct Pokemon *mon = &party[slot];
        bool32 active = slot == activeSlot;
        u32 hp = active ? gBattleMons[battler].hp : GetMonData(mon, MON_DATA_HP);
        u32 maxHP = active ? gBattleMons[battler].maxHP : GetMonData(mon, MON_DATA_MAX_HP);
        if (!hp || !maxHP || !(active ? CanDynamax(battler) : IsBenchDynamaxEligible(trainer, slot, mon)))
            continue;

        // PP is checked on the original move slots, on both the field and the bench.
        for (u32 i = 0; i < MAX_MON_MOVES; i++)
        {
            enum Move move = active ? gBattleMons[battler].moves[i] : GetMonData(mon, MON_DATA_MOVE1 + i);
            u32 pp = active ? gBattleMons[battler].pp[i] : GetMonData(mon, MON_DATA_PP1 + i);
            if (!pp || move == MOVE_NONE || GetMoveEffect(move) == EFFECT_PLACEHOLDER)
                continue;
            if (IsBattleMoveStatus(move))
            {
                enum HoldEffect item = active ? GetBattlerHoldEffect(battler)
                    : GetItemHoldEffect(GetMonData(mon, MON_DATA_HELD_ITEM));
                if (item != HOLD_EFFECT_ASSAULT_VEST || GetMoveEffect(move) == EFFECT_ME_FIRST)
                    candidate->eligible = TRUE;
                continue;
            }
            candidate->eligible = TRUE;
            u32 status = active ? gBattleMons[battler].status1 : GetMonData(mon, MON_DATA_STATUS);
            candidate->score = ScoreDynamaxCandidate(candidate->profile, hp, maxHP, status);
            break;
        }
    }
    gPotentialItemEffectBattler = itemBattler;
}

static bool32 MayDeferDynamax(enum BattlerId user, enum BattlerId foe, u32 moveSlot)
{
    const struct BattlePokemon *mon = &gBattleMons[user];
    const struct BattlePokemon *opponent = &gBattleMons[foe];
    enum Move move = mon->moves[moveSlot];
    u32 threat;
    if (!opponent->hp || opponent->volatiles.substitute || mon->hp * 4 < mon->maxHP * 3 || mon->status1
     || mon->volatiles.transformed || mon->volatiles.multipleTurns || mon->volatiles.rechargeTimer
     || IsMoveUnusable(moveSlot, move, gAiLogicData->moveLimitations[user]) || !mon->pp[moveSlot]
     || GetMoveEffect(move) != EFFECT_HIT || GetMovePriority(move) != 0 || GetMoveStrikeCount(move) > 1
     || !FrontierAI_GetRevealedDynamaxThreat(user, foe, &threat) || threat * 2 >= mon->hp)
        return FALSE;

    enum BattlerId itemBattler = gPotentialItemEffectBattler;
    enum Move maxMove = GetMaxMove(user, move);
    gPotentialItemEffectBattler = itemBattler;
    enum Type type = GetMoveType(move);
    return IsMaxMove(maxMove) && maxMove == gTypesInfo[type].maxMove;
}

static s32 ImmediateMaxGain(enum BattlerId user, enum BattlerId foe, u32 slot)
{
    const struct SimulatedDamage *maxDamage = &gAiLogicData->simulatedDmg[user][foe][slot];
    const u32 targetHP = gBattleMons[foe].hp;
    enum Move move = gBattleMons[user].moves[slot];
    rng_value_t rng = gRngValue;
    bool32 wasCalculating = gAiLogicData->aiCalcInProgress;
    enum BattlerId itemBattler = gPotentialItemEffectBattler;
    enum Type moveType = gBattleStruct->dynamicMoveType;
    enum DamageCategory category = gBattleStruct->dynamicMoveCategory;
    u32 magnitudePower = gBattleStruct->magnitudeBasePower;
    u32 presentPower = gBattleStruct->presentBasePower;
    bool32 ate = gBattleStruct->battlerState[user].ateBoost;
    bool32 gem = gSpecialStatuses[user].gemBoost;
    u32 gemParam = gSpecialStatuses[user].gemParam;
    u32 accuracy = BattleAI_GetMoveAccuracy(gAiLogicData, user, foe, move);
    uq4_12_t typeEffectiveness;
    struct SimulatedDamage ordinary = AI_CalcDamageSaveBattlers(move, user, foe, &typeEffectiveness, GIMMICK_NONE, GIMMICK_NONE);
    gRngValue = rng;
    gAiLogicData->aiCalcInProgress = wasCalculating;
    gPotentialItemEffectBattler = itemBattler;
    gBattleStruct->dynamicMoveType = moveType;
    gBattleStruct->dynamicMoveCategory = category;
    gBattleStruct->magnitudeBasePower = magnitudePower;
    gBattleStruct->presentBasePower = presentPower;
    gBattleStruct->battlerState[user].ateBoost = ate;
    gSpecialStatuses[user].gemBoost = gem;
    gSpecialStatuses[user].gemParam = gemParam;

    if (!ordinary.median || !maxDamage->median || (maxDamage->minimum >= targetHP && ordinary.minimum < targetHP))
        return 36; // Preserve a clear immediate advantage, or leave an uncertain case to B.
    s32 ordinaryValue = min(targetHP, ordinary.median) * 36 * min(100, accuracy) / (targetHP * 100);
    s32 maxValue = min(targetHP, maxDamage->median) * 36 / targetHP;
    return maxValue - ordinaryValue;
}

void FrontierAI_ConsiderDynamaxSuitability(enum BattlerId user, enum BattlerId foe, u32 moveSlot)
{
    enum FrontierDynamaxSuitabilityMode mode = FrontierAI_GetDynamaxSuitabilityMode();
    if (mode == FRONTIER_DYNAMAX_SUITABILITY_OFF || moveSlot >= MAX_MON_MOVES
     || gBattlerPartyIndexes[user] >= FRONTIER_PARTY_SIZE)
        return;

    struct FrontierDynamaxCandidate lineup[FRONTIER_PARTY_SIZE];
    FrontierAI_BuildDynamaxLineup(user, lineup);
    if (mode == FRONTIER_DYNAMAX_SUITABILITY_DIAGNOSTIC)
    {
        for (u32 slot = 0; slot < FRONTIER_PARTY_SIZE; slot++)
            DebugPrintf("Dmax plan t%u slot%u set%u eligible%u score%d", gBattleResults.battleTurnCounter + 1,
                        slot, lineup[slot].setId, lineup[slot].eligible, lineup[slot].score);
        return;
    }

    u32 activeSlot = gBattlerPartyIndexes[user];
    s32 active = lineup[activeSlot].score;
    if (!(gAiBattleData->aiUsingGimmick & (1u << user)) || active == FRONTIER_DYNAMAX_SCORE_UNKNOWN)
        return;

    s32 bench = FRONTIER_DYNAMAX_SCORE_UNKNOWN;
    for (u32 slot = 0; slot < FRONTIER_PARTY_SIZE; slot++)
    {
        if (slot != activeSlot)
            bench = max(bench, lineup[slot].score);
    }
    s32 gap = bench - active;
    if (gap < 4 || !MayDeferDynamax(user, foe, moveSlot))
        return;

    s32 gain = ImmediateMaxGain(user, foe, moveSlot);
    s32 bonus = gap >= 6 ? 2 : 1;
    if (gain >= -2 && gain < bonus)
        SetAIUsingGimmick(user, NO_GIMMICK);
}
