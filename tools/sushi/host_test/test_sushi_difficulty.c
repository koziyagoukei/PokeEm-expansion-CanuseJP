// Phase 5A の試験: 難易度の表、ふつうが Phase 4 公開版と同じに動くこと、難易度別の注文、
// 難易度別のハイスコア、難易度を変えたあとの初期化、難易度の画面の操作。
// Phase 5A-2 で難易度を「やさしい」（5A の初級）と「ふつう」（5A の中級）の2つにした。
// 上級だけを見ていた確認は、除いた理由とともに phase5a2_report.md に記録してある。
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_session.h"
#include "sushi_trace.h"

static u32 sChecks, sFailures;
#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

// Phase 4 公開版（3adf5d71）のロジックで SushiTrace_Run を seed 1〜300 に流したときの値。
// 中級の挙動を変えたらここが合わなくなる。値を直すときは、理由と公開版との比較を報告書に書くこと。
// Phase 5F でラストオーダー（閉店300フレーム前）を標準にした。ラストオーダーを 0 にした営業の値では、今もこの値と一致する
// （ラストオーダーのほかは Phase 4・5A から変わっていない）。標準の値での値は sPhase5F*Trace に記録した。
static const u32 sPhase4Trace[3] = { 0x1FD2ACFC, 0x958A8238, 0x1528A024 };
// Phase 5A（31fd43bd）の初級で同じことをしたときの値。「やさしい」は 5A の初級と同じに動く。
static const u32 sPhase5AEasyTrace[3] = { 0x88E84C4D, 0xD49EA8AB, 0xB593EA22 };
// Phase 5F の標準（ラストオーダー300フレーム）で同じことをしたときの値（ふつう、やさしい）。
static const u32 sPhase5FTrace[3] = { 0x24762A8E, 0x6CD8263C, 0x1F399F2B };
static const u32 sPhase5FEasyTrace[3] = { 0xB9DD0D9C, 0x99508300, 0x552412F4 };
#define TRACE_SEEDS 300
#define NO_LAST_ORDER 2   // legacyInit の代わりに渡す: 難易度の表の値で、ラストオーダーだけ 0 にする

static u32 TraceAll(u32 difficulty, u32 style, u32 legacyInit)
{
    u32 seed, h = 2166136261u;

    for (seed = 1; seed <= TRACE_SEEDS; seed++)
    {
        static struct SushiGame g;

        if (legacyInit == NO_LAST_ORDER)
        {
            struct SushiDifficultyParams p = gSushiDifficulties[difficulty];
            p.lastOrderFrames = 0;
            SushiLogic_InitWithParams(&g, seed, difficulty, &p);
        }
        else if (legacyInit)
            SushiLogic_Init(&g, seed);
        else
            SushiLogic_InitDifficulty(&g, seed, difficulty);
        h = SushiTrace_Mix(h, SushiTrace_Run(&g, seed, style));
    }
    return h;
}

static void Press(struct SushiGame *g, u16 key)
{
    SushiLogic_Step(g, key);
    SushiLogic_Step(g, 0);
}

static void Test_DifficultyTable(void)
{
    const struct SushiDifficultyParams *e = &gSushiDifficulties[SUSHI_DIFFICULTY_EASY];
    const struct SushiDifficultyParams *n = &gSushiDifficulties[SUSHI_DIFFICULTY_NORMAL];
    u32 d;

    printf("Test_DifficultyTable\n");
    // 中級は Phase 4 の設定値そのもの
    CHECK(n->businessFrames == 5377 && n->firstArrivalFrames == 60 && n->arrivalMinFrames == 180 && n->arrivalMaxFrames == 300);
    CHECK(n->patienceFrames == 1200 && n->orderMin == 1 && n->orderMax == 3);
    CHECK(n->businessFrames == SUSHI_BUSINESS_FRAMES && n->patienceFrames == SUSHI_PATIENCE_FRAMES);
    // やさしい（Phase 5A の初級の値）
    CHECK(e->businessFrames == 5377 && e->arrivalMinFrames == 300 && e->arrivalMaxFrames == 420 && e->patienceFrames == 1800 && e->orderMin == 1 && e->orderMax == 2);
    CHECK(e->firstArrivalFrames == 60);
    // ラストオーダー（Phase 5F で採用）: 両方とも閉店300フレーム前
    CHECK(e->lastOrderFrames == 300 && n->lastOrderFrames == 300 && SUSHI_LAST_ORDER_FRAMES == 300);
    // 難易度は2つ（Phase 5A-2）
    CHECK(SUSHI_DIFFICULTY_COUNT == 2 && SUSHI_DIFFICULTY_EASY == 0 && SUSHI_DIFFICULTY_NORMAL == 1 && SUSHI_DIFFICULTY_DEFAULT == SUSHI_DIFFICULTY_NORMAL);
    CHECK(sizeof(gSushiDifficulties) == 2 * sizeof(gSushiDifficulties[0]));
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    {
        const struct SushiDifficultyParams *p = &gSushiDifficulties[d];
        struct SushiGame g;

        CHECK(p->orderMin >= 1 && p->orderMin <= p->orderMax && p->orderMax <= SUSHI_MAX_ORDER);
        CHECK(p->arrivalMinFrames >= 1 && p->arrivalMinFrames <= p->arrivalMaxFrames && p->patienceFrames > 0);
        CHECK(SUSHI_FRAMES_TO_SECONDS_CEIL(p->businessFrames) == 90);   // 営業時間は90秒のまま
        // 初期化で難易度の値が使われる
        SushiLogic_InitDifficulty(&g, 5, d);
        CHECK(g.difficulty == d && memcmp(&g.params, p, sizeof(*p)) == 0);
        CHECK(g.framesLeft == p->businessFrames && g.arrivalTimer == p->firstArrivalFrames && SushiLogic_SecondsLeft(&g) == 90);
    }
}

static void Test_NormalMatchesPhase4(void)
{
    u32 style;

    printf("Test_NormalMatchesPhase4\n");
    for (style = 0; style < 3; style++)
    {
        u32 legacy = TraceAll(0, style, TRUE);
        u32 normal = TraceAll(SUSHI_DIFFICULTY_NORMAL, style, FALSE);
        u32 easy = TraceAll(SUSHI_DIFFICULTY_EASY, style, FALSE);

        // ラストオーダーを 0 にすれば、ふつうは Phase 4、やさしいは 5A の初級と同じに動く
        CHECK(TraceAll(SUSHI_DIFFICULTY_NORMAL, style, NO_LAST_ORDER) == sPhase4Trace[style]);
        CHECK(TraceAll(SUSHI_DIFFICULTY_EASY, style, NO_LAST_ORDER) == sPhase5AEasyTrace[style]);
        // 標準（ラストオーダー300）は、それとは違う動きになり、記録した値と一致する
        CHECK(legacy == normal && normal != sPhase4Trace[style] && easy != sPhase5AEasyTrace[style]);
        CHECK(normal == sPhase5FTrace[style] && easy == sPhase5FEasyTrace[style]);
        printf("  %u: ふつう 0x%08X、やさしい 0x%08X\n", style, normal, easy);
        // やさしいは別の動きになる（表が実際に効いている）
        CHECK(easy != normal);
    }
}

// Phase 5A-2: 除いた上級（番号2）が、どこからも参照されないこと
static void Test_RemovedHard(void)
{
    static struct SushiGame g, ref;
    struct SushiRecord record;
    struct SushiSession s;
    struct SushiDifficultyMenu m;
    struct SushiReport r;
    u32 i;

    printf("Test_RemovedHard\n");
    CHECK(Sushi_ValidDifficulty(2) == SUSHI_DIFFICULTY_NORMAL);
    CHECK(Sushi_DifficultyParams(2) == &gSushiDifficulties[SUSHI_DIFFICULTY_NORMAL]);
    // 上級の値（来店120〜180、待ち720、注文2〜3）を持つ難易度は無い
    for (i = 0; i < SUSHI_DIFFICULTY_COUNT; i++)
        CHECK(gSushiDifficulties[i].patienceFrames != 720 && gSushiDifficulties[i].arrivalMinFrames != 120 && gSushiDifficulties[i].orderMin != 2);
    // 2 で始めても「ふつう」と1バイトも違わない
    SushiLogic_InitDifficulty(&ref, 7, SUSHI_DIFFICULTY_NORMAL);
    memset(&g, 0xA5, sizeof(g));
    SushiLogic_InitDifficulty(&g, 7, 2);
    CHECK(memcmp(&g, &ref, sizeof(g)) == 0 && g.difficulty == SUSHI_DIFFICULTY_NORMAL);
    // 記録に上級が最後の難易度として残っていても、ふつうから始まる
    SushiRecord_Init(&record);
    record.lastDifficulty = 2;
    SushiRecord_Prepare(&record);
    CHECK(record.lastDifficulty == SUSHI_DIFFICULTY_NORMAL);
    SushiSession_Init(&s);
    SushiSession_SetDifficulty(&s, &record, 2);
    CHECK(s.difficulty == SUSHI_DIFFICULTY_NORMAL && record.lastDifficulty == SUSHI_DIFFICULTY_NORMAL);
    SushiDifficultyMenu_Init(&m, 2);
    CHECK(m.cursor == SUSHI_DIFFICULTY_NORMAL);
    // 上級の成績は、どの記録も変えない
    memset(&r, 0, sizeof(r));
    r.finished = TRUE;
    r.totalSales = 50000;
    r.difficulty = 2;
    CHECK(!SushiRecord_Submit(&record, &r) && record.bestSales[0] == 0 && record.bestSales[1] == 0);
    CHECK(SushiRecord_Best(&record, 2) == record.bestSales[SUSHI_DIFFICULTY_NORMAL]);
    // 記録は2つ分だけ
    CHECK(ARRAY_COUNT(record.bestSales) == 2);
}

// Phase 5A-2: 値を外から渡して始める入口。将来、店の成長で値を作るときに使う。
// 難易度の表の値を渡せば、表から始めたのと1バイトも違わない。違う値を渡せば、その値で動く
static void Test_InitWithParams(void)
{
    static struct SushiGame a, b;
    struct SushiDifficultyParams p;
    struct SushiReport r;
    u32 d;

    printf("Test_InitWithParams\n");
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    {
        memset(&a, 0x11, sizeof(a));
        memset(&b, 0x77, sizeof(b));
        SushiLogic_InitDifficulty(&a, 321, d);
        SushiLogic_InitWithParams(&b, 321, d, &gSushiDifficulties[d]);
        CHECK(memcmp(&a, &b, sizeof(a)) == 0);
    }
    p = gSushiDifficulties[SUSHI_DIFFICULTY_NORMAL];
    p.patienceFrames = 900;
    p.orderMin = p.orderMax = 2;
    SushiLogic_InitWithParams(&b, 321, SUSHI_DIFFICULTY_NORMAL, &p);
    p.patienceFrames = 1;   // 渡した値は写しなので、あとで変えても影響しない
    CHECK(b.params.patienceFrames == 900 && gSushiDifficulties[SUSHI_DIFFICULTY_NORMAL].patienceFrames == 1200);
    {
        u32 i, waiting = 0, bad = 0;

        while (b.phase == SUSHI_PHASE_PLAYING && b.frameCount < 2000)
        {
            SushiLogic_Step(&b, 0);
            for (i = 0; i < SUSHI_SEATS; i++)
            {
                if (b.seat[i].state != SUSHI_SEAT_WAITING)
                    continue;
                waiting++;
                bad += b.seat[i].orderCount != 2 || b.seat[i].patienceMax != 900;
            }
        }
        CHECK(waiting > 0 && bad == 0 && b.stats.timeouts > 0);
    }
    SushiReport_Make(&r, &b);
    CHECK(r.difficulty == SUSHI_DIFFICULTY_NORMAL);
}

static void Test_InvalidDifficulty(void)
{
    static const u32 bad[] = { SUSHI_DIFFICULTY_COUNT, 4, 0x7F, 0xFF, 0x100, 0xFFFFFFFF };
    static struct SushiGame g, ref;
    struct SushiRecord record;
    struct SushiSession s;
    struct SushiDifficultyMenu m;
    struct SushiReport r;
    u32 i;

    printf("Test_InvalidDifficulty\n");
    SushiLogic_InitDifficulty(&ref, 99, SUSHI_DIFFICULTY_NORMAL);
    SushiRecord_Init(&record);
    for (i = 0; i < ARRAY_COUNT(bad); i++)
    {
        CHECK(Sushi_ValidDifficulty(bad[i]) == SUSHI_DIFFICULTY_NORMAL);
        CHECK(Sushi_DifficultyParams(bad[i]) == &gSushiDifficulties[SUSHI_DIFFICULTY_NORMAL]);
        memset(&g, 0xA5, sizeof(g));
        SushiLogic_InitDifficulty(&g, 99, bad[i]);
        CHECK(memcmp(&g, &ref, sizeof(g)) == 0);   // 中級と1バイトも違わない
        SushiSession_Init(&s);
        SushiSession_SetDifficulty(&s, &record, bad[i]);
        CHECK(s.difficulty == SUSHI_DIFFICULTY_NORMAL && record.lastDifficulty == SUSHI_DIFFICULTY_NORMAL);
        SushiDifficultyMenu_Init(&m, bad[i]);
        CHECK(m.cursor == SUSHI_DIFFICULTY_NORMAL);
        CHECK(SushiRecord_Best(&record, bad[i]) == record.bestSales[SUSHI_DIFFICULTY_NORMAL]);
        // 範囲外の難易度の成績では、どの記録も変えない
        memset(&r, 0, sizeof(r));
        r.finished = TRUE;
        r.totalSales = 50000;
        r.difficulty = bad[i] & 0xFF;
        if (r.difficulty < SUSHI_DIFFICULTY_COUNT)
            continue;
        CHECK(!SushiRecord_Submit(&record, &r));
        CHECK(record.bestSales[0] == 0 && record.bestSales[1] == 0);
    }
    // 記録に壊れた難易度が入っていても、ふつうに直す
    record.lastDifficulty = 200;
    SushiRecord_Prepare(&record);
    CHECK(record.lastDifficulty == SUSHI_DIFFICULTY_NORMAL);
}

static void Test_OrdersByDifficulty(void)
{
    u32 d, style;

    printf("Test_OrdersByDifficulty\n");
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    {
        const struct SushiDifficultyParams *p = &gSushiDifficulties[d];
        u32 countSeen[SUSHI_MAX_ORDER + 1] = { 0 }, kindSeen[SUSHI_KIND_COUNT] = { 0 };
        u32 gapMin = 0xFFFF, gapMax = 0, bad = 0, orders = 0, seed, i, k;

        for (style = 0; style < 3; style++)
        for (seed = 1; seed <= 200; seed++)
        {
            struct SushiGame g;
            struct SushiBot bot;
            u32 f = 0, firstArrival = 0;
            u16 key = 0;

            SushiLogic_InitDifficulty(&g, seed * 7 + style, d);
            SushiBot_Init(&bot, style == 0 ? 4 : 12, style == 1 ? 15 : 0, 0, seed);
            while (g.phase == SUSHI_PHASE_PLAYING)
            {
                if (style != 2)
                    key = SushiBot_NextKeys(&bot, &g);
                else
                    key = (f % 12 < 2) ? (1 << ((u32[]){ 0, 0, 1, 4, 5, 6, 7, 8, 9 }[SushiBot_Random(&bot, 9)])) : 0;
                f++;
                SushiLogic_Step(&g, key);
                if ((g.events & SUSHI_EV_ARRIVED) && firstArrival == 0)
                {
                    firstArrival = g.frameCount;
                    bad += firstArrival != p->firstArrivalFrames;
                }
                if (g.events & SUSHI_EV_ARRIVED)
                {
                    // 次の来店までの間隔は、表の範囲から選ばれる
                    gapMin = g.arrivalTimer < gapMin ? g.arrivalTimer : gapMin;
                    gapMax = g.arrivalTimer > gapMax ? g.arrivalTimer : gapMax;
                }
                for (i = 0; i < SUSHI_SEATS; i++)
                {
                    const struct SushiCustomer *c = &g.seat[i];

                    if (c->state != SUSHI_SEAT_WAITING)
                        continue;
                    bad += c->orderCount < p->orderMin || c->orderCount > p->orderMax;
                    bad += c->patienceMax != p->patienceFrames || c->patience > p->patienceFrames;
                    if (c->patience == p->patienceFrames)   // 注文した直後のフレーム
                    {
                        orders++;
                        countSeen[c->orderCount]++;
                        for (k = 0; k < c->orderCount; k++)
                            kindSeen[c->order[k]]++;
                        for (k = c->orderCount; k < SUSHI_MAX_ORDER; k++)
                            bad += c->order[k] != SUSHI_KIND_NONE;
                    }
                }
            }
            bad += g.frameCount != p->businessFrames;
        }
        CHECK(bad == 0);
        CHECK(gapMin == p->arrivalMinFrames && gapMax == p->arrivalMaxFrames);
        for (k = 0; k <= SUSHI_MAX_ORDER; k++)
            CHECK((countSeen[k] > 0) == (k >= p->orderMin && k <= p->orderMax));
        CHECK(kindSeen[SUSHI_KIND_NONE] == 0);
        for (k = SUSHI_KIND_NONE + 1; k < SUSHI_KIND_COUNT; k++)
            CHECK(kindSeen[k] > 0);
        printf("  %u: 注文 %u 件（1かん %u / 2かん %u / 3かん %u）\n", d, orders, countSeen[1], countSeen[2], countSeen[3]);
    }
}

static void Test_HighScoreByDifficulty(void)
{
    static struct SushiRecord zero;
    struct SushiRecord record;
    struct SushiReport r;
    u32 d;

    printf("Test_HighScoreByDifficulty\n");
    // 起動直後（EWRAM が0）の記録は、初回の準備で中級・記録なしになる
    memset(&zero, 0, sizeof(zero));
    SushiRecord_Prepare(&zero);
    CHECK(zero.initialized && zero.lastDifficulty == SUSHI_DIFFICULTY_NORMAL);
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
        CHECK(zero.bestSales[d] == 0 && SushiRecord_Best(&zero, d) == 0);
    // 2回目以降の準備では何も変えない
    zero.bestSales[SUSHI_DIFFICULTY_EASY] = 77;
    zero.lastDifficulty = SUSHI_DIFFICULTY_EASY;
    SushiRecord_Prepare(&zero);
    CHECK(zero.bestSales[SUSHI_DIFFICULTY_EASY] == 77 && zero.lastDifficulty == SUSHI_DIFFICULTY_EASY);

    SushiRecord_Init(&record);
    memset(&r, 0, sizeof(r));
    r.finished = TRUE;
    r.difficulty = SUSHI_DIFFICULTY_EASY;
    r.totalSales = 3000;
    CHECK(SushiRecord_Submit(&record, &r));
    CHECK(record.bestSales[0] == 3000 && record.bestSales[1] == 0);
    r.difficulty = SUSHI_DIFFICULTY_NORMAL;
    r.totalSales = 2000;
    CHECK(SushiRecord_Submit(&record, &r));                       // やさしいより低くても、ふつうでは更新
    CHECK(!SushiRecord_Submit(&record, &r));                      // 同額は更新しない
    r.totalSales = 2500;
    r.finished = FALSE;                                           // 途中中断は更新しない
    CHECK(!SushiRecord_Submit(&record, &r));
    CHECK(record.bestSales[0] == 3000 && record.bestSales[1] == 2000);
    r.difficulty = SUSHI_DIFFICULTY_EASY;
    r.totalSales = 2999;
    r.finished = TRUE;
    CHECK(!SushiRecord_Submit(&record, &r) && record.bestSales[0] == 3000);   // ふつうの記録より高くても、やさしいの記録以下なら更新しない
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
        CHECK(SushiRecord_Best(&record, d) == record.bestSales[d]);
}

static void Test_QuitDoesNotUpdate(void)
{
    struct SushiRecord record;
    struct SushiReport r;
    u32 d, seed, updates = 0, quits = 0;

    printf("Test_QuitDoesNotUpdate\n");
    SushiRecord_Init(&record);
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    for (seed = 1; seed <= 40; seed++)
    {
        struct SushiGame g;
        struct SushiBot bot;
        u32 stopAt = 600 + seed * 100;   // 営業のいろいろな時点で中断する

        SushiLogic_InitDifficulty(&g, seed, d);
        SushiBot_Init(&bot, 4, 0, 0, seed);
        while (g.phase == SUSHI_PHASE_PLAYING && g.frameCount < stopAt)
            SushiLogic_Step(&g, SushiBot_NextKeys(&bot, &g));
        if (g.phase != SUSHI_PHASE_PLAYING)
            continue;
        Press(&g, SUSHI_KEY_START);
        Press(&g, SUSHI_KEY_SELECT);
        CHECK(g.phase == SUSHI_PHASE_EXIT && g.exitReason == SUSHI_EXIT_QUIT);
        SushiReport_Make(&r, &g);
        CHECK(r.difficulty == d && !r.finished && r.rank == SUSHI_RANK_NONE);
        updates += SushiRecord_Submit(&record, &r);
        quits++;
    }
    CHECK(quits > 60 && updates == 0);
    CHECK(record.bestSales[0] == 0 && record.bestSales[1] == 0);
}

static void Test_DifficultyChangeReset(void)
{
    static struct SushiGame used, fresh;
    struct SushiRecord record;
    struct SushiSession s;
    struct SushiReport r;
    u32 from, to, finished[SUSHI_DIFFICULTY_COUNT] = { 0 };

    printf("Test_DifficultyChangeReset\n");
    SushiRecord_Init(&record);
    SushiSession_Init(&s);
    CHECK(s.difficulty == SUSHI_DIFFICULTY_NORMAL);
    for (from = 0; from < SUSHI_DIFFICULTY_COUNT; from++)
    for (to = 0; to < SUSHI_DIFFICULTY_COUNT; to++)
    {
        struct SushiBot bot;

        // from で閉店まで遊ぶ
        SushiSession_SetDifficulty(&s, &record, from);
        SushiLogic_InitDifficulty(&used, SushiSession_NextSeed(&s, 1234), s.difficulty);
        SushiBot_Init(&bot, 4, 0, 0, from * 3 + to);
        while (used.phase == SUSHI_PHASE_PLAYING)
            SushiLogic_Step(&used, SushiBot_NextKeys(&bot, &used));
        SushiLogic_Step(&used, 0);
        CHECK(used.phase == SUSHI_PHASE_CLOSED);
        SushiReport_Make(&r, &used);
        CHECK(r.finished && r.difficulty == from);
        SushiRecord_Submit(&record, &r);
        finished[from]++;
        // to に変えて始め直すと、まっさらな状態から始めたのと1バイトも違わない
        SushiSession_SetDifficulty(&s, &record, to);
        CHECK(s.difficulty == to && record.lastDifficulty == to);
        memset(&fresh, 0xA5, sizeof(fresh));
        SushiLogic_InitDifficulty(&used, 4321, s.difficulty);
        SushiLogic_InitDifficulty(&fresh, 4321, to);
        CHECK(memcmp(&used, &fresh, sizeof(used)) == 0);
        CHECK(used.stats.visitors == 0 && used.stats.combo == 0 && SushiLogic_TotalSales(&used.stats) == 0);
        CHECK(used.framesLeft == gSushiDifficulties[to].businessFrames && used.prevHeld == 0xFFFF);
    }
    // 「もういちど」は同じ難易度。店を出て入り直すと、セッションはふつうから始まるが、記録には最後の難易度が残る
    SushiSession_SetDifficulty(&s, &record, SUSHI_DIFFICULTY_EASY);
    SushiSession_Init(&s);
    CHECK(s.difficulty == SUSHI_DIFFICULTY_NORMAL && record.lastDifficulty == SUSHI_DIFFICULTY_EASY);
    SushiRecord_Prepare(&record);
    SushiSession_SetDifficulty(&s, &record, record.lastDifficulty);   // CB2_StartSushiMinigame と同じ手順
    CHECK(s.difficulty == SUSHI_DIFFICULTY_EASY);
    CHECK(finished[0] == 2 && finished[1] == 2);
    CHECK(record.bestSales[0] > 0 && record.bestSales[1] > 0);
}

static void Test_DifficultyMenu(void)
{
    struct SushiDifficultyMenu m;
    u32 i, n, d;

    printf("Test_DifficultyMenu\n");
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    {
        SushiDifficultyMenu_Init(&m, d);
        CHECK(m.cursor == d && !m.decided && m.lock == SUSHI_DIFFICULTY_LOCK_FRAMES);
    }
    // 押したまま入った A・B・十字キーは無視する
    SushiDifficultyMenu_Init(&m, SUSHI_DIFFICULTY_NORMAL);
    for (i = 0, n = 0; i < 500; i++)
        n += SushiDifficultyMenu_Step(&m, SUSHI_KEY_A | SUSHI_KEY_B | SUSHI_KEY_DOWN) != SUSHI_DIFFICULTY_ACTION_NONE;
    CHECK(n == 0 && m.cursor == SUSHI_DIFFICULTY_NORMAL);
    // 最初の 20 フレームは A も B も受け付けない
    for (i = 1; i <= SUSHI_DIFFICULTY_LOCK_FRAMES + 2; i++)
    {
        u32 f;
        enum SushiDifficultyAction a;

        SushiDifficultyMenu_Init(&m, SUSHI_DIFFICULTY_NORMAL);
        for (f = 1; f < i; f++)
            SushiDifficultyMenu_Step(&m, 0);
        a = SushiDifficultyMenu_Step(&m, SUSHI_KEY_A);
        CHECK((a == SUSHI_DIFFICULTY_ACTION_DECIDE) == (i > SUSHI_DIFFICULTY_LOCK_FRAMES));
        SushiDifficultyMenu_Init(&m, SUSHI_DIFFICULTY_NORMAL);
        for (f = 1; f < i; f++)
            SushiDifficultyMenu_Step(&m, 0);
        a = SushiDifficultyMenu_Step(&m, SUSHI_KEY_B);
        CHECK((a == SUSHI_DIFFICULTY_ACTION_LEAVE) == (i > SUSHI_DIFFICULTY_LOCK_FRAMES));
    }
    // 連打が続いている間は決めない。止まってから押すと決まる
    SushiDifficultyMenu_Init(&m, SUSHI_DIFFICULTY_EASY);
    for (i = 0, n = 0; i < 1000; i++)
        n += SushiDifficultyMenu_Step(&m, (i % 6 < 2) ? SUSHI_KEY_A : 0) == SUSHI_DIFFICULTY_ACTION_DECIDE;
    CHECK(n == 0);
    for (i = 0; i < SUSHI_RESULT_QUIET_FRAMES; i++)
        SushiDifficultyMenu_Step(&m, 0);
    CHECK(SushiDifficultyMenu_Step(&m, SUSHI_KEY_A) == SUSHI_DIFFICULTY_ACTION_DECIDE && m.cursor == SUSHI_DIFFICULTY_EASY);
    // 決めたあとは何も受け付けない
    for (i = 0, n = 0; i < 100; i++)
        n += SushiDifficultyMenu_Step(&m, (i & 1) ? SUSHI_KEY_DOWN | SUSHI_KEY_A | SUSHI_KEY_B : 0) != SUSHI_DIFFICULTY_ACTION_NONE;
    CHECK(n == 0 && m.cursor == SUSHI_DIFFICULTY_EASY);
    // 上下は端で回り込む（2つなので、上も下も入れ替わる）。ロック中でも動かせる
    SushiDifficultyMenu_Init(&m, SUSHI_DIFFICULTY_NORMAL);
    SushiDifficultyMenu_Step(&m, 0);
    CHECK(SushiDifficultyMenu_Step(&m, SUSHI_KEY_DOWN) == SUSHI_DIFFICULTY_ACTION_CURSOR && m.cursor == SUSHI_DIFFICULTY_EASY);
    SushiDifficultyMenu_Step(&m, 0);
    CHECK(SushiDifficultyMenu_Step(&m, SUSHI_KEY_DOWN) == SUSHI_DIFFICULTY_ACTION_CURSOR && m.cursor == SUSHI_DIFFICULTY_NORMAL);
    SushiDifficultyMenu_Step(&m, 0);
    CHECK(SushiDifficultyMenu_Step(&m, SUSHI_KEY_UP) == SUSHI_DIFFICULTY_ACTION_CURSOR && m.cursor == SUSHI_DIFFICULTY_EASY);
    // 押しっぱなしでは1つしか動かない
    for (i = 0; i < 100; i++)
        SushiDifficultyMenu_Step(&m, SUSHI_KEY_UP);
    CHECK(m.cursor == SUSHI_DIFFICULTY_EASY);
    SushiDifficultyMenu_Step(&m, 0);
    CHECK(SushiDifficultyMenu_Step(&m, SUSHI_KEY_UP) == SUSHI_DIFFICULTY_ACTION_CURSOR && m.cursor == SUSHI_DIFFICULTY_NORMAL);
    // カーソルは表の範囲の外へ出ない
    for (i = 0; i < 50; i++)
    {
        SushiDifficultyMenu_Step(&m, (i % 3) ? SUSHI_KEY_UP : SUSHI_KEY_DOWN);
        SushiDifficultyMenu_Step(&m, 0);
        CHECK(m.cursor < SUSHI_DIFFICULTY_COUNT);
    }
    SushiDifficultyMenu_Init(&m, SUSHI_DIFFICULTY_NORMAL);
    SushiDifficultyMenu_Step(&m, 0);
    // 左右・START・L・R では何も起きない
    // Phase 5C: SELECT は操作案内の入口になったので、この確認から外した（test_sushi_help.c の Test_HelpEntry で確かめる）
    for (i = 0, n = 0; i < 100; i++)
        n += SushiDifficultyMenu_Step(&m, (i & 1) ? (SUSHI_KEY_LEFT | SUSHI_KEY_RIGHT | SUSHI_KEY_START | SUSHI_KEY_L | SUSHI_KEY_R) : 0) != SUSHI_DIFFICULTY_ACTION_NONE;
    CHECK(n == 0 && m.cursor == SUSHI_DIFFICULTY_NORMAL);
    CHECK(SushiDifficultyMenu_Step(&m, SUSHI_KEY_B) == SUSHI_DIFFICULTY_ACTION_LEAVE);
    // 店を出ると決めたあとも、何も受け付けない
    for (i = 0, n = 0; i < 100; i++)
        n += SushiDifficultyMenu_Step(&m, (i & 1) ? SUSHI_KEY_DOWN | SUSHI_KEY_A | SUSHI_KEY_B : 0) != SUSHI_DIFFICULTY_ACTION_NONE;
    CHECK(n == 0);
    // B の連打も、止まるまでは受け付けない（話しかけたときの連打で店を出てしまわないため）
    SushiDifficultyMenu_Init(&m, SUSHI_DIFFICULTY_NORMAL);
    for (i = 0, n = 0; i < 1000; i++)
        n += SushiDifficultyMenu_Step(&m, (i % 6 < 2) ? SUSHI_KEY_B : 0) != SUSHI_DIFFICULTY_ACTION_NONE;
    CHECK(n == 0);
    for (i = 0; i < SUSHI_RESULT_QUIET_FRAMES; i++)
        SushiDifficultyMenu_Step(&m, 0);
    CHECK(SushiDifficultyMenu_Step(&m, SUSHI_KEY_B) == SUSHI_DIFFICULTY_ACTION_LEAVE);
    // A と B を同時に押したら A（営業を始める）
    SushiDifficultyMenu_Init(&m, SUSHI_DIFFICULTY_EASY);
    for (i = 0; i < SUSHI_DIFFICULTY_LOCK_FRAMES; i++)
        SushiDifficultyMenu_Step(&m, 0);
    CHECK(SushiDifficultyMenu_Step(&m, SUSHI_KEY_A | SUSHI_KEY_B) == SUSHI_DIFFICULTY_ACTION_DECIDE && m.cursor == SUSHI_DIFFICULTY_EASY);
}

static void Test_ResultMenuDifficulty(void)
{
    struct SushiResultMenu m;
    u32 i;

    printf("Test_ResultMenuDifficulty\n");
    SushiResultMenu_Init(&m);
    for (i = 0; i < SUSHI_RESULT_LOCK_FRAMES; i++)
        SushiResultMenu_Step(&m, 0);
    CHECK(m.cursor == SUSHI_MENU_RETRY);
    // 下: もういちど → なんいどを かえる → おみせをでる → もういちど。上はその逆
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_DOWN) == SUSHI_MENU_ACTION_CURSOR && m.cursor == SUSHI_MENU_DIFFICULTY);
    SushiResultMenu_Step(&m, 0);
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_DOWN) == SUSHI_MENU_ACTION_CURSOR && m.cursor == SUSHI_MENU_LEAVE);
    SushiResultMenu_Step(&m, 0);
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_DOWN) == SUSHI_MENU_ACTION_CURSOR && m.cursor == SUSHI_MENU_RETRY);
    SushiResultMenu_Step(&m, 0);
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_UP) == SUSHI_MENU_ACTION_CURSOR && m.cursor == SUSHI_MENU_LEAVE);
    SushiResultMenu_Step(&m, 0);
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_UP) == SUSHI_MENU_ACTION_CURSOR && m.cursor == SUSHI_MENU_DIFFICULTY);
    SushiResultMenu_Step(&m, 0);
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_A) == SUSHI_MENU_ACTION_DIFFICULTY);
    CHECK(SushiResultMenu_Step(&m, 0) == SUSHI_MENU_ACTION_NONE && SushiResultMenu_Step(&m, SUSHI_KEY_A) == SUSHI_MENU_ACTION_NONE);
    // 「もういちど」は最初の位置のまま A だけで選べる（同じ難易度の再挑戦に余計な操作を足さない）
    SushiResultMenu_Init(&m);
    for (i = 0; i < SUSHI_RESULT_LOCK_FRAMES; i++)
        SushiResultMenu_Step(&m, 0);
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_A) == SUSHI_MENU_ACTION_RETRY);
}

// すべての難易度で、自動プレイとランダム入力を長く回し、成績の整合を確かめる。
static void Test_RandomAllDifficulties(void)
{
    u32 d, seed, bad = 0, sessions = 0;

    printf("Test_RandomAllDifficulties\n");
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    for (seed = 1; seed <= 2250; seed++)   // 5A-2 で難易度が2つになったので、1つあたりを増やして合計4,500営業のまま
    {
        struct SushiGame g;
        struct SushiBot bot;
        struct SushiReport r;
        const struct SushiKitchenStats *k = &g.kitchen;
        u32 style = seed % 3, f = 0, i, onPlates, shari, cooking, done;
        u16 key = 0;

        SushiLogic_InitDifficulty(&g, seed * 2654435761u, d);
        SushiBot_Init(&bot, style == 0 ? 4 : 12, style == 1 ? 15 : 0, style == 1 ? 5 : 0, seed);
        while (g.phase == SUSHI_PHASE_PLAYING && f < 20000)
        {
            if (style != 2)
                key = SushiBot_NextKeys(&bot, &g);
            else
                key = (f % 7 < 2) ? (1 << ((u32[]){ 0, 0, 1, 1, 4, 5, 6, 7, 8, 9 }[SushiBot_Random(&bot, 10)])) : 0;
            f++;
            SushiLogic_Step(&g, key);
            for (i = 0, onPlates = 0; i < SUSHI_PLATES; i++)
                onPlates += g.plate[i] != SUSHI_KIND_NONE;
            for (i = 0, shari = cooking = done = 0; i < SUSHI_COOK_SLOTS; i++)
            {
                shari += g.cook[i].state == SUSHI_COOK_SHARI;
                cooking += g.cook[i].state == SUSHI_COOK_COOKING;
                done += g.cook[i].state == SUSHI_COOK_DONE;
            }
            bad += k->shariPlaced != k->canceledShari + k->cookStarted + shari;
            bad += k->cookStarted != k->canceledCook + k->cookFinished + cooking;
            bad += k->cookFinished != k->plated + k->discardedSlot + done;
            bad += k->plated != k->served + k->discardedPlate + k->debugConsumed + onPlates;
            for (i = 0; i < SUSHI_SEATS; i++)
                bad += g.seat[i].state == SUSHI_SEAT_WAITING
                    && (g.seat[i].orderCount < g.params.orderMin || g.seat[i].orderCount > g.params.orderMax);
        }
        SushiLogic_Step(&g, 0);
        bad += g.phase != SUSHI_PHASE_CLOSED || g.frameCount != g.params.businessFrames;
        SushiReport_Make(&r, &g);
        bad += r.difficulty != d || !r.finished;
        bad += r.stats.visitors != r.stats.completed + r.stats.timeouts + r.stats.unfinished;
        bad += r.stats.sushiServed > r.stats.sushiOrdered;
        bad += r.totalSales != r.stats.sales + r.stats.comboBonus + r.stats.speedBonus;
        bad += r.stats.visitors > 0 && r.rank == SUSHI_RANK_NONE;
        sessions++;
    }
    CHECK(bad == 0);
    printf("  %u 営業\n", sessions);
}

int main(void)
{
    Test_DifficultyTable();
    Test_NormalMatchesPhase4();
    Test_RemovedHard();
    Test_InitWithParams();
    Test_InvalidDifficulty();
    Test_OrdersByDifficulty();
    Test_HighScoreByDifficulty();
    Test_QuitDoesNotUpdate();
    Test_DifficultyChangeReset();
    Test_DifficultyMenu();
    Test_ResultMenuDifficulty();
    Test_RandomAllDifficulties();
    printf("%u checks, %u failures\n", sChecks, sFailures);
    return sFailures != 0;
}
