#ifndef GUARD_SUSHI_DIFFICULTY_SCREEN_H
#define GUARD_SUSHI_DIFFICULTY_SCREEN_H

#include "sushi/sushi_result.h"
#include "sushi/sushi_session.h"

// 難易度の画面の描画（Phase 5A）。記録を読むだけで、変更しない。
extern const u8 *const gSushiDifficultyNames[SUSHI_DIFFICULTY_COUNT];

bool32 SushiDifficultyScreen_Init(const struct SushiRecord *record);
bool32 SushiDifficultyScreen_DrawStep(const struct SushiDifficultyMenu *menu);   // 文字を少しずつ描く。描き終えたら TRUE
void SushiDifficultyScreen_Update(const struct SushiDifficultyMenu *menu);
void SushiDifficultyScreen_Free(void);         // 多重呼び出し可

#endif // GUARD_SUSHI_DIFFICULTY_SCREEN_H
