#ifndef GUARD_SUSHI_VOICE_H
#define GUARD_SUSHI_VOICE_H

// どの肉声を、いつ鳴らすかを決める。実際の再生は sushi_sound.c が行う。
// ・同時に鳴らすのは1本。提供の声は、前の声が鳴っている間と、前の声から一定時間は見送る
// ・見送った声は後から鳴らさない
// ・乱数はここだけの系列を使い、客の注文には影響しない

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
#define SUSHI_VOICE_NONE  (-1)

enum SushiVoiceMode
{
    SUSHI_VOICE_MODE_NORMAL,       // 開閉店と提供
    SUSHI_VOICE_MODE_QUIET,        // 開閉店だけ
    SUSHI_VOICE_MODE_OFF,
    SUSHI_VOICE_MODE_COUNT,
};

struct SushiVoiceDirector
{
    u32 rng;
    u16 cooldown;        // 次の提供の声を鳴らせるまでのフレーム数
    u16 requested;       // 提供の声を鳴らしたい場面の数（1営業分）
    u16 started;         // 実際に鳴らした声の数（開閉店を含む）
    u16 skipped;         // 見送った提供の声の数
};

void SushiVoice_Init(struct SushiVoiceDirector *director, u32 seed);
// 次の3つは、鳴らす声（enum SushiVoice）か SUSHI_VOICE_NONE を返す。
s32 SushiVoice_Open(struct SushiVoiceDirector *director, u32 mode);
s32 SushiVoice_Step(struct SushiVoiceDirector *director, const struct SushiGame *game, u32 mode, bool32 playing);
s32 SushiVoice_Close(struct SushiVoiceDirector *director, const struct SushiGame *game, u32 mode);

#endif // GUARD_SUSHI_VOICE_H
