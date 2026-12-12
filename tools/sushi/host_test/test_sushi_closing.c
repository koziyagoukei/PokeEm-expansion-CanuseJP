// Phase 5E の試験: ラストオーダー（閉店の何フレーム前から新しい客を入れないか）の営業パラメータ。
// 標準は 0（閉店まで入れる、Phase 4 公開版と同じ）。比較用の値は試験と比較の道具（closing_compare.c）だけで使う。
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_result.h"
#include "sushi/sushi_session.h"
#include "sushi_trace.h"

static u32 sChecks, sFailures;
#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const u16 kLastOrders[] = { 0, SUSHI_SECONDS_TO_FRAMES(5), SUSHI_SECONDS_TO_FRAMES(10), SUSHI_SECONDS_TO_FRAMES(15) };

static void Start(struct SushiGame *g, u32 seed, u32 difficulty, u32 lastOrder)
{
    struct SushiDifficultyParams p = gSushiDifficulties[difficulty];

    p.lastOrderFrames = lastOrder;
    SushiLogic_InitWithParams(g, seed, difficulty, &p);
}

// 標準の値は 0 のままで、通常の遊び（難易度の表から始める）には比較用の値が入らない
static void Test_StandardIsUnchanged(void)
{
    static struct SushiGame a, b;
    u32 d, seed, style;

    printf("Test_StandardIsUnchanged\n");
    CHECK(SUSHI_LAST_ORDER_FRAMES == 0);
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    {
        CHECK(gSushiDifficulties[d].lastOrderFrames == 0 && Sushi_DifficultyParams(d)->lastOrderFrames == 0);
        // 表から始めた営業では、最後のフレームまでラストオーダーにならない
        SushiLogic_InitDifficulty(&a, 77, d);
        while (a.phase == SUSHI_PHASE_PLAYING)
        {
            CHECK(!SushiLogic_LastOrderPassed(&a) || sFailures > 100);
            SushiLogic_Step(&a, 0);
        }
        // 0 は「ラストオーダーなし」。閉店のあとも、過ぎたことにはならない
        CHECK(a.framesLeft == 0 && !SushiLogic_LastOrderPassed(&a));
        // 0 を渡すのと、表から始めるのは1バイトも違わない。営業の並びも同じ
        for (seed = 1; seed <= 40; seed++)
            for (style = 0; style < 3; style++)
            {
                SushiLogic_InitDifficulty(&a, seed, d);
                Start(&b, seed, d, 0);
                CHECK(memcmp(&a, &b, sizeof(a)) == 0);
                CHECK(SushiTrace_Run(&a, seed, style) == SushiTrace_Run(&b, seed, style));
            }
    }
}

// 境界: 来店の時刻を決めて、残りが L+1 なら入り、L なら入らない
static void Test_Boundary(void)
{
    static struct SushiGame g;
    struct SushiDifficultyParams p = gSushiDifficulties[SUSHI_DIFFICULTY_NORMAL];
    u32 i, L, k;

    printf("Test_Boundary\n");
    for (i = 1; i < ARRAY_COUNT(kLastOrders); i++)
    {
        L = kLastOrders[i];
        for (k = 0; k < 2; k++)
        {
            u32 steps;

            p.lastOrderFrames = L;
            // 最初の来店は firstArrivalFrames 回目の Step。そのときの残りは businessFrames - (first - 1)
            p.firstArrivalFrames = p.businessFrames - L + k;   // k=0: 残り L+1、k=1: 残り L
            SushiLogic_InitWithParams(&g, 9, SUSHI_DIFFICULTY_NORMAL, &p);
            for (steps = 1; steps < p.firstArrivalFrames; steps++)
                SushiLogic_Step(&g, 0);
            CHECK(g.stats.visitors == 0 && g.framesLeft == (k == 0 ? L + 1 : L));
            CHECK(SushiLogic_LastOrderPassed(&g) == (k == 1));
            SushiLogic_Step(&g, 0);
            CHECK(g.stats.visitors == (k == 0 ? 1u : 0u));
            CHECK(((g.events & SUSHI_EV_ARRIVED) != 0) == (k == 0));
            // そのあと閉店まで、新しい客は来ない（k=0 の客の1人だけ）。
            // 客のいない k=1 では、止めている間に乱数を引かない（来店の間隔を引き直さない）
            {
                u32 rng = g.rngState;
                while (g.phase == SUSHI_PHASE_PLAYING)
                    SushiLogic_Step(&g, 0);
                CHECK(g.stats.visitors == (k == 0 ? 1u : 0u));
                if (k == 1)
                    CHECK(g.rngState == rng);
            }
        }
    }
}

// ラストオーダーまでは、標準と毎フレーム同じに進む。過ぎたら新しい客は来ず、来ていた客には提供と会計が続く
static void Test_StopAndContinue(void)
{
    static struct SushiGame a, b;
    u32 d, i, seed;
    u32 servedAfter = 0, completedAfter = 0, salesAfter = 0, games = 0;

    printf("Test_StopAndContinue\n");
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
        for (i = 1; i < ARRAY_COUNT(kLastOrders); i++)
            for (seed = 1; seed <= 60; seed++)
            {
                struct SushiBot ba, bb;
                u32 L = kLastOrders[i], visitorsAtStop = 0, completedAtStop = 0, salesAtStop = 0, servedAtStop = 0;
                bool32 stopped = FALSE;

                SushiLogic_InitDifficulty(&a, seed, d);
                Start(&b, seed, d, L);
                SushiBot_Init(&ba, 12, 15, 0, seed);
                SushiBot_Init(&bb, 12, 15, 0, seed);
                while (b.phase == SUSHI_PHASE_PLAYING)
                {
                    u16 ka = SushiBot_NextKeys(&ba, &a), kb = SushiBot_NextKeys(&bb, &b);

                    if (!stopped && b.framesLeft <= L)
                    {
                        stopped = TRUE;
                        visitorsAtStop = b.stats.visitors;
                        completedAtStop = b.stats.completed;
                        salesAtStop = b.stats.sales;
                        servedAtStop = b.stats.sushiServed;
                        // ここまでは標準と同じ（同じ入力、同じ状態）
                        CHECK(ka == kb && SushiTrace_Frame(0, &a) == SushiTrace_Frame(0, &b));
                        CHECK(memcmp(&a.stats, &b.stats, sizeof(a.stats)) == 0 && a.rngState == b.rngState);
                    }
                    if (!stopped)
                        CHECK(ka == kb && SushiTrace_Frame(0, &a) == SushiTrace_Frame(0, &b));
                    SushiLogic_Step(&a, ka);
                    SushiLogic_Step(&b, kb);
                    if (stopped)
                        CHECK(!(b.events & SUSHI_EV_ARRIVED));
                }
                CHECK(stopped && b.stats.visitors == visitorsAtStop);
                // 閉店のときの統計: 来た客 = 会計 + 時間切れ + 閉店時に残っていた客（退店中の客は会計か時間切れに数え済み）
                CHECK(b.stats.visitors == b.stats.completed + b.stats.timeouts + b.stats.unfinished);
                CHECK(a.stats.visitors == a.stats.completed + a.stats.timeouts + a.stats.unfinished);
                CHECK(b.stats.visitors <= a.stats.visitors);
                CHECK(SushiLogic_TotalSales(&b.stats) == b.stats.sales + b.stats.comboBonus + b.stats.speedBonus);
                servedAfter += b.stats.sushiServed - servedAtStop;
                completedAfter += b.stats.completed - completedAtStop;
                salesAfter += b.stats.sales - salesAtStop;
                games++;
            }
    printf("  ラストオーダー後の提供 %u 貫、会計 %u 人、基本売上 %u 円（%u 営業）\n", servedAfter, completedAfter, salesAfter, games);
    CHECK(servedAfter > games && completedAfter > games / 2 && salesAfter > 0);
}

// 来ていた客の待ち時間は縮めない。ラストオーダーの前後で、残りの待ち時間の減り方は1フレームに1
static void Test_PatienceUntouched(void)
{
    static struct SushiGame g;
    u32 i, before[SUSHI_SEATS], checked = 0;

    printf("Test_PatienceUntouched\n");
    Start(&g, 31, SUSHI_DIFFICULTY_NORMAL, kLastOrders[3]);
    while (g.phase == SUSHI_PHASE_PLAYING)
    {
        for (i = 0; i < SUSHI_SEATS; i++)
            before[i] = g.seat[i].state == SUSHI_SEAT_WAITING ? g.seat[i].patience : 0xFFFF;
        SushiLogic_Step(&g, 0);
        for (i = 0; i < SUSHI_SEATS; i++)
            if (before[i] != 0xFFFF && before[i] > 1 && g.seat[i].state == SUSHI_SEAT_WAITING)
            {
                CHECK(g.seat[i].patience == before[i] - 1 && g.seat[i].patienceMax == SUSHI_PATIENCE_FRAMES);
                checked += SushiLogic_LastOrderPassed(&g);
            }
    }
    CHECK(checked > 100);
}

// 休憩中は時間が止まるので、ラストオーダーの時刻も動かない。休憩の長さと場所によらず、同じ営業になる
static void Test_Pause(void)
{
    static struct SushiGame a, b;
    u32 i, seed, pauseAt, n;

    printf("Test_Pause\n");
    for (seed = 1; seed <= 20; seed++)
        for (i = 1; i < ARRAY_COUNT(kLastOrders); i++)
        {
            u32 L = kLastOrders[i], ha = 2166136261u, hb = 2166136261u;

            Start(&a, seed, SUSHI_DIFFICULTY_NORMAL, L);
            Start(&b, seed, SUSHI_DIFFICULTY_NORMAL, L);
            pauseAt = SUSHI_BUSINESS_FRAMES - L - 3 + seed % 6;   // ラストオーダーのすぐ前後で休む
            while (a.phase == SUSHI_PHASE_PLAYING)
            {
                SushiLogic_Step(&a, 0);
                ha = SushiTrace_Frame(ha, &a);
            }
            for (n = 0; b.phase == SUSHI_PHASE_PLAYING || b.phase == SUSHI_PHASE_PAUSED; n++)
            {
                if (b.frameCount == pauseAt && b.phase == SUSHI_PHASE_PLAYING && n < 10000)
                {
                    u32 left = b.framesLeft, visitors = b.stats.visitors, k;
                    bool32 passed = SushiLogic_LastOrderPassed(&b);

                    SushiLogic_Step(&b, SUSHI_KEY_START);   // 休憩
                    for (k = 0; k < 300 + seed * 7; k++)
                        SushiLogic_Step(&b, (k & 1) ? 0 : SUSHI_KEY_RIGHT);
                    CHECK(b.phase == SUSHI_PHASE_PAUSED && b.framesLeft == left && b.stats.visitors == visitors);
                    CHECK(SushiLogic_LastOrderPassed(&b) == passed);
                    SushiLogic_Step(&b, 0);
                    SushiLogic_Step(&b, SUSHI_KEY_START);   // 再開
                    SushiLogic_Step(&b, 0);
                    hb = SushiTrace_Frame(hb, &b);   // 再開の後のフレーム（休憩の前の1フレームに相当）
                    n += 10000;
                    continue;
                }
                SushiLogic_Step(&b, 0);
                if (b.phase == SUSHI_PHASE_PLAYING || b.phase == SUSHI_PHASE_CLOSED)
                    hb = SushiTrace_Frame(hb, &b);
            }
            CHECK(a.stats.visitors == b.stats.visitors && a.stats.timeouts == b.stats.timeouts && a.stats.unfinished == b.stats.unfinished);
            CHECK(a.rngState == b.rngState);
        }
}

// もういちど（同じ値で初期化し直す）では、前の営業のラストオーダーの状態が残らない
static void Test_Retry(void)
{
    static struct SushiGame g, fresh;
    struct SushiSession s;
    struct SushiRecord r;
    struct SushiReport rep;
    u32 i, best;

    printf("Test_Retry\n");
    memset(&r, 0, sizeof(r));
    SushiRecord_Prepare(&r);
    SushiSession_Init(&s);
    for (i = 1; i < ARRAY_COUNT(kLastOrders); i++)
    {
        Start(&g, 5, SUSHI_DIFFICULTY_NORMAL, kLastOrders[i]);
        while (g.phase == SUSHI_PHASE_PLAYING)
            SushiLogic_Step(&g, 0);
        CHECK(SushiLogic_LastOrderPassed(&g));
        Start(&g, 6, SUSHI_DIFFICULTY_NORMAL, kLastOrders[i]);
        Start(&fresh, 6, SUSHI_DIFFICULTY_NORMAL, kLastOrders[i]);
        CHECK(memcmp(&g, &fresh, sizeof(g)) == 0 && !SushiLogic_LastOrderPassed(&g) && g.framesLeft == SUSHI_BUSINESS_FRAMES);
        // 標準の値で始め直せば、標準に戻る
        SushiLogic_InitDifficulty(&g, 6, SUSHI_DIFFICULTY_NORMAL);
        CHECK(g.params.lastOrderFrames == 0);
    }
    // ハイスコア: 記録は営業の報告だけを見る。比較用の営業を記録に渡さない限り、記録は変わらない
    best = r.bestSales[SUSHI_DIFFICULTY_NORMAL];
    Start(&g, 8, SUSHI_DIFFICULTY_NORMAL, kLastOrders[2]);
    while (g.phase == SUSHI_PHASE_PLAYING)
        SushiLogic_Step(&g, 0);
    SushiReport_Make(&rep, &g);
    CHECK(rep.finished && r.bestSales[SUSHI_DIFFICULTY_NORMAL] == best && r.bestSales[SUSHI_DIFFICULTY_EASY] == 0);
    CHECK(rep.difficulty == SUSHI_DIFFICULTY_NORMAL);
}

int main(void)
{
    Test_StandardIsUnchanged();
    Test_Boundary();
    Test_StopAndContinue();
    Test_PatienceUntouched();
    Test_Pause();
    Test_Retry();
    printf("%u checks, %u failures\n", sChecks, sFailures);
    return sFailures != 0;
}
