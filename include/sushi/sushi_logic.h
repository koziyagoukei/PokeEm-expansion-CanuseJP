#ifndef GUARD_SUSHI_LOGIC_H
#define GUARD_SUSHI_LOGIC_H

// 鮨屋ミニゲームのゲームロジック。
// 描画・音・GBAのハードウェアには一切触れない。1回の SushiLogic_Step が1フレーム。
// 結果は events に積み、描画と音はそれを読むだけにする。

#include "sushi/sushi_types.h"
#include "sushi/sushi_config.h"

// ---- 入力（GBAのキー配置とは独立したビット） ----
#define SUSHI_KEY_A       (1 << 0)
#define SUSHI_KEY_B       (1 << 1)
#define SUSHI_KEY_SELECT  (1 << 2)
#define SUSHI_KEY_START   (1 << 3)
#define SUSHI_KEY_RIGHT   (1 << 4)
#define SUSHI_KEY_LEFT    (1 << 5)
#define SUSHI_KEY_UP      (1 << 6)
#define SUSHI_KEY_DOWN    (1 << 7)
#define SUSHI_KEY_R       (1 << 8)
#define SUSHI_KEY_L       (1 << 9)
#define SUSHI_KEY_DPAD    (SUSHI_KEY_RIGHT | SUSHI_KEY_LEFT | SUSHI_KEY_UP | SUSHI_KEY_DOWN)

enum SushiIngredient
{
    SUSHI_ING_SHARI,
    SUSHI_ING_MAGURO,
    SUSHI_ING_SALMON,
    SUSHI_ING_IKA,
    SUSHI_ING_TAMAGO,
    SUSHI_ING_MENEGI,
    SUSHI_ING_COUNT,
};

enum SushiKind
{
    SUSHI_KIND_NONE,
    SUSHI_KIND_MAGURO,
    SUSHI_KIND_SALMON,
    SUSHI_KIND_IKA,
    SUSHI_KIND_TAMAGO,
    SUSHI_KIND_MENEGI,
    SUSHI_KIND_COUNT,
};

struct SushiRecipe
{
    u8 neta;           // enum SushiIngredient（シャリは全レシピ共通）
    u8 unlockLevel;    // 解放条件（初期は全て0）
    u16 price;         // 円
    u16 cookFrames;    // 調理時間
};

extern const struct SushiRecipe gSushiRecipes[SUSHI_KIND_COUNT];
enum SushiKind Sushi_KindFromNeta(enum SushiIngredient neta);

enum SushiPhase
{
    SUSHI_PHASE_PLAYING,
    SUSHI_PHASE_PAUSED,
    SUSHI_PHASE_CLOSED,   // 営業終了。以降は加算・提供を受け付けない
    SUSHI_PHASE_EXIT,     // 画面を閉じてよい
};

enum SushiFocus
{
    SUSHI_FOCUS_INGREDIENT,
    SUSHI_FOCUS_PLATE,
    SUSHI_FOCUS_SEAT,
};

enum SushiCookState
{
    SUSHI_COOK_EMPTY,
    SUSHI_COOK_SHARI,     // シャリだけ置いた
    SUSHI_COOK_COOKING,
    SUSHI_COOK_DONE,      // 完成したが提供皿に空きがない
};

struct SushiCookSlot
{
    u8 state;
    u8 kind;
    u16 timer;
    u16 timerMax;
};

struct SushiCustomer
{
    u8 active;
    u8 look;                       // 見た目の索引
    u8 orderCount;
    u8 order[SUSHI_MAX_ORDER];     // enum SushiKind
    u8 servedMask;
    u16 patience;
    u16 patienceMax;
};

struct SushiStats
{
    u32 sales;
    u16 visitors;
    u16 completed;
    u16 sushiServed;
    u16 mistakes;
    u16 timeouts;
    u16 combo;
    u16 maxCombo;
};

// ---- イベント（1フレーム分。描画・音が読む） ----
#define SUSHI_EV_CURSOR_MOVED   (1 << 0)
#define SUSHI_EV_FOCUS_CHANGED  (1 << 1)
#define SUSHI_EV_PICK_SHARI     (1 << 2)
#define SUSHI_EV_PICK_NETA      (1 << 3)   // eventArg = enum SushiIngredient
#define SUSHI_EV_CANCEL         (1 << 4)
#define SUSHI_EV_INVALID        (1 << 5)   // 何もできない操作
#define SUSHI_EV_PAUSED         (1 << 6)
#define SUSHI_EV_RESUMED        (1 << 7)
#define SUSHI_EV_TIME_UP        (1 << 8)
#define SUSHI_EV_EXIT           (1 << 9)
#define SUSHI_EV_SECOND_TICK    (1 << 10)  // 表示上の秒が変わった
#define SUSHI_EV_SERVE_TRY      (1 << 11)  // eventArg = plate, eventArg2 = seat（Phase 1 は判定なし）
#define SUSHI_EV_PLATE_PICKED   (1 << 12)  // 提供皿の鮨を持って客席選択へ

enum SushiExitReason
{
    SUSHI_EXIT_NONE,
    SUSHI_EXIT_QUIT,      // 一時停止から中断
    SUSHI_EXIT_FINISHED,  // 営業終了後に確認
};

struct SushiRepeat
{
    u16 heldFrames[4];   // RIGHT, LEFT, UP, DOWN
};

struct SushiGame
{
    u8 phase;            // enum SushiPhase
    u8 focus;            // enum SushiFocus
    u8 ingredientCursor;
    u8 plateCursor;
    u8 seatCursor;
    u8 exitReason;
    u16 prevHeld;
    struct SushiRepeat repeat;
    u32 framesLeft;
    u32 frameCount;      // 営業中に進んだフレーム数
    u32 rngState;
    struct SushiCookSlot cook[SUSHI_COOK_SLOTS];
    u8 plate[SUSHI_PLATES];                 // enum SushiKind
    struct SushiCustomer seat[SUSHI_SEATS];
    struct SushiStats stats;
    u32 events;
    u8 eventArg;
    u8 eventArg2;
};

void SushiLogic_Init(struct SushiGame *game, u32 seed);
void SushiLogic_Step(struct SushiGame *game, u16 heldKeys);
u32 SushiLogic_Random(struct SushiGame *game);
u32 SushiLogic_SecondsLeft(const struct SushiGame *game);
bool32 SushiLogic_CustomerWants(const struct SushiCustomer *customer, u8 kind);

#endif // GUARD_SUSHI_LOGIC_H
