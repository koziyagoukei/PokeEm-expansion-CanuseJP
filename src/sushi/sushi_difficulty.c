#include "sushi/sushi_logic.h"

// 難易度の表（Phase 5A、5A-2 で2つにした）。ゲームロジックは難易度ごとに分岐せず、この表の値だけを使う。
// ふつうは Phase 4 公開版（3adf5d71）の sushi_config.h の値そのもの。やさしいは Phase 5A の初級の値。
// 営業時間はどちらも同じ90秒（5377フレーム）。指示書の暫定案の5375フレームとの違いは phase5a_report.md を参照。
// Phase 5A の上級（来店120〜180、待ち720、注文2〜3）は 5A-2 で除いた。値と検証結果は phase5a_report.md に残してある。
// 店の成長による調整は、この表ではなく別の表で持つ（sushi_logic.h の struct SushiDifficultyParams の説明）。
const struct SushiDifficultyParams gSushiDifficulties[SUSHI_DIFFICULTY_COUNT] =
{
    [SUSHI_DIFFICULTY_EASY] =
    {
        .businessFrames = SUSHI_BUSINESS_FRAMES,
        .firstArrivalFrames = SUSHI_FIRST_ARRIVAL_FRAMES,
        .arrivalMinFrames = 300,
        .arrivalMaxFrames = 420,
        .patienceFrames = 1800,
        .orderMin = 1,
        .orderMax = 2,
        .lastOrderFrames = SUSHI_LAST_ORDER_FRAMES,
        .orderKinds = SUSHI_KIND_MASK_ALL,
        .cookPercent = SUSHI_COOK_PERCENT_BASE,
        .priceTable = SUSHI_PRICES_STANDARD,
    },
    [SUSHI_DIFFICULTY_NORMAL] =
    {
        .businessFrames = SUSHI_BUSINESS_FRAMES,
        .firstArrivalFrames = SUSHI_FIRST_ARRIVAL_FRAMES,
        .arrivalMinFrames = SUSHI_ARRIVAL_MIN_FRAMES,
        .arrivalMaxFrames = SUSHI_ARRIVAL_MAX_FRAMES,
        .patienceFrames = SUSHI_PATIENCE_FRAMES,
        .orderMin = SUSHI_ORDER_MIN,
        .orderMax = SUSHI_ORDER_MAX,
        .lastOrderFrames = SUSHI_LAST_ORDER_FRAMES,
        .orderKinds = SUSHI_KIND_MASK_ALL,
        .cookPercent = SUSHI_COOK_PERCENT_BASE,
        .priceTable = SUSHI_PRICES_STANDARD,
    },
};

u32 Sushi_ValidDifficulty(u32 difficulty)
{
    return difficulty < SUSHI_DIFFICULTY_COUNT ? difficulty : SUSHI_DIFFICULTY_DEFAULT;
}

const struct SushiDifficultyParams *Sushi_DifficultyParams(u32 difficulty)
{
    return &gSushiDifficulties[Sushi_ValidDifficulty(difficulty)];
}

// 範囲の確かめ。店の成長などで値を合成したあと、SushiLogic_InitWithParams に渡す前の共通の入口（Phase 6A）。
// 上限はロジックの配列の大きさと、u16 の時間の数え方から決まる。バランスの良し悪しは見ない。
bool32 Sushi_ValidParams(const struct SushiDifficultyParams *params)
{
    if (params == NULL)
        return FALSE;
    return params->businessFrames != 0
        && params->firstArrivalFrames < params->businessFrames
        && params->arrivalMinFrames != 0
        && params->arrivalMinFrames <= params->arrivalMaxFrames
        && params->arrivalMaxFrames <= params->businessFrames      // 来店の間隔が営業時間より長い営業は作らない（Phase 6D）
        && params->patienceFrames != 0
        && params->patienceFrames <= SUSHI_PATIENCE_FRAMES_MAX
        && params->orderMin >= 1
        && params->orderMin <= params->orderMax
        && params->orderMax <= SUSHI_MAX_ORDER
        && params->lastOrderFrames < params->businessFrames
        && params->orderKinds != 0                                // 注文できる鮨が無い営業は始めない
        && (params->orderKinds & ~SUSHI_KIND_MASK_ALL) == 0       // 範囲外の種類（なしのビット0を含む）
        && params->cookPercent >= SUSHI_COOK_PERCENT_MIN         // 調理時間の倍率（Phase 6D）
        && params->cookPercent <= SUSHI_COOK_PERCENT_MAX
        && params->priceTable < SUSHI_PRICE_TABLE_COUNT;          // 売値の表（Phase 6E）
}

u32 Sushi_ScalePercent(u32 value, u32 percent)
{
    u32 result = (value * percent + 50) / 100;

    // 営業の値は u16 なので、入りきらない値は 0xFFFF で止める（回り込んで小さな値にしない。範囲の確かめで断られる）
    return result <= 0xFFFF ? result : 0xFFFF;
}
