#ifndef GUARD_SUSHI_HELP_SCREEN_H
#define GUARD_SUSHI_HELP_SCREEN_H

#include "sushi/sushi_result.h"

// 操作案内の画面（Phase 5C）。ページの中身は sushi_help_screen.c の表 sHelpPages にある。
bool32 SushiHelpScreen_Init(void);
bool32 SushiHelpScreen_DrawStep(const struct SushiHelpMenu *menu);   // 最初のページを少しずつ描く。描き終えたら TRUE
void SushiHelpScreen_Update(const struct SushiHelpMenu *menu);       // ページが変わったら、数フレームかけて描き直す
void SushiHelpScreen_Free(void);                                     // 多重呼び出し可

#endif // GUARD_SUSHI_HELP_SCREEN_H
