// 鮨屋ミニゲームのロジックをPC上で試験する（GBA不要・ROM不要）。
//   sh tools/sushi/host_test/run.sh
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_logic.h"

static int sFailures;
static int sChecks;

#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void Step(struct SushiGame *g, u16 held) { SushiLogic_Step(g, held); }
static void Press(struct SushiGame *g, u16 key) { Step(g, key); Step(g, 0); }
static void Idle(struct SushiGame *g, u32 frames) { while (frames--) Step(g, 0); }

static void Begin(struct SushiGame *g)
{
    SushiLogic_Init(g, 12345);
    Step(g, 0); // 開始時に押されているキーの扱いを解除
}

static void Test_TimeConstants(void)
{
    printf("Test_TimeConstants\n");
    CHECK(SUSHI_BUSINESS_FRAMES == 5377);
    CHECK(SUSHI_FRAMES_TO_SECONDS_CEIL(SUSHI_BUSINESS_FRAMES) == 90);
    CHECK(SUSHI_FRAMES_TO_SECONDS_CEIL(1) == 1);
    CHECK(SUSHI_FRAMES_TO_SECONDS_CEIL(0) == 0);
}

static void Test_BusinessEndsAfter90Seconds(void)
{
    struct SushiGame g;
    u32 frames = 0, ticks = 0;

    printf("Test_BusinessEndsAfter90Seconds\n");
    SushiLogic_Init(&g, 1);
    CHECK(SushiLogic_SecondsLeft(&g) == 90);
    while (g.phase == SUSHI_PHASE_PLAYING && frames < 10000)
    {
        Step(&g, 0);
        frames++;
        if (g.events & SUSHI_EV_SECOND_TICK)
            ticks++;
    }
    CHECK(frames == SUSHI_BUSINESS_FRAMES);
    CHECK(g.phase == SUSHI_PHASE_CLOSED);
    CHECK(g.events & SUSHI_EV_TIME_UP);
    CHECK(ticks == 90);
    // 終了後は A で退出のみ（Phase 3 から、閉店直後の入力待ちが終わってから受け付ける）
    Press(&g, SUSHI_KEY_RIGHT);
    CHECK(g.phase == SUSHI_PHASE_CLOSED);
    Idle(&g, SUSHI_CLOSE_LOCK_FRAMES);
    Press(&g, SUSHI_KEY_A);
    CHECK(g.phase == SUSHI_PHASE_EXIT);
    CHECK(g.exitReason == SUSHI_EXIT_FINISHED);
}

static void Test_PauseStopsTime(void)
{
    struct SushiGame g;
    u32 before, frameCount;

    printf("Test_PauseStopsTime\n");
    Begin(&g);
    Idle(&g, 100);
    Press(&g, SUSHI_KEY_START);
    CHECK(g.phase == SUSHI_PHASE_PAUSED);
    before = g.framesLeft;
    frameCount = g.frameCount;
    Idle(&g, 500);
    // 一時停止中のカーソル操作も無効
    Press(&g, SUSHI_KEY_RIGHT);
    Press(&g, SUSHI_KEY_A);
    CHECK(g.framesLeft == before);
    CHECK(g.frameCount == frameCount);
    CHECK(g.ingredientCursor == 0);
    Press(&g, SUSHI_KEY_START);
    CHECK(g.phase == SUSHI_PHASE_PLAYING);
    Idle(&g, 10);
    CHECK(g.framesLeft < before);
}

static void Test_QuitFromPause(void)
{
    struct SushiGame g;

    printf("Test_QuitFromPause\n");
    Begin(&g);
    Press(&g, SUSHI_KEY_SELECT); // 営業中の SELECT は無視
    CHECK(g.phase == SUSHI_PHASE_PLAYING);
    Press(&g, SUSHI_KEY_START);
    Press(&g, SUSHI_KEY_SELECT);
    CHECK(g.phase == SUSHI_PHASE_EXIT);
    CHECK(g.exitReason == SUSHI_EXIT_QUIT);
}

static void Test_IngredientCursorWrapsAndRepeats(void)
{
    struct SushiGame g;
    u32 i;

    printf("Test_IngredientCursorWrapsAndRepeats\n");
    Begin(&g);
    Press(&g, SUSHI_KEY_LEFT);
    CHECK(g.ingredientCursor == SUSHI_ING_COUNT - 1);
    Press(&g, SUSHI_KEY_RIGHT);
    CHECK(g.ingredientCursor == 0);
    // 押しっぱなし: 1回 + DELAY後にINTERVALごと
    for (i = 0; i < SUSHI_REPEAT_DELAY + SUSHI_REPEAT_INTERVAL * 2 + 1; i++)
        Step(&g, SUSHI_KEY_RIGHT);
    Step(&g, 0);
    CHECK(g.ingredientCursor == 4); // 1 + 3回のリピート
}

static void Test_HeldKeyAtStartIsIgnored(void)
{
    struct SushiGame g;

    printf("Test_HeldKeyAtStartIsIgnored\n");
    SushiLogic_Init(&g, 1);
    Step(&g, SUSHI_KEY_A | SUSHI_KEY_RIGHT);
    CHECK(g.events == 0 || g.events == SUSHI_EV_SECOND_TICK);
    CHECK(g.ingredientCursor == 0);
    Step(&g, 0);
    Press(&g, SUSHI_KEY_RIGHT);
    CHECK(g.ingredientCursor == 1);
}

static void Test_AIsNotRepeated(void)
{
    struct SushiGame g;
    u32 i, picks = 0;

    printf("Test_AIsNotRepeated\n");
    Begin(&g);
    for (i = 0; i < 120; i++)
    {
        Step(&g, SUSHI_KEY_A);
        if (g.events & SUSHI_EV_PICK_SHARI)
            picks++;
    }
    CHECK(picks == 1);
}

static void Test_PickEvents(void)
{
    struct SushiGame g;

    printf("Test_PickEvents\n");
    Begin(&g);
    Step(&g, SUSHI_KEY_A);
    CHECK(g.events & SUSHI_EV_PICK_SHARI);
    Step(&g, 0);
    Press(&g, SUSHI_KEY_RIGHT); // まぐろ
    Step(&g, SUSHI_KEY_A);
    CHECK(g.events & SUSHI_EV_PICK_NETA);
    CHECK(g.eventArg == SUSHI_ING_MAGURO);
    CHECK(Sushi_KindFromNeta(g.eventArg) == SUSHI_KIND_MAGURO);
}

static void Test_FocusSwitchWithLR(void)
{
    struct SushiGame g;

    printf("Test_FocusSwitchWithLR\n");
    Begin(&g);
    Press(&g, SUSHI_KEY_R);
    CHECK(g.focus == SUSHI_FOCUS_PLATE);
    Press(&g, SUSHI_KEY_L);
    CHECK(g.focus == SUSHI_FOCUS_INGREDIENT);
    Press(&g, SUSHI_KEY_UP);
    CHECK(g.focus == SUSHI_FOCUS_PLATE);
    Press(&g, SUSHI_KEY_DOWN);
    CHECK(g.focus == SUSHI_FOCUS_INGREDIENT);
}

// Phase 1・2 で画面に置いていた固定の見本客と同じ客を、試験側で用意する。
static void SeatSampleCustomers(struct SushiGame *g)
{
    static const u8 sOrders[SUSHI_SEATS][SUSHI_MAX_ORDER] =
    {
        { SUSHI_KIND_MAGURO, SUSHI_KIND_MAGURO, SUSHI_KIND_NONE },
        { SUSHI_KIND_SALMON, SUSHI_KIND_IKA,    SUSHI_KIND_TAMAGO },
        { SUSHI_KIND_MENEGI, SUSHI_KIND_NONE,   SUSHI_KIND_NONE },
    };
    static const u8 sCounts[SUSHI_SEATS] = { 2, 3, 1 };
    u32 i;

    for (i = 0; i < SUSHI_SEATS; i++)
    {
        g->seat[i].state = SUSHI_SEAT_WAITING;
        g->seat[i].visitId = i + 1;
        g->seat[i].orderCount = sCounts[i];
        memcpy(g->seat[i].order, sOrders[i], sizeof(sOrders[i]));
        g->seat[i].patience = g->seat[i].patienceMax = 1200;
    }
}

static void Test_ServeFlowSelectsMatchingSeat(void)
{
    struct SushiGame g;

    printf("Test_ServeFlowSelectsMatchingSeat\n");
    Begin(&g);
    SeatSampleCustomers(&g);
    // 皿0=まぐろ(客0が注文), 皿1=イカ(客1が注文), 皿2=空
    // （Phase 2 から皿は空で始まるので、Phase 1 と同じ見本の皿を試験側で用意する）
    g.plate[0] = SUSHI_KIND_MAGURO;
    g.plate[1] = SUSHI_KIND_IKA;
    Press(&g, SUSHI_KEY_R);
    Press(&g, SUSHI_KEY_RIGHT); // 皿1 イカ
    Step(&g, SUSHI_KEY_A);
    CHECK(g.events & SUSHI_EV_PLATE_PICKED);
    CHECK(g.focus == SUSHI_FOCUS_SEAT);
    CHECK(g.seatCursor == 1);
    Step(&g, 0);
    Press(&g, SUSHI_KEY_B);
    CHECK(g.focus == SUSHI_FOCUS_PLATE);
    Press(&g, SUSHI_KEY_LEFT);  // 皿0 まぐろ
    Press(&g, SUSHI_KEY_A);
    CHECK(g.seatCursor == 0);
    Press(&g, SUSHI_KEY_RIGHT);
    Step(&g, SUSHI_KEY_A);
    CHECK(g.events & SUSHI_EV_SERVE_TRY);
    CHECK(g.eventArg == 0 && g.eventArg2 == 1);
    CHECK(g.focus == SUSHI_FOCUS_PLATE);
    Step(&g, 0);
    // 空の皿では客席選択に入らない
    Press(&g, SUSHI_KEY_RIGHT);
    Press(&g, SUSHI_KEY_RIGHT);
    CHECK(g.plateCursor == 2);
    Step(&g, SUSHI_KEY_A);
    CHECK(g.events & SUSHI_EV_INVALID);
    CHECK(g.focus == SUSHI_FOCUS_PLATE);
}

static void Test_FixedSeedIsReproducible(void)
{
    struct SushiGame a, b;
    u32 i;
    int same = 1;

    printf("Test_FixedSeedIsReproducible\n");
    SushiLogic_Init(&a, 777);
    SushiLogic_Init(&b, 777);
    for (i = 0; i < 1000; i++)
        if (SushiLogic_Random(&a) != SushiLogic_Random(&b))
            same = 0;
    CHECK(same);
    SushiLogic_Init(&b, 778);
    CHECK(SushiLogic_Random(&a) != SushiLogic_Random(&b));
}

static void Test_RecipeTable(void)
{
    printf("Test_RecipeTable\n");
    CHECK(gSushiRecipes[SUSHI_KIND_MAGURO].price == 150);
    CHECK(gSushiRecipes[SUSHI_KIND_SALMON].price == 150);
    CHECK(gSushiRecipes[SUSHI_KIND_IKA].price == 120);
    CHECK(gSushiRecipes[SUSHI_KIND_TAMAGO].price == 100);
    CHECK(gSushiRecipes[SUSHI_KIND_MENEGI].price == 180);
    CHECK(Sushi_KindFromNeta(SUSHI_ING_SHARI) == SUSHI_KIND_NONE);
    CHECK(Sushi_KindFromNeta(SUSHI_ING_MENEGI) == SUSHI_KIND_MENEGI);
}

int main(void)
{
    Test_TimeConstants();
    Test_BusinessEndsAfter90Seconds();
    Test_PauseStopsTime();
    Test_QuitFromPause();
    Test_IngredientCursorWrapsAndRepeats();
    Test_HeldKeyAtStartIsIgnored();
    Test_AIsNotRepeated();
    Test_PickEvents();
    Test_FocusSwitchWithLR();
    Test_ServeFlowSelectsMatchingSeat();
    Test_FixedSeedIsReproducible();
    Test_RecipeTable();
    printf("%d checks, %d failures\n", sChecks, sFailures);
    return sFailures ? 1 : 0;
}
