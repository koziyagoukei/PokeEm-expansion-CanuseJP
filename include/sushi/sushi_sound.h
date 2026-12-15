#ifndef GUARD_SUSHI_SOUND_H
#define GUARD_SUSHI_SOUND_H

#include "sushi/sushi_voice.h"

void SushiSound_Begin(void);   // 戦闘BGMの設定を使い、入店ごとに一度だけ再生する
void SushiSound_End(void);     // 肉声と店のBGMを止め、通常のフィールド復帰処理にBGMを任せる
void SushiSound_PlayVoice(s32 voice);   // SUSHI_VOICE_NONE なら何もしない
bool32 SushiSound_IsVoicePlaying(void);
void SushiSound_HandleEvents(const struct SushiGame *game);   // 効果音だけ。肉声は sushi_voice.c が決める
void SushiSound_Stop(void);    // 肉声を止める

#endif // GUARD_SUSHI_SOUND_H
