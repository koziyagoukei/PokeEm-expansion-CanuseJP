#ifndef GUARD_SUSHI_SHOP_SCREEN_H
#define GUARD_SUSHI_SHOP_SCREEN_H

#include "sushi/sushi_flow.h"
#include "sushi/sushi_shop.h"

// モード選択と経営画面の描画（Phase 6B）。店のデータは読むだけで、変更しない。
enum SushiShopScreenKind
{
    SUSHI_SHOP_SCREEN_MODE,   // モード選択
    SUSHI_SHOP_SCREEN_SHOP,   // 経営画面
};

bool32 SushiShopScreen_Init(u32 kind, const struct SushiShop *shop);
bool32 SushiShopScreen_DrawStep(const struct SushiListMenu *menu);   // 文字を少しずつ描く。描き終えたら TRUE
void SushiShopScreen_Update(const struct SushiListMenu *menu);
void SushiShopScreen_Free(void);         // 多重呼び出し可

#endif // GUARD_SUSHI_SHOP_SCREEN_H
