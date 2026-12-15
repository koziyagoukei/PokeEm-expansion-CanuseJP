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

// 遊ぶ形。入店したときのモード選択で決める（Phase 6B）。
enum SushiPlayMode
{
    SUSHI_MODE_SCORE_ATTACK,   // Phase 5 公開版と同じ遊び方。経営のデータには何も反映しない
    SUSHI_MODE_SHOP,           // 経営。正常に閉店した営業の売上だけが店の資金になる
    SUSHI_MODE_COUNT,
};


struct SushiReport
{
    struct SushiStats stats;
    u32 totalSales;
    u8 rank;             // enum SushiRank
    u8 achievement;      // 注文達成率（%、切り捨て）。来店客数が0なら0
    u8 difficulty;       // enum SushiDifficulty
    bool8 finished;      // 正常に閉店した
    bool8 newRecord;     // ハイスコアを更新した（SushiRecord_Submit の結果を入れる）
    u8 mode;             // enum SushiPlayMode。SushiReport_Make はスコアアタックにする。経営の営業では呼ぶ側が書き換える（Phase 6A）
};

void SushiReport_Make(struct SushiReport *result, const struct SushiGame *game);
enum SushiRank SushiReport_Rank(u32 completed, u32 visitors, u32 mistakes, u32 timeouts);

// ---- 成績画面の操作 ----
// 上下で 0 → 1 → 2 → 0 の順に動く。画面では「もういちど」「なんいどを かえる」を左の列、「おみせをでる」を右の列に置く。
enum { SUSHI_MENU_RETRY, SUSHI_MENU_DIFFICULTY, SUSHI_MENU_LEAVE, SUSHI_MENU_COUNT };
// 成績画面の使い方（Phase 6B）。選択肢の数と中身が変わる。
enum SushiResultKind
{
    SUSHI_RESULT_KIND_SCORE,   // スコアアタック: もういちど / なんいどを かえる / おみせをでる（Phase 5 と同じ）
    SUSHI_RESULT_KIND_SHOP,    // 経営の営業のあと: おみせに もどる / おみせを でる
    SUSHI_RESULT_KIND_VIEW,    // 経営画面から前回の成績を見る: おみせに もどる だけ。B でも戻る
    SUSHI_RESULT_KIND_COUNT,
};
// 経営の成績画面の選択肢
enum { SUSHI_SHOP_MENU_BACK, SUSHI_SHOP_MENU_LEAVE, SUSHI_SHOP_MENU_COUNT };
enum { SUSHI_PAGE_SUMMARY, SUSHI_PAGE_DETAIL, SUSHI_PAGE_COUNT };

enum SushiMenuAction
{
    SUSHI_MENU_ACTION_NONE,
    SUSHI_MENU_ACTION_CURSOR,
    SUSHI_MENU_ACTION_PAGE,
    SUSHI_MENU_ACTION_RETRY,       // 同じ難易度ですぐに始める
    SUSHI_MENU_ACTION_DIFFICULTY,  // 難易度の画面へ
    SUSHI_MENU_ACTION_LEAVE,
    SUSHI_MENU_ACTION_SHOP,        // 経営画面へ戻る（Phase 6B）
};

struct SushiResultMenu
{
    u8 lock;             // 0 になるまで A を受け付けない
    u8 cursor;
    u8 page;
    bool8 decided;
    u16 prevHeld;
    u8 kind;             // enum SushiResultKind（Phase 6B）。Phase 5 までの項目の位置を変えないよう、末尾に置く
};

void SushiResultMenu_Init(struct SushiResultMenu *menu);   // スコアアタックの成績画面
void SushiResultMenu_InitKind(struct SushiResultMenu *menu, u32 kind);
u32 SushiResultMenu_Count(const struct SushiResultMenu *menu);   // 選択肢の数
enum SushiMenuAction SushiResultMenu_Step(struct SushiResultMenu *menu, u16 heldKeys);

// ---- 難易度の画面の操作（Phase 5A） ----
enum SushiDifficultyAction
{
    SUSHI_DIFFICULTY_ACTION_NONE,
    SUSHI_DIFFICULTY_ACTION_CURSOR,
    SUSHI_DIFFICULTY_ACTION_DECIDE,   // cursor の難易度で営業を始める
    SUSHI_DIFFICULTY_ACTION_LEAVE,    // B: 戻る（Phase 6B から、経営画面かモード選択へ。Phase 5 では店を出た）
    SUSHI_DIFFICULTY_ACTION_HELP,     // SELECT: 操作案内を見る（Phase 5C）
};

struct SushiDifficultyMenu
{
    u8 lock;             // 0 になるまで A を受け付けない
    u8 cursor;           // enum SushiDifficulty
    bool8 decided;
    u16 prevHeld;
};

void SushiDifficultyMenu_Init(struct SushiDifficultyMenu *menu, u32 difficulty);
enum SushiDifficultyAction SushiDifficultyMenu_Step(struct SushiDifficultyMenu *menu, u16 heldKeys);

// ---- 操作案内の操作（Phase 5C） ----
// ページの中身は sushi_help_screen.c の表（sHelpPages）にある。ページ数を変えるときは両方を合わせる。
#define SUSHI_HELP_PAGE_COUNT 3

enum SushiHelpAction
{
    SUSHI_HELP_ACTION_NONE,
    SUSHI_HELP_ACTION_PAGE,    // page が変わった
    SUSHI_HELP_ACTION_CLOSE,   // 案内を終える（最後のページで A、B、START）
};

// A: 次のページ（最後のページなら終える） / 左右: 前後のページ（端で止まる） / B: 閉じる / START: スキップ
struct SushiHelpMenu
{
    u8 lock;             // 0 になるまで操作を受け付けない
    u8 page;             // 0 〜 SUSHI_HELP_PAGE_COUNT - 1
    bool8 closed;
    u16 prevHeld;
};

void SushiHelpMenu_Init(struct SushiHelpMenu *menu);
enum SushiHelpAction SushiHelpMenu_Step(struct SushiHelpMenu *menu, u16 heldKeys);

#endif // GUARD_SUSHI_RESULT_H
