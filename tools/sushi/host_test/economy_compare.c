// Phase 6C: 経済バランスの予備調査（合否は判定しない。値段・来店・注文数は変えない）。
//   sh tools/sushi/host_test/economy_compare.sh [営業回数（省略時 300）]
// 解放の8通り（まぐろ・たまご ＋ サーモン・いか・めねぎ の有無）× 2難易度 × 4つの操作で、同じシード 1〜N を使って営業を流し、
// 売上の平均と中央値、来店客数、鮨ごとの注文数、達成率、最大コンボ、評価の分布、時間切れ、1貫の平均単価、
// 初期の状態からの売上の変化を出す。そのあと、買う順を3通り決めて、全部を買えるまでの日数を流して数える。
//
// 自動操作（sushi_bot.h）について: 席の注文、待ち時間、皿と枠の中身を毎フレーム読み、決めた間隔でボタンを押す。
// 人と違い、読み違い・迷い・疲れはない。結果は人の腕前と同じではない。食材の位置が離れているほど、カーソルの移動に時間がかかる。
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sushi/sushi_result.h"
#include "sushi/sushi_shop.h"
#include "sushi_bot.h"

struct Style { const char *name; u16 interval, reaction, slip; };
static const struct Style sStyles[] =
{
    { "高速（4f、反応0f）",          4,  0,  0 },
    { "通常（12f、反応15f）",        12, 15, 0 },
    { "遅い（24f、反応45f）",        24, 45, 0 },
    { "ミスあり（通常＋押し間違い5%）", 12, 15, 5 },
};
#define STYLES ARRAY_COUNT(sStyles)
static struct SushiShop sStandardShop;   // 値段を読むための標準（6D）の設定の店（main で用意する）
static const char *const sDiffs[] = { "やさしい", "ふつう" };
static const char *const sKindShort[SUSHI_KIND_COUNT] = { "", "ま", "サ", "い", "た", "め" };
static const u8 sBuyable[3] = { SUSHI_KIND_SALMON, SUSHI_KIND_IKA, SUSHI_KIND_MENEGI };

#define MAX_RUNS 2000

struct Run
{
    u32 total, base;
    u16 visitors, completed, timeouts, mistakes, maxCombo, served;
    u16 ordered[SUSHI_KIND_COUNT];
    u8 rank, achievement;
};

static u32 StateMask(u32 state)
{
    u32 i, mask = SUSHI_KIND_MASK_FALLBACK;

    for (i = 0; i < 3; i++)
        if (state & (1 << i))
            mask |= SUSHI_KIND_BIT(sBuyable[i]);
    return mask;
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

static void Play(struct Run *r, u32 seed, u32 d, const struct Style *st, u32 mask)
{
    static struct SushiGame g;
    struct SushiDifficultyParams p = gSushiDifficulties[d];
    struct SushiBot bot;
    struct SushiReport rep;
    u32 i, j, lastVisit = 0;

    p.orderKinds = mask;
    SushiLogic_InitWithParams(&g, seed, d, &p);
    SushiBot_Init(&bot, st->interval, st->reaction, st->slip, seed);
    memset(r, 0, sizeof(*r));
    while (g.phase == SUSHI_PHASE_PLAYING)
    {
        SushiLogic_Step(&g, SushiBot_NextKeys(&bot, &g));
        for (i = 0; i < SUSHI_SEATS; i++)
        {
            const struct SushiCustomer *c = &g.seat[i];

            if (c->state == SUSHI_SEAT_WAITING && c->visitId > lastVisit)
            {
                lastVisit = c->visitId;
                for (j = 0; j < c->orderCount; j++)
                    r->ordered[c->order[j]]++;
            }
        }
    }
    SushiReport_Make(&rep, &g);
    r->total = rep.totalSales;
    r->base = g.stats.sales;
    r->visitors = g.stats.visitors;
    r->completed = g.stats.completed;
    r->timeouts = g.stats.timeouts;
    r->mistakes = g.stats.mistakes;
    r->maxCombo = g.stats.maxCombo;
    r->served = g.stats.sushiServed;
    r->rank = rep.rank;
    r->achievement = rep.achievement;
}

static int CompareU32(const void *a, const void *b)
{
    u32 x = *(const u32 *)a, y = *(const u32 *)b;
    return x < y ? -1 : x > y;
}

struct Summary
{
    double mean, visitors, achievement, maxCombo, timeouts, unitPrice, ordered[SUSHI_KIND_COUNT];
    u32 median;
    u32 ranks[SUSHI_RANK_COUNT];
};

static void Summarize(struct Summary *s, const struct Run *runs, u32 n)
{
    static u32 totals[MAX_RUNS];
    double served = 0, base = 0;
    u32 i, k;

    memset(s, 0, sizeof(*s));
    for (i = 0; i < n; i++)
    {
        totals[i] = runs[i].total;
        s->mean += runs[i].total;
        s->visitors += runs[i].visitors;
        s->achievement += runs[i].achievement;
        s->maxCombo += runs[i].maxCombo;
        s->timeouts += runs[i].timeouts;
        served += runs[i].served;
        base += runs[i].base;
        for (k = 0; k < SUSHI_KIND_COUNT; k++)
            s->ordered[k] += runs[i].ordered[k];
        s->ranks[runs[i].rank]++;
    }
    qsort(totals, n, sizeof(u32), CompareU32);
    s->median = n % 2 ? totals[n / 2] : (totals[n / 2 - 1] + totals[n / 2]) / 2;
    s->mean /= n;
    s->visitors /= n;
    s->achievement /= n;
    s->maxCombo /= n;
    s->timeouts /= n;
    s->unitPrice = served > 0 ? base / served : 0;
    for (k = 0; k < SUSHI_KIND_COUNT; k++)
        s->ordered[k] /= n;
}

// 経営を1日目から流す: 決めた順で、買えるようになったらすぐ買う。全部を買えた日（営業した日数）を返す
static u32 Progress(const u8 *order, u32 d, const struct Style *st, u32 firstSeed, u32 days[3])
{
    static struct SushiShop shop;
    struct Run r;
    u32 day = 0, next = 0;

    days[0] = days[1] = days[2] = 0;
    memset(&shop, 0, sizeof(shop));
    SushiShop_Prepare(&shop);
    while (next < 3 && day < 1000)
    {
        Play(&r, firstSeed + day, d, st, SushiShop_RecipeMask(&shop));
        day++;
        SushiShop_AddFunds(&shop, r.total);
        while (next < 3 && SushiShop_BuyRecipe(&shop, order[next]) == SUSHI_SHOP_BUY_OK)
            days[next++] = day;
    }
    return day;
}

int main(int argc, char **argv)
{
    static struct Run runs[MAX_RUNS];
    static struct Summary sum[8];
    static const u8 orders[3][3] =
    {
        { SUSHI_KIND_SALMON, SUSHI_KIND_IKA, SUSHI_KIND_MENEGI },   // 安い順
        { SUSHI_KIND_MENEGI, SUSHI_KIND_SALMON, SUSHI_KIND_IKA },   // めねぎを先に
        { SUSHI_KIND_SALMON, SUSHI_KIND_MENEGI, SUSHI_KIND_IKA },   // いかを最後に
    };
    u32 n = argc > 1 ? (u32)atoi(argv[1]) : 300;
    u32 d, st, state, i, k, o;
    char name[64];

    if (n == 0 || n > MAX_RUNS)
        n = 300;
    SushiShop_Init(&sStandardShop);
    SushiShop_SetBalance(&sStandardShop, &gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_6D]);
    printf("# Phase 6C 経済バランスの予備調査（シード 1〜%u、各条件 %u 回）\n\n", n, n);
    printf("材料の値段: サーモン %u円、いか %u円、めねぎ %u円。鮨の売値: ま%u た%u サ%u い%u め%u（円）\n\n",
           SushiShop_RecipePrice(&sStandardShop, SUSHI_KIND_SALMON), SushiShop_RecipePrice(&sStandardShop, SUSHI_KIND_IKA), SushiShop_RecipePrice(&sStandardShop, SUSHI_KIND_MENEGI),
           gSushiRecipes[SUSHI_KIND_MAGURO].price, gSushiRecipes[SUSHI_KIND_TAMAGO].price, gSushiRecipes[SUSHI_KIND_SALMON].price,
           gSushiRecipes[SUSHI_KIND_IKA].price, gSushiRecipes[SUSHI_KIND_MENEGI].price);
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    {
        for (st = 0; st < STYLES; st++)
        {
            printf("## %s / %s\n\n", sDiffs[d], sStyles[st].name);
            printf("| 解放 | 売上平均 | 中央値 | 初期比 | 来店 | 達成率 | 最大コンボ | 時間切れ | 1貫単価 | 注文（ま/サ/い/た/め） | 評価 S/A/B/C/D |\n");
            printf("|---|---:|---:|---:|---:|---:|---:|---:|---:|---|---|\n");
            for (state = 0; state < 8; state++)
            {
                for (i = 0; i < n; i++)
                    Play(&runs[i], i + 1, d, &sStyles[st], StateMask(state));
                Summarize(&sum[state], runs, n);
            }
            for (state = 0; state < 8; state++)
            {
                struct Summary *s = &sum[state];

                StateName(name, state);
                printf("| %s | %.0f | %u | %+.1f%% | %.1f | %.1f%% | %.1f | %.2f | %.1f | %.1f/%.1f/%.1f/%.1f/%.1f | %u/%u/%u/%u/%u |\n",
                       name, s->mean, s->median, (s->mean / sum[0].mean - 1) * 100, s->visitors, s->achievement, s->maxCombo, s->timeouts,
                       s->unitPrice, s->ordered[1], s->ordered[2], s->ordered[3], s->ordered[4], s->ordered[5],
                       s->ranks[SUSHI_RANK_S], s->ranks[SUSHI_RANK_A], s->ranks[SUSHI_RANK_B], s->ranks[SUSHI_RANK_C], s->ranks[SUSHI_RANK_D]);
            }
            // 1つ買い足したときの売上の変化（買う前の状態ごと）
            printf("\n1つ買い足したときの売上平均の変化（円/日）と、その材料を買う前の売上平均で買えるまでの日数:\n\n");
            printf("| 買う前 | +サーモン | +いか | +めねぎ |\n|---|---|---|---|\n");
            for (state = 0; state < 8; state++)
            {
                StateName(name, state);
                printf("| %s |", name);
                for (k = 0; k < 3; k++)
                {
                    if (state & (1 << k))
                        printf(" - |");
                    else
                        printf(" %+.0f（%.1f日） |", sum[state | (1 << k)].mean - sum[state].mean,
                               (double)SushiShop_RecipePrice(&sStandardShop, sBuyable[k]) / sum[state].mean);
                }
                printf("\n");
            }
            printf("\n");
        }
    }
    // 1日目から流して、全部を買えるまでの日数（シード 1〜N の各シードを1日目にして、その後は連番）
    printf("## 経営を1日目から流したとき、買えた日（営業した日数。平均、最小〜最大）\n\n");
    printf("| 難易度 | 操作 | 買う順 | 1つ目 | 2つ目 | 3つ目（全部） |\n|---|---|---|---|---|---|\n");
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
        for (st = 0; st < STYLES; st++)
            for (o = 0; o < 3; o++)
            {
                double mean[3] = { 0 };
                u32 lo[3] = { 9999, 9999, 9999 }, hi[3] = { 0 }, days[3], trials = n < 100 ? n : 100;

                for (i = 0; i < trials; i++)
                {
                    Progress(orders[o], d, &sStyles[st], 1 + i * 1000, days);
                    for (k = 0; k < 3; k++)
                    {
                        mean[k] += days[k];
                        if (days[k] < lo[k]) lo[k] = days[k];
                        if (days[k] > hi[k]) hi[k] = days[k];
                    }
                }
                printf("| %s | %s | %s→%s→%s |", sDiffs[d], sStyles[st].name,
                       sKindShort[orders[o][0]], sKindShort[orders[o][1]], sKindShort[orders[o][2]]);
                for (k = 0; k < 3; k++)
                    printf(" %.1f（%u〜%u） |", mean[k] / trials, lo[k], hi[k]);
                printf("\n");
            }
    return 0;
}
