// 鮨屋ミニゲームの自動プレイ。画面に見えている状態だけを読み、ボタン操作だけで遊ぶ。
// PC の試験（test_sushi_service.c / autoplay.c）と、実ROMの受入試験で同じものを使う。
#ifndef GUARD_SUSHI_BOT_H
#define GUARD_SUSHI_BOT_H

#include "sushi/sushi_logic.h"

struct SushiBot
{
    u16 interval;    // ボタンを押す間隔（フレーム）。押しているのは2フレーム
    u16 reaction;    // 新しい注文を見てから動き出すまで（フレーム）
    u16 slipPercent; // 押し間違える割合（%）
    u16 wait;
    u16 press;
    u16 key;
    u32 rng;
    u32 seenFrame[SUSHI_SEATS];
    u16 seenVisit[SUSHI_SEATS];
    u32 frame;
};

static inline u32 SushiBot_Random(struct SushiBot *bot, u32 n)
{
    bot->rng ^= bot->rng << 13;
    bot->rng ^= bot->rng >> 17;
    bot->rng ^= bot->rng << 5;
    return (bot->rng >> 8) % n;
}

static inline void SushiBot_Init(struct SushiBot *bot, u32 interval, u32 reaction, u32 slipPercent, u32 seed)
{
    u32 i;

    bot->interval = interval;
    bot->reaction = reaction;
    bot->slipPercent = slipPercent;
    bot->wait = interval;
    bot->press = bot->key = 0;
    bot->rng = seed * 2654435761u | 1;
    bot->frame = 0;
    for (i = 0; i < SUSHI_SEATS; i++)
    {
        bot->seenFrame[i] = 0;
        bot->seenVisit[i] = 0;
    }
}

static inline bool32 SushiBot_Knows(const struct SushiBot *bot, const struct SushiGame *g, u32 seat)
{
    return g->seat[seat].state == SUSHI_SEAT_WAITING && bot->seenVisit[seat] == g->seat[seat].visitId
        && bot->frame - bot->seenFrame[seat] >= bot->reaction;
}

static inline u16 SushiBot_Toward(u32 from, u32 to, u32 count)
{
    return (to + count - from) % count <= count / 2 ? SUSHI_KEY_RIGHT : SUSHI_KEY_LEFT;
}

// 次に押すキー。することが無ければ 0。SUSHI_KEY_B は、皿を捨てる長押しの意味で返すことがある（*hold）。
static inline u16 SushiBot_Choose(const struct SushiBot *bot, const struct SushiGame *g, bool32 *hold)
{
    u8 need[SUSHI_KIND_COUNT] = { 0 }, have[SUSHI_KIND_COUNT] = { 0 };
    u32 i, j, shari = 0, empty = 0, lacking = 0, bench;
    s32 serve = -1, junk = -1, cook = 0;
    u16 best = 0xFFFF;

    *hold = FALSE;
    if (g->focus == SUSHI_FOCUS_SEAT)
    {
        u8 kind = g->plate[g->plateCursor];

        if (SushiLogic_CustomerWants(&g->seat[g->seatCursor], kind))
            return SUSHI_KEY_A;
        for (i = 0; i < SUSHI_SEATS; i++)
            if (SushiLogic_CustomerWants(&g->seat[i], kind))
                return SUSHI_KEY_RIGHT;
        return SUSHI_KEY_B;
    }

    for (i = 0; i < SUSHI_SEATS; i++)
        if (SushiBot_Knows(bot, g, i))
            for (j = 0; j < g->seat[i].orderCount; j++)
                if (!(g->seat[i].servedMask & (1 << j)))
                    need[g->seat[i].order[j]]++;
    for (i = 0; i < SUSHI_PLATES; i++)
    {
        u8 kind = g->plate[i];

        if (kind == SUSHI_KIND_NONE)
            continue;
        have[kind]++;
        if (need[kind] == 0)
            junk = i;
        else if (serve < 0 || (g->focus == SUSHI_FOCUS_PLATE && g->plateCursor == i))
            serve = i;
    }
    for (i = 0; i < SUSHI_COOK_SLOTS; i++)
    {
        shari += g->cook[i].state == SUSHI_COOK_SHARI;
        empty += g->cook[i].state == SUSHI_COOK_EMPTY;
        if (g->cook[i].state >= SUSHI_COOK_COOKING)
            have[g->cook[i].kind]++;
    }
    // 足りない鮨のうち、いちばん急いでいる客のもの
    for (i = 0; i < SUSHI_SEATS; i++)
        if (SushiBot_Knows(bot, g, i))
            for (j = 0; j < g->seat[i].orderCount; j++)
            {
                u8 kind = g->seat[i].order[j];

                if (!(g->seat[i].servedMask & (1 << j)) && need[kind] > have[kind] && g->seat[i].patience < best)
                {
                    best = g->seat[i].patience;
                    cook = kind;
                }
            }
    for (i = 1; i < SUSHI_KIND_COUNT; i++)
        lacking += need[i] > have[i] ? need[i] - have[i] : 0;

    if (serve < 0 && junk >= 0 && SushiLogic_PlatesFull(g) && lacking > 0)
        serve = junk; // 出す相手のいない鮨で皿が埋まった
    if (serve >= 0)
    {
        bench = g->focus == SUSHI_FOCUS_COOK ? g->cookCursor : SUSHI_COOK_SLOTS + g->plateCursor;
        if (g->focus == SUSHI_FOCUS_INGREDIENT)
            return SUSHI_KEY_R;
        if (bench != SUSHI_COOK_SLOTS + (u32)serve)
            return SushiBot_Toward(bench, SUSHI_COOK_SLOTS + serve, SUSHI_COOK_SLOTS + SUSHI_PLATES);
        if (serve == junk)
        {
            *hold = TRUE;
            return SUSHI_KEY_B;
        }
        return SUSHI_KEY_A;
    }
    if (shari > 0 && cook != 0)
        i = gSushiRecipes[cook].neta;
    else if (empty > 0 && lacking > shari)
        i = SUSHI_ING_SHARI;
    else
        return 0;
    // 2枠使えるときは、ネタより先にシャリを2つ置く
    if (shari > 0 && empty > 0 && lacking > shari && g->ingredientCursor == SUSHI_ING_SHARI)
        i = SUSHI_ING_SHARI;
    if (g->focus != SUSHI_FOCUS_INGREDIENT)
        return SUSHI_KEY_L;
    if (g->ingredientCursor != i)
        return SushiBot_Toward(g->ingredientCursor, i, SUSHI_ING_COUNT);
    return SUSHI_KEY_A;
}

// 1フレーム分の入力を返す。
static inline u16 SushiBot_NextKeys(struct SushiBot *bot, const struct SushiGame *g)
{
    bool32 hold;
    u32 i;

    bot->frame++;
    for (i = 0; i < SUSHI_SEATS; i++)
    {
        if (g->seat[i].state == SUSHI_SEAT_WAITING && bot->seenVisit[i] != g->seat[i].visitId)
        {
            bot->seenVisit[i] = g->seat[i].visitId;
            bot->seenFrame[i] = bot->frame;
        }
    }
    if (bot->press > 0)
    {
        bot->press--;
        return bot->key;
    }
    if (bot->wait > 0)
    {
        bot->wait--;
        return 0;
    }
    if (g->phase != SUSHI_PHASE_PLAYING)
        return 0;
    bot->key = SushiBot_Choose(bot, g, &hold);
    if (bot->key == 0)
        return 0;
    if (bot->slipPercent > 0 && SushiBot_Random(bot, 100) < bot->slipPercent)
    {
        static const u16 sSlips[] = { SUSHI_KEY_A, SUSHI_KEY_B, SUSHI_KEY_LEFT, SUSHI_KEY_RIGHT, SUSHI_KEY_UP, SUSHI_KEY_DOWN };

        bot->key = sSlips[SushiBot_Random(bot, ARRAY_COUNT(sSlips))];
        hold = FALSE;
    }
    bot->press = hold ? SUSHI_DISCARD_HOLD_FRAMES : 1;
    bot->wait = bot->interval - 2;
    return bot->key;
}

#endif // GUARD_SUSHI_BOT_H
