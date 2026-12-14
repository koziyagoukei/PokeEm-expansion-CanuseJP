// Phase 6D: 設備の強化と店の段階の予備調査（合否は判定しない。値段・効果の値は変えない）。
//   sh tools/sushi/host_test/equip_compare.sh [営業回数（省略時 200）]
// 解放の8通り × 調理台3段階 × 客席3段階 × 2難易度 = 144通りを、経営と同じ合成（SushiShop_MakeParams）で営業の値にして、
// 同じシード 1〜N と同じ自動操作（sushi_bot.h）で流す。調理時間は 6D の 60・45・30 フレーム。
// 出すもの: 売上の平均と中央値、来店、達成率、注文ミス、時間切れ、評価の分布、最大コンボ、スピードボーナス、
// 完成品が枠で待ったフレーム（皿が空かない）、調理枠の使用、皿に鮨が置かれていたフレーム、満席で来店が遅れたフレーム、
// 強化1段階ごとの売上の変化。最後に、買う順を決めて1日目から経営を流し、強化・解放の日を数える。
//
// 自動操作は人と違い、読み違い・迷い・疲れがない。結果は人の腕前と同じではない（報告書ではボットの結果として分けて扱う）。
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sushi/sushi_result.h"
#include "sushi/sushi_shop.h"
#include "sushi_bot.h"

struct Style { const char *name; u16 interval, reaction, slip; };
static const struct Style sStyles[] =
{
    { "通常（12f、反応15f）", 12, 15, 0 },
    { "遅い（24f、反応45f）", 24, 45, 0 },
};
#define STYLES ARRAY_COUNT(sStyles)
static const char *const sDiffs[] = { "やさしい", "ふつう" };
static const char *const sKindShort[SUSHI_KIND_COUNT] = { "", "ま", "サ", "い", "た", "め" };
static const u8 sBuyable[3] = { SUSHI_KIND_SALMON, SUSHI_KIND_IKA, SUSHI_KIND_MENEGI };

#define MAX_RUNS 1000

struct Run
{
    u32 total, speedBonus;
    u16 visitors, timeouts, mistakes, maxCombo, speedCount;
    u8 rank, achievement;
    u32 doneFrames, cookFrames, bothBusy, plateFrames, blocked, waitingSum, frames, cooked;
    u32 serveSum, serveCount, cookWait;
};

struct Summary
{
    double mean, visitors, achievement, mistakes, timeouts, maxCombo, speedBonus, speedCount;
    double doneWait, cookUse, bothBusy, plateDwell, blocked, waiting, serve, cookWait;
    u32 median, ranks[SUSHI_RANK_COUNT];
};

static void MakeShop(struct SushiShop *shop, u32 state, u32 counter, u32 seat)
{
    u32 i;

    memset(shop, 0, sizeof(*shop));
    SushiShop_Prepare(shop);
    for (i = 0; i < 3; i++)
        if (state & (1 << i))
            SushiShop_UnlockRecipe(shop, sBuyable[i]);
    shop->equipLevel[SUSHI_EQUIP_COUNTER] = counter;
    shop->equipLevel[SUSHI_EQUIP_SEATING] = seat;
}

static void StateName(char *buf, u32 state)
{
    u32 i;

    strcpy(buf, "ま・た");
    for (i = 0; i < 3; i++)
        if (state & (1 << i))
        {
            strcat(buf, "・");
            strcat(buf, sKindShort[sBuyable[i]]);
        }
}

static void Play(struct Run *r, u32 seed, u32 d, const struct Style *st, const struct SushiShop *shop)
{
    static struct SushiGame g;
    struct SushiDifficultyParams p;
    struct SushiBot bot;
    struct SushiReport rep;
    u8 prev[SUSHI_SEATS] = { 0 };
    u32 i, since[SUSHI_SEATS] = { 0 };

    if (!SushiShop_MakeParams(shop, d, &p))
    {
        printf("営業の値を作れない\n");
        exit(1);
    }
    SushiLogic_InitWithParams(&g, seed, d, &p);
    SushiBot_Init(&bot, st->interval, st->reaction, st->slip, seed);
    memset(r, 0, sizeof(*r));
    while (g.phase == SUSHI_PHASE_PLAYING)
    {
        u32 busy = 0, empty = 0, cooking = 0, plated = 0, waiting = 0;

        SushiLogic_Step(&g, SushiBot_NextKeys(&bot, &g));
        if (g.events & SUSHI_EV_PICK_NETA)
            r->cooked++;
        r->frames++;
        for (i = 0; i < SUSHI_COOK_SLOTS; i++)
        {
            if (g.cook[i].state == SUSHI_COOK_DONE)
                r->doneFrames++;
            if (g.cook[i].state == SUSHI_COOK_COOKING || g.cook[i].state == SUSHI_COOK_DONE)
                busy++;
            cooking += g.cook[i].state == SUSHI_COOK_COOKING;
        }
        r->cookFrames += busy;
        r->bothBusy += busy == SUSHI_COOK_SLOTS;
        for (i = 0; i < SUSHI_PLATES; i++)
        {
            r->plateFrames += g.plate[i] != SUSHI_KIND_NONE;
            plated += g.plate[i] != SUSHI_KIND_NONE;
        }
        for (i = 0; i < SUSHI_SEATS; i++)
        {
            const struct SushiCustomer *c = &g.seat[i];

            empty += c->state == SUSHI_SEAT_EMPTY;
            r->waitingSum += c->state == SUSHI_SEAT_WAITING;
            waiting += c->state == SUSHI_SEAT_WAITING;
            if (c->state == SUSHI_SEAT_WAITING && prev[i] != SUSHI_SEAT_WAITING)
                since[i] = r->frames;
            if (c->state == SUSHI_SEAT_COMPLETED && prev[i] != SUSHI_SEAT_COMPLETED)
            {
                r->serveSum += r->frames - since[i];
                r->serveCount++;
            }
            if (c->state == SUSHI_SEAT_COMPLETED && prev[i] != SUSHI_SEAT_COMPLETED && c->speedBonus > 0)
                r->speedCount++;
            prev[i] = c->state;
        }
        if (g.arrivalTimer == 0 && empty == 0 && !SushiLogic_LastOrderPassed(&g))
            r->blocked++;
        // 調理を待つだけの時間: 待つ客がいて、皿は空で、枠で調理中（出せる鮨が無く、焼き上がりを待っている）
        if (waiting > 0 && plated == 0 && cooking > 0)
            r->cookWait++;
    }
    SushiReport_Make(&rep, &g);
    r->total = rep.totalSales;
    r->speedBonus = g.stats.speedBonus;
    r->visitors = g.stats.visitors;
    r->timeouts = g.stats.timeouts;
    r->mistakes = g.stats.mistakes;
    r->maxCombo = g.stats.maxCombo;
    r->rank = rep.rank;
    r->achievement = rep.achievement;
}

static int CompareU32(const void *a, const void *b)
{
    u32 x = *(const u32 *)a, y = *(const u32 *)b;
    return x < y ? -1 : x > y;
}

static void Measure(struct Summary *s, u32 n, u32 d, const struct Style *st, const struct SushiShop *shop)
{
    static struct Run r;
    static u32 totals[MAX_RUNS];
    double cooked = 0, done = 0, serveSum = 0, serveCount = 0;
    u32 i;

    memset(s, 0, sizeof(*s));
    for (i = 0; i < n; i++)
    {
        Play(&r, i + 1, d, st, shop);
        totals[i] = r.total;
        s->mean += r.total;
        s->visitors += r.visitors;
        s->achievement += r.achievement;
        s->mistakes += r.mistakes;
        s->timeouts += r.timeouts;
        s->maxCombo += r.maxCombo;
        s->speedBonus += r.speedBonus;
        s->speedCount += r.speedCount;
        done += r.doneFrames;
        cooked += r.cooked;
        s->cookUse += (double)r.cookFrames / (r.frames * SUSHI_COOK_SLOTS);
        s->bothBusy += (double)r.bothBusy / r.frames;
        s->plateDwell += r.plateFrames;
        s->blocked += r.blocked;
        s->waiting += (double)r.waitingSum / r.frames;
        s->cookWait += r.cookWait;
        serveSum += r.serveSum;
        serveCount += r.serveCount;
        s->ranks[r.rank]++;
    }
    qsort(totals, n, sizeof(u32), CompareU32);
    s->median = n % 2 ? totals[n / 2] : (totals[n / 2 - 1] + totals[n / 2]) / 2;
    s->doneWait = cooked > 0 ? done / cooked : 0;
    s->plateDwell = cooked > 0 ? s->plateDwell / cooked : 0;
    s->mean /= n; s->visitors /= n; s->achievement /= n; s->mistakes /= n; s->timeouts /= n;
    s->maxCombo /= n; s->speedBonus /= n; s->speedCount /= n; s->cookUse /= n; s->bothBusy /= n;
    s->blocked /= n; s->waiting /= n; s->cookWait /= n;
    s->serve = serveCount > 0 ? serveSum / serveCount : 0;
}

// 経営を1日目から流す: 決めた順（0〜2 は材料、3 は調理台、4 は客席）で、買えるようになったらすぐ買う
#define ITEM_COUNTER 3
#define ITEM_SEATING 4
static void Progress(const u8 *order, u32 count, u32 d, const struct Style *st, u32 firstSeed, u32 *days, double *salesAt30)
{
    static struct SushiShop shop;
    struct Run r;
    u32 day = 0, next = 0;

    memset(&shop, 0, sizeof(shop));
    SushiShop_Prepare(&shop);
    *salesAt30 = 0;
    while ((next < count || day < 30) && day < 1000)
    {
        Play(&r, firstSeed + day, d, st, &shop);
        day++;
        if (day <= 30)
            *salesAt30 += r.total;
        SushiShop_AddFunds(&shop, r.total);
        while (next < count)
        {
            u32 item = order[next];
            enum SushiShopBuy res = item < 3 ? SushiShop_BuyRecipe(&shop, sBuyable[item])
                                             : SushiShop_Upgrade(&shop, item == ITEM_COUNTER ? SUSHI_EQUIP_COUNTER : SUSHI_EQUIP_SEATING);
            if (res != SUSHI_SHOP_BUY_OK)
                break;
            days[next++] = day;
        }
    }
}

int main(int argc, char **argv)
{
    static struct Summary sum[8][3][3];
    static const char *const itemNames[5] = { "サ", "い", "め", "調", "席" };
    static const struct { const char *name; u8 order[7]; } paths[] =
    {
        { "材料を先に",         { 0, 1, 2, 3, 4, 3, 4 } },
        { "設備を先に",         { 3, 4, 3, 4, 0, 1, 2 } },
        { "調理台を先に",       { 3, 3, 0, 1, 2, 4, 4 } },
        { "交互（材料・設備）", { 0, 3, 2, 4, 1, 3, 4 } },
        { "いかを買わない",     { 0, 2, 3, 4, 3, 4, 1 } },
    };
    u32 n = argc > 1 ? (u32)atoi(argv[1]) : 200;
    u32 d, st, state, c, s, i, k, o;
    char name[64];

    if (n == 0 || n > MAX_RUNS)
        n = 200;
    printf("# Phase 6D 設備と店の成長の予備調査（シード 1〜%u、各条件 %u 回）\n\n", n, n);
    printf("調理台: Lv.1 %u%%（%uf）・Lv.2 %u%%（%uf、%u円）・Lv.3 %u%%（%uf、%u円）。客席: Lv.1 %u%%・Lv.2 %u%%（%u円）・Lv.3 %u%%（%u円）。"
           "店の段階の来店の間隔: %u%%/%u%%/%u%%/%u%%\n\n",
           gSushiEquipTable[0][0].percent, Sushi_ScalePercent(30, gSushiEquipTable[0][0].percent),
           gSushiEquipTable[0][1].percent, Sushi_ScalePercent(30, gSushiEquipTable[0][1].percent), gSushiEquipTable[0][1].price,
           gSushiEquipTable[0][2].percent, Sushi_ScalePercent(30, gSushiEquipTable[0][2].percent), gSushiEquipTable[0][2].price,
           gSushiEquipTable[1][0].percent, gSushiEquipTable[1][1].percent, gSushiEquipTable[1][1].price,
           gSushiEquipTable[1][2].percent, gSushiEquipTable[1][2].price,
           gSushiShopArrivalTables[SUSHI_ARRIVAL_A][1], gSushiShopArrivalTables[SUSHI_ARRIVAL_A][2], gSushiShopArrivalTables[SUSHI_ARRIVAL_A][3], gSushiShopArrivalTables[SUSHI_ARRIVAL_A][4]);
    printf("列の意味: 完成待ち＝調理が終わったのに皿が空かず枠で待ったフレーム（1貫あたり）、枠使用＝2つの調理枠が使われていた割合、"
           "両枠＝2つとも使われていた割合、皿滞留＝皿に鮨が置かれていたフレーム（1貫あたり）、満席＝来店の時刻なのに満席で待たせたフレーム（1日）、"
           "待ち客＝注文して待つ客の平均人数、SB＝スピードボーナスの回数と額、提供＝注文してから会計までの平均フレーム、"
           "焼き待ち＝待つ客がいるのに皿が空で、調理中の鮨を待つだけのフレーム（1日）\n\n");
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
        for (st = 0; st < STYLES; st++)
        {
            for (state = 0; state < 8; state++)
                for (c = 0; c < 3; c++)
                    for (s = 0; s < 3; s++)
                    {
                        static struct SushiShop shop;

                        MakeShop(&shop, state, c, s);
                        Measure(&sum[state][c][s], n, d, &sStyles[st], &shop);
                    }
            printf("## %s / %s\n\n", sDiffs[d], sStyles[st].name);
            printf("| 解放 | 調 | 席 | 売上平均 | 中央値 | 初期比 | 来店 | 達成率 | ミス | 時間切れ | 最大コンボ | SB回/額 | 完成待ち | 枠使用 | 両枠 | 皿滞留 | 満席 | 待ち客 | 提供 | 焼き待ち | 評価 S/A/B/C/D |\n");
            printf("|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---|\n");
            for (state = 0; state < 8; state++)
                for (c = 0; c < 3; c++)
                    for (s = 0; s < 3; s++)
                    {
                        const struct Summary *x = &sum[state][c][s];

                        StateName(name, state);
                        printf("| %s | %u | %u | %.0f | %u | %+.1f%% | %.1f | %.1f%% | %.2f | %.2f | %.1f | %.1f/%.0f | %.1f | %.0f%% | %.0f%% | %.1f | %.0f | %.2f | %.0f | %.0f | %u/%u/%u/%u/%u |\n",
                               name, c + 1, s + 1, x->mean, x->median, (x->mean / sum[0][0][0].mean - 1) * 100, x->visitors, x->achievement,
                               x->mistakes, x->timeouts, x->maxCombo, x->speedCount, x->speedBonus, x->doneWait, x->cookUse * 100,
                               x->bothBusy * 100, x->plateDwell, x->blocked, x->waiting, x->serve, x->cookWait,
                               x->ranks[SUSHI_RANK_S], x->ranks[SUSHI_RANK_A], x->ranks[SUSHI_RANK_B], x->ranks[SUSHI_RANK_C], x->ranks[SUSHI_RANK_D]);
                    }
            printf("\n強化1段階ごとの売上平均の変化（円/日、解放の状態ごと）:\n\n");
            printf("| 解放 | 調1→2（席1） | 調2→3（席1） | 席1→2（調1） | 席2→3（調1） | 調1→3（席3） | 席1→3（調3） | 両方1→3 | +いか（調1席1） | +いか（調3席3） |\n");
            printf("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|\n");
            for (state = 0; state < 8; state++)
            {
                StateName(name, state);
                printf("| %s | %+.0f | %+.0f | %+.0f | %+.0f | %+.0f | %+.0f | %+.0f |", name,
                       sum[state][1][0].mean - sum[state][0][0].mean, sum[state][2][0].mean - sum[state][1][0].mean,
                       sum[state][0][1].mean - sum[state][0][0].mean, sum[state][0][2].mean - sum[state][0][1].mean,
                       sum[state][2][2].mean - sum[state][0][2].mean, sum[state][2][2].mean - sum[state][2][0].mean,
                       sum[state][2][2].mean - sum[state][0][0].mean);
                if (state & 2)
                    printf(" - | - |\n");
                else
                    printf(" %+.0f | %+.0f |\n", sum[state | 2][0][0].mean - sum[state][0][0].mean, sum[state | 2][2][2].mean - sum[state][2][2].mean);
            }
            printf("\n");
        }
    printf("## 経営を1日目から流したとき、買えた日（営業した日数の平均、最小〜最大）と、30日間の売上の合計の平均\n\n");
    printf("| 難易度 | 操作 | 買う順 | 1 | 2 | 3 | 4 | 5 | 6 | 7（全部） | 30日の売上 |\n|---|---|---|---|---|---|---|---|---|---|---:|\n");
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
        for (st = 0; st < STYLES; st++)
            for (o = 0; o < ARRAY_COUNT(paths); o++)
            {
                double mean[7] = { 0 }, sales = 0, s30;
                u32 lo[7], hi[7] = { 0 }, days[7], trials = n < 50 ? n : 50;

                for (k = 0; k < 7; k++)
                    lo[k] = 9999;
                for (i = 0; i < trials; i++)
                {
                    Progress(paths[o].order, 7, d, &sStyles[st], 1 + i * 1000, days, &s30);
                    sales += s30;
                    for (k = 0; k < 7; k++)
                    {
                        mean[k] += days[k];
                        if (days[k] < lo[k]) lo[k] = days[k];
                        if (days[k] > hi[k]) hi[k] = days[k];
                    }
                }
                printf("| %s | %s | %s（", sDiffs[d], sStyles[st].name, paths[o].name);
                for (k = 0; k < 7; k++)
                    printf("%s%s", k ? "・" : "", itemNames[paths[o].order[k]]);
                printf("） |");
                for (k = 0; k < 7; k++)
                    printf(" %s %.1f（%u〜%u） |", itemNames[paths[o].order[k]], mean[k] / trials, lo[k], hi[k]);
                printf(" %.0f |\n", sales / trials);
            }
    return 0;
}
