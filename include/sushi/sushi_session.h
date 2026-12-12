#ifndef GUARD_SUSHI_SESSION_H
#define GUARD_SUSHI_SESSION_H

// 営業をまたいで残すもの。セーブデータには触れない。
// ・struct SushiRecord   ゲームの起動中は残る（難易度ごとのハイスコア、最後に選んだ難易度）。置き場所は sushi_minigame.c
// ・struct SushiSession  入場してから店を出るまで残る（肉声の設定・乱数の更新・いまの難易度）
// 将来セーブするときは struct SushiRecord だけを読み書きすればよい。

#include "sushi/sushi_result.h"
#include "sushi/sushi_voice.h"

struct SushiRecord
{
    u32 bestSales[SUSHI_DIFFICULTY_COUNT];   // 難易度ごとの最高売上
    u8 lastDifficulty;   // 最後に選んだ難易度。次に入店したときの初期位置
    bool8 initialized;   // 起動直後は FALSE（EWRAM は0で始まる）。SushiRecord_Prepare が初期化する
};

struct SushiSession
{
    u8 voiceMode;        // enum SushiVoiceMode
    u8 difficulty;       // enum SushiDifficulty。「もういちど」はこの難易度で始める
    u16 round;           // 始めた営業の数
};

void SushiRecord_Init(struct SushiRecord *record);
void SushiRecord_Prepare(struct SushiRecord *record);   // 未初期化なら初期化する（初回の難易度は「ふつう」）
bool32 SushiRecord_Submit(struct SushiRecord *record, const struct SushiReport *result);   // 更新したら TRUE
u32 SushiRecord_Best(const struct SushiRecord *record, u32 difficulty);

void SushiSession_Init(struct SushiSession *session);   // 難易度は「ふつう」
void SushiSession_SetDifficulty(struct SushiSession *session, struct SushiRecord *record, u32 difficulty);
u32 SushiSession_NextSeed(struct SushiSession *session, u32 entropy);   // 営業を始めるたびに1回呼ぶ
void SushiSession_ChangeVoiceMode(struct SushiSession *session, s32 delta);

#endif // GUARD_SUSHI_SESSION_H
