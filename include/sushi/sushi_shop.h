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

// 設備（Phase 6D）。段階は 0〜SUSHI_EQUIP_LEVEL_MAX で、画面では Lv.1〜Lv.3 と出す。効果と値段は gSushiEquipTable。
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
// 2種類で Lv.1、3種類で Lv.2、4種類で Lv.3、5種類で Lv.4。arrivalPercent は来店の間隔（下限と上限の両方）にかける倍率。
#define SUSHI_SHOP_STAGE_MIN 1
#define SUSHI_SHOP_STAGE_MAX 4
extern const u8 gSushiShopStageArrival[SUSHI_SHOP_STAGE_MAX + 1];   // 0 は使わない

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
// 解放の値段の表。0 は売っていない（初期のレシピと範囲外）。値段だけを変えるときは、この表だけを直す。
extern const u16 gSushiRecipePrices[SUSHI_KIND_COUNT];

enum SushiShopBuy
{
    SUSHI_SHOP_BUY_OK,          // 買える（SushiShop_BuyRecipe では、買った）
    SUSHI_SHOP_BUY_INVALID,     // 店を始めていない、範囲外の鮨、売っていない鮨
    SUSHI_SHOP_BUY_OWNED,       // もう使える（初期のレシピ、買ったレシピ）
    SUSHI_SHOP_BUY_NO_FUNDS,    // 資金が足りない
};

u32 SushiShop_RecipePrice(u32 kind);                                      // 売っていなければ0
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
//   arrivalMin/MaxFrames 店の段階の倍率（6D）
//   patienceFrames      客席の段階の倍率（6D）
//   cookPercent         調理台の段階の倍率（6D）。調理時間そのものはレシピごとにロジックが計算する
// ほか（営業時間、最初の来店、ラストオーダー、注文数）は難易度の表の値そのもの。倍率はどれも Sushi_ScalePercent（四捨五入）。
// 店を始めていないとき、作った値が Sushi_ValidParams を満たさないときは FALSE（その日は営業しない）。
bool32 SushiShop_MakeParams(const struct SushiShop *shop, u32 difficulty, struct SushiDifficultyParams *params);

#endif // GUARD_SUSHI_SHOP_H
