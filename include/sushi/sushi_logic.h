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
    u16 price;         // 円。スコアアタック（Phase 5 公開版）の売値。経営の売値は Sushi_SalePrice の表で別に持つ（Phase 6E）
    u16 cookFrames;    // 調理時間
};

extern const struct SushiRecipe gSushiRecipes[SUSHI_KIND_COUNT];

// 売値の表（Phase 6E）。営業の値の priceTable で選ぶ。STANDARD は gSushiRecipes の price（Phase 5 公開版の売値）で、
// スコアアタックはいつもこれを使う。ほかは経営の比較用の表（gSushiShopSalePrices、sushi_recipes.c）。
// 基本売上・コンボボーナス・スピードボーナスは、どれも営業の値の表の売値から計算する。
enum SushiPriceTable
{
    SUSHI_PRICES_STANDARD,   // Phase 5 公開版: まぐろ150・サーモン150・いか120・たまご100・めねぎ180
    SUSHI_PRICES_6E,         // Phase 6E の比較案: まぐろ150・サーモン200・いか160・たまご100・めねぎ250
    SUSHI_PRICE_TABLE_COUNT,
};
extern const u16 gSushiShopSalePrices[SUSHI_PRICE_TABLE_COUNT - 1][SUSHI_KIND_COUNT];   // STANDARD より後ろの表
// 表 table の鮨 kind の売値。範囲外の鮨は0。範囲外の表は STANDARD として読む（壊れた値で売値を0や異常な値にしない）
u32 Sushi_SalePrice(u32 table, u32 kind);

// 鮨の種類の集合（Phase 6C）。ビット k が enum SushiKind の k。SUSHI_KIND_NONE のビット0は使わない。
#define SUSHI_KIND_BIT(kind)  (1u << (kind))
#define SUSHI_KIND_MASK_ALL   (((1u << SUSHI_KIND_COUNT) - 1) & ~1u)   // 5種類すべて
// 集合が壊れていて1種類も残らないときに使う集合（経営の初期のレシピ、まぐろとたまご）。
// 壊れたデータを「すべて使える」にはしない。範囲外のビットは捨てる（Sushi_OrderKinds）
#define SUSHI_KIND_MASK_FALLBACK (SUSHI_KIND_BIT(SUSHI_KIND_MAGURO) | SUSHI_KIND_BIT(SUSHI_KIND_TAMAGO))

// コンボの段。combo（増やした後の値）が minCombo 以上の、いちばん上の段を使う。
struct SushiComboTier
{
    u16 minCombo;
    u16 bonusPercent;  // 基本価格への上乗せ（倍率 105% なら 5）
};

#define SUSHI_COMBO_TIER_COUNT 5
extern const struct SushiComboTier gSushiComboTiers[SUSHI_COMBO_TIER_COUNT];
u32 Sushi_ComboBonusPercent(u32 combo);
enum SushiKind Sushi_KindFromNeta(enum SushiIngredient neta);

// 難易度。並びは画面の並びと同じ。セーブデータには入らない。
// Phase 5A-2 で「やさしい」「ふつう」の2つにした（Phase 5A の上級は除いた。経緯は phase5a2_report.md）。
enum SushiDifficulty
{
    SUSHI_DIFFICULTY_EASY,     // やさしい（Phase 5A の初級と同じ値）
    SUSHI_DIFFICULTY_NORMAL,   // ふつう（Phase 4 公開版と同じ）
    SUSHI_DIFFICULTY_COUNT,
};
#define SUSHI_DIFFICULTY_DEFAULT SUSHI_DIFFICULTY_NORMAL

// 営業の値。ロジックはこの値だけを読み、難易度や店の状態で分岐しない。
// 今は難易度の表（sushi_difficulty.c）の値をそのまま使う。
// 将来、店の成長（食材やレシピの解放、設備）で調整するときは、難易度の表とは別の表から
// この値を作って SushiLogic_InitWithParams に渡す。難易度の表と店の成長は、それぞれ独立に変えられる。
// これ以外（価格・調理時間・操作・コンボ・席や枠の数）は変えない。
struct SushiDifficultyParams
{
    u16 businessFrames;     // 営業時間
    u16 firstArrivalFrames; // 営業開始から最初の来店まで
    u16 arrivalMinFrames;   // 来店から次の来店まで（下限・上限を含む）
    u16 arrivalMaxFrames;
    u16 patienceFrames;     // 注文してから怒って帰るまで
    u8 orderMin;            // 1人の注文数（下限・上限を含む）
    u8 orderMax;
    // ラストオーダー（Phase 5E）: 残りがこのフレーム数以下になったら、新しい客を入れない。
    // すでに来ている客の調理・提供・会計はそのまま続き、待ち時間も変えない。0 は閉店まで客を入れる（Phase 4 の動き）。
    // 標準は両方の難易度とも SUSHI_LAST_ORDER_FRAMES（300、Phase 5F で採用）。
    u16 lastOrderFrames;
    // 注文に使う鮨の種類（Phase 6C）。SUSHI_KIND_BIT の集まり。ここに無い鮨は注文されず、そのネタは置けない。
    // 難易度の表（スコアアタック）は5種類すべて。経営では、営業を始めるときに解放済みのレシピから作る（その日の間は変わらない）。
    // 5種類すべてのときの注文の決め方と乱数の使い方は Phase 5 と同じ。
    u8 orderKinds;
    // 調理時間の倍率（Phase 6D、%）。レシピの基本調理時間（gSushiRecipes の cookFrames）にかける（SushiLogic_CookFrames）。
    // 難易度の表（スコアアタック）は 100 で、Phase 5 と同じ調理時間。経営では調理台の段階から作る（200・150・100）。
    u8 cookPercent;
    // 売値の表（Phase 6E、enum SushiPriceTable）。難易度の表（スコアアタック）は STANDARD で、Phase 5 と同じ売値。
    // 経営では、店の設定（struct SushiShopBalance）の売値の表を入れる。
    u8 priceTable;
};

// 営業の値の範囲（Phase 6D）。合成した値はこの範囲に入っていなければ営業を始めない（Sushi_ValidParams）。
#define SUSHI_COOK_PERCENT_BASE   100   // 倍率の基準（レシピの調理時間そのまま）
#define SUSHI_COOK_PERCENT_MIN    25
#define SUSHI_COOK_PERCENT_MAX    250
#define SUSHI_COOK_FRAMES_MIN     1     // 0フレームの調理は作らない
#define SUSHI_COOK_FRAMES_MAX     600   // 10秒
#define SUSHI_PATIENCE_FRAMES_MAX 7200  // 2分。待ち時間に上限を付け、待ち続ける客を作らない

extern const struct SushiDifficultyParams gSushiDifficulties[SUSHI_DIFFICULTY_COUNT];
// 割合をかける（Phase 6D）。value * percent / 100 を四捨五入する（(value * percent + 50) / 100）。
// value は u16、percent は 255 以下で使うので、u32 の計算はあふれない。結果は 0xFFFF で止める。範囲の確かめは呼んだ側でする。
u32 Sushi_ScalePercent(u32 value, u32 percent);
u32 Sushi_ValidDifficulty(u32 difficulty);   // 範囲外（Phase 5A の上級の番号2を含む）は「ふつう」にする
const struct SushiDifficultyParams *Sushi_DifficultyParams(u32 difficulty);
// 営業の値が、ロジックが扱える範囲にあるか（Phase 6A）。表の外から値を作ったときは、渡す前にこれで確かめる。
bool32 Sushi_ValidParams(const struct SushiDifficultyParams *params);

enum SushiPhase
{
    SUSHI_PHASE_PLAYING,
    SUSHI_PHASE_PAUSED,
    SUSHI_PHASE_CLOSED,   // 営業終了。以降は来店・調理・提供・加算をしない
    SUSHI_PHASE_EXIT,     // 画面を閉じてよい
};

enum SushiFocus
{
    SUSHI_FOCUS_INGREDIENT,
    SUSHI_FOCUS_PLATE,
    SUSHI_FOCUS_SEAT,
    SUSHI_FOCUS_COOK,     // 調理枠（取り消し・廃棄の対象を選ぶ）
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
    u16 timer;           // 残りフレーム
    u16 timerMax;
    u32 seq;             // SHARI: 置いた順 / DONE: 完成した順（小さいほど先）
};

// 調理の通算。常に次が成り立つ（鮨の複製・消失・二重搬出の検査に使う）。
//   shariPlaced  = canceledShari + cookStarted + SHARIの枠数
//   cookStarted  = canceledCook + cookFinished + COOKINGの枠数
//   cookFinished = plated + discardedSlot + DONEの枠数
//   plated       = served + discardedPlate + debugConsumed + 提供皿の鮨の数
struct SushiKitchenStats
{
    u16 shariPlaced;
    u16 cookStarted;
    u16 cookFinished;
    u16 plated;
    u16 canceledShari;
    u16 canceledCook;
    u16 discardedSlot;
    u16 discardedPlate;
    u16 debugConsumed;
    u16 served;
};

// 空席 → 来店中 → 提供待ち → 注文完了 → 退店中 → 空席
//                        └→ 待ち時間切れ ┘
enum SushiSeatState
{
    SUSHI_SEAT_EMPTY,
    SUSHI_SEAT_ARRIVING,
    SUSHI_SEAT_WAITING,    // 注文済み。提供できるのはこの状態だけ
    SUSHI_SEAT_COMPLETED,
    SUSHI_SEAT_TIMED_OUT,
    SUSHI_SEAT_LEAVING,
};

struct SushiCustomer
{
    u8 state;                      // enum SushiSeatState
    u8 look;                       // 見た目の索引（0 〜 SUSHI_LOOK_COUNT-1）
    u8 orderCount;
    u8 order[SUSHI_MAX_ORDER];     // enum SushiKind
    u8 servedMask;                 // order[i] を提供済みなら 1 << i
    bool8 paid;                    // 退店中の見せ方に使う（会計済み / 怒って帰る）
    u16 visitId;                   // 来店ごとの通し番号（1〜）。同じ席の別の客と取り違えないため
    u16 timer;                     // 来店・完了・時間切れ・退店の残りフレーム
    u16 patience;
    u16 patienceMax;
    u16 pendingBonus;              // 未確定のコンボボーナス。会計で確定し、未完了なら客と一緒に消える
    u16 speedBonus;                // 会計で付いたスピードボーナス（表示用）
};

// 成績。定義は docs/sushi_minigame/phase4_report.md にまとめる。閉店後は次が成り立つ。
//   visitors = completed + timeouts + unfinished
struct SushiStats
{
    u32 sales;          // 基本売上。会計が済んだ客の代金だけ（ボーナスは含まない）
    u16 visitors;       // 席に向かい始めた客
    u16 completed;
    u16 sushiOrdered;   // 注文を受けた時点で数える
    u16 sushiServed;    // 正しく提供した数（後で時間切れになった客の分も含む）
    u16 mistakes;
    u16 timeouts;
    u16 discarded;      // 捨てた完成品（調理枠・提供皿）。シャリ・調理中の取り消しは含まない
    u16 unfinished;     // 閉店の瞬間に来店中・提供待ちだった客。時間切れには数えない
    u16 combo;          // 正しい提供の連続数。注文ミスと待ち時間切れで 0 に戻る
    u16 maxCombo;
    u16 leftover;       // 閉店の瞬間に皿と枠に残っていた完成品。discarded には数えない
    u32 comboBonus;     // 会計で確定した分だけ
    u32 speedBonus;
};

// ---- イベント（1フレーム分。描画・音が読む） ----
#define SUSHI_EV_CURSOR_MOVED   (1 << 0)
#define SUSHI_EV_FOCUS_CHANGED  (1 << 1)
#define SUSHI_EV_PICK_SHARI     (1 << 2)   // シャリを置けた。eventArg = SUSHI_ING_SHARI
#define SUSHI_EV_PICK_NETA      (1 << 3)   // ネタを載せて調理開始。eventArg = enum SushiIngredient
#define SUSHI_EV_CANCEL         (1 << 4)
#define SUSHI_EV_INVALID        (1 << 5)   // 何もできない操作（状態は変わらない）
#define SUSHI_EV_PAUSED         (1 << 6)
#define SUSHI_EV_RESUMED        (1 << 7)
#define SUSHI_EV_TIME_UP        (1 << 8)
#define SUSHI_EV_EXIT           (1 << 9)
#define SUSHI_EV_SECOND_TICK    (1 << 10)  // 表示上の秒が変わった
#define SUSHI_EV_SERVE_TRY      (1 << 11)  // 提供を決定した。eventArg = plate, eventArg2 = seat。結果は下の SERVED / SERVE_WRONG
#define SUSHI_EV_PLATE_PICKED   (1 << 12)  // 提供皿の鮨を持って客席選択へ
#define SUSHI_EV_NO_SLOT        (1 << 13)  // INVALID の理由: 空いた調理枠が無い
#define SUSHI_EV_NO_SHARI       (1 << 14)  // INVALID の理由: シャリだけの枠が無い
#define SUSHI_EV_COOK_DONE      (1 << 15)  // 調理完了。eventDoneSlots = 枠のビット
#define SUSHI_EV_PLATED         (1 << 16)  // 提供皿へ移った。eventPlates = 皿のビット
#define SUSHI_EV_COOK_CANCELED  (1 << 17)  // シャリ・調理中の品を取り消した
#define SUSHI_EV_DISCARDED      (1 << 18)  // 完成品を捨てた
#define SUSHI_EV_DEBUG_CONSUMED (1 << 19)  // 試験用の消費（提供ではない）
#define SUSHI_EV_SERVED         (1 << 20)  // 正しい提供。eventArg = plate, eventArg2 = seat
#define SUSHI_EV_SERVE_WRONG    (1 << 21)  // 注文に無い鮨。eventArg = plate, eventArg2 = seat
#define SUSHI_EV_NO_CUSTOMER    (1 << 22)  // INVALID の理由: 提供できる客がいない
#define SUSHI_EV_ORDER_COMPLETE (1 << 23)  // 全部提供して会計した
#define SUSHI_EV_ARRIVED        (1 << 24)
#define SUSHI_EV_ORDERED        (1 << 25)
#define SUSHI_EV_TIMED_OUT      (1 << 26)
#define SUSHI_EV_TARGET_LOST    (1 << 27)  // 提供先に選んでいた客が帰った
#define SUSHI_EV_CLOSE_READY    (1 << 28)  // 閉店後の入力待ちが終わり、A を受け付ける
#define SUSHI_EV_OPTION_PREV    (1 << 29)  // 休憩中の左右。ロジックの状態は変わらず、画面側が設定を切り替える
#define SUSHI_EV_OPTION_NEXT    (1 << 30)

// 操作の結果。OK 以外では状態を一切変えない（WRONG_ORDER だけは注文ミスの回数を増やす）。
enum SushiResult
{
    SUSHI_OK,
    SUSHI_NG_NOT_PLAYING,  // 休憩中・営業終了後
    SUSHI_NG_BAD_TARGET,   // 範囲外の枠・皿・食材
    SUSHI_NG_NO_SLOT,
    SUSHI_NG_NO_SHARI,
    SUSHI_NG_EMPTY,        // 対象に何も無い
    SUSHI_NG_NO_CUSTOMER,  // 空席、提供待ちでない客、選んだときと別の客
    SUSHI_NG_WRONG_ORDER,  // 注文に無い鮨（注文ミス）
    SUSHI_NG_LOCKED,       // その日の営業で使えない（解放していない）ネタ（Phase 6C）
};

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
    u8 cookCursor;
    u8 exitReason;
    u8 holdFrames;       // Bを押し始めてからのフレーム数（0 = 判定していない）
    bool8 holdHasItem;   // 押し始めたときに、対象に品があったか
    u16 prevHeld;
    struct SushiRepeat repeat;
    u32 framesLeft;
    u32 frameCount;      // 営業中に進んだフレーム数
    u32 rngState;
    struct SushiCookSlot cook[SUSHI_COOK_SLOTS];
    u32 cookSeq;                            // seq の発番
    u8 plate[SUSHI_PLATES];                 // enum SushiKind
    struct SushiCustomer seat[SUSHI_SEATS];
    u16 arrivalTimer;                       // 次の来店まで。満席なら 0 のまま空席を待つ
    u16 nextVisitId;
    u16 targetVisitId;                      // 提供先に選んでいる客（SUSHI_FOCUS_SEAT の間だけ有効）
    u16 closedFrames;                       // 閉店してからのフレーム数（SUSHI_CLOSE_LOCK_FRAMES で止まる）
    struct SushiStats stats;
    struct SushiKitchenStats kitchen;
    u32 events;
    u8 eventArg;
    u8 eventArg2;
    u8 eventDoneSlots;
    u8 eventPlates;
    u8 eventKind;        // SERVED で提供した鮨（enum SushiKind）
    u8 eventSlots;       // PICK_SHARI・PICK_NETA で使った調理枠のビット
    // Phase 5A。Phase 4 までの項目の位置を変えないよう、末尾に置く。
    u8 difficulty;       // enum SushiDifficulty
    struct SushiDifficultyParams params;   // Init で難易度の表から写す
};

void SushiLogic_Init(struct SushiGame *game, u32 seed);   // 「ふつう」で始める
void SushiLogic_InitDifficulty(struct SushiGame *game, u32 seed, u32 difficulty);   // 難易度の表の値で始める
// 値を外から渡して始める。difficulty は成績と記録に使う。params は写すので、呼んだ側で捨ててよい
void SushiLogic_InitWithParams(struct SushiGame *game, u32 seed, u32 difficulty, const struct SushiDifficultyParams *params);
void SushiLogic_Step(struct SushiGame *game, u16 heldKeys);
u32 SushiLogic_Random(struct SushiGame *game);
u32 SushiLogic_SecondsLeft(const struct SushiGame *game);
bool32 SushiLogic_CustomerWants(const struct SushiCustomer *customer, u8 kind);
// その日の営業で使える鮨・食材か（Phase 6C）。シャリはいつも使える。範囲外は FALSE
bool32 SushiLogic_KindAvailable(const struct SushiGame *game, u32 kind);
bool32 SushiLogic_IngredientAvailable(const struct SushiGame *game, u32 ingredient);
// その営業での鮨の調理時間（Phase 6D）。レシピの基本調理時間に cookPercent をかけて四捨五入し、
// SUSHI_COOK_FRAMES_MIN〜MAX に収める。cookPercent が 0（未設定）なら 100、範囲外なら MIN〜MAX に寄せる。
u32 SushiLogic_CookFrames(const struct SushiGame *game, u32 kind);
// 種類の集合 mask の中で index 番目（0から）の鮨。数え終わらなければ SUSHI_KIND_NONE
u32 Sushi_NthKind(u32 mask, u32 index);
u32 Sushi_KindCount(u32 mask);
// 営業で使う鮨の集合。範囲外のビットを捨て、空なら SUSHI_KIND_MASK_FALLBACK
u32 Sushi_OrderKinds(u32 mask);

// 調理の操作。SushiLogic_Step が入力に応じて呼ぶ。失敗時は状態を変えず理由を返す。
enum SushiResult SushiLogic_PlaceShari(struct SushiGame *game);
enum SushiResult SushiLogic_AddNeta(struct SushiGame *game, u32 ingredient);
enum SushiResult SushiLogic_ClearCookSlot(struct SushiGame *game, u32 slotId);   // 取り消し・廃棄
enum SushiResult SushiLogic_DiscardPlate(struct SushiGame *game, u32 plateId);
enum SushiResult SushiLogic_DebugConsumePlate(struct SushiGame *game, u32 plateId);
bool32 SushiLogic_PlatesFull(const struct SushiGame *game);

// 提供。visitId は提供先を選んだときの客の番号で、今その席にいる客と違えば何もしない。
enum SushiResult SushiLogic_Serve(struct SushiGame *game, u32 plateId, u32 seatId, u32 visitId);
u32 SushiLogic_OrderPrice(const struct SushiGame *game, const struct SushiCustomer *customer);   // 営業の値の売値の表で数える（Phase 6E）
u32 SushiLogic_KindPrice(const struct SushiGame *game, u32 kind);   // 営業の値の売値の表での1貫の売値（Phase 6E）
bool32 SushiLogic_LastOrderPassed(const struct SushiGame *game); // ラストオーダーを過ぎて、新しい客を入れない
u32 SushiLogic_TotalSales(const struct SushiStats *stats);   // 最終売上 = 基本売上 + 2種のボーナス
bool32 SushiLogic_CanClose(const struct SushiGame *game);   // 閉店画面で A を受け付けるか

#endif // GUARD_SUSHI_LOGIC_H
