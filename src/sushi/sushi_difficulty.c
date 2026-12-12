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
