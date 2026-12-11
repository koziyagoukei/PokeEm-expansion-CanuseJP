#ifndef GUARD_SUSHI_SOUND_H
#define GUARD_SUSHI_SOUND_H

#include "sushi/sushi_logic.h"

enum SushiVoice
{
    SUSHI_VOICE_IRASSHAI,          // へいらっしゃい
    SUSHI_VOICE_RICE,              // ライスイズビューティフル
    SUSHI_VOICE_MAGURO,
    SUSHI_VOICE_SALMON,
    SUSHI_VOICE_IKA,
    SUSHI_VOICE_TAMAGO,
    SUSHI_VOICE_MENEGI,
    SUSHI_VOICE_OKANJOU,           // お勘定
    SUSHI_VOICE_COUNT,
};

void SushiSound_Begin(void);   // BGM をミニゲーム用の音量に下げる
void SushiSound_End(void);     // 肉声を止め、BGM を元の音量に戻す（Begin していなければ BGM には触れない）
void SushiSound_PlayVoice(enum SushiVoice voice);
void SushiSound_HandleEvents(const struct SushiGame *game);
void SushiSound_Stop(void);    // 肉声を止める

#endif // GUARD_SUSHI_SOUND_H
