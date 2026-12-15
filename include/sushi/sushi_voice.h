#ifndef GUARD_SUSHI_VOICE_H
#define GUARD_SUSHI_VOICE_H

// どの肉声を、いつ鳴らすかを決める。実際の再生は sushi_sound.c が行う。
// ・同時に鳴らすのは1本。提供の声は、前の声が鳴っている間と、前の声から一定時間は見送る
// ・どの場面で鳴らすか、間隔を何フレームにするかは、設定ごとの表（sushi_voice.c の sVoiceModeRules）で決める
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

// 番号は Phase 4 と同じ。「にぎやか」は Phase 5B で末尾に足した。
// 休憩中の左右で、ふつう → ひかえめ → なし → にぎやか → ふつう の順に回る（右）。
enum SushiVoiceMode
{
    SUSHI_VOICE_MODE_NORMAL,       // 開閉店と提供。提供の声は120フレームあける（Phase 4 と同じ）
    SUSHI_VOICE_MODE_QUIET,        // 開閉店だけ
    SUSHI_VOICE_MODE_OFF,
    SUSHI_VOICE_MODE_LIVELY,       // にぎやか: 開閉店と提供。提供の声は60フレームあける
    SUSHI_VOICE_MODE_COUNT,
};

// 設定ごとの鳴らし方
struct SushiVoiceModeRule
{
    bool8 openClose;     // 開店の声と「お勘定」
    bool8 serve;         // 正しい提供の声
    u16 interval;        // 声が始まってから、次の提供の声を鳴らせるまでのフレーム数
};
const struct SushiVoiceModeRule *SushiVoice_ModeRule(u32 mode);   // 範囲外は「なし」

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
