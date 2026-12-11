#include "sushi/sushi_logic.h"

// 難易度の表（Phase 5A）。ゲームロジックは難易度ごとに分岐せず、この表の値だけを使う。
// 中級は Phase 4 公開版（3adf5d71）の sushi_config.h の値そのもの。初級・上級は暫定値。
// 営業時間は3つとも同じ90秒（5377フレーム）。指示書の暫定案の5375フレームとの違いは phase5a_report.md を参照。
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
    },
    [SUSHI_DIFFICULTY_HARD] =
    {
        .businessFrames = SUSHI_BUSINESS_FRAMES,
        .firstArrivalFrames = SUSHI_FIRST_ARRIVAL_FRAMES,
        .arrivalMinFrames = 120,
        .arrivalMaxFrames = 180,
        .patienceFrames = 720,
        .orderMin = 2,
        .orderMax = 3,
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
