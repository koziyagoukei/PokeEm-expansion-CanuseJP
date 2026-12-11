#ifndef GUARD_SUSHI_RESULT_H
#define GUARD_SUSHI_RESULT_H

// 営業成績の集計・評価と、成績画面の操作。描画とGBA固有の処理には触れない。

#include "sushi/sushi_logic.h"

enum SushiRank
{
    SUSHI_RANK_NONE,   // 評価しない（途中中断、来店客数0）
    SUSHI_RANK_D,
    SUSHI_RANK_C,
    SUSHI_RANK_B,
    SUSHI_RANK_A,
    SUSHI_RANK_S,
    SUSHI_RANK_COUNT,
};

#define SUSHI_RANK_NO_LIMIT 0xFFFF

// 上から順に調べ、最初に満たした行の評価になる。
struct SushiRankRule
{
    u8 rank;
    u8 minAchievement;   // 注文達成率（%）の下限
    u16 maxMistakes;
    u16 maxTimeouts;
};

struct SushiReport
{
    struct SushiStats stats;
    u32 totalSales;
    u8 rank;             // enum SushiRank
    u8 achievement;      // 注文達成率（%、切り捨て）。来店客数が0なら0
    bool8 finished;      // 正常に閉店した
    bool8 newRecord;     // ハイスコアを更新した（SushiRecord_Submit の結果を入れる）
};

void SushiReport_Make(struct SushiReport *result, const struct SushiGame *game);
enum SushiRank SushiReport_Rank(u32 completed, u32 visitors, u32 mistakes, u32 timeouts);

// ---- 成績画面の操作 ----
enum { SUSHI_MENU_RETRY, SUSHI_MENU_LEAVE, SUSHI_MENU_COUNT };
enum { SUSHI_PAGE_SUMMARY, SUSHI_PAGE_DETAIL, SUSHI_PAGE_COUNT };

enum SushiMenuAction
{
    SUSHI_MENU_ACTION_NONE,
    SUSHI_MENU_ACTION_CURSOR,
    SUSHI_MENU_ACTION_PAGE,
    SUSHI_MENU_ACTION_RETRY,
    SUSHI_MENU_ACTION_LEAVE,
};

struct SushiResultMenu
{
    u8 lock;             // 0 になるまで A を受け付けない
    u8 cursor;
    u8 page;
    bool8 decided;
    u16 prevHeld;
};

void SushiResultMenu_Init(struct SushiResultMenu *menu);
enum SushiMenuAction SushiResultMenu_Step(struct SushiResultMenu *menu, u16 heldKeys);

#endif // GUARD_SUSHI_RESULT_H
