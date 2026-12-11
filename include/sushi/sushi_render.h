#ifndef GUARD_SUSHI_RENDER_H
#define GUARD_SUSHI_RENDER_H

#include "sushi/sushi_logic.h"
#include "sushi/sushi_session.h"

// 休憩・閉店の画面の暗さ（0〜16）
#define SUSHI_PAUSED_BLEND 8
#define SUSHI_CLOSED_BLEND 6

// 描画。ロジックの状態とイベントを読んで BG/OBJ/Window を合わせるだけで、状態は変更しない。
bool32 SushiRender_Init(const struct SushiGame *game);   // BG・Window・スプライトを確保
void SushiRender_Update(const struct SushiGame *game, u32 voiceMode);   // 毎フレーム。voiceMode は休憩画面に出す
void SushiRender_Free(void);                              // 確保したものを全て解放（多重呼び出し可）

#endif // GUARD_SUSHI_RENDER_H
