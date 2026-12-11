#include "global.h"
#include "sound.h"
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

static const u8 sNetaVoices[SUSHI_ING_COUNT] =
{
    [SUSHI_ING_SHARI]  = SUSHI_VOICE_RICE,
    [SUSHI_ING_MAGURO] = SUSHI_VOICE_MAGURO,
    [SUSHI_ING_SALMON] = SUSHI_VOICE_SALMON,
    [SUSHI_ING_IKA]    = SUSHI_VOICE_IKA,
    [SUSHI_ING_TAMAGO] = SUSHI_VOICE_TAMAGO,
    [SUSHI_ING_MENEGI] = SUSHI_VOICE_MENEGI,
};

static EWRAM_DATA struct MusicPlayerInfo *sVoicePlayer = NULL;
static EWRAM_DATA u8 sVoicePlaying = 0;      // sVoicePlayer で最後に鳴らした声
static EWRAM_DATA bool8 sBgmLowered = FALSE;
static EWRAM_DATA u8 sSavedBgmVolume = 0;    // トラックの volX（64 = 通常）

void SushiSound_Begin(void)
{
    if (sBgmLowered)
        return;
    // 曲そのもの・オプションには触れず、再生中のトラックの倍率だけを変える。元の倍率は終了時に戻す。
    sSavedBgmVolume = gMPlayInfo_BGM.tracks[0].volX;
    sBgmLowered = TRUE;
    m4aMPlayVolumeControl(&gMPlayInfo_BGM, TRACKS_ALL, sSavedBgmVolume * 4 * SUSHI_BGM_VOLUME / 256);
}

void SushiSound_End(void)
{
    SushiSound_Stop();
    if (!sBgmLowered)
        return;
    m4aMPlayVolumeControl(&gMPlayInfo_BGM, TRACKS_ALL, sSavedBgmVolume * 4);
    sBgmLowered = FALSE;
}

void SushiSound_PlayVoice(enum SushiVoice voice)
{
    if (voice >= SUSHI_VOICE_COUNT)
        return;
    // 同時に鳴るのは1声まで。前の声は止めて、連打しても重ならないようにする。
    SushiSound_Stop();
    SetPokemonCryVolume(120);
    SetPokemonCryPanpot(0);
    SetPokemonCryPitch(15360); // key 60 = 収録時の高さ
    SetPokemonCryLength(255);
    SetPokemonCryProgress(0);
    SetPokemonCryRelease(0);
    SetPokemonCryChorus(0);
    SetPokemonCryPriority(CRY_PRIORITY_NORMAL);
    sVoicePlayer = SetPokemonCryTone((struct ToneData *)&sVoiceTones[voice]);
    sVoicePlaying = voice;
}

void SushiSound_Stop(void)
{
    if (sVoicePlayer != NULL)
    {
        m4aMPlayStop(sVoicePlayer);
        sVoicePlayer = NULL;
    }
}

// 会計の声は、その間の調理の声より優先する。調理の声は鳴らさないだけで、操作は待たせない。
static bool32 IsCheckoutVoicePlaying(void)
{
    return sVoicePlayer != NULL && sVoicePlaying == SUSHI_VOICE_OKANJOU && IsPokemonCryPlaying(sVoicePlayer);
}

void SushiSound_HandleEvents(const struct SushiGame *game)
{
    u32 ev = game->events;

    if (ev == 0)
        return;

    // 肉声: 会計が済んだときと、シャリ・ネタを実際に置けたときだけ。拒否された操作ではイベント自体が立たない。
    if (ev & SUSHI_EV_ORDER_COMPLETE)
        SushiSound_PlayVoice(SUSHI_VOICE_OKANJOU);
    else if ((ev & (SUSHI_EV_PICK_SHARI | SUSHI_EV_PICK_NETA)) && !IsCheckoutVoicePlaying())
        SushiSound_PlayVoice(sNetaVoices[game->eventArg]);

    // 効果音: 肉声とは別の再生経路なので重ねてよい。1フレームに1つだけ選ぶ（操作の結果を優先する）。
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
    else if (ev & SUSHI_EV_COOK_DONE)
        PlaySE(SE_PIN);
    else if (ev & (SUSHI_EV_DEBUG_CONSUMED | SUSHI_EV_PLATE_PICKED | SUSHI_EV_FOCUS_CHANGED | SUSHI_EV_CANCEL))
        PlaySE(SE_SELECT);
    else if (ev & SUSHI_EV_ARRIVED)
        PlaySE(SE_DOOR);
}
