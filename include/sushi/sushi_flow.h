#ifndef GUARD_SUSHI_FLOW_H
#define GUARD_SUSHI_FLOW_H

// 画面の移り変わりと、モード選択・経営画面の選択肢の操作（Phase 6B）。描画とGBA固有の処理には触れない。
// 画面を切り替える処理（暗くする・解放・確保）は sushi_minigame.c が行い、どの画面へ行くかはここで決める。
//
//   フッコウルームからは（操作案内 →）経営画面に直行し、経営画面の B でフィールドへ。
//   元の単体版の入店 →（初めての入店だけ 操作案内 →）モード選択
//   モード選択: けいえいモード → 経営画面 / スコアアタック → 難易度 / もどる・B → フィールド
//   経営画面: えいぎょうする → 難易度 / ざいりょうを かう → 材料を買う画面 / せつびを きょうか → 設備の画面
//             / まえの せいせき → 成績画面（見るだけ）
//             / おみせを でる → フィールド / B → モード選択
//   材料を買う画面（Phase 6C）: B → 経営画面
//   設備を強化する画面（Phase 6D）: B → 経営画面
//   難易度: A → 営業 / B → 経営画面（経営）・モード選択（スコアアタック） / SELECT → 操作案内 → 難易度
//   営業: 閉店 → 成績画面 / 途中の店じまい → 経営画面（経営）・フィールド（スコアアタック、Phase 5 と同じ）
//   成績画面（スコアアタック）: もういちど → 営業 / なんいどを かえる → 難易度 / おみせをでる → フィールド
//   成績画面（経営）: おみせに もどる → 経営画面 / おみせを でる → フィールド
//   前回の成績: おみせに もどる・B → 経営画面
//   画面の用意に失敗したら、どこからでもフィールドへ

#include "sushi/sushi_session.h"

// 値は Phase 5 までの画面の番号のまま（検証プログラムが読む）。新しい画面は後ろに足す。
enum SushiScreen
{
    SUSHI_SCREEN_DIFFICULTY,
    SUSHI_SCREEN_GAME,
    SUSHI_SCREEN_RESULT,
    SUSHI_SCREEN_EXIT,         // フィールドへ戻る
    SUSHI_SCREEN_HELP,
    SUSHI_SCREEN_MODE,         // モード選択（Phase 6B）
    SUSHI_SCREEN_SHOP,         // 経営画面（Phase 6B）
    SUSHI_SCREEN_MARKET,       // 材料を買う画面（Phase 6C）
    SUSHI_SCREEN_EQUIP,        // 設備を強化する画面（Phase 6D）
    SUSHI_SCREEN_COUNT,
};

enum SushiFlowEvent
{
    SUSHI_FLOW_NONE,
    SUSHI_FLOW_HELP_CLOSE,
    SUSHI_FLOW_MODE_SHOP,
    SUSHI_FLOW_MODE_SCORE,
    SUSHI_FLOW_MODE_LEAVE,
    SUSHI_FLOW_SHOP_OPEN,          // えいぎょうする
    SUSHI_FLOW_SHOP_VIEW,          // まえの せいせき
    SUSHI_FLOW_SHOP_LEAVE,         // おみせを でる
    SUSHI_FLOW_SHOP_BACK,          // B
    SUSHI_FLOW_DIFFICULTY_DECIDE,
    SUSHI_FLOW_DIFFICULTY_BACK,
    SUSHI_FLOW_DIFFICULTY_HELP,
    SUSHI_FLOW_GAME_FINISHED,
    SUSHI_FLOW_GAME_ABORTED,
    SUSHI_FLOW_RESULT_RETRY,
    SUSHI_FLOW_RESULT_DIFFICULTY,
    SUSHI_FLOW_RESULT_SHOP,
    SUSHI_FLOW_RESULT_LEAVE,
    SUSHI_FLOW_LOAD_FAILED,
    SUSHI_FLOW_SHOP_MARKET,        // ざいりょうを かう（Phase 6C）
    SUSHI_FLOW_MARKET_BACK,        // 材料を買う画面の B
    SUSHI_FLOW_SHOP_EQUIP,         // せつびを きょうか（Phase 6D）
    SUSHI_FLOW_EQUIP_BACK,         // 設備の画面の B
    SUSHI_FLOW_EVENT_COUNT,
};

struct SushiFlow
{
    u8 screen;           // enum SushiScreen。いまの画面（切り替えの途中なら、次の画面）
    u8 helpReturn;       // 操作案内を閉じたあとの画面
    bool8 shopOnly;      // フッコウルームではモード選択を経由しない
    bool8 viewOnly;      // 成績画面を、前回の成績を見るだけに使っている
};

// 入店したとき。操作案内を出すなら、閉じたあとはモード選択へ
void SushiFlow_Init(struct SushiFlow *flow, bool32 showHelp);
void SushiFlow_InitShop(struct SushiFlow *flow, struct SushiSession *session, bool32 showHelp);
// event を受けて次の画面を返す。いまの画面で受け付けない event なら、何も変えずにいまの画面を返す。
// モードを選んだときは session->mode を書き換える。
u32 SushiFlow_Next(struct SushiFlow *flow, struct SushiSession *session, u32 event);

// ---- モード選択と経営画面の選択肢 ----
enum { SUSHI_MODE_ITEM_SHOP, SUSHI_MODE_ITEM_SCORE, SUSHI_MODE_ITEM_LEAVE, SUSHI_MODE_ITEM_COUNT };
// Phase 6C で「ざいりょうを かう」を2番目に、Phase 6D で「せつびを きょうか」を3番目に足した
enum { SUSHI_SHOP_ITEM_OPEN, SUSHI_SHOP_ITEM_MARKET, SUSHI_SHOP_ITEM_EQUIP, SUSHI_SHOP_ITEM_VIEW, SUSHI_SHOP_ITEM_LEAVE, SUSHI_SHOP_ITEM_COUNT };
#define SUSHI_LIST_MAX_ITEMS 5

enum SushiListAction
{
    SUSHI_LIST_ACTION_NONE,
    SUSHI_LIST_ACTION_CURSOR,
    SUSHI_LIST_ACTION_DECIDE,   // cursor の項目を選んだ
    SUSHI_LIST_ACTION_CANCEL,   // B
    SUSHI_LIST_ACTION_DENIED,   // 選べない項目で A（前回の成績がまだ無いなど）。画面はそのまま
};

// 上下で選び（端で回り込む）、A で決める、B で戻る。出してからしばらくは A・B を受け付けない（押しっぱなし・連打の持ち越し防止）。
struct SushiListMenu
{
    u8 lock;
    u8 cursor;
    u8 count;
    u8 disabled;         // 選べない項目のビット
    bool8 decided;
    u16 prevHeld;
};

void SushiListMenu_Init(struct SushiListMenu *menu, u32 count, u32 cursor, u32 disabled);
enum SushiListAction SushiListMenu_Step(struct SushiListMenu *menu, u16 heldKeys);
bool32 SushiListMenu_IsEnabled(const struct SushiListMenu *menu, u32 item);

// 選択肢の操作の結果を、画面の移り変わりの event にする
u32 SushiFlow_ModeEvent(enum SushiListAction action, u32 cursor);
u32 SushiFlow_ShopEvent(enum SushiListAction action, u32 cursor);
u32 SushiFlow_DifficultyEvent(enum SushiDifficultyAction action);
u32 SushiFlow_ResultEvent(enum SushiMenuAction action);

#endif // GUARD_SUSHI_FLOW_H
