#ifndef GUARD_BATTLE_GIMMICK_EXTRA_H
#define GUARD_BATTLE_GIMMICK_EXTRA_H

#include "battle_gimmick.h"

bool32 UseZMoveFollowUpRules(void);
bool32 IsGimmickLimitReached(enum BattlerId battler, enum Gimmick gimmick);
bool32 HasBattlerUsedAnyGimmick(enum BattlerId battler);
bool32 HasBattlerUsedZMoveForFollowUp(enum BattlerId battler);
bool32 CanUseSelectedGimmickWithMove(enum BattlerId battler, enum Move move);
void ClearGimmickAsActivated(enum BattlerId battler, enum Gimmick gimmick);

#endif // GUARD_BATTLE_GIMMICK_EXTRA_H
