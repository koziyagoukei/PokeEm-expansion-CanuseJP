#ifndef GUARD_SUSHI_SESSION_H
#define GUARD_SUSHI_SESSION_H

// 入場してから「おみせをでる」までの間、営業をまたいで残すもの（ハイスコア・肉声の設定・乱数の更新）。
// セーブデータには触れない。将来保存するときは struct SushiRecord だけを読み書きすればよい。

#include "sushi/sushi_result.h"
#include "sushi/sushi_voice.h"

struct SushiRecord
{
    u32 bestSales;
};

struct SushiSession
{
    struct SushiRecord record;
    u8 voiceMode;        // enum SushiVoiceMode
    u16 round;           // 始めた営業の数
};

void SushiRecord_Init(struct SushiRecord *record);
bool32 SushiRecord_Submit(struct SushiRecord *record, const struct SushiReport *result);   // 更新したら TRUE

void SushiSession_Init(struct SushiSession *session);
u32 SushiSession_NextSeed(struct SushiSession *session, u32 entropy);   // 営業を始めるたびに1回呼ぶ
void SushiSession_ChangeVoiceMode(struct SushiSession *session, s32 delta);

#endif // GUARD_SUSHI_SESSION_H
