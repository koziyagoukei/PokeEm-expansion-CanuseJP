#include "sushi/sushi_voice.h"

static const u8 sServeVoices[SUSHI_KIND_COUNT] =
{
    [SUSHI_KIND_MAGURO] = SUSHI_VOICE_MAGURO,
    [SUSHI_KIND_SALMON] = SUSHI_VOICE_SALMON,
    [SUSHI_KIND_IKA]    = SUSHI_VOICE_IKA,
    [SUSHI_KIND_TAMAGO] = SUSHI_VOICE_TAMAGO,
    [SUSHI_KIND_MENEGI] = SUSHI_VOICE_MENEGI,
};

static s32 Start(struct SushiVoiceDirector *director, s32 voice)
{
    director->cooldown = SUSHI_VOICE_INTERVAL_FRAMES;
    director->started++;
    return voice;
}

void SushiVoice_Init(struct SushiVoiceDirector *director, u32 seed)
{
    // 注文と同じシードから作るが、別の系列にする。
    director->rng = seed ^ 0x50534853;
    if (director->rng == 0)
        director->rng = 0x5A5A1234;
    director->cooldown = 0;
    director->requested = 0;
    director->started = 0;
    director->skipped = 0;
}

s32 SushiVoice_Open(struct SushiVoiceDirector *director, u32 mode)
{
    u32 i;

    if (mode >= SUSHI_VOICE_MODE_OFF)
        return SUSHI_VOICE_NONE;
    for (i = 0; i < 4; i++) // 似たシードでも偏らないよう、少し回してから使う
    {
        director->rng ^= director->rng << 13;
        director->rng ^= director->rng >> 17;
        director->rng ^= director->rng << 5;
    }
    return Start(director, (director->rng >> 8) % 100 < SUSHI_VOICE_RARE_PERCENT ? SUSHI_VOICE_RICE : SUSHI_VOICE_IRASSHAI);
}

// SushiLogic_Step のあと、毎フレーム1回呼ぶ。
s32 SushiVoice_Step(struct SushiVoiceDirector *director, const struct SushiGame *game, u32 mode, bool32 playing)
{
    if (director->cooldown > 0)
        director->cooldown--;
    if (!(game->events & SUSHI_EV_SERVED) || mode != SUSHI_VOICE_MODE_NORMAL)
        return SUSHI_VOICE_NONE;
    director->requested++;
    if (director->cooldown > 0 || playing)
    {
        director->skipped++;
        return SUSHI_VOICE_NONE;
    }
    return Start(director, sServeVoices[game->eventKind]);
}

// 成績画面へ移るときに1回呼ぶ。提供の声が鳴っていても、間隔の途中でも鳴らす。
s32 SushiVoice_Close(struct SushiVoiceDirector *director, const struct SushiGame *game, u32 mode)
{
    if (mode >= SUSHI_VOICE_MODE_OFF || game->exitReason != SUSHI_EXIT_FINISHED)
        return SUSHI_VOICE_NONE;
    return Start(director, SUSHI_VOICE_OKANJOU);
}
