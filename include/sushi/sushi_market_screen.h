#ifndef GUARD_SUSHI_MARKET_SCREEN_H
#define GUARD_SUSHI_MARKET_SCREEN_H

#include "sushi/sushi_market.h"

// 材料を買う画面と設備を強化する画面の描画（Phase 6C・6D）。店のデータは読むだけで、変更しない。
bool32 SushiMarketScreen_Init(const struct SushiShop *shop, u32 list);   // list: enum SushiMarketList（Phase 6D で設備の一覧も）
bool32 SushiMarketScreen_DrawStep(const struct SushiMarketMenu *menu);   // 文字を少しずつ描く。描き終えたら TRUE
void SushiMarketScreen_Update(const struct SushiMarketMenu *menu);       // 毎フレーム。変わった所を1フレームに1行ずつ描き直す
void SushiMarketScreen_Free(void);                                       // 多重呼び出し可

#endif // GUARD_SUSHI_MARKET_SCREEN_H
