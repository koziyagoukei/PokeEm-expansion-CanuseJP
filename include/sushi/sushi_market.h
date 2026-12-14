#ifndef GUARD_SUSHI_MARKET_H
#define GUARD_SUSHI_MARKET_H

// 材料を買う画面の操作（Phase 6C）。描画とGBA固有の処理には触れない。
// 買うかどうかを決めるだけで、資金と解放は呼んだ側が SushiShop_BuyRecipe で1回だけ変える。
//
//   一覧: 上下で材料を選ぶ（端で回り込む）。A で、買える材料なら確認へ。買えない材料（もう使える、資金が足りない）は失敗の音だけ。
//         B で経営画面へ戻る。
//   確認: 左右・上下で「はい」「いいえ」。A で決める。B は「いいえ」と同じ。どちらでも一覧へ戻る。
//   確認を開いたとき・閉じたときは、しばらく A・B を受け付けない（連打で買ってしまう・確認を開き直すのを防ぐ）。

#include "sushi/sushi_shop.h"

#define SUSHI_MARKET_ROWS 5   // 材料の行の数

// 行の並び（営業画面の食材の列と同じ順）
extern const u8 gSushiMarketKinds[SUSHI_MARKET_ROWS];

enum SushiMarketAction
{
    SUSHI_MARKET_ACTION_NONE,
    SUSHI_MARKET_ACTION_CURSOR,          // 一覧のカーソルが動いた
    SUSHI_MARKET_ACTION_DENIED,          // 買えない材料で A（理由は SushiShop_CheckBuy で分かる）
    SUSHI_MARKET_ACTION_CONFIRM,         // 確認を開いた
    SUSHI_MARKET_ACTION_CONFIRM_CURSOR,  // 「はい」「いいえ」を動かした
    SUSHI_MARKET_ACTION_BUY,             // 「はい」で決めた。呼んだ側が SushiShop_BuyRecipe を1回呼ぶ
    SUSHI_MARKET_ACTION_CANCEL,          // 確認を「いいえ」か B で閉じた
    SUSHI_MARKET_ACTION_LEAVE,           // 一覧で B。経営画面へ
};

enum { SUSHI_MARKET_YES, SUSHI_MARKET_NO };

struct SushiMarketMenu
{
    u8 lock;
    u8 cursor;           // 行（0 から SUSHI_MARKET_ROWS - 1）
    bool8 confirm;       // 確認を開いている
    u8 confirmCursor;    // SUSHI_MARKET_YES / NO
    bool8 decided;       // 一覧を出た
    u16 prevHeld;
};

void SushiMarketMenu_Init(struct SushiMarketMenu *menu, u32 cursor);
enum SushiMarketAction SushiMarketMenu_Step(struct SushiMarketMenu *menu, u16 heldKeys, const struct SushiShop *shop);
u32 SushiMarketMenu_Kind(const struct SushiMarketMenu *menu);   // カーソルの行の鮨（enum SushiKind）

#endif // GUARD_SUSHI_MARKET_H
