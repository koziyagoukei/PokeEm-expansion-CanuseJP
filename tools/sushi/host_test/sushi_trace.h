// 営業1回分の状態の並びを 32bit のハッシュにまとめる（Phase 5A）。
// 中級が Phase 4 公開版（3adf5d71）と1フレームも違わずに動くことを確かめるために使う。
// 構造体の並びには依存せず、画面と成績に関わる値だけを順に混ぜる。
#ifndef GUARD_SUSHI_TRACE_H
#define GUARD_SUSHI_TRACE_H

#include "sushi/sushi_logic.h"
#include "sushi_bot.h"

static inline u32 SushiTrace_Mix(u32 h, u32 v)
{
    u32 i;

    for (i = 0; i < 4; i++)
    {
        h ^= (v >> (i * 8)) & 0xFF;
        h *= 16777619u;
    }
    return h;
}

static inline u32 SushiTrace_Frame(u32 h, const struct SushiGame *g)
{
    const struct SushiStats *s = &g->stats;
    u32 i, j;

    h = SushiTrace_Mix(h, g->events);
    h = SushiTrace_Mix(h, g->eventArg | g->eventArg2 << 8 | g->eventKind << 16 | g->eventSlots << 24);
    h = SushiTrace_Mix(h, g->eventDoneSlots | g->eventPlates << 8 | g->phase << 16 | g->focus << 24);
    h = SushiTrace_Mix(h, g->ingredientCursor | g->plateCursor << 8 | g->seatCursor << 16 | g->cookCursor << 24);
    h = SushiTrace_Mix(h, g->framesLeft);
    h = SushiTrace_Mix(h, g->rngState);
    h = SushiTrace_Mix(h, g->arrivalTimer | g->nextVisitId << 16);
    for (i = 0; i < SUSHI_SEATS; i++)
    {
        const struct SushiCustomer *c = &g->seat[i];

        h = SushiTrace_Mix(h, c->state | c->look << 8 | c->orderCount << 16 | c->servedMask << 24);
        for (j = 0; j < SUSHI_MAX_ORDER; j++)
            h = SushiTrace_Mix(h, c->order[j]);
        h = SushiTrace_Mix(h, c->visitId | c->timer << 16);
        h = SushiTrace_Mix(h, c->patience | c->patienceMax << 16);
        h = SushiTrace_Mix(h, c->pendingBonus | c->speedBonus << 16 | c->paid << 31);
    }
    for (i = 0; i < SUSHI_COOK_SLOTS; i++)
        h = SushiTrace_Mix(h, g->cook[i].state | g->cook[i].kind << 8 | g->cook[i].timer << 16);
    for (i = 0; i < SUSHI_PLATES; i++)
        h = SushiTrace_Mix(h, g->plate[i]);
    h = SushiTrace_Mix(h, s->sales);
    h = SushiTrace_Mix(h, s->visitors | s->completed << 16);
    h = SushiTrace_Mix(h, s->sushiOrdered | s->sushiServed << 16);
    h = SushiTrace_Mix(h, s->mistakes | s->timeouts << 16);
    h = SushiTrace_Mix(h, s->discarded | s->unfinished << 16);
    h = SushiTrace_Mix(h, s->combo | s->maxCombo << 16);
    h = SushiTrace_Mix(h, s->leftover);
    h = SushiTrace_Mix(h, s->comboBonus);
    h = SushiTrace_Mix(h, s->speedBonus);
    return h;
}

// 初期化済みの g を、自動プレイ（style 0: 高速, 1: 通常, 2: ランダム入力）で閉店まで進める。
static inline u32 SushiTrace_Run(struct SushiGame *g, u32 seed, u32 style)
{
    static const u16 kInterval[] = { 4, 12, 12 }, kReaction[] = { 0, 15, 0 };
    static const u8 kRandomKeys[] = { 0, 0, 0, 1, 4, 5, 6, 7, 8, 9 };
    struct SushiBot bot;
    u32 h = 2166136261u, f = 0;
    u16 key = 0;

    SushiBot_Init(&bot, kInterval[style], kReaction[style], 0, seed);
    h = SushiTrace_Frame(h, g);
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
        h = SushiTrace_Frame(h, g);
    }
    return h;
}

#endif // GUARD_SUSHI_TRACE_H
