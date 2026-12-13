// Phase 5E: 閉店処理の公平性の比較（合否は判定しない）。
//   sh tools/sushi/host_test/closing_compare.sh [営業回数（省略時 1000）]
// 来店を止める時期（ラストオーダー）を A 止めない（Phase 4〜5E の動き）、B 閉店5秒前、C 10秒前、D 15秒前、
// E Phase 5F で採用した標準（300 フレーム）の5つにして、
// 2つの難易度 × 4つの操作で、同じシード 1〜N を使って営業を流す。営業時間・待ち時間・来店の間隔・注文数は変えない。
// ラストオーダーは営業パラメータ（lastOrderFrames）を、この道具の中で写しに入れて渡す。標準の表は変えない。
//
// 「ミスあり」の出し間違い: 客席で A を押す前に、決めた割合で、その鮨を待っていない別の客へカーソルを動かして出す（注文ミス）。
//   押し間違い（sushi_bot.h の slipPercent）は、決めた割合で別のキーを押すもので、多くは移動や取り消しになり、注文ミスにはなりにくい。
// 自動操作（sushi_bot.h）について: 席の注文、待ち時間の残り（画面では8段階のゲージ）、皿と枠の中身を毎フレーム読み、
// 決めた間隔でボタンを押す。人と違い、読み違い・迷い・疲れはなく、急ぎの客を正確に選ぶ。結果は人の腕前と同じではない。
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sushi/sushi_result.h"
#include "sushi_bot.h"

struct Style { const char *name; u16 interval, reaction, slip, wrong; };
static const struct Style sStyles[] =
{
    { "高速・正確（4f間隔、反応0f）",                  4,  0, 0, 0 },
    { "通常（12f間隔、反応15f）",                      12, 15, 0, 0 },
    { "遅い（24f間隔、反応45f）",                      24, 45, 0, 0 },
    { "ミスあり（通常＋押し間違い5%＋出し間違い5%）", 12, 15, 5, 5 },
};
#define STYLES ARRAY_COUNT(sStyles)
// A は Phase 4〜5E の動き（ラストオーダーなし）。E は Phase 5F で採用した標準（300 フレーム、難易度の表の値）
static const char *const sConds[] = { "A 停止なし", "B 5秒前", "C 10秒前", "D 15秒前", "E 採用（300f）" };
static const u16 sLastOrder[] = { 0, SUSHI_SECONDS_TO_FRAMES(5), SUSHI_SECONDS_TO_FRAMES(10), SUSHI_SECONDS_TO_FRAMES(15), SUSHI_LAST_ORDER_FRAMES };
#define CONDS 5
static const char *const sDiffs[] = { "やさしい", "ふつう" };

// 評価方式の比較に使う「閉店直前の客」: 閉店の10秒前より後に来て、閉店のときに残っていた客
#define LATE_FRAMES SUSHI_SECONDS_TO_FRAMES(10)

struct Run
{
    u16 visitors, ordered, completed, timeouts, unfinished, mistakes, maxCombo, lateUnfinished;
    u32 sales, comboBonus, speedBonus, total;
    u8 rank, rankLateExcluded, rankAllExcluded;
    u16 lastComplete;   // 最後の会計から閉店まで（フレーム）。会計なしは営業時間
    u16 idle;           // 閉店前の、来店中・注文待ちの客が1人もいない最後の連続時間（フレーム）
    u16 unfinishedArrivedLeft; // 未完了客が来たときの残り時間の最大（フレーム）
};

static u8 RankOf(u32 completed, u32 visitors, u32 mistakes, u32 timeouts)
{
    return SushiReport_Rank(completed, visitors, mistakes, timeouts);
}

// abandon > 0 なら、閉店の abandon フレーム前より後に来た客を、自動操作から見えなくする（放置の確かめ）
static void Play(struct Run *r, u32 seed, u32 d, const struct Style *st, u32 lastOrder, u32 abandon)
{
    static struct SushiGame g, view;
    struct SushiDifficultyParams p = gSushiDifficulties[d];
    struct SushiBot bot;
    struct SushiReport rep;
    u16 arrivedLeft[SUSHI_SEATS] = { 0 };
    u32 i, lastComplete = 0, idleRun = 0, rng = seed * 747796405u | 1;
    s32 wrongSeat = -1;
    u16 override = 0, overrideLeft = 0, prevKey = 0;

    p.lastOrderFrames = lastOrder;
    SushiLogic_InitWithParams(&g, seed, d, &p);
    SushiBot_Init(&bot, st->interval, st->reaction, st->slip, seed);
    while (g.phase == SUSHI_PHASE_PLAYING)
    {
        u16 key;
        bool32 busy = FALSE;

        if (abandon)
        {
            view = g;
            for (i = 0; i < SUSHI_SEATS; i++)
                if (g.seat[i].state != SUSHI_SEAT_EMPTY && arrivedLeft[i] <= abandon)
                    view.seat[i].state = SUSHI_SEAT_EMPTY;
            key = SushiBot_NextKeys(&bot, &view);
        }
        else
        {
            key = SushiBot_NextKeys(&bot, &g);
        }
        // 出し間違い: ボタンを押し始めるフレームだけ、押すキーを差し替える（押している2フレームとも同じキー）
        if (overrideLeft > 0)
        {
            key = override;
            overrideLeft--;
        }
        else if (st->wrong && key != 0 && prevKey == 0)
        {
            if (wrongSeat >= 0 && (g.focus != SUSHI_FOCUS_SEAT || g.seat[wrongSeat].state != SUSHI_SEAT_WAITING))
                wrongSeat = -1;
            if (wrongSeat < 0 && g.focus == SUSHI_FOCUS_SEAT && key == SUSHI_KEY_A)
            {
                rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                if ((rng >> 8) % 100 < st->wrong)
                    for (i = 1; i < SUSHI_SEATS && wrongSeat < 0; i++)
                    {
                        u32 j = (g.seatCursor + i) % SUSHI_SEATS;
                        if (g.seat[j].state == SUSHI_SEAT_WAITING && !SushiLogic_CustomerWants(&g.seat[j], g.plate[g.plateCursor]))
                            wrongSeat = j;
                    }
            }
            if (wrongSeat >= 0)
            {
                override = g.seatCursor == (u32)wrongSeat ? SUSHI_KEY_A : SUSHI_KEY_RIGHT;
                if (override == SUSHI_KEY_A)
                    wrongSeat = -1;
                key = override;
                overrideLeft = 1;
            }
        }
        prevKey = key;
        SushiLogic_Step(&g, key);
        for (i = 0; i < SUSHI_SEATS; i++)
        {
            if (g.events & SUSHI_EV_ARRIVED && g.seat[i].state == SUSHI_SEAT_ARRIVING && g.seat[i].timer == SUSHI_ARRIVE_FRAMES)
                arrivedLeft[i] = g.framesLeft + 1;   // 来店したフレームの初めの残り
            busy |= g.seat[i].state == SUSHI_SEAT_ARRIVING || g.seat[i].state == SUSHI_SEAT_WAITING;
        }
        if (g.events & SUSHI_EV_ORDER_COMPLETE)
            lastComplete = g.frameCount;
        idleRun = busy ? 0 : idleRun + 1;
    }
    SushiReport_Make(&rep, &g);
    memset(r, 0, sizeof(*r));
    r->visitors = g.stats.visitors;
    r->ordered = g.stats.sushiOrdered;
    r->completed = g.stats.completed;
    r->timeouts = g.stats.timeouts;
    r->unfinished = g.stats.unfinished;
    r->mistakes = g.stats.mistakes;
    r->maxCombo = g.stats.maxCombo;
    r->sales = g.stats.sales;
    r->comboBonus = g.stats.comboBonus;
    r->speedBonus = g.stats.speedBonus;
    r->total = rep.totalSales;
    r->rank = rep.rank;
    r->lastComplete = g.params.businessFrames - lastComplete;
    r->idle = idleRun;
    for (i = 0; i < SUSHI_SEATS; i++)
        if (g.seat[i].state == SUSHI_SEAT_ARRIVING || g.seat[i].state == SUSHI_SEAT_WAITING)
        {
            r->lateUnfinished += arrivedLeft[i] <= LATE_FRAMES;
            if (arrivedLeft[i] > r->unfinishedArrivedLeft)
                r->unfinishedArrivedLeft = arrivedLeft[i];
        }
    r->rankLateExcluded = RankOf(r->completed, r->visitors - r->lateUnfinished, r->mistakes, r->timeouts);
    r->rankAllExcluded = RankOf(r->completed, r->visitors - r->unfinished, r->mistakes, r->timeouts);
}

static int CmpU32(const void *a, const void *b)
{
    u32 x = *(const u32 *)a, y = *(const u32 *)b;
    return x < y ? -1 : x > y;
}

static u32 *sBuf;
#define FIELD_STATS(field) \
    static void Stats_##field(const struct Run *runs, u32 n, double *mean, u32 *med, u32 *p10, u32 *p90) \
    { u32 i; double s = 0; for (i = 0; i < n; i++) { sBuf[i] = runs[i].field; s += runs[i].field; } \
      qsort(sBuf, n, sizeof(u32), CmpU32); *mean = s / n; *med = sBuf[n / 2]; *p10 = sBuf[n / 10]; *p90 = sBuf[n * 9 / 10]; }
FIELD_STATS(visitors) FIELD_STATS(ordered) FIELD_STATS(completed) FIELD_STATS(timeouts) FIELD_STATS(unfinished)
FIELD_STATS(mistakes) FIELD_STATS(sales) FIELD_STATS(comboBonus) FIELD_STATS(speedBonus) FIELD_STATS(total)
FIELD_STATS(maxCombo) FIELD_STATS(lastComplete) FIELD_STATS(idle)

// 平均 / 中央値（10%点〜90%点）。time なら秒（1秒 = 59.75フレーム）
#define CELL(field, time) do { double m, k = (time) ? 1.0 / 59.75 : 1.0; u32 md, lo, hi; Stats_##field(runs, n, &m, &md, &lo, &hi); \
    if (time) printf(" %.1f / %.1f（%.1f〜%.1f） |", m * k, md * k, lo * k, hi * k); \
    else printf(" %.1f / %u（%u〜%u） |", m, md, lo, hi); } while (0)

int main(int argc, char **argv)
{
    u32 n = argc > 1 ? (u32)atoi(argv[1]) : 1000;
    struct Run *all = malloc(sizeof(struct Run) * n * CONDS);
    u32 d, s, c, i;

    sBuf = malloc(sizeof(u32) * n);
    printf("# 閉店処理の比較（シード 1〜%u、各条件 %u 営業）\n", n, n);
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    {
        printf("\n## %s\n", sDiffs[d]);
        for (s = 0; s < STYLES; s++)
        {
            printf("\n### %s / %s\n\n", sDiffs[d], sStyles[s].name);
            for (c = 0; c < CONDS; c++)
                for (i = 0; i < n; i++)
                    Play(&all[c * n + i], i + 1, d, &sStyles[s], sLastOrder[c], 0);
            printf("平均 / 中央値（10%%点〜90%%点）。時間は秒。\n\n");
            printf("| 条件 | 来店 | 注文（貫） | 会計 | 時間切れ | 未完了 | 注文ミス | 最大コンボ |\n| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |\n");
            for (c = 0; c < CONDS; c++)
            {
                const struct Run *runs = &all[c * n];
                printf("| %s |", sConds[c]);
                CELL(visitors, 0); CELL(ordered, 0); CELL(completed, 0); CELL(timeouts, 0); CELL(unfinished, 0); CELL(mistakes, 0); CELL(maxCombo, 0);
                printf("\n");
            }
            printf("\n| 条件 | 基本売上 | コンボ | はやさ | 最終売上 | 最後の会計から閉店 | 何もない時間 |\n| --- | ---: | ---: | ---: | ---: | ---: | ---: |\n");
            for (c = 0; c < CONDS; c++)
            {
                const struct Run *runs = &all[c * n];
                printf("| %s |", sConds[c]);
                CELL(sales, 0); CELL(comboBonus, 0); CELL(speedBonus, 0); CELL(total, 0); CELL(lastComplete, 1); CELL(idle, 1);
                printf("\n");
            }
            printf("\n| 条件 | 達成率 | S | A | B | C | D | 未完了あり | 未完了が無ければSだった | 直前客除外でS | 未完了全除外でS | 現行よりランク上/下 | 最終売上の差 平均（中央値、最小〜最大） |\n| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |\n");
            for (c = 0; c < CONDS; c++)
            {
                const struct Run *runs = &all[c * n];
                u32 rk[SUSHI_RANK_COUNT] = { 0 }, withUnf = 0, wouldS = 0, lateS = 0, allS = 0, up = 0, down = 0;
                double comp = 0, vis = 0, diff = 0;
                s32 dmin = 0x7FFFFFFF, dmax = -0x7FFFFFFF;

                for (i = 0; i < n; i++)
                {
                    const struct Run *r = &runs[i], *a = &all[i];
                    s32 dt = (s32)r->total - (s32)a->total;

                    rk[r->rank]++;
                    comp += r->completed; vis += r->visitors;
                    withUnf += r->unfinished > 0;
                    wouldS += r->rank != SUSHI_RANK_S && r->rankAllExcluded == SUSHI_RANK_S;
                    lateS += r->rankLateExcluded == SUSHI_RANK_S;
                    allS += r->rankAllExcluded == SUSHI_RANK_S;
                    up += r->rank > a->rank; down += r->rank < a->rank;
                    diff += dt; dmin = dt < dmin ? dt : dmin; dmax = dt > dmax ? dt : dmax;
                    sBuf[i] = (u32)(dt + 0x40000000);
                }
                qsort(sBuf, n, sizeof(u32), CmpU32);
                printf("| %s | %.1f%% | %.1f%% | %.1f%% | %.1f%% | %.1f%% | %.1f%% | %.1f%% | %.1f%% | %.1f%% | %.1f%% | %u / %u | %+.0f（%+d、%+d〜%+d） |\n", sConds[c], 100 * comp / vis,
                       100.0 * rk[SUSHI_RANK_S] / n, 100.0 * rk[SUSHI_RANK_A] / n, 100.0 * rk[SUSHI_RANK_B] / n, 100.0 * rk[SUSHI_RANK_C] / n, 100.0 * rk[SUSHI_RANK_D] / n,
                       100.0 * withUnf / n, 100.0 * wouldS / n, 100.0 * lateS / n, 100.0 * allS / n, up, down,
                       diff / n, (s32)sBuf[n / 2] - 0x40000000, dmin, dmax);
            }
            // 現行で、閉店のときに残っていた客は、閉店の何秒前に来たか（1営業で最も早く来た客）
            {
                u32 m = 0;
                for (i = 0; i < n; i++)
                    if (all[i].unfinished > 0)
                        sBuf[m++] = all[i].unfinishedArrivedLeft;
                qsort(sBuf, m, sizeof(u32), CmpU32);
                if (m > 0)
                    printf("\nA（停止なし）で閉店のときに残っていた客（%u 営業）が来た時刻: 閉店の %.1f 秒前（中央値）、%.1f 秒前（90%%点）、最も早くて %.1f 秒前\n",
                           m, sBuf[m / 2] / 59.75, sBuf[m * 9 / 10] / 59.75, sBuf[m - 1] / 59.75);
            }
            // 放置の確かめ: 閉店の10秒前・20秒前より後に来た客を自動操作から見えなくしたとき（現行の来店）
            {
                u32 a, k;
                static const u16 abandon[] = { SUSHI_SECONDS_TO_FRAMES(10), SUSHI_SECONDS_TO_FRAMES(20) };
                printf("\n放置の確かめ（A 停止なしの来店。閉店のN秒前より後に来た客を放置）: 方式ごとのSの割合\n\n| 放置 | 現行 | 直前客除外 | 未完了全除外 | 最終売上 平均 |\n| --- | ---: | ---: | ---: | ---: |\n");
                for (k = 0; k < 3; k++)
                {
                    u32 sCur = 0, sLate = 0, sAll = 0;
                    double tot = 0;
                    for (a = 0; a < n; a++)
                    {
                        struct Run r;
                        if (k == 0)
                            r = all[a];
                        else
                            Play(&r, a + 1, d, &sStyles[s], 0, abandon[k - 1]);
                        sCur += r.rank == SUSHI_RANK_S; sLate += r.rankLateExcluded == SUSHI_RANK_S; sAll += r.rankAllExcluded == SUSHI_RANK_S;
                        tot += r.total;
                    }
                    printf("| %s | %.1f%% | %.1f%% | %.1f%% | %.0f |\n", k == 0 ? "しない" : k == 1 ? "10秒" : "20秒",
                           100.0 * sCur / n, 100.0 * sLate / n, 100.0 * sAll / n, tot / n);
                }
            }
        }
    }
    free(all);
    free(sBuf);
    return 0;
}
