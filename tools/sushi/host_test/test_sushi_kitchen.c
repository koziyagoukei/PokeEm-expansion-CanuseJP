// 鮨屋ミニゲームの調理ロジックをPC上で試験する（Phase 2）。
//   sh tools/sushi/host_test/run.sh
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_logic.h"

static int sFailures;
static int sChecks;

#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define COOK 30

static void Step(struct SushiGame *g, u16 held) { SushiLogic_Step(g, held); }
static void Press(struct SushiGame *g, u16 key) { Step(g, key); Step(g, 0); }
static void Idle(struct SushiGame *g, u32 frames) { while (frames--) Step(g, 0); }
static void Hold(struct SushiGame *g, u16 key, u32 frames) { while (frames--) Step(g, key); }

// 調理だけを調べるため、この試験では客を来させない（接客は test_sushi_service.c）。
static void NoCustomers(struct SushiGame *g) { g->arrivalTimer = 0xFFFF; }

static void Begin(struct SushiGame *g)
{
    SushiLogic_Init(g, 12345);
    NoCustomers(g);
    Step(g, 0);
}

static void Select(struct SushiGame *g, u8 ingredient)
{
    while (g->ingredientCursor != ingredient)
        Press(g, SUSHI_KEY_RIGHT);
}

// 食材を選んで A を押し、そのフレームのイベントを返す。ボタンは押したまま。
static u32 Pick(struct SushiGame *g, u8 ingredient)
{
    Select(g, ingredient);
    Step(g, SUSHI_KEY_A);
    return g->events;
}

static u32 Tap(struct SushiGame *g, u8 ingredient)
{
    u32 ev = Pick(g, ingredient);

    Step(g, 0);
    return ev;
}

static u8 CountPlates(const struct SushiGame *g)
{
    u8 i, n = 0;

    for (i = 0; i < SUSHI_PLATES; i++)
        n += g->plate[i] != SUSHI_KIND_NONE;
    return n;
}

static u8 CountSlots(const struct SushiGame *g, u8 state)
{
    u8 i, n = 0;

    for (i = 0; i < SUSHI_COOK_SLOTS; i++)
        n += g->cook[i].state == state;
    return n;
}

// 通算数と現物が一致する = 鮨の複製・消失・二重搬出が無い
static int Conserved(const struct SushiGame *g)
{
    const struct SushiKitchenStats *k = &g->kitchen;

    return k->shariPlaced == (u16)(k->canceledShari + k->cookStarted + CountSlots(g, SUSHI_COOK_SHARI))
        && k->cookStarted == (u16)(k->canceledCook + k->cookFinished + CountSlots(g, SUSHI_COOK_COOKING))
        && k->cookFinished == (u16)(k->plated + k->discardedSlot + CountSlots(g, SUSHI_COOK_DONE))
        && k->plated == (u16)(k->served + k->discardedPlate + k->debugConsumed + CountPlates(g));
}

// 時間・入力以外の「調理場の状態」だけを比べる
struct Kitchen
{
    struct SushiCookSlot cook[SUSHI_COOK_SLOTS];
    u8 plate[SUSHI_PLATES];
    struct SushiKitchenStats stats;
};

static struct Kitchen Snapshot(const struct SushiGame *g)
{
    struct Kitchen k;

    memset(&k, 0, sizeof(k));
    memcpy(k.cook, g->cook, sizeof(k.cook));
    memcpy(k.plate, g->plate, sizeof(k.plate));
    k.stats = g->kitchen;
    return k;
}

static int SameKitchen(const struct SushiGame *g, const struct Kitchen *before)
{
    return memcmp(g->cook, before->cook, sizeof(g->cook)) == 0
        && memcmp(g->plate, before->plate, sizeof(g->plate)) == 0
        && memcmp(&g->kitchen, &before->stats, sizeof(g->kitchen)) == 0;
}

// 完成品を皿3枚と調理枠2つに満たす（皿: まぐろ・サーモン・イカ、枠: たまご・芽ネギ）
static void FillEverything(struct SushiGame *g)
{
    u8 ing;

    for (ing = SUSHI_ING_MAGURO; ing <= SUSHI_ING_MENEGI; ing++)
    {
        Tap(g, SUSHI_ING_SHARI);
        Tap(g, ing);
        Idle(g, COOK);
    }
}

static void FocusCook(struct SushiGame *g, u8 slot)
{
    g->focus = SUSHI_FOCUS_COOK;
    g->cookCursor = slot;
}

static void Test_RecipesAllCookable(void)
{
    static const u16 sPrices[] = { 150, 150, 120, 100, 180 };
    struct SushiGame g;
    u8 ing;

    printf("Test_RecipesAllCookable\n");
    for (ing = SUSHI_ING_MAGURO; ing <= SUSHI_ING_MENEGI; ing++)
    {
        u8 kind = Sushi_KindFromNeta(ing);

        CHECK(gSushiRecipes[kind].cookFrames == COOK);
        CHECK(gSushiRecipes[kind].price == sPrices[ing - SUSHI_ING_MAGURO]);
        Begin(&g);
        CHECK(CountSlots(&g, SUSHI_COOK_EMPTY) == 2 && CountPlates(&g) == 0);
        CHECK(Tap(&g, SUSHI_ING_SHARI) & SUSHI_EV_PICK_SHARI);
        CHECK(g.cook[0].state == SUSHI_COOK_SHARI && g.cook[0].kind == SUSHI_KIND_NONE);
        CHECK(Tap(&g, ing) & SUSHI_EV_PICK_NETA);
        CHECK(g.cook[0].state == SUSHI_COOK_COOKING && g.cook[0].kind == kind);
        Idle(&g, COOK);
        CHECK(g.cook[0].state == SUSHI_COOK_EMPTY);
        CHECK(g.plate[0] == kind && CountPlates(&g) == 1);
        CHECK(Conserved(&g));
    }
}

static void Test_NetaWithoutShariIsRejected(void)
{
    struct SushiGame g;
    struct Kitchen before;
    u8 ing;

    printf("Test_NetaWithoutShariIsRejected\n");
    Begin(&g);
    before = Snapshot(&g);
    for (ing = SUSHI_ING_MAGURO; ing <= SUSHI_ING_MENEGI; ing++)
    {
        u32 ev = Tap(&g, ing);

        CHECK((ev & SUSHI_EV_INVALID) && (ev & SUSHI_EV_NO_SHARI));
        CHECK(!(ev & (SUSHI_EV_PICK_SHARI | SUSHI_EV_PICK_NETA | SUSHI_EV_NO_SLOT)));
        CHECK(SameKitchen(&g, &before));
    }
    // 調理中の枠しか無いときも、ネタは載らない
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_MAGURO);
    CHECK(Tap(&g, SUSHI_ING_SALMON) & SUSHI_EV_NO_SHARI);
    CHECK(g.cook[0].kind == SUSHI_KIND_MAGURO && g.cook[1].state == SUSHI_COOK_EMPTY);
}

static void Test_ShariRejectedWhenSlotsFull(void)
{
    struct SushiGame g;
    struct Kitchen before;
    u32 ev;

    printf("Test_ShariRejectedWhenSlotsFull\n");
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_SHARI);
    CHECK(CountSlots(&g, SUSHI_COOK_SHARI) == 2);
    before = Snapshot(&g);
    ev = Tap(&g, SUSHI_ING_SHARI);
    CHECK((ev & SUSHI_EV_INVALID) && (ev & SUSHI_EV_NO_SLOT) && !(ev & SUSHI_EV_PICK_SHARI));
    CHECK(SameKitchen(&g, &before));
    // 完成待ちで埋まっているときも同じ
    Begin(&g);
    FillEverything(&g);
    CHECK(CountSlots(&g, SUSHI_COOK_DONE) == 2);
    before = Snapshot(&g);
    CHECK(Tap(&g, SUSHI_ING_SHARI) & SUSHI_EV_NO_SLOT);
    CHECK(Tap(&g, SUSHI_ING_MAGURO) & SUSHI_EV_NO_SHARI);
    CHECK(SameKitchen(&g, &before));
}

static void Test_TwoSlotsCookInParallel(void)
{
    struct SushiGame g;

    printf("Test_TwoSlotsCookInParallel\n");
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_MAGURO);
    Idle(&g, 5);
    g.ingredientCursor = SUSHI_ING_SHARI;
    CHECK(Tap(&g, SUSHI_ING_SHARI) & SUSHI_EV_PICK_SHARI); // 片方が調理中でも置ける
    CHECK(g.cook[0].state == SUSHI_COOK_COOKING && g.cook[1].state == SUSHI_COOK_SHARI);
    Tap(&g, SUSHI_ING_IKA);
    CHECK(CountSlots(&g, SUSHI_COOK_COOKING) == 2);
    CHECK(g.cook[0].timer < g.cook[1].timer);
    Idle(&g, COOK);
    CHECK(g.plate[0] == SUSHI_KIND_MAGURO && g.plate[1] == SUSHI_KIND_IKA && g.plate[2] == SUSHI_KIND_NONE);
    CHECK(Conserved(&g));
}

static void Test_SameKindRepeatedly(void)
{
    struct SushiGame g;
    u32 i;

    printf("Test_SameKindRepeatedly\n");
    Begin(&g);
    for (i = 0; i < 20; i++)
    {
        CHECK(Tap(&g, SUSHI_ING_SHARI) & SUSHI_EV_PICK_SHARI);
        CHECK(Tap(&g, SUSHI_ING_TAMAGO) & SUSHI_EV_PICK_NETA);
        Idle(&g, COOK);
        CHECK(CountPlates(&g) == 1 && g.plate[0] == SUSHI_KIND_TAMAGO);
        CHECK(SushiLogic_DebugConsumePlate(&g, 0) == SUSHI_OK);
    }
    CHECK(g.kitchen.plated == 20 && g.kitchen.debugConsumed == 20 && Conserved(&g));
}

static void Test_OldestShariFirst(void)
{
    struct SushiGame g;

    printf("Test_OldestShariFirst\n");
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI); // 枠0
    Tap(&g, SUSHI_ING_SHARI); // 枠1
    Tap(&g, SUSHI_ING_MAGURO);
    CHECK(g.cook[0].state == SUSHI_COOK_COOKING && g.cook[1].state == SUSHI_COOK_SHARI);
    Tap(&g, SUSHI_ING_SALMON);
    CHECK(g.cook[1].kind == SUSHI_KIND_SALMON);
    // 右の枠のシャリが先、左の枠があと
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_SHARI);
    CHECK(SushiLogic_ClearCookSlot(&g, 0) == SUSHI_OK);
    Tap(&g, SUSHI_ING_SHARI);
    CHECK(g.cook[0].state == SUSHI_COOK_SHARI && g.cook[1].state == SUSHI_COOK_SHARI);
    Tap(&g, SUSHI_ING_IKA);
    CHECK(g.cook[0].state == SUSHI_COOK_SHARI && g.cook[1].kind == SUSHI_KIND_IKA);
}

static void Test_CookTakesExactFrames(void)
{
    struct SushiGame g;
    u32 frames = 0, early = 0;

    printf("Test_CookTakesExactFrames\n");
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI);
    CHECK(Pick(&g, SUSHI_ING_MAGURO) & SUSHI_EV_PICK_NETA);
    CHECK(g.cook[0].timer == COOK && g.cook[0].timerMax == COOK);
    do
    {
        Step(&g, 0);
        frames++;
        if (frames < COOK && CountPlates(&g) != 0)
            early++;
    } while (!(g.events & SUSHI_EV_COOK_DONE) && frames < 1000);
    CHECK(frames == COOK && early == 0);
    CHECK(g.eventDoneSlots == 1 && g.eventPlates == 1 && (g.events & SUSHI_EV_PLATED));
    Step(&g, 0);
    CHECK(!(g.events & (SUSHI_EV_COOK_DONE | SUSHI_EV_PLATED)) && g.eventPlates == 0);
}

static void Test_AutoPlatingFillsLeftmost(void)
{
    struct SushiGame g;

    printf("Test_AutoPlatingFillsLeftmost\n");
    Begin(&g);
    g.plate[0] = SUSHI_KIND_MAGURO;
    g.plate[2] = SUSHI_KIND_IKA;
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_MENEGI);
    Idle(&g, COOK);
    CHECK(g.plate[0] == SUSHI_KIND_MAGURO && g.plate[1] == SUSHI_KIND_MENEGI && g.plate[2] == SUSHI_KIND_IKA);
    CHECK(g.cook[0].state == SUSHI_COOK_EMPTY);
}

static void Test_FullPlatesHoldFinished(void)
{
    struct SushiGame g;
    struct Kitchen before;

    printf("Test_FullPlatesHoldFinished\n");
    Begin(&g);
    CHECK(!SushiLogic_PlatesFull(&g));
    FillEverything(&g);
    CHECK(SushiLogic_PlatesFull(&g));
    CHECK(g.plate[0] == SUSHI_KIND_MAGURO && g.plate[1] == SUSHI_KIND_SALMON && g.plate[2] == SUSHI_KIND_IKA);
    CHECK(g.cook[0].state == SUSHI_COOK_DONE && g.cook[0].kind == SUSHI_KIND_TAMAGO);
    CHECK(g.cook[1].state == SUSHI_COOK_DONE && g.cook[1].kind == SUSHI_KIND_MENEGI);
    before = Snapshot(&g);
    Idle(&g, 600);
    CHECK(SameKitchen(&g, &before) && Conserved(&g));
}

static void Test_FreedPlateIsRefilled(void)
{
    struct SushiGame g;

    printf("Test_FreedPlateIsRefilled\n");
    Begin(&g);
    FillEverything(&g);
    Press(&g, SUSHI_KEY_UP);
    Press(&g, SUSHI_KEY_RIGHT); // 皿1
    CHECK(g.focus == SUSHI_FOCUS_PLATE && g.plateCursor == 1);
    Step(&g, SUSHI_KEY_SELECT); // 試験用の消費
    CHECK((g.events & SUSHI_EV_DEBUG_CONSUMED) && (g.events & SUSHI_EV_PLATED) && g.eventPlates == 2);
    CHECK(g.plate[0] == SUSHI_KIND_MAGURO && g.plate[1] == SUSHI_KIND_TAMAGO && g.plate[2] == SUSHI_KIND_IKA);
    CHECK(g.cook[0].state == SUSHI_COOK_EMPTY && g.cook[1].state == SUSHI_COOK_DONE);
    Step(&g, 0);
    CHECK(g.cook[1].state == SUSHI_COOK_DONE); // 1枚の空きに移るのは1つだけ
    CHECK(Conserved(&g));
}

static void Test_PlatingOrderIsDeterministic(void)
{
    struct SushiGame g;

    printf("Test_PlatingOrderIsDeterministic\n");
    // 同じフレームに完成: 左の枠が先
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_SALMON);
    Tap(&g, SUSHI_ING_TAMAGO);
    g.cook[0].timer = g.cook[1].timer = 5;
    Idle(&g, 4);
    CHECK(CountPlates(&g) == 0);
    Step(&g, 0);
    CHECK(g.eventDoneSlots == 3 && g.eventPlates == 3);
    CHECK(g.plate[0] == SUSHI_KIND_SALMON && g.plate[1] == SUSHI_KIND_TAMAGO);
    // 同時に完成して皿が1枚だけ空いている: 左の枠だけが移る
    Begin(&g);
    g.plate[0] = g.plate[1] = SUSHI_KIND_IKA;
    g.kitchen.plated = g.kitchen.cookFinished = g.kitchen.cookStarted = g.kitchen.shariPlaced = 2;
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_SALMON);
    Tap(&g, SUSHI_ING_TAMAGO);
    g.cook[0].timer = g.cook[1].timer = 1;
    Step(&g, 0);
    CHECK(g.plate[2] == SUSHI_KIND_SALMON && g.cook[1].state == SUSHI_COOK_DONE && Conserved(&g));
    // 皿待ちの間は、右の枠でも先に完成したものが先
    Begin(&g);
    g.plate[0] = g.plate[1] = g.plate[2] = SUSHI_KIND_IKA;
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_SALMON);
    Tap(&g, SUSHI_ING_TAMAGO);
    g.cook[0].timer = 9;
    g.cook[1].timer = 3;
    Idle(&g, 20);
    CHECK(CountSlots(&g, SUSHI_COOK_DONE) == 2);
    CHECK(SushiLogic_DebugConsumePlate(&g, 2) == SUSHI_OK);
    Step(&g, 0);
    CHECK(g.plate[2] == SUSHI_KIND_TAMAGO && g.cook[0].state == SUSHI_COOK_DONE);
}

static void Test_BenchCursorReachesCookSlots(void)
{
    struct SushiGame g;

    printf("Test_BenchCursorReachesCookSlots\n");
    Begin(&g);
    Press(&g, SUSHI_KEY_UP);
    CHECK(g.focus == SUSHI_FOCUS_PLATE && g.plateCursor == 0);
    Press(&g, SUSHI_KEY_LEFT);
    CHECK(g.focus == SUSHI_FOCUS_COOK && g.cookCursor == 1);
    Press(&g, SUSHI_KEY_LEFT);
    CHECK(g.focus == SUSHI_FOCUS_COOK && g.cookCursor == 0);
    Press(&g, SUSHI_KEY_LEFT);
    CHECK(g.focus == SUSHI_FOCUS_PLATE && g.plateCursor == 2);
    Press(&g, SUSHI_KEY_RIGHT);
    CHECK(g.focus == SUSHI_FOCUS_COOK && g.cookCursor == 0);
    Press(&g, SUSHI_KEY_A);
    CHECK(g.focus == SUSHI_FOCUS_COOK);
    Press(&g, SUSHI_KEY_L);
    CHECK(g.focus == SUSHI_FOCUS_INGREDIENT);
    Press(&g, SUSHI_KEY_R);
    CHECK(g.focus == SUSHI_FOCUS_PLATE);
}

static void Test_CancelOnlySelectedSlot(void)
{
    struct SushiGame g;

    printf("Test_CancelOnlySelectedSlot\n");
    // シャリだけの枠1を取り消す。枠0の調理は続く
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_MAGURO);
    g.cook[0].timer = g.cook[0].timerMax = 200;
    FocusCook(&g, 1);
    Hold(&g, SUSHI_KEY_B, SUSHI_DISCARD_HOLD_FRAMES);
    CHECK(g.cook[1].state == SUSHI_COOK_SHARI); // まだ
    Step(&g, SUSHI_KEY_B);
    CHECK(g.events & SUSHI_EV_COOK_CANCELED);
    CHECK(g.cook[1].state == SUSHI_COOK_EMPTY && g.cook[0].state == SUSHI_COOK_COOKING);
    // 調理途中の枠0を取り消す。皿には何も出てこない
    Step(&g, 0);
    FocusCook(&g, 0);
    Hold(&g, SUSHI_KEY_B, SUSHI_DISCARD_HOLD_FRAMES + 1);
    CHECK((g.events & SUSHI_EV_COOK_CANCELED) && g.cook[0].state == SUSHI_COOK_EMPTY);
    Idle(&g, 300);
    CHECK(CountPlates(&g) == 0 && g.kitchen.canceledShari == 1 && g.kitchen.canceledCook == 1);
    CHECK(Conserved(&g));
    // 完成待ちの枠も捨てられる（廃棄あつかい）
    Begin(&g);
    FillEverything(&g);
    FocusCook(&g, 1);
    Hold(&g, SUSHI_KEY_B, SUSHI_DISCARD_HOLD_FRAMES + 1);
    CHECK((g.events & SUSHI_EV_DISCARDED) && g.cook[1].state == SUSHI_COOK_EMPTY);
    CHECK(g.cook[0].state == SUSHI_COOK_DONE && CountPlates(&g) == 3 && Conserved(&g));
}

static void Test_DiscardOnlySelectedPlate(void)
{
    struct SushiGame g;

    printf("Test_DiscardOnlySelectedPlate\n");
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_MAGURO);
    Idle(&g, COOK);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_SALMON);
    Idle(&g, COOK);
    Press(&g, SUSHI_KEY_R);
    Press(&g, SUSHI_KEY_RIGHT);
    Hold(&g, SUSHI_KEY_B, SUSHI_DISCARD_HOLD_FRAMES + 1);
    CHECK(g.events & SUSHI_EV_DISCARDED);
    CHECK(g.plate[0] == SUSHI_KIND_MAGURO && g.plate[1] == SUSHI_KIND_NONE);
    CHECK(g.focus == SUSHI_FOCUS_PLATE);
    // 押し続けても2つ目は捨てない。カーソルを動かしても同じ
    Hold(&g, SUSHI_KEY_B, 100);
    Hold(&g, SUSHI_KEY_B | SUSHI_KEY_LEFT, 1);
    Hold(&g, SUSHI_KEY_B, 100);
    CHECK(g.plateCursor == 0 && g.plate[0] == SUSHI_KIND_MAGURO && g.kitchen.discardedPlate == 1);
    Step(&g, 0);
    CHECK(g.focus == SUSHI_FOCUS_PLATE);
    CHECK(Conserved(&g));
    // 長押しの途中でカーソルを動かしたら、移った先の鮨も元の鮨も捨てない
    Begin(&g);
    FillEverything(&g);
    Press(&g, SUSHI_KEY_R);
    Hold(&g, SUSHI_KEY_B, 20);
    Hold(&g, SUSHI_KEY_B | SUSHI_KEY_RIGHT, 1);
    Hold(&g, SUSHI_KEY_B, 200);
    CHECK(g.plateCursor == 1 && CountPlates(&g) == 3 && g.kitchen.discardedPlate == 0);
}

static void Test_ShortBReturnsWithoutDiscard(void)
{
    struct SushiGame g;

    printf("Test_ShortBReturnsWithoutDiscard\n");
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_MAGURO);
    Idle(&g, COOK);
    Tap(&g, SUSHI_ING_SHARI);
    Press(&g, SUSHI_KEY_R);
    Hold(&g, SUSHI_KEY_B, SUSHI_DISCARD_HOLD_FRAMES); // ぎりぎりで離す
    Step(&g, 0);
    CHECK((g.events & SUSHI_EV_CANCEL) && g.focus == SUSHI_FOCUS_INGREDIENT);
    CHECK(g.plate[0] == SUSHI_KIND_MAGURO && g.cook[0].state == SUSHI_COOK_SHARI);
    FocusCook(&g, 0);
    Press(&g, SUSHI_KEY_B);
    CHECK(g.focus == SUSHI_FOCUS_INGREDIENT && g.cook[0].state == SUSHI_COOK_SHARI);
    // 空の皿・空の枠でも、B を離せば食材列へ戻る
    Press(&g, SUSHI_KEY_R);
    Press(&g, SUSHI_KEY_RIGHT);
    Hold(&g, SUSHI_KEY_B, 10);
    Step(&g, 0);
    CHECK(g.focus == SUSHI_FOCUS_INGREDIENT);
    // 食材列の B は調理枠に影響しない
    Hold(&g, SUSHI_KEY_B, 100);
    CHECK(g.cook[0].state == SUSHI_COOK_SHARI && CountPlates(&g) == 1);
}

static void Test_HoldDoesNotHitNewArrival(void)
{
    struct SushiGame g;

    printf("Test_HoldDoesNotHitNewArrival\n");
    // 空の皿で B を押している間に完成品が来ても捨てない
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_IKA);
    Press(&g, SUSHI_KEY_R);
    Hold(&g, SUSHI_KEY_B, 200);
    CHECK(g.plate[0] == SUSHI_KIND_IKA && g.kitchen.discardedPlate == 0);
    // 押した次のフレームに来た場合も同じ
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_IKA);
    Press(&g, SUSHI_KEY_R);
    Idle(&g, g.cook[0].timer - 2);
    Step(&g, SUSHI_KEY_B);
    CHECK(g.plate[0] == SUSHI_KIND_NONE && g.holdFrames == 1);
    Hold(&g, SUSHI_KEY_B, 200);
    CHECK(g.plate[0] == SUSHI_KIND_IKA && g.kitchen.discardedPlate == 0);
    // 調理中の枠を押している間に皿へ移ったら、移った先は捨てない
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI);
    Tap(&g, SUSHI_ING_IKA);
    g.cook[0].timer = 10;
    FocusCook(&g, 0);
    Hold(&g, SUSHI_KEY_B, 200);
    CHECK(g.plate[0] == SUSHI_KIND_IKA && g.cook[0].state == SUSHI_COOK_EMPTY);
    CHECK(g.kitchen.canceledCook == 0 && g.kitchen.discardedPlate == 0 && Conserved(&g));
    // 捨てて空いた皿に完成待ちの品が入っても、続けては捨てない
    Begin(&g);
    FillEverything(&g);
    Press(&g, SUSHI_KEY_R);
    Hold(&g, SUSHI_KEY_B, 300);
    CHECK(g.kitchen.discardedPlate == 1 && g.plate[0] == SUSHI_KIND_TAMAGO && Conserved(&g));
}

static void Test_BadCallsChangeNothing(void)
{
    struct SushiGame g;
    struct Kitchen before;

    printf("Test_BadCallsChangeNothing\n");
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI);
    before = Snapshot(&g);
    CHECK(SushiLogic_AddNeta(&g, SUSHI_ING_SHARI) == SUSHI_NG_BAD_TARGET);
    CHECK(SushiLogic_AddNeta(&g, SUSHI_ING_COUNT) == SUSHI_NG_BAD_TARGET);
    CHECK(SushiLogic_AddNeta(&g, 0xFFFFFFFF) == SUSHI_NG_BAD_TARGET);
    CHECK(SushiLogic_ClearCookSlot(&g, 1) == SUSHI_NG_EMPTY);
    CHECK(SushiLogic_ClearCookSlot(&g, SUSHI_COOK_SLOTS) == SUSHI_NG_BAD_TARGET);
    CHECK(SushiLogic_DiscardPlate(&g, 0) == SUSHI_NG_EMPTY);
    CHECK(SushiLogic_DiscardPlate(&g, SUSHI_PLATES) == SUSHI_NG_BAD_TARGET);
    CHECK(SushiLogic_DebugConsumePlate(&g, 2) == SUSHI_NG_EMPTY);
    CHECK(SushiLogic_DebugConsumePlate(&g, 99) == SUSHI_NG_BAD_TARGET);
    CHECK(SameKitchen(&g, &before));
}

static void Test_HoldingACooksOnce(void)
{
    struct SushiGame g;
    u32 i, picks = 0;

    printf("Test_HoldingACooksOnce\n");
    Begin(&g);
    for (i = 0; i < 300; i++)
    {
        Step(&g, SUSHI_KEY_A);
        picks += (g.events & (SUSHI_EV_PICK_SHARI | SUSHI_EV_INVALID)) != 0;
    }
    CHECK(picks == 1 && CountSlots(&g, SUSHI_COOK_SHARI) == 1);
    Step(&g, 0);
    Select(&g, SUSHI_ING_MAGURO);
    for (i = 0, picks = 0; i < 300; i++)
    {
        Step(&g, SUSHI_KEY_A);
        picks += (g.events & (SUSHI_EV_PICK_NETA | SUSHI_EV_INVALID)) != 0;
    }
    CHECK(picks == 1 && g.kitchen.cookStarted == 1 && CountPlates(&g) == 1);
}

static void Test_AIsNotLostWhenDirectionOverlaps(void)
{
    struct SushiGame g;

    printf("Test_AIsNotLostWhenDirectionOverlaps\n");
    Begin(&g);
    Step(&g, SUSHI_KEY_A | SUSHI_KEY_RIGHT); // 見えているシャリに効き、カーソルも動く
    CHECK((g.events & SUSHI_EV_PICK_SHARI) && g.ingredientCursor == SUSHI_ING_MAGURO);
    CHECK(g.cook[0].state == SUSHI_COOK_SHARI);
}

static void Test_PauseFreezesCooking(void)
{
    struct SushiGame g;
    struct Kitchen before;
    u32 frames = 0;

    printf("Test_PauseFreezesCooking\n");
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI);
    Pick(&g, SUSHI_ING_SALMON);
    Idle(&g, 12);
    before = Snapshot(&g);
    Press(&g, SUSHI_KEY_START);
    CHECK(g.phase == SUSHI_PHASE_PAUSED);
    Idle(&g, 600);
    Hold(&g, SUSHI_KEY_A | SUSHI_KEY_B, 100);
    Idle(&g, 1);
    CHECK(SameKitchen(&g, &before));
    CHECK(SushiLogic_PlaceShari(&g) == SUSHI_NG_NOT_PLAYING && SameKitchen(&g, &before));
    Step(&g, SUSHI_KEY_START);
    CHECK(g.phase == SUSHI_PHASE_PLAYING && SameKitchen(&g, &before)); // 再開のフレームも進まない
    while (CountPlates(&g) == 0 && frames < 1000)
    {
        Step(&g, 0);
        frames++;
    }
    CHECK(frames == COOK - 12);
    // B を押したまま休憩しても、再開後に捨てない
    Press(&g, SUSHI_KEY_R);
    Hold(&g, SUSHI_KEY_B, 20);
    Step(&g, SUSHI_KEY_B | SUSHI_KEY_START);
    CHECK(g.phase == SUSHI_PHASE_PAUSED && g.holdFrames == 0);
    Hold(&g, SUSHI_KEY_B, 60);
    Step(&g, SUSHI_KEY_B | SUSHI_KEY_START);
    Hold(&g, SUSHI_KEY_B, 100);
    CHECK(g.phase == SUSHI_PHASE_PLAYING && CountPlates(&g) == 1);
}

static void Test_ClosingFreezesKitchen(void)
{
    struct SushiGame g;
    struct Kitchen before;
    u32 i;

    printf("Test_ClosingFreezesKitchen\n");
    Begin(&g);
    FillEverything(&g);
    CHECK(SushiLogic_ClearCookSlot(&g, 1) == SUSHI_OK);
    Tap(&g, SUSHI_ING_SHARI);
    g.framesLeft = 10;
    g.ingredientCursor = SUSHI_ING_MAGURO;
    Pick(&g, SUSHI_ING_MAGURO);      // 調理の途中で閉店する
    Idle(&g, 20);
    CHECK(g.phase == SUSHI_PHASE_CLOSED);
    CHECK(g.cook[0].state == SUSHI_COOK_DONE && g.cook[1].state == SUSHI_COOK_COOKING);
    before = Snapshot(&g);
    Idle(&g, 200);
    CHECK(SushiLogic_PlaceShari(&g) == SUSHI_NG_NOT_PLAYING);
    CHECK(SushiLogic_AddNeta(&g, SUSHI_ING_IKA) == SUSHI_NG_NOT_PLAYING);
    CHECK(SushiLogic_ClearCookSlot(&g, 0) == SUSHI_NG_NOT_PLAYING);
    CHECK(SushiLogic_DiscardPlate(&g, 0) == SUSHI_NG_NOT_PLAYING);
    CHECK(SushiLogic_DebugConsumePlate(&g, 0) == SUSHI_NG_NOT_PLAYING);
    for (i = 1; i < 10; i++)         // A（退出）以外のすべてのキー
        Press(&g, 1 << i);
    Hold(&g, SUSHI_KEY_B, 100);
    Step(&g, 0);
    CHECK(g.phase == SUSHI_PHASE_CLOSED && SameKitchen(&g, &before));
    Press(&g, SUSHI_KEY_A);
    CHECK(g.phase == SUSHI_PHASE_EXIT && SameKitchen(&g, &before));
    // ちょうど最後の営業フレームで完成したものは、皿へ移ってから閉まる
    Begin(&g);
    Tap(&g, SUSHI_ING_SHARI);
    Pick(&g, SUSHI_ING_IKA);
    g.framesLeft = COOK;
    Idle(&g, COOK);
    CHECK(g.phase == SUSHI_PHASE_CLOSED && g.plate[0] == SUSHI_KIND_IKA);
}

static void Test_ReentryStartsClean(void)
{
    struct SushiGame g, fresh;

    printf("Test_ReentryStartsClean\n");
    memset(&fresh, 0, sizeof(fresh));
    SushiLogic_Init(&fresh, 99);
    Begin(&g);
    FillEverything(&g);
    Press(&g, SUSHI_KEY_R);
    Hold(&g, SUSHI_KEY_B, 10);
    SushiLogic_Init(&g, 99);
    CHECK(memcmp(&g, &fresh, sizeof(g)) == 0);
    CHECK(CountSlots(&g, SUSHI_COOK_EMPTY) == SUSHI_COOK_SLOTS && CountPlates(&g) == 0);
    memset(&g, 0xFF, sizeof(g)); // 前回の中身に左右されない
    SushiLogic_Init(&g, 99);
    CHECK(memcmp(&g, &fresh, sizeof(g)) == 0);
}

// Phase 2 の Test_ServingIsNotImplementedYet を、提供処理の実装にあわせて置き換えたもの。
// 「判定も消費もしない」→「客がいなければ、どの皿・席の組でも拒否して何も変えない」。
static void Test_ServingNeedsCustomer(void)
{
    struct SushiGame g;
    u32 plate, seat;

    printf("Test_ServingNeedsCustomer\n");
    Begin(&g);
    FillEverything(&g);
    for (plate = 0; plate < SUSHI_PLATES; plate++)
    {
        for (seat = 0; seat < SUSHI_SEATS; seat++)
        {
            CHECK(SushiLogic_Serve(&g, plate, seat, g.seat[seat].visitId) == SUSHI_NG_NO_CUSTOMER);
        }
    }
    CHECK(CountPlates(&g) == 3 && g.seat[0].servedMask == 0);
    g.focus = SUSHI_FOCUS_PLATE;
    Press(&g, SUSHI_KEY_SELECT); // 試験用の消費は注文・売上・コンボに触れない
    CHECK(g.kitchen.debugConsumed == 1);
    CHECK(g.stats.sales == 0 && g.stats.combo == 0 && g.stats.sushiServed == 0);
    CHECK(g.seat[0].servedMask == 0 && Conserved(&g));
}

// ---------------- ランダム入力 ----------------
static u32 sRng;

static u32 Rand(u32 n)
{
    sRng ^= sRng << 13;
    sRng ^= sRng >> 17;
    sRng ^= sRng << 5;
    return sRng % n;
}

static int SlotIsSane(const struct SushiCookSlot *s)
{
    switch (s->state)
    {
    case SUSHI_COOK_EMPTY:
        return s->kind == 0 && s->timer == 0 && s->timerMax == 0 && s->seq == 0;
    case SUSHI_COOK_SHARI:
        return s->kind == 0 && s->timer == 0 && s->seq != 0;
    case SUSHI_COOK_COOKING:
        return s->kind > 0 && s->kind < SUSHI_KIND_COUNT && s->timer > 0 && s->timer <= s->timerMax;
    case SUSHI_COOK_DONE:
        return s->kind > 0 && s->kind < SUSHI_KIND_COUNT && s->timer == 0 && s->seq != 0;
    }
    return 0;
}

static void CountKinds(const struct SushiGame *g, int *kinds)
{
    u32 i;

    memset(kinds, 0, sizeof(int) * SUSHI_KIND_COUNT);
    for (i = 0; i < SUSHI_COOK_SLOTS; i++)
        kinds[g->cook[i].kind]++;
    for (i = 0; i < SUSHI_PLATES; i++)
        kinds[g->plate[i]]++;
}

// 1フレーム分の前後を比べ、許された変化だけが起きたかを調べる。0 なら正常、ほかは違反の番号。
static int CheckTransition(const struct SushiGame *a, const struct SushiGame *b, u16 held)
{
    int before[SUSHI_KIND_COUNT], after[SUSHI_KIND_COUNT];
    u32 i, removed = 0;
    u16 newKeys = held & ~a->prevHeld;
    bool32 running = a->phase == SUSHI_PHASE_PLAYING && !(newKeys & SUSHI_KEY_START);

    for (i = 0; i < SUSHI_COOK_SLOTS; i++)
        if (!SlotIsSane(&b->cook[i]))
            return 1;
    for (i = 0; i < SUSHI_PLATES; i++)
        if (b->plate[i] >= SUSHI_KIND_COUNT)
            return 2;
    if (!Conserved(b))
        return 3;
    if (b->ingredientCursor >= SUSHI_ING_COUNT || b->plateCursor >= SUSHI_PLATES
     || b->cookCursor >= SUSHI_COOK_SLOTS || b->seatCursor >= SUSHI_SEATS || b->focus > SUSHI_FOCUS_COOK)
        return 4;
    if (!running)
    {
        struct Kitchen k = Snapshot(a);

        return SameKitchen(b, &k) && a->framesLeft == b->framesLeft ? 0 : 5;
    }
    if (CountSlots(b, SUSHI_COOK_DONE) > 0 && CountPlates(b) < SUSHI_PLATES)
        return 6; // 皿が空いているのに搬出されていない
    if ((b->events & (SUSHI_EV_PICK_SHARI | SUSHI_EV_PICK_NETA)) && (!(newKeys & SUSHI_KEY_A) || (b->events & SUSHI_EV_INVALID)))
        return 7;
    {
        struct SushiStats stats = b->stats;

        stats.discarded = a->stats.discarded; // 廃棄数だけは調理場の操作で増える
        if (b->phase == SUSHI_PHASE_CLOSED)
        {
            // 閉店の瞬間だけ、皿と枠に残った完成品を数える（Phase 4 で追加した項目）
            if (stats.leftover != CountPlates(b) + CountSlots(b, SUSHI_COOK_DONE))
                return 30;
            stats.leftover = 0;
        }
        if (memcmp(&a->stats, &stats, sizeof(stats)) || memcmp(a->seat, b->seat, sizeof(a->seat))
         || b->stats.discarded != (u16)(b->kitchen.discardedPlate + b->kitchen.discardedSlot))
            return 8;
    }

    // 鮨の種類ごとの数: 増えるのは調理開始、減るのは選択中の対象の取り消し・廃棄・試験用消費だけ
    CountKinds(a, before);
    CountKinds(b, after);
    if (b->events & SUSHI_EV_PICK_NETA)
    {
        before[Sushi_KindFromNeta(b->eventArg)]++;
        if ((u16)(b->kitchen.cookStarted - a->kitchen.cookStarted) != 1)
            return 9;
    }
    for (i = 1; i < SUSHI_KIND_COUNT; i++)
    {
        if (after[i] > before[i])
            return 10;
        removed += before[i] - after[i];
    }
    if (removed > 1)
        return 11;
    if (removed == 1 && !(b->events & (SUSHI_EV_COOK_CANCELED | SUSHI_EV_DISCARDED | SUSHI_EV_DEBUG_CONSUMED)))
        return 12;
    if ((b->events & (SUSHI_EV_COOK_CANCELED | SUSHI_EV_DISCARDED)) && !(held & SUSHI_KEY_B))
        return 13;

    // 皿の鮨は、選択中の皿で捨てる・消費するとき以外は消えも入れ替わりもしない
    for (i = 0; i < SUSHI_PLATES; i++)
    {
        if (a->plate[i] == SUSHI_KIND_NONE)
        {
            if (b->plate[i] != SUSHI_KIND_NONE && !(b->eventPlates & (1 << i)))
                return 14;
        }
        else if (b->plate[i] != a->plate[i] || (b->eventPlates & (1 << i)))
        {
            if (a->focus != SUSHI_FOCUS_PLATE || a->plateCursor != i
             || !(b->events & (SUSHI_EV_DISCARDED | SUSHI_EV_DEBUG_CONSUMED)))
                return 15;
        }
    }
    // 選んでいない調理枠は、ネタ追加・調理の進行・搬出だけで変わる
    for (i = 0; i < SUSHI_COOK_SLOTS; i++)
    {
        const struct SushiCookSlot *s = &a->cook[i], *t = &b->cook[i];

        if (a->focus == SUSHI_FOCUS_COOK && a->cookCursor == i)
            continue;
        if (s->state == SUSHI_COOK_SHARI && t->state != SUSHI_COOK_SHARI
         && !(t->state == SUSHI_COOK_COOKING && (b->events & SUSHI_EV_PICK_NETA)))
            return 16;
        if (s->state == SUSHI_COOK_COOKING && s->timer > 1
         && (t->state != SUSHI_COOK_COOKING || t->timer != s->timer - 1 || t->kind != s->kind))
            return 17;
        if (s->state == SUSHI_COOK_DONE && t->state != SUSHI_COOK_DONE && !(b->events & SUSHI_EV_PLATED))
            return 18;
    }
    return 0;
}

static u16 RandomKeys(u16 held)
{
    u32 r = Rand(100);

    if (r < 45)
        return held;             // 押しっぱなし（十字リピートが起きるように）
    if (r < 65)
        return 0;
    if (r < 80)
        return SUSHI_KEY_A;
    if (r < 93)
        return 1 << Rand(10);
    return Rand(1024);           // 同時押し
}

// ときどき B の長押しを最後まで続ける
static u16 NextKeys(const struct SushiGame *g, u16 held, u32 *bHold)
{
    if (*bHold > 0)
    {
        (*bHold)--;
        return SUSHI_KEY_B;
    }
    if (Rand(120) == 0)
        *bHold = 25 + Rand(40);
    held = RandomKeys(held);
    if (g->phase == SUSHI_PHASE_PAUSED && Rand(50) != 0)
        held &= ~SUSHI_KEY_SELECT; // すぐ中断してばかりにならないように
    return held;
}

static void Test_RandomInput(void)
{
    static struct SushiGame g, before;
    u32 seed, violations = 0, frames = 0, sessions = 0, closed = 0, quit = 0;
    u32 cooked = 0, discarded = 0, canceled = 0, consumed = 0, fullFrames = 0;

    printf("Test_RandomInput\n");
    for (seed = 1; seed <= 1000 && violations == 0; seed++)
    {
        u16 held = 0;
        u32 bHold = 0;

        sRng = (seed * 2654435761u) | 1;
        SushiLogic_Init(&g, seed);
        NoCustomers(&g);
        sessions++;
        while (g.phase != SUSHI_PHASE_EXIT)
        {
            int bad;

            held = NextKeys(&g, held, &bHold);
            before = g;
            Step(&g, held);
            frames++;
            fullFrames += SushiLogic_PlatesFull(&g);
            bad = CheckTransition(&before, &g, held);
            if (bad)
            {
                violations++;
                printf("  seed %u frame %u: 違反 %d (keys %03x)\n", seed, g.frameCount, bad, held);
                break;
            }
        }
        if (g.exitReason == SUSHI_EXIT_FINISHED)
            closed++;
        else
            quit++;
        cooked += g.kitchen.plated;
        discarded += g.kitchen.discardedPlate + g.kitchen.discardedSlot;
        canceled += g.kitchen.canceledShari + g.kitchen.canceledCook;
        consumed += g.kitchen.debugConsumed;
    }
    printf("  %u 回の営業（閉店 %u、中断 %u）、%u フレーム: 搬出 %u、廃棄 %u、取り消し %u、試験用消費 %u、皿満杯 %u フレーム\n",
           sessions, closed, quit, frames, cooked, discarded, canceled, consumed, fullFrames);
    CHECK(violations == 0);
    // 試験が実際に各経路を通ったこと
    CHECK(closed > 0 && quit > 0);
    CHECK(cooked > 1000 && discarded > 100 && canceled > 100 && consumed > 100 && fullFrames > 1000);
}

static void Test_RandomInputLongRun(void)
{
    static struct SushiGame g, before;
    u32 i, violations = 0, bHold = 0;
    u16 held = 0;

    printf("Test_RandomInputLongRun\n");
    sRng = 20261211;
    SushiLogic_Init(&g, 1);
    for (i = 0; i < 3000000 && violations == 0; i++)
    {
        int bad;

        held = NextKeys(&g, held, &bHold);
        if (g.phase == SUSHI_PHASE_PAUSED)
            held &= ~SUSHI_KEY_SELECT;        // 中断させずに続ける
        g.framesLeft = SUSHI_BUSINESS_FRAMES; // 閉店させない
        NoCustomers(&g);
        before = g;
        Step(&g, held);
        bad = CheckTransition(&before, &g, held);
        if (bad)
        {
            violations++;
            printf("  frame %u: 違反 %d\n", i, bad);
        }
    }
    printf("  連続 %u フレーム（90秒営業の約 %u 回分）\n", i, i / SUSHI_BUSINESS_FRAMES);
    CHECK(violations == 0 && i == 3000000);
}

int main(void)
{
    Test_RecipesAllCookable();
    Test_NetaWithoutShariIsRejected();
    Test_ShariRejectedWhenSlotsFull();
    Test_TwoSlotsCookInParallel();
    Test_SameKindRepeatedly();
    Test_OldestShariFirst();
    Test_CookTakesExactFrames();
    Test_AutoPlatingFillsLeftmost();
    Test_FullPlatesHoldFinished();
    Test_FreedPlateIsRefilled();
    Test_PlatingOrderIsDeterministic();
    Test_BenchCursorReachesCookSlots();
    Test_CancelOnlySelectedSlot();
    Test_DiscardOnlySelectedPlate();
    Test_ShortBReturnsWithoutDiscard();
    Test_HoldDoesNotHitNewArrival();
    Test_BadCallsChangeNothing();
    Test_HoldingACooksOnce();
    Test_AIsNotLostWhenDirectionOverlaps();
    Test_PauseFreezesCooking();
    Test_ClosingFreezesKitchen();
    Test_ReentryStartsClean();
    Test_ServingNeedsCustomer();
    Test_RandomInput();
    Test_RandomInputLongRun();
    printf("%d checks, %d failures\n", sChecks, sFailures);
    return sFailures ? 1 : 0;
}
