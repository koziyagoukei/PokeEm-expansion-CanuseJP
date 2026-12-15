// 営業1回分の肉声の判断の並びを 32bit のハッシュにまとめる（Phase 5B）。
// 「ふつう」「ひかえめ」「なし」が Phase 4 公開版（3adf5d71）と1フレームも違わずに判断することを確かめるために使う。
// 声が鳴っている間は SushiVoice_Step に playing=TRUE を渡す。声の長さは実際の音源の長さ（フレーム、切り上げ）。
#ifndef GUARD_SUSHI_VOICE_TRACE_H
#define GUARD_SUSHI_VOICE_TRACE_H

#include "sushi/sushi_voice.h"
#include "sushi_trace.h"

// sound/direct_sound_samples/sushi/*.wav の長さ（13,379Hz のサンプル数 ÷ 13,379 × 60、切り上げ）
static const u16 sSushiVoiceFrames[SUSHI_VOICE_COUNT] =
{
    [SUSHI_VOICE_IRASSHAI] = 53,
    [SUSHI_VOICE_RICE]     = 89,
    [SUSHI_VOICE_MAGURO]   = 38,
    [SUSHI_VOICE_SALMON]   = 36,
    [SUSHI_VOICE_IKA]      = 28,
    [SUSHI_VOICE_TAMAGO]   = 30,
    [SUSHI_VOICE_MENEGI]   = 42,
    [SUSHI_VOICE_OKANJOU]  = 48,
};

struct SushiVoiceTrace
{
    u32 hash;
    u32 started;      // 鳴らした声（開閉店を含む）
    u32 serves;       // 正しい提供
    u32 skipped;      // 見送った提供の声
    u32 minGap;       // 声の開始から次の声の開始までの最短（開店の声の次から数える）
    u32 overlap;      // 前の声が鳴っている間に始めた回数（「お勘定」を除く）
    u32 okanjou;      // 「お勘定」の回数
    u32 playingFrames;
};

static inline void SushiVoiceTrace_Run(struct SushiVoiceTrace *t, struct SushiGame *g, u32 seed, u32 style, u32 mode)
{
    static const u16 kInterval[] = { 4, 12, 12, 6 }, kReaction[] = { 0, 15, 0, 0 };
    static const u8 kRandomKeys[] = { 0, 0, 0, 1, 4, 5, 6, 7, 8, 9 };
    struct SushiVoiceDirector v;
    struct SushiBot bot;
    u32 f = 0, playingLeft = 0, last = 0;
    bool32 any = FALSE;
    s32 voice;
    u16 key = 0;

    memset(t, 0, sizeof(*t));
    t->hash = 2166136261u;
    t->minGap = 0xFFFF;
    SushiVoice_Init(&v, seed);
    SushiBot_Init(&bot, kInterval[style], kReaction[style], 0, seed);
    voice = SushiVoice_Open(&v, mode);
    t->hash = SushiTrace_Mix(t->hash, (u32)voice);
    if (voice != SUSHI_VOICE_NONE)
    {
        playingLeft = sSushiVoiceFrames[voice];
        t->started++;
    }
    while (g->phase == SUSHI_PHASE_PLAYING && f < 100000)
    {
        if (style != 2)
            key = SushiBot_NextKeys(&bot, g);
        else if (f % 12 == 0)
            key = 1 << kRandomKeys[SushiBot_Random(&bot, 10)];
        else if (f % 12 >= 2)
            key = 0;
        f++;
        SushiLogic_Step(g, key);
        t->serves += (g->events & SUSHI_EV_SERVED) != 0;
        voice = SushiVoice_Step(&v, g, mode, playingLeft > 0);
        if (playingLeft > 0)
        {
            playingLeft--;
            t->playingFrames++;
        }
        if (voice != SUSHI_VOICE_NONE)
        {
            t->hash = SushiTrace_Mix(t->hash, f | (u32)voice << 24);
            t->overlap += playingLeft > 0;
            if (any && f - last < t->minGap)
                t->minGap = f - last;
            any = TRUE;
            last = f;
            playingLeft = sSushiVoiceFrames[voice];
            t->started++;
        }
    }
    SushiLogic_Step(g, 0);
    voice = SushiVoice_Close(&v, g, mode);
    t->okanjou += voice == SUSHI_VOICE_OKANJOU;
    t->started += voice != SUSHI_VOICE_NONE;
    t->hash = SushiTrace_Mix(t->hash, (u32)voice);
    t->hash = SushiTrace_Mix(t->hash, v.requested | v.skipped << 16);
    t->hash = SushiTrace_Mix(t->hash, v.started | v.cooldown << 16);
    t->skipped = v.skipped;
}

#endif // GUARD_SUSHI_VOICE_TRACE_H
