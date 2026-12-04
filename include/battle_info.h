#ifndef GUARD_BATTLE_STATUS_MENU_H
#define GUARD_BATTLE_STATUS_MENU_H

void CB2_BattleInfoFromBattle(void);

#if TESTING
void Test_BattleInfoConcealDuration(u32 extendedTotal, u32 *remaining, u32 *total);
#endif

#endif // GUARD_BATTLE_STATUS_MENU_H
