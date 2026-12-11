// 自動プレイによるバランスの目安（Phase 4）。合否は判定しない。
//   sh tools/sushi/host_test/autoplay.sh [営業回数]
// 操作はすべてボタン入力で、調理や提供を直接書き換えることはしない。人の遊びやすさを決めるものではない。
#include <stdio.h>
#include <stdlib.h>
#include "sushi/sushi_result.h"
#include "sushi_bot.h"

struct Style
{
    const char *name;
    u16 interval, reaction, slipPercent;
    bool8 random;
};

static const struct Style sStyles[] =
{
    { "高速・ミスなし（4f間隔、反応0f）",       4,  0,  0, FALSE },
    { "通常（12f間隔、反応15f）",              12, 15,  0, FALSE },
    { "通常・押し間違い5%",                    12, 15,  5, FALSE },
    { "遅い（24f間隔、反応45f）",              24, 45,  0, FALSE },
    { "とても遅い（40f間隔、反応60f）",        40, 60,  0, FALSE },
    { "ランダム入力（12f間隔）",               12,  0,  0, TRUE },
};

int main(int argc, char **argv)
{
    u32 sessions = argc > 1 ? atoi(argv[1]) : 1000;
    u32 s, seed, i;

    printf("| 条件 | 売上 平均（最小〜最大） | 来店 | 会計 | 完了率 | 時間切れ | 未完了 | 注文ミス | 廃棄 | 調理枠の使用 | 完成待ち | 皿の平均 | 皿満杯 | 満席 | 最終売上 平均（最小〜最大） | コンボ分 | はやさ分 | 最大コンボ 平均（最大） | S | A | B | C | D | 未完了を除けばS |\n");
    printf("| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |\n");
    for (s = 0; s < ARRAY_COUNT(sStyles); s++)
    {
        const struct Style *style = &sStyles[s];
        double sales = 0, visitors = 0, completed = 0, timeouts = 0, unfinished = 0, mistakes = 0, discarded = 0;
        double busy = 0, stuck = 0, plates = 0, full = 0, house = 0, frames = 0;
        u32 min = 0xFFFFFFFF, max = 0, minTotal = 0xFFFFFFFF, maxTotal = 0, maxCombo = 0, lateS = 0;
        double total = 0, comboBonus = 0, speedBonus = 0, combo = 0;
        u32 ranks[SUSHI_RANK_COUNT] = { 0 };

        for (seed = 1; seed <= sessions; seed++)
        {
            struct SushiGame g;
            struct SushiBot bot;
            u32 f = 0, waiting;
            u16 key = 0;

            SushiLogic_Init(&g, seed);
            SushiBot_Init(&bot, style->interval, style->reaction, style->slipPercent, seed);
            while (g.phase == SUSHI_PHASE_PLAYING)
            {
                if (!style->random)
                    key = SushiBot_NextKeys(&bot, &g);
                else if (f % style->interval == 0)      // 休憩（START）と、閉店させる SELECT は押さない
                    key = 1 << (u32[]){ 0, 0, 0, 1, 4, 5, 6, 7, 8, 9 }[SushiBot_Random(&bot, 10)];
                else if (f % style->interval >= 2)
                    key = 0;
                f++;
                SushiLogic_Step(&g, key);
                for (i = 0; i < SUSHI_COOK_SLOTS; i++)
                {
                    busy += g.cook[i].state != SUSHI_COOK_EMPTY;
                    stuck += g.cook[i].state == SUSHI_COOK_DONE;
                }
                for (i = 0; i < SUSHI_PLATES; i++)
                    plates += g.plate[i] != SUSHI_KIND_NONE;
                full += SushiLogic_PlatesFull(&g);
                for (i = 0, waiting = 0; i < SUSHI_SEATS; i++)
                    waiting += g.seat[i].state != SUSHI_SEAT_EMPTY;
                house += waiting == SUSHI_SEATS;
                frames++;
            }
            sales += g.stats.sales;
            min = g.stats.sales < min ? g.stats.sales : min;
            max = g.stats.sales > max ? g.stats.sales : max;
            visitors += g.stats.visitors;
            completed += g.stats.completed;
            timeouts += g.stats.timeouts;
            unfinished += g.stats.unfinished;
            mistakes += g.stats.mistakes;
            discarded += g.stats.discarded;
            {
                struct SushiReport r;

                SushiReport_Make(&r, &g);
                total += r.totalSales;
                minTotal = r.totalSales < minTotal ? r.totalSales : minTotal;
                maxTotal = r.totalSales > maxTotal ? r.totalSales : maxTotal;
                comboBonus += g.stats.comboBonus;
                speedBonus += g.stats.speedBonus;
                combo += g.stats.maxCombo;
                maxCombo = g.stats.maxCombo > maxCombo ? g.stats.maxCombo : maxCombo;
                ranks[r.rank]++;
                // 参考: 閉店時に残っていた客を来店数から除いた場合の S
                lateS += SushiReport_Rank(g.stats.completed, g.stats.visitors - g.stats.unfinished, g.stats.mistakes, g.stats.timeouts) == SUSHI_RANK_S;
            }
        }
        printf("| %s | %.0f（%u〜%u） | %.1f | %.1f | %.1f%% | %.2f | %.2f | %.1f | %.2f | %.0f%% | %.1f%% | %.2f枚 | %.1f%% | %.1f%% | %.0f（%u〜%u） | %.0f | %.0f | %.1f（%u） | %.1f%% | %.1f%% | %.1f%% | %.1f%% | %.1f%% | %.1f%% |\n",
               style->name, sales / sessions, min, max, visitors / sessions, completed / sessions, 100 * completed / visitors,
               timeouts / sessions, unfinished / sessions, mistakes / sessions, discarded / sessions,
               100 * busy / frames / SUSHI_COOK_SLOTS, 100 * stuck / frames / SUSHI_COOK_SLOTS, plates / frames, 100 * full / frames, 100 * house / frames,
               total / sessions, minTotal, maxTotal, comboBonus / sessions, speedBonus / sessions, combo / sessions, maxCombo,
               100.0 * ranks[SUSHI_RANK_S] / sessions, 100.0 * ranks[SUSHI_RANK_A] / sessions, 100.0 * ranks[SUSHI_RANK_B] / sessions,
               100.0 * ranks[SUSHI_RANK_C] / sessions, 100.0 * ranks[SUSHI_RANK_D] / sessions, 100.0 * lateS / sessions);
    }
    return 0;
}
