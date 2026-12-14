#ifndef GUARD_SUSHI_RESULT_SCREEN_H
#define GUARD_SUSHI_RESULT_SCREEN_H

#include "sushi/sushi_result.h"
#include "sushi/sushi_session.h"

// 経営の営業の成績画面に出すもの（Phase 6B）
struct SushiResultShopInfo
{
    u8 kind;             // SUSHI_RESULT_KIND_SHOP（営業のあと）か SUSHI_RESULT_KIND_VIEW（前回の成績を見る）
    u16 day;             // 何日目の営業か
    u32 fundsAdded;      // 資金に実際に入った額（上限で売上より少ないことがある）
    u32 fundsAfter;      // その営業のあとの資金
};

// 成績画面の描画。成績と記録を読むだけで、どちらも変更しない。shop が NULL ならスコアアタックの成績画面（Phase 5 と同じ）。
bool32 SushiResultScreen_Init(const struct SushiReport *result, const struct SushiRecord *record, const struct SushiResultShopInfo *shop);
bool32 SushiResultScreen_DrawStep(void);   // 文字を1行ずつ描く。描き終えたら TRUE
void SushiResultScreen_Update(const struct SushiResultMenu *menu);
void SushiResultScreen_Free(void);         // 多重呼び出し可

#endif // GUARD_SUSHI_RESULT_SCREEN_H
