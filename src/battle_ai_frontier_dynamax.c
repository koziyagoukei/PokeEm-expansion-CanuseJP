#include "global.h"
#include "frontier_dynamax_suitability.h"
#include "battle.h"
#include "battle_ai_frontier.h"
#include "battle_ai_main.h"
#include "battle_ai_util.h"
#include "battle_dynamax.h"
#include "battle_gimmick.h"
#include "battle_script_commands.h"
#include "battle_util.h"
#include "move.h"
#include "random.h"
#include "constants/abilities.h"
#include "constants/battle_move_effects.h"
#include "constants/battle_set_effect.h"
#include "constants/hold_effects.h"

static u32 EstimateAttackDamage(enum BattlerId user, enum BattlerId foe, enum Move move, bool32 physical)
{
    u32 power = IsMaxMove(move) ? 120 : GetMovePower(move);
    const struct BattlePokemon *self = &gBattleMons[user];
    const struct BattlePokemon *opponent = &gBattleMons[foe];
    enum Species species = GetBattlerVisualSpecies(foe);
    enum Type moveType = GetMoveType(move);
    enum Type types[3];
    GetBattlerTypes(user, FALSE, types);
    u32 atkStage = opponent->statStages[physical ? STAT_ATK : STAT_SPATK];
    u32 defStage = self->statStages[physical ? STAT_DEF : STAT_SPDEF];
    u32 level = opponent->level;
    // Use a strong neutral-nature public estimate. No enemy EVs, IVs or actual
    // stats, held items, ability, or unrevealed moves are used here.
    u32 offense = ((2 * GetSpeciesBaseStat(species, physical ? STAT_ATK : STAT_SPATK) + 94) * level) / 100 + 5;
    offense = offense * gStatStageRatios[atkStage][0] / gStatStageRatios[atkStage][1];
    u32 defense = physical ? self->defense : self->spDefense;
    defense = defense * gStatStageRatios[defStage][0] / gStatStageRatios[defStage][1];
    u32 damage = ((2 * level / 5 + 2) * power * offense / max(1, defense)) / 50 + 2;
    if (GetSpeciesType(species, 0) == moveType || GetSpeciesType(species, 1) == moveType)
        damage = damage * 3 / 2;
    for (u32 i = 0; i < ARRAY_COUNT(types); i++)
    {
        if (types[i] != TYPE_NONE && (i == 0 || types[i] != types[0]) && (i != 2 || types[i] != types[1]))
            damage = UQ_4_12_TO_INT(damage * GetTypeModifier(moveType, types[i]));
    }
    if (physical && (opponent->status1 & STATUS1_BURN))
        damage /= 2;
    return damage;
}

static u32 EstimateRevealedDamage(enum BattlerId user, enum BattlerId foe)
{
    enum Move move = gBattleHistory->moveHistory[foe][gBattleHistory->moveHistoryIndex[foe]];
    bool32 maxMove = IsMaxMove(move) && move != MOVE_MAX_GUARD && GetActiveGimmick(foe) == GIMMICK_DYNAMAX;
    if (!maxMove && (GetMovePower(move) < 2 || GetMoveStrikeCount(move) > 1 || GetMoveEffect(move) != EFFECT_HIT))
        return 0;

    // A revealed Max move does not reveal its base move or damage category.
    enum Species species = GetBattlerVisualSpecies(foe);
    bool32 physical = maxMove ? GetSpeciesBaseAttack(species) >= GetSpeciesBaseSpAttack(species)
                              : GetMoveCategory(move) == DAMAGE_CATEGORY_PHYSICAL;
    return EstimateAttackDamage(user, foe, move, physical);
}

bool32 FrontierAI_GetRevealedDynamaxThreat(enum BattlerId user, enum BattlerId foe, u32 *damage)
{
    if (GetActiveGimmick(foe) != GIMMICK_NONE)
        return FALSE;
    if (gBattleMons[foe].volatiles.rechargeTimer)
    {
        *damage = 0;
        return TRUE;
    }
    enum Move move = gLastPrintedMoves[foe];
    enum BattleMoveEffects effect = GetMoveEffect(move);
    if (GetMovePriority(move) != 0 || GetMovePower(move) < 2
     || GetMoveStrikeCount(move) > 1 || (effect != EFFECT_HIT && effect != EFFECT_RECOIL))
        return FALSE;
    *damage = EstimateAttackDamage(user, foe, move, IsBattleMovePhysical(move));
    return TRUE;
}

static bool32 HasUnspentTurnAfterGuard(enum BattlerId user, enum BattlerId foe, u32 remainingTurns)
{
    if (remainingTurns < 2 || gBattleMons[user].volatiles.consecutiveMoveUses)
        return FALSE;

    return GetActiveGimmick(foe) == GIMMICK_DYNAMAX && gBattleStruct->dynamax.dynamaxTurns[foe] == 1;
}

// Score any move's damage in common units. A likely KO is worth more than
// bringing a full-health opponent low, while miss risk reduces both values.
static s32 DamageValue(const struct SimulatedDamage *damage, u32 accuracy, u32 targetHp, bool32 substitute)
{
    accuracy = min(accuracy, 100);
    u32 direct = min(damage->median, targetHp);
    return ((direct * 36 / targetHp) + (damage->minimum >= targetHp && !substitute ? 20 : 0)) * accuracy / 100;
}

static s32 OrdinaryOptions(enum BattlerId user, enum BattlerId foe, enum Move move, u32 damage, bool32 freeTurn)
{
    switch (GetMoveEffect(move))
    {
    case EFFECT_RESTORE_HP:
    case EFFECT_MORNING_SUN:
        return gBattleMons[user].hp * 2 <= gBattleMons[user].maxHP ? 16 : 0;
    case EFFECT_HIT_ESCAPE:
        return damage != 0 && CountUsablePartyMons(user) != 0 ? 5 : 0;
    case EFFECT_NON_VOLATILE_STATUS:
        return freeTurn && !gBattleMons[foe].status1 && !gBattleMons[foe].volatiles.substitute ? 6 : 0;
    default:
        if (freeTurn && IsStatRaisingMove(move))
            return 12;
        if (damage && MoveHasAdditionalEffect(move, MOVE_EFFECT_ABSORB)
         && gBattleMons[user].hp * 2 <= gBattleMons[user].maxHP)
            return 7;
        return 0;
    }
}

static s32 MaxFollowUpValue(enum BattlerId user, enum Move move, u32 hp, u32 revealedDamage, bool32 freeTurn)
{
    const struct BattlePokemon *mon = &gBattleMons[user];
    if (revealedDamage >= hp)
        return 0;

    s32 score = freeTurn ? 4 : 0;
    if (GetBattlerAbility(user) == ABILITY_CONTRARY)
        return score;

    switch (move)
    {
    case MOVE_MAX_OOZE:
        return score + (mon->statStages[STAT_SPATK] < MAX_STAT_STAGE && HasMoveWithCategory(user, DAMAGE_CATEGORY_SPECIAL) ? 10 : 0);
    case MOVE_MAX_KNUCKLE:
        return score + (mon->statStages[STAT_ATK] < MAX_STAT_STAGE && HasMoveWithCategory(user, DAMAGE_CATEGORY_PHYSICAL) ? 10 : 0);
    case MOVE_MAX_AIRSTREAM:
        return score + (mon->statStages[STAT_SPEED] < MAX_STAT_STAGE ? 7 : 0);
    case MOVE_MAX_STEELSPIKE:
    case MOVE_MAX_QUAKE:
    case MOVE_MAX_PHANTASM:
    case MOVE_MAX_DARKNESS:
    case MOVE_MAX_WYRMWIND:
    case MOVE_MAX_FLUTTERBY:
        return score + 4;
    case MOVE_MAX_FLARE:
        return score + (!(AI_GetWeather() & B_WEATHER_SUN) && HasDamagingMoveOfType(user, TYPE_FIRE) ? 6 : 0);
    case MOVE_MAX_GEYSER:
        return score + (!(AI_GetWeather() & B_WEATHER_RAIN) && HasDamagingMoveOfType(user, TYPE_WATER) ? 6 : 0);
    default:
        return score;
    }
}

static bool32 ShouldUseTacticalDynamax(enum BattlerId user, enum BattlerId foe, u32 maxSlot,
                                      const struct SimulatedDamage *maxDamage, u32 maxAccuracy, bool32 baselineUsesMax)
{
    const struct BattlePokemon *mon = &gBattleMons[user];
    const struct BattlePokemon *opponent = &gBattleMons[foe];
    if (!opponent->hp || maxSlot >= MAX_MON_MOVES)
        return baselineUsesMax;

    enum Move effectiveMove = GetMaxMove(user, mon->moves[maxSlot]);
    bool32 freeTurn = opponent->volatiles.rechargeTimer != 0;
    bool32 substitute = opponent->volatiles.substitute;
    u32 hp = mon->hp;
    u32 maxHp = hp;
    if (!HasShedinjaHPHandling(mon->species))
    {
        uq4_12_t multiplier = GetDynamaxLevelHPMultiplier(GetMonData(GetBattlerMon(user), MON_DATA_DYNAMAX_LEVEL), FALSE);
        maxHp = UQ_4_12_TO_INT(hp * multiplier + UQ_4_12_ROUND);
    }

    u32 threat = EstimateRevealedDamage(user, foe);
    u32 incoming = freeTurn ? 0 : threat;
    s32 maxValue = DamageValue(maxDamage, maxAccuracy, opponent->hp, substitute) - 9;
    if (effectiveMove == MOVE_MAX_GUARD)
    {
        if (!freeTurn && incoming >= hp && HasUnspentTurnAfterGuard(user, foe, DYNAMAX_TURNS_COUNT))
            maxValue += 14;
    }
    else if (maxDamage->median != 0)
    {
        if (incoming >= hp && incoming < maxHp)
            maxValue += 16;
        if (maxDamage->minimum < opponent->hp || substitute)
            maxValue += MaxFollowUpValue(user, effectiveMove, maxHp - min(maxHp, incoming), threat, freeTurn);
    }

    s32 normalValue = -100;
    for (u32 i = 0; i < MAX_MON_MOVES; i++)
    {
        enum Move move = mon->moves[i];
        if (IsMoveUnusable(i, move, gAiLogicData->moveLimitations[user]))
            continue;
        const struct SimulatedDamage *damage = &gAiLogicData->simulatedDmg[user][foe][i];
        u32 accuracy = gAiLogicData->moveAccuracy[user][foe][i];
        s32 value = DamageValue(damage, accuracy, opponent->hp, substitute);
        value += OrdinaryOptions(user, foe, move, damage->median, freeTurn);
        normalValue = max(normalValue, value);
    }
    if (maxValue >= normalValue + 4)
        return TRUE;
    if (normalValue >= maxValue + 4)
        return FALSE;
    return baselineUsesMax;
}

struct PostActionContext
{
    const struct BattlePokemon *mon;
    u32 hp;
    u32 atkValue;
    u32 spAtkValue;
    u32 revealedDamage;
    enum Move revealedMove;
    enum Ability ability;
    enum HoldEffect holdEffect;
    bool8 freeTurn;
    bool8 substitute;
    bool8 foeActedFirst;
    bool8 physicalThreat;
};

static u32 ScaleForStatStage(u32 value, u32 before, u32 after)
{
    if (before == after || !value)
        return value;
    return value * gStatStageRatios[after][0] * gStatStageRatios[before][1]
                 / (gStatStageRatios[after][1] * gStatStageRatios[before][0]);
}

static bool32 FoeActedFirst(enum BattlerId user, enum BattlerId foe)
{
    // Equal base priority and two displayed moves give a prior observation,
    // which can still reflect a speed tie or a temporary order effect.
    return gBattleResults.battleTurnCounter != 0
        && gActionsByTurnOrder[0] == B_ACTION_USE_MOVE && gActionsByTurnOrder[1] == B_ACTION_USE_MOVE
        && gBattlerByTurnOrder[0] == foe && gLastPrintedMoves[user] != MOVE_NONE
        && gLastPrintedMoves[foe] != MOVE_NONE
        && GetMovePriority(gLastPrintedMoves[foe]) == GetMovePriority(gLastPrintedMoves[user]);
}

static bool32 GetObservableOrderSpeeds(u16 speeds[2])
{
    if ((gFieldStatuses & STATUS_FIELD_TRICK_ROOM)
     || ((gSideStatuses[B_SIDE_PLAYER] | gSideStatuses[B_SIDE_OPPONENT]) & SIDE_STATUS_TAILWIND))
        return FALSE;

    for (enum BattlerId battler = B_BATTLER_0; battler <= B_BATTLER_1; battler++)
    {
        enum Ability ability = GetBattlerAbility(battler);
        enum HoldEffect holdEffect = GetBattlerHoldEffect(battler);
        if (!IsBattlerAlive(battler)
         || ability == ABILITY_QUICK_DRAW || ability == ABILITY_STALL || ability == ABILITY_MYCELIUM_MIGHT
         || holdEffect == HOLD_EFFECT_QUICK_CLAW || holdEffect == HOLD_EFFECT_CUSTAP_BERRY || holdEffect == HOLD_EFFECT_LAGGING_TAIL
         || gProtectStructs[battler].quickDraw || gProtectStructs[battler].usedCustapBerry
         || gProtectStructs[battler].laggingTail || gProtectStructs[battler].myceliumMight)
            return FALSE;

        speeds[battler] = GetBattlerTotalSpeedStat(battler, ability, holdEffect);
    }
    // A speed tie can be resolved differently on the next turn.
    return speeds[B_BATTLER_0] != speeds[B_BATTLER_1];
}

static bool32 HasNeutralObservedPriority(enum BattlerId battler, enum Move move)
{
    enum Ability ability = GetBattlerAbility(battler);
    // Avoid the Prankster bookkeeping in GetBattleMovePriority.
    if (ability == ABILITY_PRANKSTER && IsBattleMoveStatus(move))
        return FALSE;
    return GetBattleMovePriority(battler, ability, move) == 0;
}

void FrontierAI_RecordMoveOrder(enum BattlerId battler, enum Move move)
{
    if (!(gBattleTypeFlags & BATTLE_TYPE_FRONTIER) || gBattlersCount != 2
     || (gBattleTypeFlags & (BATTLE_TYPE_LINK | BATTLE_TYPE_RECORDED_LINK | BATTLE_TYPE_PALACE)))
        return;

    // The attack string confirms that the action was actually performed.
    // The turn-order array is only used here to identify the current action.
    u32 action = gCurrentTurnActionNumber;
    if (action >= 2 || gBattlerByTurnOrder[action] != battler || gActionsByTurnOrder[action] != B_ACTION_USE_MOVE)
        return;

    typeof(gBattleStruct->frontierMoveOrder) *order = &gBattleStruct->frontierMoveOrder;
    if (action == 0)
    {
        order->turn = gBattleTurnCounter;
        order->firstBattlerPlusOne = 0;
    }
    order->complete = FALSE;

    u16 speeds[2];
    if (GetActiveGimmick(battler) != GIMMICK_NONE || gBattleStruct->baseMove != move
     || !HasNeutralObservedPriority(battler, move) || !GetObservableOrderSpeeds(speeds))
        return;

    if (action == 0)
    {
        order->firstBattlerPlusOne = battler + 1;
        order->speed[B_BATTLER_0] = speeds[B_BATTLER_0];
        order->speed[B_BATTLER_1] = speeds[B_BATTLER_1];
    }
    else if (order->turn == gBattleTurnCounter && order->firstBattlerPlusOne != 0
          && order->firstBattlerPlusOne != battler + 1
          && order->speed[B_BATTLER_0] == speeds[B_BATTLER_0]
          && order->speed[B_BATTLER_1] == speeds[B_BATTLER_1])
    {
        order->complete = TRUE;
    }
}

static bool32 GetComparableObservedSpeeds(enum BattlerId foe, u16 speeds[2])
{
    const typeof(gBattleStruct->frontierMoveOrder) *order = &gBattleStruct->frontierMoveOrder;
    if (!order->complete || gBattleTurnCounter == 0 || order->turn != gBattleTurnCounter - 1
     || order->firstBattlerPlusOne != foe + 1)
        return FALSE;

    // The observation is a stability check. Current legal moves still determine priority.
    return GetObservableOrderSpeeds(speeds)
        && order->speed[B_BATTLER_0] == speeds[B_BATTLER_0]
        && order->speed[B_BATTLER_1] == speeds[B_BATTLER_1];
}

static bool32 HasUncertainMoveExecution(enum BattlerId battler, enum Ability ability)
{
    const struct BattlePokemon *mon = &gBattleMons[battler];
    return mon->volatiles.multipleTurns || mon->volatiles.rechargeTimer
        || mon->volatiles.confusionTimer || mon->volatiles.infatuation || mon->volatiles.flinched
        || (ability == ABILITY_TRUANT && mon->volatiles.truantCounter);
}

static bool32 EveryLegalMoveThreatensDynamax(enum BattlerId user, enum BattlerId foe,
                                           const u16 speeds[2], s32 maxPriority, u32 hp)
{
    // A new gimmick can invalidate the available slots and effective priorities.
    if (GetActiveGimmick(foe) != GIMMICK_NONE || GetUsableGimmickMask(foe))
        return FALSE;
    // The switch experiment evaluates the current matchup even when the foe
    // could leave. It makes no prediction about the replacement.
    if (!FRONTIER_AI_ALLOW_SWITCH_ALTERNATIVES && CanBattlerSwitch(foe)
     && (GetBattlerHoldEffect(foe) == HOLD_EFFECT_SHED_SHELL
      || (CanBattlerEscape(foe) && !IsAbilityPreventingEscape(foe))))
        return FALSE;

    enum Ability foeAbility = GetBattlerAbility(foe);
    if (HasUncertainMoveExecution(foe, foeAbility))
        return FALSE;

    // Use actual slot limits, including PP and move locks. CheckMoveLimitations
    // updates the engine's potential item-effect battler as a side effect.
    enum BattlerId previousItemEffectBattler = gPotentialItemEffectBattler;
    u32 unusable = CheckMoveLimitations(foe, 0, MOVE_LIMITATIONS_ALL);
    gPotentialItemEffectBattler = previousItemEffectBattler;

    struct BattleCalcValues order = { .battlerAtk = foe, .battlerDef = user };
    bool32 hasAttack = FALSE;
    for (u32 slot = 0; slot < MAX_MON_MOVES; slot++)
    {
        enum Move move = gBattleMons[foe].moves[slot];
        if (IsMoveUnusable(slot, move, unusable))
            continue;

        // This experiment evaluates the consequences if the foe attacks.
        // A status-only or empty candidate set cannot establish a threat.
        if (IsBattleMoveStatus(move))
        {
            if (!FRONTIER_AI_ALLOW_STATUS_ALTERNATIVES)
                return FALSE;
            continue;
        }

        s32 priority = GetBattleMovePriority(foe, foeAbility, move);
        if (GetWhichBattlerFasterArgs(&order, FALSE, speeds[foe], speeds[user], priority, maxPriority) != 1)
            return FALSE;

        // Keep the existing fixed-power damage estimate and margin. Moves
        // outside that estimate give no basis for withholding Dynamax.
        enum BattleMoveEffects effect = GetMoveEffect(move);
        if (GetMovePower(move) < 2 || GetMoveStrikeCount(move) > 1
         || (effect != EFFECT_HIT && effect != EFFECT_RECOIL)
         || BattleAI_GetMoveAccuracy(gAiLogicData, foe, user, move) < 100
         || CanEndureHit(foe, user, move)
         || EstimateAttackDamage(user, foe, move, IsBattleMovePhysical(move)) / 2 <= hp)
            return FALSE;

        hasAttack = TRUE;
    }
    return hasAttack;
}

bool32 FrontierAI_ShouldPreserveDoomedDynamax(enum BattlerId user, enum BattlerId foe, enum Move move)
{
    if (!(gBattleTypeFlags & BATTLE_TYPE_FRONTIER)
     || (gBattleTypeFlags & (BATTLE_TYPE_LINK | BATTLE_TYPE_RECORDED_LINK | BATTLE_TYPE_PALACE))
     || IsDoubleBattle() || IsOnPlayerSide(user)
     || gBattleMons[user].volatiles.substitute || CountUsablePartyMons(user) == 0)
        return FALSE;

    // Retain fix2's observation gate, including the fallback after switches
    // and changes to the conditions under which the order was observed.
    u16 speeds[2];
    if (gFieldTimers.trickRoomTimer
     || ((gSideStatuses[GetBattlerSide(user)] | gSideStatuses[GetBattlerSide(foe)]) & SIDE_STATUS_TAILWIND)
     || gBattleMons[user].statStages[STAT_SPEED] != DEFAULT_STAT_STAGE
     || gBattleMons[foe].statStages[STAT_SPEED] != DEFAULT_STAT_STAGE
     || ((gBattleMons[user].status1 | gBattleMons[foe].status1) & (STATUS1_PARALYSIS | STATUS1_SLEEP | STATUS1_FREEZE))
     || !GetComparableObservedSpeeds(foe, speeds))
        return FALSE;

    // Use the attack that Dynamax would execute. Locked moves and Struggle can
    // replace the selected slot, and Gale Wings can still raise Max priority.
    enum Ability ability = GetBattlerAbility(user);
    if (!IsMoveValid(move) || gProtectStructs[user].noValidMoves || HasUncertainMoveExecution(user, ability)
     || GetBattlerHoldEffect(user) == HOLD_EFFECT_CHOICE_SCARF)
        return FALSE;

    enum Move maxMove = GetMaxMove(user, move);
    if (!IsMaxMove(maxMove) || maxMove == MOVE_MAX_GUARD
     || (GetMoveType(move) == TYPE_FLYING && ability == ABILITY_GALE_WINGS
      && (GetConfig(B_GALE_WINGS) < GEN_7 || IsBattlerAtMaxHp(user))))
        return FALSE;

    // Keep a margin around the public damage estimate. At these HP values,
    // Dynamax is unlikely to buy an action, so leave it for the bench.
    u32 hp = gBattleMons[user].hp;
    if (!HasShedinjaHPHandling(gBattleMons[user].species))
    {
        u32 level = GetMonData(GetBattlerMon(user), MON_DATA_DYNAMAX_LEVEL);
        hp = UQ_4_12_TO_INT(hp * GetDynamaxLevelHPMultiplier(level, FALSE) + UQ_4_12_ROUND);
    }
    return EveryLegalMoveThreatensDynamax(user, foe, speeds, GetBattleMovePriority(user, ability, maxMove), hp);
}

static struct PostActionContext GetPostActionContext(enum BattlerId user, enum BattlerId foe)
{
    const struct BattlePokemon *mon = &gBattleMons[user];
    struct PostActionContext ctx = {
        .mon = mon,
        .hp = gBattleMons[foe].hp,
        .revealedMove = gLastPrintedMoves[foe],
        .ability = GetBattlerAbility(user),
        .holdEffect = GetBattlerHoldEffect(user),
        .freeTurn = gBattleMons[foe].volatiles.rechargeTimer != 0,
        .substitute = gBattleMons[foe].volatiles.substitute != 0,
        .foeActedFirst = FoeActedFirst(user, foe),
    };

    // Use only a displayed, fixed-power non-Max attack with a known category.
    // The damage estimate still has no knowledge of the opponent's spread,
    // modifiers or next choice. Zero keeps the unknown case unscored.
    enum BattleMoveEffects effect = GetMoveEffect(ctx.revealedMove);
    bool32 activeMax = effect == EFFECT_MAX_MOVE && GetActiveGimmick(foe) == GIMMICK_DYNAMAX;
    if (!ctx.freeTurn && (activeMax || (GetMovePower(ctx.revealedMove) >= 2 && GetMoveStrikeCount(ctx.revealedMove) <= 1
     && (effect == EFFECT_HIT || effect == EFFECT_RECOIL || effect == EFFECT_HIT_ESCAPE))))
    {
        enum Species species = GetBattlerVisualSpecies(foe);
        ctx.physicalThreat = activeMax ? GetSpeciesBaseAttack(species) >= GetSpeciesBaseSpAttack(species)
                                      : GetMoveCategory(ctx.revealedMove) == DAMAGE_CATEGORY_PHYSICAL;
        ctx.revealedDamage = EstimateAttackDamage(user, foe, ctx.revealedMove, ctx.physicalThreat);
    }

    // Relative attacking strength against a neutral target. This is also
    // usable after a KO, when the next opponent's typing is unknown.
    for (u32 i = 0; i < MAX_MON_MOVES; i++)
    {
        enum Move move = mon->moves[i];
        if (IsMoveUnusable(i, move, gAiLogicData->moveLimitations[user]))
            continue;
        u32 power = GetMovePower(move);
        if (IS_BATTLER_OF_TYPE(user, GetMoveType(move)))
            power = power * 3 / 2;
        if (GetMoveCategory(move) == DAMAGE_CATEGORY_PHYSICAL)
            ctx.atkValue = max(ctx.atkValue, power * mon->attack);
        else if (GetMoveCategory(move) == DAMAGE_CATEGORY_SPECIAL)
            ctx.spAtkValue = max(ctx.spAtkValue, power * mon->spAttack);
    }
    ctx.atkValue = ScaleForStatStage(ctx.atkValue, DEFAULT_STAT_STAGE, mon->statStages[STAT_ATK]);
    ctx.spAtkValue = ScaleForStatStage(ctx.spAtkValue, DEFAULT_STAT_STAGE, mon->statStages[STAT_SPATK]);
    if (mon->status1 & STATUS1_BURN && ctx.ability != ABILITY_GUTS)
        ctx.atkValue /= 2;
    if (mon->status1 & STATUS1_FROSTBITE)
        ctx.spAtkValue /= 2;
    return ctx;
}

static s32 WeatherAfterAction(enum BattlerId user, enum Move move)
{
    bool32 rainMove = move == MOVE_MAX_GEYSER || move == MOVE_RAIN_DANCE;
    bool32 sunMove = move == MOVE_MAX_FLARE || move == MOVE_SUNNY_DAY;
    if (!rainMove && !sunMove)
        return 0;
    u32 weather = AI_GetWeather();
    if (weather & B_WEATHER_PRIMAL_ANY)
        return 0;
    if (rainMove && !(weather & B_WEATHER_RAIN) && HasDamagingMoveOfType(user, TYPE_WATER))
        return 6;
    if (sunMove && !(weather & B_WEATHER_SUN) && HasDamagingMoveOfType(user, TYPE_FIRE))
        return 6;
    return 0;
}

static s32 HealthAfterAction(const struct PostActionContext *ctx, enum Move move, u32 damage)
{
    const struct BattlePokemon *mon = ctx->mon;
    switch (GetMoveEffect(move))
    {
    case EFFECT_RESTORE_HP:
    case EFFECT_ROOST:
        return mon->volatiles.healBlockTimer ? 0 : mon->maxHP / 2;
    case EFFECT_MORNING_SUN:
    case EFFECT_MOONLIGHT:
    case EFFECT_SYNTHESIS:
        if (mon->volatiles.healBlockTimer)
            return 0;
        if (ctx->ability == ABILITY_MEGA_SOL || (AI_GetWeather() & B_WEATHER_SUN && ctx->holdEffect != HOLD_EFFECT_UTILITY_UMBRELLA))
            return mon->maxHP * 2 / 3;
        return mon->maxHP / ((AI_GetWeather() & B_WEATHER_ANY && ctx->holdEffect != HOLD_EFFECT_UTILITY_UMBRELLA) ? 4 : 2);
    case EFFECT_RECOIL:
    case EFFECT_CHLOROBLAST:
        if (damage && ctx->ability != ABILITY_ROCK_HEAD && ctx->ability != ABILITY_MAGIC_GUARD)
        {
            if (GetMoveEffect(move) == EFFECT_CHLOROBLAST)
                return -(s32)((mon->maxHP + 1) / 2);
            return -(s32)max(1, damage * GetMoveRecoil(move) / 100);
        }
        return 0;
    default:
        break;
    }
    if (!damage || mon->volatiles.healBlockTimer || ctx->substitute)
        return 0;
    for (u32 i = 0; i < GetMoveAdditionalEffectCount(move); i++)
    {
        const struct AdditionalEffect *effect = GetMoveAdditionalEffectById(move, i);
        if (effect->moveEffect == MOVE_EFFECT_ABSORB && !effect->chance)
        {
            u32 healed = max(1, damage * effect->argument.absorbPercentage / 100);
            return ctx->holdEffect == HOLD_EFFECT_BIG_ROOT ? healed * 13 / 10 : healed;
        }
    }
    return 0;
}

static void GetPostActionStages(const struct PostActionContext *ctx, enum Move move, u8 *stages,
                                bool32 damagingHit, bool32 charging)
{
    memcpy(stages, ctx->mon->statStages, NUM_BATTLE_STATS);
    for (u32 i = 0; i < GetMoveAdditionalEffectCount(move); i++)
    {
        const struct AdditionalEffect *effect = GetMoveAdditionalEffectById(move, i);
        if (!effect->self || effect->chance || effect->onlyIfTargetRaisedStats || effect->pledgeCombo
         || (effect->onChargeTurnOnly ? !charging : (!IsBattleMoveStatus(move) && !damagingHit))
         || (effect->moveEffect != MOVE_EFFECT_STAT_PLUS && effect->moveEffect != MOVE_EFFECT_STAT_MINUS))
            continue;
        s32 direction = effect->moveEffect == MOVE_EFFECT_STAT_PLUS ? 1 : -1;
        if (ctx->ability == ABILITY_CONTRARY)
            direction = -direction;
        if (ctx->ability == ABILITY_SIMPLE)
            direction *= 2;
        s32 changes[] = {effect->attack, effect->defense, effect->speed, effect->spAtk, effect->spDef};
        for (u32 stat = STAT_ATK; stat <= STAT_SPDEF; stat++)
            stages[stat] = min(MAX_STAT_STAGE, max(MIN_STAT_STAGE, stages[stat] + direction * changes[stat - STAT_ATK]));
    }
}

static s32 RemainingOpportunity(s32 hp, u32 nextHit, bool32 foeFirst)
{
    if (hp <= 0)
        return -12;
    if ((u32)hp <= nextHit)
        return foeFirst ? -8 : -4;
    return 0;
}

static s32 PostActionValue(const struct PostActionContext *ctx, enum BattlerId user, enum Move move,
                           const struct SimulatedDamage *damage, u32 accuracy, u32 hp, bool32 charging, bool32 guard)
{
    const struct BattlePokemon *mon = ctx->mon;
    bool32 damagingHit = damage->median != 0;
    bool32 koOnHit = damage->minimum >= ctx->hp && !ctx->substitute;
    u32 threat = ctx->revealedDamage;
    bool32 foeFirst = threat && (GetMovePriority(ctx->revealedMove) > GetMovePriority(move)
                              || (GetMovePriority(ctx->revealedMove) == GetMovePriority(move) && ctx->foeActedFirst));
    u32 reply = guard || (koOnHit && !foeFirst) ? 0 : threat;
    s32 value = DamageValue(damage, accuracy, ctx->hp, ctx->substitute);
    u32 moveChance = 100;
    if ((mon->status1 & STATUS1_PARALYSIS) && !(B_MAGIC_GUARD == GEN_4 && ctx->ability == ABILITY_MAGIC_GUARD))
        moveChance = GetConfig(B_PARALYSIS_CHANCE) >= GEN_CHAMPIONS ? 87 : 75;
    if (((mon->status1 & STATUS1_FREEZE) && !MoveThawsUser(move))
     || ((mon->status1 & STATUS1_SLEEP) && move != MOVE_SLEEP_TALK && move != MOVE_SNORE))
        moveChance = 50; // Wake-up and thaw timing remain uncertain.
    if (foeFirst && reply >= hp)
        moveChance /= 2;

    u8 stages[NUM_BATTLE_STATS];
    GetPostActionStages(ctx, move, stages, damagingHit, charging);
    s32 changeInHp = HealthAfterAction(ctx, move, min(damage->median, ctx->hp));
    changeInHp = min(changeInHp, (s32)(mon->maxHP - mon->hp + (foeFirst ? min(reply, hp) : 0)));
    s32 beforeHealthChange = (s32)hp - (s32)reply;
    s32 remainingHp = beforeHealthChange + changeInHp;

    // A next attack is worth at most the direct-damage scale. Count only the
    // change from our own neutral best attack; an alternative category can
    // absorb a stat drop. A future switch can reset the cost at a turn's price.
    u32 before = max(ctx->atkValue, ctx->spAtkValue);
    s32 continuation = 0;
    if (before && remainingHp > 0)
    {
        u32 after = max(ScaleForStatStage(ctx->atkValue, mon->statStages[STAT_ATK], stages[STAT_ATK]),
                        ScaleForStatStage(ctx->spAtkValue, mon->statStages[STAT_SPATK], stages[STAT_SPATK]));
        continuation = (s32)min(after * 36 / before, 54) - 36;
        continuation = max(-18, continuation);
        if (continuation < 0 && (GetMoveEffect(move) == EFFECT_HIT_ESCAPE))
            continuation = 0;
        if (damagingHit || IsBattleMoveStatus(move))
            continuation += WeatherAfterAction(user, move);
    }
    u32 nextHit = 0;
    if (threat && !koOnHit && !guard)
    {
        u32 stat = ctx->physicalThreat ? STAT_DEF : STAT_SPDEF;
        nextHit = ScaleForStatStage(threat, stages[stat], mon->statStages[stat]);
    }
    if (remainingHp > 0)
    {
        if (!threat || koOnHit)
            continuation += (s32)stages[STAT_DEF] + stages[STAT_SPDEF] - mon->statStages[STAT_DEF] - mon->statStages[STAT_SPDEF];
        else if (nextHit && foeFirst && stages[STAT_SPEED] > mon->statStages[STAT_SPEED])
            continuation += 3;
    }

    s32 opportunity = RemainingOpportunity(beforeHealthChange, nextHit, foeFirst);
    continuation += opportunity;
    s32 healthOpportunity = RemainingOpportunity(remainingHp, nextHit, foeFirst) - opportunity;
    s32 health = max(-12, min(12, changeInHp * 36 / (s32)mon->maxHP));
    // Healing and recoil contribute their HP value or the change in the next
    // action's availability, whichever matters more. They do not earn both.
    health = changeInHp >= 0 ? max(health, healthOpportunity) : min(health, healthOpportunity);
    s32 miscellaneous = 0;
    enum BattleMoveEffects effect = GetMoveEffect(move);
    if (effect == EFFECT_HIT_ESCAPE || effect == EFFECT_NON_VOLATILE_STATUS)
        miscellaneous = OrdinaryOptions(user, GetOppositeBattler(user), move, damage->median, ctx->freeTurn);
    // The action's effects require landing the move, except for the stat
    // change during its charge. C's follow-up/heal bonuses are replaced here.
    u32 effectAccuracy = charging || GetMoveTarget(move) == TARGET_USER ? 100 : min(accuracy, 100);
    return (value + (health + miscellaneous) * (s32)effectAccuracy / 100) * (s32)moveChance / 100
        + max(-18, min(18, continuation)) * (s32)(effectAccuracy * moveChance) / 10000;
}

static bool32 MayCompareMaxAttacks(enum BattlerId user, enum Move effective)
{
    const struct BattlePokemon *mon = &gBattleMons[user];
    return FrontierAI_GetDynamaxEvaluation(user) == FRONTIER_DYNAMAX_GUARD_ALTERNATIVES
        && effective == MOVE_MAX_GUARD
        && !mon->volatiles.multipleTurns && !mon->volatiles.rechargeTimer
        && !gProtectStructs[user].noValidMoves && CanDynamax(user);
}

static bool32 ShouldUsePostActionDynamax(enum BattlerId user, enum BattlerId foe, u8 *moveSlot, u32 normalSlot,
                                         const struct SimulatedDamage *maxDamageBySlot, const u8 *maxAccuracyBySlot, bool32 baselineUsesMax)
{
    struct PostActionContext ctx = GetPostActionContext(user, foe);
    const struct BattlePokemon *mon = ctx.mon;
    u32 maxSlot = *moveSlot;
    const struct SimulatedDamage *maxDamage = &maxDamageBySlot[maxSlot];
    u32 maxAccuracy = maxAccuracyBySlot[maxSlot];
    enum Move normal = mon->moves[normalSlot];
    enum Move effective = GetMaxMove(user, mon->moves[maxSlot]);
    u32 maxHp = mon->hp;
    if (!HasShedinjaHPHandling(mon->species))
    {
        uq4_12_t multiplier = GetDynamaxLevelHPMultiplier(GetMonData(GetBattlerMon(user), MON_DATA_DYNAMAX_LEVEL), FALSE);
        maxHp = UQ_4_12_TO_INT(mon->hp * multiplier + UQ_4_12_ROUND);
    }

    struct SimulatedDamage normalDamage = gAiLogicData->simulatedDmg[user][foe][normalSlot];
    bool32 charging = GetMoveEffect(normal) == EFFECT_TWO_TURNS_ATTACK && !mon->volatiles.multipleTurns;
    if (charging && ctx.holdEffect != HOLD_EFFECT_POWER_HERB)
    {
        // Meteor Beam and other charge moves may strengthen the user now,
        // but their direct damage belongs to the turn on which they fire.
        // Sun exceptions are limited to the two Solar moves.
        if ((normal != MOVE_SOLAR_BEAM && normal != MOVE_SOLAR_BLADE)
         || (!(AI_GetWeather() & B_WEATHER_SUN) && ctx.ability != ABILITY_MEGA_SOL))
            normalDamage = (struct SimulatedDamage){0};
    }
    bool32 guard = effective == MOVE_MAX_GUARD && HasUnspentTurnAfterGuard(user, foe, DYNAMAX_TURNS_COUNT);
    s32 normalValue = PostActionValue(&ctx, user, normal, &normalDamage,
        gAiLogicData->moveAccuracy[user][foe][normalSlot], mon->hp, charging, FALSE);
    s32 maxValue = PostActionValue(&ctx, user, effective, maxDamage, maxAccuracy, maxHp, FALSE, guard) - 9;
    if (MayCompareMaxAttacks(user, effective))
    {
        u32 limitations = gAiLogicData->moveLimitations[user];
        for (u32 i = 0; i < MAX_MON_MOVES; i++)
        {
            enum Move base = mon->moves[i];
            // Keep the same base-slot restrictions used to populate the Max cache.
            if (IsMoveUnusable(i, base, limitations) || !mon->pp[i] || IsBattleMoveStatus(base))
                continue;
            enum Move attack = GetMaxMove(user, base);
            if (!IsMaxMove(attack) || attack == MOVE_MAX_GUARD)
                continue;
            s32 value = PostActionValue(&ctx, user, attack, &maxDamageBySlot[i], maxAccuracyBySlot[i], maxHp, FALSE, FALSE) - 9;
            if (value > maxValue)
            {
                maxValue = value;
                maxSlot = i;
            }
        }
    }

    bool32 useMax = maxValue >= normalValue + 4 || (normalValue < maxValue + 4 && baselineUsesMax);
    if (useMax)
        *moveSlot = maxSlot;
    return useMax;
}

// Returns true with the ordinary cache when holding Dynamax. D also returns the already scored move.
bool32 FrontierAI_EvaluateDynamaxPlans(enum BattlerId user, enum BattlerId foe, u8 *moveSlot,
                                     u32 (*chooseOrdinaryMove)(enum BattlerId, u32))
{
    struct AiLogicData *aiData = gAiLogicData;
    struct SimulatedDamage maxDamage[MAX_MON_MOVES];
    uq4_12_t maxEffectiveness[MAX_MON_MOVES];
    u8 maxAccuracy[MAX_MON_MOVES];
    u8 maxBerry[MAX_MON_MOVES];
    u32 maxSlot = *moveSlot;
    if (!gBattleMons[foe].hp || maxSlot >= MAX_MON_MOVES)
        return FALSE;

    memcpy(maxDamage, aiData->simulatedDmg[user][foe], sizeof(maxDamage));
    memcpy(maxEffectiveness, aiData->effectiveness[user][foe], sizeof(maxEffectiveness));
    memcpy(maxAccuracy, aiData->moveAccuracy[user][foe], sizeof(maxAccuracy));
    memcpy(maxBerry, aiData->resistBerryAffected[user][foe], sizeof(maxBerry));

    bool32 wasCalculating = aiData->aiCalcInProgress;
    rng_value_t seed = gRngValue;
    gBattleStruct->gimmick.usableGimmick[user] = GIMMICK_NONE;
    SaveBattlerData(foe);
    SetBattlerData(foe);
    CalcBattlerAiMovesData(aiData, user, foe, AI_GetWeather(), gFieldTimers.terrain);
    RestoreBattlerData(foe);
    gRngValue = seed;
    aiData->aiCalcInProgress = wasCalculating;

    bool32 baselineUsesMax = gAiBattleData->aiUsingGimmick & (1u << user);
    bool32 usesMax;
    if (chooseOrdinaryMove != NULL)
    {
        s32 maxScores[MAX_MON_MOVES];
        memcpy(maxScores, gAiThinkingStruct->score, sizeof(maxScores));
        SetAIUsingGimmick(user, NO_GIMMICK);
        u32 normalSlot = chooseOrdinaryMove(user, maxSlot);
        usesMax = ShouldUsePostActionDynamax(user, foe, moveSlot, normalSlot, maxDamage, maxAccuracy, baselineUsesMax);
        if (usesMax)
        {
            memcpy(gAiThinkingStruct->score, maxScores, sizeof(maxScores));
            memcpy(gAiBattleData->finalScore[user][foe], maxScores, sizeof(maxScores));
            gRngValue = seed;
        }
        else
        {
            *moveSlot = normalSlot;
        }
    }
    else
    {
        gBattleStruct->gimmick.usableGimmick[user] = GIMMICK_DYNAMAX;
        usesMax = ShouldUseTacticalDynamax(user, foe, maxSlot, &maxDamage[maxSlot], maxAccuracy[maxSlot], baselineUsesMax);
    }
    gBattleStruct->gimmick.usableGimmick[user] = GIMMICK_DYNAMAX;
    if (!usesMax)
    {
        SetAIUsingGimmick(user, NO_GIMMICK);
        return TRUE;
    }

    SetAIUsingGimmick(user, USE_GIMMICK);
    memcpy(aiData->simulatedDmg[user][foe], maxDamage, sizeof(maxDamage));
    memcpy(aiData->effectiveness[user][foe], maxEffectiveness, sizeof(maxEffectiveness));
    memcpy(aiData->moveAccuracy[user][foe], maxAccuracy, sizeof(maxAccuracy));
    memcpy(aiData->resistBerryAffected[user][foe], maxBerry, sizeof(maxBerry));
    return FALSE;
}

u32 FrontierAI_ConsiderActiveMaxGuard(enum BattlerId user, enum BattlerId foe, u32 moveSlot)
{
    if (moveSlot >= MAX_MON_MOVES
     || !HasUnspentTurnAfterGuard(user, foe, gBattleStruct->dynamax.dynamaxTurns[user])
     || gBattleMons[foe].volatiles.rechargeTimer
     || gAiLogicData->simulatedDmg[user][foe][moveSlot].minimum >= gBattleMons[foe].hp
     || EstimateRevealedDamage(user, foe) < gBattleMons[user].hp)
        return moveSlot;

    for (u32 i = 0; i < MAX_MON_MOVES; i++)
    {
        enum Move move = gBattleMons[user].moves[i];
        if (!IsMoveUnusable(i, move, gAiLogicData->moveLimitations[user]) && IsBattleMoveStatus(move))
            return i;
    }
    return moveSlot;
}
