#ifndef GUARD_SUSHI_RESULT_SCREEN_H
#define GUARD_SUSHI_RESULT_SCREEN_H

#include "sushi/sushi_result.h"
#include "sushi/sushi_session.h"

// 成績画面の描画。成績と記録を読むだけで、どちらも変更しない。
bool32 SushiResultScreen_Init(const struct SushiReport *result, const struct SushiRecord *record);
bool32 SushiResultScreen_DrawStep(void);   // 文字を1行ずつ描く。描き終えたら TRUE
void SushiResultScreen_Update(const struct SushiResultMenu *menu);
void SushiResultScreen_Free(void);         // 多重呼び出し可

#endif // GUARD_SUSHI_RESULT_SCREEN_H
