#ifndef GUARD_SUSHI_SESSION_H
#define GUARD_SUSHI_SESSION_H

// 営業をまたいで残すもの。セーブデータには触れない。
// ・struct SushiRecord   ゲームの起動中は残る（ハイスコア）。置き場所は sushi_minigame.c
// ・struct SushiSession  入場してから店を出るまで残る（肉声の設定・乱数の更新）
// 将来セーブするときは struct SushiRecord だけを読み書きすればよい。

#include "sushi/sushi_result.h"
#include "sushi/sushi_voice.h"

struct SushiRecord
{
    u32 bestSales;
};

struct SushiSession
{
    u8 voiceMode;        // enum SushiVoiceMode
    u16 round;           // 始めた営業の数
};

void SushiRecord_Init(struct SushiRecord *record);
bool32 SushiRecord_Submit(struct SushiRecord *record, const struct SushiReport *result);   // 更新したら TRUE

void SushiSession_Init(struct SushiSession *session);
u32 SushiSession_NextSeed(struct SushiSession *session, u32 entropy);   // 営業を始めるたびに1回呼ぶ
void SushiSession_ChangeVoiceMode(struct SushiSession *session, s32 delta);

#endif // GUARD_SUSHI_SESSION_H
