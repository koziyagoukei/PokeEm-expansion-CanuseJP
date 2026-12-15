// Phase 5E・5F の試験: ラストオーダー（閉店の何フレーム前から新しい客を入れないか）の営業パラメータ。
// Phase 5F で標準を 300（両方の難易度）にした。0 は閉店まで入れる（Phase 4 公開版と同じ）。5・10・15秒は Phase 5E の比較の値。
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_result.h"
#include "sushi/sushi_session.h"
#include "sushi_trace.h"

static u32 sChecks, sFailures;
#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const u16 kLastOrders[] = { 0, SUSHI_SECONDS_TO_FRAMES(5), SUSHI_SECONDS_TO_FRAMES(10), SUSHI_SECONDS_TO_FRAMES(15), SUSHI_LAST_ORDER_FRAMES };

static void Start(struct SushiGame *g, u32 seed, u32 difficulty, u32 lastOrder)
{
    struct SushiDifficultyParams p = gSushiDifficulties[difficulty];

    p.lastOrderFrames = lastOrder;
    SushiLogic_InitWithParams(g, seed, difficulty, &p);
}

// Phase 5F: 標準は閉店300フレーム前のラストオーダー（両方の難易度）。0 にすれば Phase 5E までと同じに動く
static void Test_StandardLastOrder(void)
{
    static struct SushiGame a, b;
    u32 d, seed, style;

    printf("Test_StandardLastOrder\n");
    CHECK(SUSHI_LAST_ORDER_FRAMES == 300);
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    {
        u32 arrivedAfter = 0;
        bool32 sawBefore = FALSE;

        CHECK(gSushiDifficulties[d].lastOrderFrames == 300 && Sushi_DifficultyParams(d)->lastOrderFrames == 300);
        // ほかの値は変えていない
        CHECK(gSushiDifficulties[d].businessFrames == 5377 && gSushiDifficulties[d].firstArrivalFrames == 60);
        // 表から始めた営業: 残り301までは過ぎておらず、残り300から過ぎている。過ぎたあとは誰も来ない
        SushiLogic_InitDifficulty(&a, 77, d);
        CHECK(a.params.lastOrderFrames == 300);
        while (a.phase == SUSHI_PHASE_PLAYING)
        {
            bool32 passed = SushiLogic_LastOrderPassed(&a);
            CHECK(passed == (a.framesLeft <= 300) || sFailures > 100);
            sawBefore |= a.framesLeft == 301 && !passed;
            SushiLogic_Step(&a, 0);
            arrivedAfter += passed && (a.events & SUSHI_EV_ARRIVED);
        }
        CHECK(sawBefore && arrivedAfter == 0 && a.framesLeft == 0 && SushiLogic_LastOrderPassed(&a));
        // 表から始めるのと、300 を渡すのは1バイトも違わない。0 を渡すと別の営業になる
        for (seed = 1; seed <= 40; seed++)
            for (style = 0; style < 3; style++)
            {
                SushiLogic_InitDifficulty(&a, seed, d);
                Start(&b, seed, d, 300);
                CHECK(memcmp(&a, &b, sizeof(a)) == 0);
                CHECK(SushiTrace_Run(&a, seed, style) == SushiTrace_Run(&b, seed, style));
            }
        // 0 は「ラストオーダーなし」。閉店のあとも、過ぎたことにはならない
        Start(&b, 77, d, 0);
        while (b.phase == SUSHI_PHASE_PLAYING)
            SushiLogic_Step(&b, 0);
        CHECK(b.framesLeft == 0 && !SushiLogic_LastOrderPassed(&b));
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

                Start(&a, seed, d, 0);   // ラストオーダーなし（Phase 4 と同じ）と比べる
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
        // 標準の値で始め直せば、標準（300）に戻る
        SushiLogic_InitDifficulty(&g, 6, SUSHI_DIFFICULTY_NORMAL);
        CHECK(g.params.lastOrderFrames == 300 && !SushiLogic_LastOrderPassed(&g));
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

// 標準のラストオーダーのあと: 調理中の鮨は完成し、来ていた客には提供・会計・ボーナス・時間切れが通常どおり起きる。
// 自動操作の4つの速さ × 2つの難易度 × 250シードで、ラストオーダー後に起きたことを数え、毎営業の統計の整合を確かめる。
static void Test_AfterLastOrder(void)
{
    static const u16 styles[4][3] = { { 4, 0, 0 }, { 12, 15, 0 }, { 24, 45, 0 }, { 12, 15, 5 } };
    static struct SushiGame g;
    u32 d, s, seed, cookDone = 0, served = 0, completed = 0, timeouts = 0, bonus = 0, wrong = 0, games = 0;

    printf("Test_AfterLastOrder\n");
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
        for (s = 0; s < 4; s++)
            for (seed = 1; seed <= 250; seed++)
            {
                struct SushiBot bot;
                u32 bonusAt = 0, salesAt = 0;
                bool32 passed = FALSE;

                SushiLogic_InitDifficulty(&g, seed, d);
                SushiBot_Init(&bot, styles[s][0], styles[s][1], styles[s][2], seed);
                while (g.phase == SUSHI_PHASE_PLAYING)
                {
                    u32 sales = g.stats.sales;

                    if (!passed && SushiLogic_LastOrderPassed(&g))
                    {
                        passed = TRUE;
                        bonusAt = g.stats.comboBonus + g.stats.speedBonus;
                        salesAt = g.stats.sales;
                    }
                    SushiLogic_Step(&g, SushiBot_NextKeys(&bot, &g));
                    if (!passed)
                        continue;
                    CHECK(!(g.events & SUSHI_EV_ARRIVED));
                    cookDone += (g.events & SUSHI_EV_COOK_DONE) != 0;
                    served += (g.events & SUSHI_EV_SERVED) != 0;
                    completed += (g.events & SUSHI_EV_ORDER_COMPLETE) != 0;
                    timeouts += (g.events & SUSHI_EV_TIMED_OUT) != 0;
                    wrong += (g.events & SUSHI_EV_SERVE_WRONG) != 0;
                    // 基本売上は会計のフレームだけ増え、増えるのは1人分の注文の値段（1貫 100円〜3貫 540円）
                    if (g.stats.sales != sales)
                        CHECK((g.events & SUSHI_EV_ORDER_COMPLETE) && g.stats.sales - sales >= 100 && g.stats.sales - sales <= 540);
                    // 待ち時間は縮めない（最大値は難易度の値のまま）
                    {
                        u32 i;
                        for (i = 0; i < SUSHI_SEATS; i++)
                            if (g.seat[i].state == SUSHI_SEAT_WAITING)
                                CHECK(g.seat[i].patienceMax == g.params.patienceFrames || sFailures > 100);
                    }
                }
                CHECK(passed && g.framesLeft == 0);
                CHECK(g.stats.visitors == g.stats.completed + g.stats.timeouts + g.stats.unfinished);
                CHECK(SushiLogic_TotalSales(&g.stats) == g.stats.sales + g.stats.comboBonus + g.stats.speedBonus);
                CHECK(g.stats.sales >= salesAt);
                bonus += g.stats.comboBonus + g.stats.speedBonus > bonusAt;
                games++;
            }
    printf("  ラストオーダー後（%u 営業）: 調理完了 %u、提供 %u、会計 %u、時間切れ %u、注文ミス %u、ボーナスが増えた営業 %u\n",
           games, cookDone, served, completed, timeouts, wrong, bonus);
    CHECK(cookDone > 0 && served > 0 && completed > 0 && timeouts > 0 && bonus > 0);
}

// 再挑戦・難易度の変更: 前の営業がラストオーダーを過ぎていても、次の営業は来店できる状態から始まる。ハイスコアは標準の営業で更新される
static void Test_RetryAndDifficulty(void)
{
    static struct SushiGame g, fresh;
    struct SushiSession session;
    struct SushiRecord record;
    struct SushiReport rep;
    u32 round, best[SUSHI_DIFFICULTY_COUNT] = { 0 }, updates = 0;

    printf("Test_RetryAndDifficulty\n");
    memset(&record, 0, sizeof(record));
    SushiRecord_Prepare(&record);
    SushiSession_Init(&session);
    for (round = 0; round < 12; round++)
    {
        u32 d = (round / 3) % SUSHI_DIFFICULTY_COUNT, seed;
        struct SushiBot bot;

        SushiSession_SetDifficulty(&session, &record, d);
        seed = SushiSession_NextSeed(&session, round * 7919u);
        SushiLogic_InitDifficulty(&g, seed, session.difficulty);
        SushiLogic_InitDifficulty(&fresh, seed, d);
        CHECK(memcmp(&g, &fresh, sizeof(g)) == 0 && g.difficulty == d);
        CHECK(!SushiLogic_LastOrderPassed(&g) && g.params.lastOrderFrames == 300 && g.framesLeft == 5377);
        CHECK(memcmp(&g.params, &gSushiDifficulties[d], sizeof(g.params)) == 0);
        SushiBot_Init(&bot, round % 2 ? 4 : 12, round % 2 ? 0 : 15, 0, seed);
        while (g.phase == SUSHI_PHASE_PLAYING)
            SushiLogic_Step(&g, SushiBot_NextKeys(&bot, &g));
        CHECK(SushiLogic_LastOrderPassed(&g));
        SushiReport_Make(&rep, &g);
        CHECK(rep.finished && rep.difficulty == d);
        {
            bool32 higher = rep.totalSales > best[d];
            bool32 updated = SushiRecord_Submit(&record, &rep);
            CHECK(updated == higher);
            if (higher)
                best[d] = rep.totalSales, updates++;
        }
        CHECK(SushiRecord_Best(&record, 0) == best[0] && SushiRecord_Best(&record, 1) == best[1]);
    }
    CHECK(updates >= 2 && best[0] > 0 && best[1] > 0);
}

int main(void)
{
    Test_StandardLastOrder();
    Test_AfterLastOrder();
    Test_RetryAndDifficulty();
    Test_Boundary();
    Test_StopAndContinue();
    Test_PatienceUntouched();
    Test_Pause();
    Test_Retry();
    printf("%u checks, %u failures\n", sChecks, sFailures);
    return sFailures != 0;
}
