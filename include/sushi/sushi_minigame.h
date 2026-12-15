#ifndef GUARD_SUSHI_MINIGAME_H
#define GUARD_SUSHI_MINIGAME_H

// スクリプトの special から呼ぶ入口。終了後はスクリプトへ戻る。
u16 GetSushiShopStatus(void);
u16 StartSushiMinigame(void);

// 呼び出し側で gMain.savedCallback を設定済みの場合の入口。
void CB2_StartSushiMinigame(void);

#endif // GUARD_SUSHI_MINIGAME_H
