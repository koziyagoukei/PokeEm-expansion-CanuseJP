#ifndef GUARD_SUSHI_RENDER_H
#define GUARD_SUSHI_RENDER_H

#include "sushi/sushi_logic.h"

// 描画。ロジックの状態とイベントを読んで BG/OBJ/Window を合わせるだけで、状態は変更しない。
bool32 SushiRender_Init(const struct SushiGame *game);   // BG・Window・スプライトを確保
void SushiRender_Update(const struct SushiGame *game);   // 毎フレーム
void SushiRender_Free(void);                              // 確保したものを全て解放（多重呼び出し可）

#endif // GUARD_SUSHI_RENDER_H
