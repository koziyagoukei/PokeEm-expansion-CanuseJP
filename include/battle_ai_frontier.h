#ifndef GUARD_BATTLE_AI_FRONTIER_H
#define GUARD_BATTLE_AI_FRONTIER_H

enum FrontierDynamaxEvaluation
{
    FRONTIER_DYNAMAX_BASELINE,
    FRONTIER_DYNAMAX_ALIGNED,
    FRONTIER_DYNAMAX_TACTICAL,
    FRONTIER_DYNAMAX_POST_ACTION,
    FRONTIER_DYNAMAX_GUARD_ALTERNATIVES,
};

enum FrontierDynamaxEvaluation FrontierAI_GetDynamaxEvaluation(enum BattlerId battler);
bool32 FrontierAI_EvaluateDynamaxPlans(enum BattlerId battlerAtk, enum BattlerId battlerDef, u8 *moveSlot,
                                     u32 (*chooseOrdinaryMove)(enum BattlerId, u32));
u32 FrontierAI_ConsiderActiveMaxGuard(enum BattlerId battlerAtk, enum BattlerId battlerDef, u32 moveSlot);

bool32 FrontierAI_ShouldPreserveDoomedDynamax(enum BattlerId user, enum BattlerId foe, enum Move move);
void FrontierAI_RecordMoveOrder(enum BattlerId battler, enum Move move);

// Extra judgement for the hub's さいきょう setting (AI_FLAG_FRONTIER_EXPERT).
s32 AI_FrontierExpert(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, s32 score);
// Called after a move was chosen; may hold Dynamax or Terastallization for a later turn.
void FrontierAI_ReconsiderGimmick(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move);

#if TESTING
bool32 Test_FrontierAI_ShouldReserveDynamax(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move);
#endif

// A Frontier opponent forfeits when it has certainly lost (every AI setting).
bool32 IsAiCheckmated(enum BattlerId battler);
bool32 ShouldAiForfeitFrontierBattle(enum BattlerId battler);

#endif // GUARD_BATTLE_AI_FRONTIER_H
