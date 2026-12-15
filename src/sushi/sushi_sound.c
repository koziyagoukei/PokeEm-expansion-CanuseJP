#include "global.h"
#include "sound.h"
#include "frontier_music.h"
#include "m4a.h"
#include "gba/m4a_internal.h"
#include "constants/songs.h"
#include "sushi/sushi_sound.h"

// 効果音と肉声。肉声はポケモンの鳴き声と同じ再生経路（SetPokemonCryTone）を使い、
// 既存の曲テーブルやボイスグループには手を入れない。
// 素材: マスター様ご本人の収録音声（13379Hz・8bit・モノラルに変換）。

static const u32 sVoice_Irasshai[] = INCBIN_U32("sound/direct_sound_samples/sushi/voice_irasshai.bin");
static const u32 sVoice_Rice[]     = INCBIN_U32("sound/direct_sound_samples/sushi/voice_rice_is_beautiful.bin");
static const u32 sVoice_Maguro[]   = INCBIN_U32("sound/direct_sound_samples/sushi/voice_maguro.bin");
static const u32 sVoice_Salmon[]   = INCBIN_U32("sound/direct_sound_samples/sushi/voice_salmon.bin");
static const u32 sVoice_Ika[]      = INCBIN_U32("sound/direct_sound_samples/sushi/voice_ika.bin");
static const u32 sVoice_Tamago[]   = INCBIN_U32("sound/direct_sound_samples/sushi/voice_tamago.bin");
static const u32 sVoice_Menegi[]   = INCBIN_U32("sound/direct_sound_samples/sushi/voice_menegi.bin");
static const u32 sVoice_Okanjou[]  = INCBIN_U32("sound/direct_sound_samples/sushi/voice_okanjou.bin");

#define VOICE_TONE(sample) { .type = 0, .key = 60, .length = 0, .pan_sweep = 0, .wav = (struct WaveData *)(sample), .attack = 0xFF, .decay = 0, .sustain = 0xFF, .release = 0 }

static const struct ToneData sVoiceTones[SUSHI_VOICE_COUNT] =
{
    [SUSHI_VOICE_IRASSHAI] = VOICE_TONE(sVoice_Irasshai),
    [SUSHI_VOICE_RICE]     = VOICE_TONE(sVoice_Rice),
    [SUSHI_VOICE_MAGURO]   = VOICE_TONE(sVoice_Maguro),
    [SUSHI_VOICE_SALMON]   = VOICE_TONE(sVoice_Salmon),
    [SUSHI_VOICE_IKA]      = VOICE_TONE(sVoice_Ika),
    [SUSHI_VOICE_TAMAGO]   = VOICE_TONE(sVoice_Tamago),
    [SUSHI_VOICE_MENEGI]   = VOICE_TONE(sVoice_Menegi),
    [SUSHI_VOICE_OKANJOU]  = VOICE_TONE(sVoice_Okanjou),
};

static EWRAM_DATA struct MusicPlayerInfo *sVoicePlayer = NULL;
static EWRAM_DATA bool8 sSushiBgmActive = FALSE;

void SushiSound_Begin(void)
{
    if (sSushiBgmActive)
        return;
    // Make one selection per visit. Screen changes must not restart the song or reroll it.
    sSushiBgmActive = TRUE;
    ResetMapMusic();
    m4aMPlayStop(&gMPlayInfo_BGM);
    PlayBGM(FrontierMusic_ChooseSavedBGM(MUS_VS_TRAINER));
    m4aMPlayImmInit(&gMPlayInfo_BGM);
    m4aMPlayVolumeControl(&gMPlayInfo_BGM, TRACKS_ALL, SUSHI_BGM_VOLUME);
}

void SushiSound_End(void)
{
    SushiSound_Stop();
    if (!sSushiBgmActive)
        return;
    m4aMPlayStop(&gMPlayInfo_BGM);
    // CB2_ReturnToFieldContinueScriptPlayMapMusic resumes the map's normal music.
    ResetMapMusic();
    sSushiBgmActive = FALSE;
}

void SushiSound_PlayVoice(s32 voice)
{
    if (voice < 0 || voice >= SUSHI_VOICE_COUNT)
        return;
    // 同時に鳴るのは1声まで。前の声は止めて、連打しても重ならないようにする。
    SushiSound_Stop();
    SetPokemonCryVolume(SUSHI_VOICE_VOLUME);
    SetPokemonCryPanpot(0);
    SetPokemonCryPitch(15360); // key 60 = 収録時の高さ
    SetPokemonCryLength(255);
    SetPokemonCryProgress(0);
    SetPokemonCryRelease(0);
    SetPokemonCryChorus(0);
    SetPokemonCryPriority(CRY_PRIORITY_NORMAL);
    sVoicePlayer = SetPokemonCryTone((struct ToneData *)&sVoiceTones[voice]);
}

void SushiSound_Stop(void)
{
    if (sVoicePlayer != NULL)
    {
        m4aMPlayStop(sVoicePlayer);
        sVoicePlayer = NULL;
    }
}

bool32 SushiSound_IsVoicePlaying(void)
{
    return sVoicePlayer != NULL && IsPokemonCryPlaying(sVoicePlayer);
}

void SushiSound_HandleEvents(const struct SushiGame *game)
{
    u32 ev = game->events;

    if (ev == 0)
        return;

    // 肉声とは別の再生経路なので重ねてよい。1フレームに1つだけ選ぶ（操作の結果を優先する）。
    if (ev & SUSHI_EV_TIME_UP)
        PlaySE(SE_DING_DONG);           // 営業終了（暫定）
    else if (ev & SUSHI_EV_PAUSED)
        PlaySE(SE_WIN_OPEN);
    else if (ev & SUSHI_EV_RESUMED)
        PlaySE(SE_SELECT);
    else if (ev & SUSHI_EV_ORDER_COMPLETE)
        PlaySE(SE_SHOP);
    else if (ev & SUSHI_EV_SERVED)
        PlaySE(SE_SUCCESS);
    else if (ev & SUSHI_EV_SERVE_WRONG)
        PlaySE(SE_FAILURE);
    else if (ev & SUSHI_EV_INVALID)
        PlaySE(SE_BOO);
    else if (ev & SUSHI_EV_TIMED_OUT)
        PlaySE(SE_CONTEST_CONDITION_LOSE);
    else if (ev & (SUSHI_EV_COOK_CANCELED | SUSHI_EV_DISCARDED))
        PlaySE(SE_FLEE);
    else if (ev & SUSHI_EV_PICK_SHARI)
        PlaySE(SE_CLICK);
    else if (ev & SUSHI_EV_PICK_NETA)
        PlaySE(SE_SWITCH);
    else if (ev & SUSHI_EV_COOK_DONE)
        PlaySE(SE_PIN);
    else if (ev & (SUSHI_EV_DEBUG_CONSUMED | SUSHI_EV_PLATE_PICKED | SUSHI_EV_FOCUS_CHANGED | SUSHI_EV_CANCEL
                 | SUSHI_EV_OPTION_PREV | SUSHI_EV_OPTION_NEXT))
        PlaySE(SE_SELECT);
    else if (ev & SUSHI_EV_ARRIVED)
        PlaySE(SE_DOOR);
}
