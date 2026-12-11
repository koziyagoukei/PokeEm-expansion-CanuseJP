#include "sushi/sushi_session.h"

void SushiRecord_Init(struct SushiRecord *record)
{
    record->bestSales = 0;
}

bool32 SushiRecord_Submit(struct SushiRecord *record, const struct SushiReport *result)
{
    // 正常に閉店した営業だけが対象。同額は更新としない。
    if (!result->finished || result->totalSales <= record->bestSales)
        return FALSE;
    record->bestSales = result->totalSales;
    return TRUE;
}

void SushiSession_Init(struct SushiSession *session)
{
    SushiRecord_Init(&session->record);
    session->voiceMode = SUSHI_VOICE_MODE_NORMAL;
    session->round = 0;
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
