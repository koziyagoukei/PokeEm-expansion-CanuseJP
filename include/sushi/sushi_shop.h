#ifndef GUARD_SUSHI_SHOP_H
#define GUARD_SUSHI_SHOP_H

// 店舗経営のデータ（Phase 6A）。描画・音・GBAのハードウェアと、本編の所持金・セーブデータには触れない。
// 営業のロジック（sushi_logic.c）は経営のことを知らない。経営は営業の結果（struct SushiReport）を受け取るだけで、
// 営業の値は SushiShop_MakeParams で作って SushiLogic_InitWithParams に渡す。
//
// この構造体は RAM 上の形で、そのままセーブの形式にはしない（並びの詰め物や、u32 の並び順に頼らないため）。
// 永続保存（Phase 6F）では、項目を1つずつ決まった順とバイト数で書き出す別の形式を作る。調査は phase6_design.md。

#include "sushi/sushi_result.h"

#define SUSHI_SHOP_DATA_VERSION     1

// 上限。どれもこの値で止まり、回り込まない。
#define SUSHI_SHOP_FUNDS_MAX        999999      // 店の資金（円）。本編の所持金の上限と同じ桁数
#define SUSHI_SHOP_TOTAL_SALES_MAX  999999999   // 累計売上（円）。資金とは別に、上限で止まるまで数える
#define SUSHI_SHOP_DAYS_MAX         9999        // 正常に終えた営業の日数

// 設備（Phase 6D、値段は 6E で正式採用）。段階は 0〜SUSHI_EQUIP_LEVEL_MAX で、画面では Lv.1〜Lv.3 と出す。効果と値段は gSushiEquipTable。
enum SushiEquipment
{
    SUSHI_EQUIP_COUNTER,   // 調理台: 調理時間の倍率
    SUSHI_EQUIP_SEATING,   // 客席: 客の待ち時間の倍率
    SUSHI_EQUIP_COUNT,
};

#define SUSHI_EQUIP_LEVEL_MAX 2   // 0 が初期（Lv.1）
#define SUSHI_EQUIP_LEVELS    (SUSHI_EQUIP_LEVEL_MAX + 1)

// 設備の段階ごとの値（Phase 6D、暫定値）。price はその段階へ上げる値段（初期の段階は0）。
// percent は、調理台なら調理時間の倍率、客席なら待ち時間の倍率（どちらも %）。値を変えるときは、この表だけを直す。
struct SushiEquipLevelInfo
{
    u16 price;
    u8 percent;
};
extern const struct SushiEquipLevelInfo gSushiEquipTable[SUSHI_EQUIP_COUNT][SUSHI_EQUIP_LEVELS];

// 店の段階（Phase 6D）。解放したレシピの数から決め、別には持たない（数と段階が食い違わない）。
// 2種類で Lv.1、3種類で Lv.2、4種類で Lv.3、5種類で Lv.4。来店の間隔（下限と上限の両方）に、段階ごとの倍率をかける。
#define SUSHI_SHOP_STAGE_MIN 1
#define SUSHI_SHOP_STAGE_MAX 4

// ---- 経営の釣り合いの設定（Phase 6E） ----
// 売値・材料の解放の値段・解放の順・来店の間隔の倍率を、表の番号で切り替える。
// 店ごとに持ち（struct SushiShop の balance）、新しい店は SUSHI_SHOP_BALANCE_DEFAULT の組み合わせで始める。
// 正式採用（2026-12-15）は SUSHI_SHOP_BALANCE_6E。SUSHI_SHOP_BALANCE_6D は比較のために残した 6D の値（設備の値段だけは共通の表で、採用値）。
enum SushiUnlockPrices
{
    SUSHI_UNLOCK_PRICES_6D,   // サーモン2,000円・いか3,000円・めねぎ4,500円（6C〜6D）
    SUSHI_UNLOCK_PRICES_6E,   // いか6,000円・サーモン12,000円・めねぎ18,000円（6E の正式採用。比較案 4,000・8,000・12,000 の 1.5 倍）
    SUSHI_UNLOCK_PRICES_COUNT,
};
enum SushiUnlockOrder
{
    SUSHI_UNLOCK_ORDER_FREE,    // どの材料からでも買える（6C〜6D）
    SUSHI_UNLOCK_ORDER_FIXED,   // いか → サーモン → めねぎ の順にしか買えない（gSushiUnlockOrder）
    SUSHI_UNLOCK_ORDER_COUNT,
};
enum SushiArrivalCurve
{
    SUSHI_ARRIVAL_A,   // 現行（6D）: 100%・95%・90%・85%
    SUSHI_ARRIVAL_B,   // 緩やか: 100%・97%・94%・90%
    SUSHI_ARRIVAL_C,   // 補正なし: すべて 100%
    SUSHI_ARRIVAL_COUNT,
};
struct SushiShopBalance
{
    u8 salePrices;     // enum SushiPriceTable（sushi_logic.h）
    u8 unlockPrices;   // enum SushiUnlockPrices
    u8 unlockOrder;    // enum SushiUnlockOrder
    u8 arrival;        // enum SushiArrivalCurve
};
enum SushiShopBalancePreset
{
    SUSHI_SHOP_BALANCE_6D,     // Phase 6D の標準（比較の基準）
    SUSHI_SHOP_BALANCE_6E,     // Phase 6E の正式採用（新しい店の標準）
    SUSHI_SHOP_BALANCE_COUNT,
};
#ifndef SUSHI_SHOP_BALANCE_DEFAULT
#define SUSHI_SHOP_BALANCE_DEFAULT SUSHI_SHOP_BALANCE_6E   // 比較のときは -DSUSHI_SHOP_BALANCE_DEFAULT=0 で 6D の値にできる
#endif
extern const struct SushiShopBalance gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_COUNT];
extern const u16 gSushiRecipePriceTables[SUSHI_UNLOCK_PRICES_COUNT][SUSHI_KIND_COUNT];   // 0 は売っていない
extern const u8 gSushiShopArrivalTables[SUSHI_ARRIVAL_COUNT][SUSHI_SHOP_STAGE_MAX + 1];  // 段階0は使わない
#define SUSHI_UNLOCK_ORDER_LENGTH 3
extern const u8 gSushiUnlockOrder[SUSHI_UNLOCK_ORDER_LENGTH];   // 決まった順のときの買う順

// 前回の正式な営業の成績。正常に閉店し、店に反映できた営業だけを残す。
// Phase 6B: 成績画面でそのまま見直せるよう、営業の集計（struct SushiStats）を丸ごと持つ。
struct SushiShopDayResult
{
    struct SushiStats stats;   // 基本売上、コンボボーナス、はやさボーナスと、来店・会計・ミスなどの数
    u32 totalSales;      // 最終売上（基本売上＋コンボボーナス＋はやさボーナス）
    u32 fundsAdded;      // 資金に実際に入った額。資金の上限で入りきらなかった分はここに入らない
    u32 fundsAfter;      // 反映したあとの資金
    u16 day;             // 何日目の営業だったか（1から）
    u8 rank;             // enum SushiRank
    u8 difficulty;       // enum SushiDifficulty
    u8 achievement;      // 注文達成率（%）
    bool8 valid;         // FALSE: まだ記録が無い
};

struct SushiShop
{
    u16 version;                              // SUSHI_SHOP_DATA_VERSION
    bool8 initialized;                        // FALSE: まだ店を始めていない（EWRAM は起動時に0になる）
    u32 funds;                                // 0〜SUSHI_SHOP_FUNDS_MAX
    u32 totalSales;                           // 0〜SUSHI_SHOP_TOTAL_SALES_MAX
    u16 daysCompleted;                        // 0〜SUSHI_SHOP_DAYS_MAX
    u8 recipeUnlocked[SUSHI_KIND_COUNT];      // 鮨の種類ごとに TRUE/FALSE。SUSHI_KIND_NONE は使わない
    u8 equipLevel[SUSHI_EQUIP_COUNT];         // 0〜SUSHI_EQUIP_LEVEL_MAX
    struct SushiShopBalance balance;          // 経営の釣り合いの設定（Phase 6E）。範囲外の項目は新しい店の設定の値として読む
    u32 lastTicket;                           // 最後に出した営業の番号
    u32 openTicket;                           // 始めて、まだ反映していない営業の番号。0 は無し
    struct SushiShopDayResult lastDay;
};

// 営業の結果を反映したか。APPLIED 以外は、店のデータを何も変えていない。
enum SushiShopApply
{
    SUSHI_SHOP_APPLIED,
    SUSHI_SHOP_REJECT_INVALID,        // 引数が無い、店を始めていない、結果の中身が合わない
    SUSHI_SHOP_REJECT_MODE,           // スコアアタックの結果
    SUSHI_SHOP_REJECT_NOT_FINISHED,   // 途中で店じまいした営業
    SUSHI_SHOP_REJECT_TICKET,         // 始めていない営業か、もう反映した営業（二重の反映）
};

// ---- 初期化 ----
void SushiShop_Init(struct SushiShop *shop);      // 新しい店にする（資金0円、0日、まぐろとたまご、設備は初期）
bool32 SushiShop_Prepare(struct SushiShop *shop); // まだ始めていなければ初期化する。初期化したら TRUE。始めた店は変えない
bool32 SushiShop_IsReady(const struct SushiShop *shop);
u32 SushiShop_CurrentDay(const struct SushiShop *shop);   // 次に営業する日（画面の「Nにちめ」）。1から

// ---- 資金 ----
u32 SushiShop_Funds(const struct SushiShop *shop);
u32 SushiShop_AddFunds(struct SushiShop *shop, u32 amount);       // 入った額を返す（上限で止まる）。不正なら0で何も変えない
bool32 SushiShop_CanPay(const struct SushiShop *shop, u32 amount);
bool32 SushiShop_Pay(struct SushiShop *shop, u32 amount);         // 払えなければ FALSE で何も変えない

// ---- レシピと設備 ----
// 解放済みかどうか。初期のレシピ（まぐろ、たまご）は、データが壊れていても常に解放済みとして扱う（失わないように）。
// 購入したレシピは recipeUnlocked が TRUE（1）のときだけ解放済み。それ以外の値は壊れたものとして未解放に扱う（全部を解放にはしない）。
bool32 SushiShop_IsRecipeUnlocked(const struct SushiShop *shop, u32 kind);
bool32 SushiShop_UnlockRecipe(struct SushiShop *shop, u32 kind);  // 支払わずに解放する（試験用）。新しく解放したら TRUE
u32 SushiShop_RecipeMask(const struct SushiShop *shop);           // 解放済みの鮨の集合（SUSHI_KIND_BIT）。始めていない店は0
bool32 SushiShop_IsInitialRecipe(u32 kind);

// ---- 材料の購入（Phase 6C） ----
// 解放の値段は gSushiRecipePriceTables（Phase 6E で表を2つにした）。値段だけを変えるときは、この表だけを直す。

enum SushiShopBuy
{
    SUSHI_SHOP_BUY_OK,          // 買える（SushiShop_BuyRecipe では、買った）
    SUSHI_SHOP_BUY_INVALID,     // 店を始めていない、範囲外の鮨、売っていない鮨
    SUSHI_SHOP_BUY_OWNED,       // もう使える（初期のレシピ、買ったレシピ）
    SUSHI_SHOP_BUY_NO_FUNDS,    // 資金が足りない
    SUSHI_SHOP_BUY_LOCKED,      // 決まった順のとき、前の材料をまだ買っていない（Phase 6E）
};

// 店の設定（Phase 6E）。範囲外の項目は、新しい店の設定（SUSHI_SHOP_BALANCE_DEFAULT）の値に直して返す。始めていない店は新しい店の設定
void SushiShop_GetBalance(const struct SushiShop *shop, struct SushiShopBalance *out);
// 設定を変える（試験と比較の道具用。画面からは変えない）。範囲外の項目があれば FALSE で何も変えない
bool32 SushiShop_SetBalance(struct SushiShop *shop, const struct SushiShopBalance *balance);
bool32 SushiShop_ValidBalance(const struct SushiShopBalance *balance);
u32 SushiShop_SalePrice(const struct SushiShop *shop, u32 kind);         // 経営での1貫の売値（設定の売値の表）
u32 SushiShop_RecipePrice(const struct SushiShop *shop, u32 kind);       // 解放の値段。売っていなければ0
// 決まった順のときに先に買う材料（SUSHI_KIND_NONE なら無し）。自由な順、初期のレシピ、範囲外は NONE
u32 SushiShop_RequiredRecipe(const struct SushiShop *shop, u32 kind);
u32 SushiShop_StageArrivalPercent(const struct SushiShop *shop);         // 今の段階の来店の間隔の倍率。始めていない店は0
enum SushiShopBuy SushiShop_CheckBuy(const struct SushiShop *shop, u32 kind);   // 確かめるだけで何も変えない
// 確かめてから、資金を減らしてレシピを解放する。OK 以外は資金も解放も変えない。累計売上は変えない。
enum SushiShopBuy SushiShop_BuyRecipe(struct SushiShop *shop, u32 kind);
// 設備の段階（0〜MAX）。始めていない店、範囲外の設備は0。壊れた値（MAX より大きい）は、強化済みにはせず0（初期）として扱う。
u32 SushiShop_EquipmentLevel(const struct SushiShop *shop, u32 equipment);

// ---- 設備の強化（Phase 6D） ----
// 結果は材料の購入と同じ形。OWNED は「もう最大の段階」。INVALID は、店を始めていない、範囲外の設備、段階の値が壊れている。
u32 SushiShop_UpgradePrice(const struct SushiShop *shop, u32 equipment);   // 次の段階の値段。上げられなければ0
enum SushiShopBuy SushiShop_CheckUpgrade(const struct SushiShop *shop, u32 equipment);
// 確かめてから、資金を減らして段階を1つ上げる。OK 以外は資金も段階も変えない。累計売上は変えない。
enum SushiShopBuy SushiShop_Upgrade(struct SushiShop *shop, u32 equipment);
u32 SushiShop_EquipPercent(u32 equipment, u32 level);   // 段階の効果（%）。範囲外は0
u32 SushiShop_RecipeCount(const struct SushiShop *shop); // 解放済みのレシピの数（2〜5）。始めていない店は0
u32 SushiShop_Stage(const struct SushiShop *shop);       // 店の段階（1〜4）。始めていない店は0

// ---- 営業 ----
// 経営の形で営業を始めるときに1回呼び、返った番号を営業の終わりまで持つ。0 は失敗。
u32 SushiShop_BeginDay(struct SushiShop *shop);
// 途中で店じまいしたときに呼ぶ。番号を無効にする（呼ばなくても、次の BeginDay で無効になる）。
void SushiShop_CancelDay(struct SushiShop *shop, u32 ticket);
// 営業の結果を店に反映する。同じ番号では1回しか反映しない。
enum SushiShopApply SushiShop_ApplyReport(struct SushiShop *shop, const struct SushiReport *report, u32 ticket);

// 前回の営業の成績を、成績画面で見られる形（struct SushiReport）にする（Phase 6B）。記録が無ければ FALSE で、out は変えない。
// 読むだけで、店のデータは何も変えない。
bool32 SushiShop_LastReport(const struct SushiShop *shop, struct SushiReport *out);

// 営業の値を作る。難易度の表の値に、店の状態を合わせる。
//   orderKinds          解放済みのレシピ（6C）
//   arrivalMin/MaxFrames 店の段階の倍率（6D。6E から設定の表で切り替え）
//   priceTable          設定の売値の表（6E）
//   patienceFrames      客席の段階の倍率（6D）
//   cookPercent         調理台の段階の倍率（6D）。調理時間そのものはレシピごとにロジックが計算する
// ほか（営業時間、最初の来店、ラストオーダー、注文数）は難易度の表の値そのもの。倍率はどれも Sushi_ScalePercent（四捨五入）。
// 店を始めていないとき、作った値が Sushi_ValidParams を満たさないときは FALSE（その日は営業しない）。
bool32 SushiShop_MakeParams(const struct SushiShop *shop, u32 difficulty, struct SushiDifficultyParams *params);

#endif // GUARD_SUSHI_SHOP_H
