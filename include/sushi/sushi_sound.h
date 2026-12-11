#ifndef GUARD_SUSHI_SOUND_H
#define GUARD_SUSHI_SOUND_H

#include "sushi/sushi_voice.h"

void SushiSound_Begin(void);   // BGM をミニゲーム用の音量に下げる
void SushiSound_End(void);     // 肉声を止め、BGM を元の音量に戻す（Begin していなければ BGM には触れない）
void SushiSound_PlayVoice(s32 voice);   // SUSHI_VOICE_NONE なら何もしない
bool32 SushiSound_IsVoicePlaying(void);
void SushiSound_HandleEvents(const struct SushiGame *game);   // 効果音だけ。肉声は sushi_voice.c が決める
void SushiSound_Stop(void);    // 肉声を止める

#endif // GUARD_SUSHI_SOUND_H
