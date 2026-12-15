#include "sushi/sushi_session.h"

void SushiRecord_Init(struct SushiRecord *record)
{
    u32 i;

    for (i = 0; i < SUSHI_DIFFICULTY_COUNT; i++)
        record->bestSales[i] = 0;
    record->lastDifficulty = SUSHI_DIFFICULTY_DEFAULT;
    record->initialized = TRUE;
    record->helpSeen = FALSE;
}

void SushiRecord_Prepare(struct SushiRecord *record)
{
    if (!record->initialized)
        SushiRecord_Init(record);
    record->lastDifficulty = Sushi_ValidDifficulty(record->lastDifficulty);
}

bool32 SushiRecord_Submit(struct SushiRecord *record, const struct SushiReport *result)
{
    u32 difficulty = result->difficulty;

    // 正常に閉店したスコアアタックの営業だけが対象（経営の営業は入れない、Phase 6A）。同額は更新としない。難易度の記録は互いに影響しない。
    if (!result->finished || result->mode != SUSHI_MODE_SCORE_ATTACK || difficulty >= SUSHI_DIFFICULTY_COUNT || result->totalSales <= record->bestSales[difficulty])
        return FALSE;
    record->bestSales[difficulty] = result->totalSales;
    return TRUE;
}

u32 SushiRecord_Best(const struct SushiRecord *record, u32 difficulty)
{
    return record->bestSales[Sushi_ValidDifficulty(difficulty)];
}

bool32 SushiRecord_ShouldShowHelp(const struct SushiRecord *record)
{
    return !record->helpSeen;
}

void SushiRecord_MarkHelpSeen(struct SushiRecord *record)
{
    record->helpSeen = TRUE;
}

void SushiSession_Init(struct SushiSession *session)
{
    session->voiceMode = SUSHI_VOICE_MODE_NORMAL;
    session->difficulty = SUSHI_DIFFICULTY_DEFAULT;
    session->round = 0;
    session->mode = SUSHI_MODE_SCORE_ATTACK;
}

void SushiSession_SetDifficulty(struct SushiSession *session, struct SushiRecord *record, u32 difficulty)
{
    session->difficulty = Sushi_ValidDifficulty(difficulty);
    record->lastDifficulty = session->difficulty;
}

u32 SushiSession_NextSeed(struct SushiSession *session, u32 entropy)
{
    u32 round = session->round;
    u32 seed = SUSHI_FIXED_SEED != 0 ? SUSHI_FIXED_SEED : entropy;

    if (session->round < 0xFFFF)
        session->round++;
    // 同じ元の値でも、営業ごとに違うシードにする。元の値が固定なら、並びも毎回同じになる。
    return seed + round * 0x9E3779B9;
}

void SushiSession_ChangeVoiceMode(struct SushiSession *session, s32 delta)
{
    session->voiceMode = (session->voiceMode + SUSHI_VOICE_MODE_COUNT + delta) % SUSHI_VOICE_MODE_COUNT;
}
