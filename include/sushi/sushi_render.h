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

// 営業画面の絵を、ほかの画面でも使う（Phase 5C の操作案内）。
// 読み込んだ絵とスプライトは、呼んだ画面が ResetSpriteData と FreeAllSpritePalettes でまとめて解放する。
enum SushiIcon
{
    SUSHI_ICON_INGREDIENT,   // 32x32 食材（frame = enum SushiIngredient）
    SUSHI_ICON_SUSHI,        // 16x16 鮨（0 シャリ、1〜5 鮨、11 喜ぶ、12 怒る）
    SUSHI_ICON_GAUGE,        // 32x8 ゲージ（0〜8 量、9 OK、10 FULL、11 FAST）
    SUSHI_ICON_BUBBLE,       // 64x32 注文の吹き出し
    SUSHI_ICON_CURSOR,       // 32x32 カーソル（0 枠、1 矢印）
    SUSHI_ICON_COUNT,
};
void SushiRender_LoadIcons(void);
u8 SushiRender_CreateIcon(u32 icon, u32 frame, s16 x, s16 y);   // 文字より手前に出す。失敗したら MAX_SPRITES

#endif // GUARD_SUSHI_RENDER_H
