// 鮨屋ミニゲームの接客ロジックをPC上で試験する（Phase 3）。
//   sh tools/sushi/host_test/run.sh
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_logic.h"
#include "sushi_bot.h"

static int sFailures;
static int sChecks;

#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void Step(struct SushiGame *g, u16 held) { SushiLogic_Step(g, held); }
static void Press(struct SushiGame *g, u16 key) { Step(g, key); Step(g, 0); }
static void Idle(struct SushiGame *g, u32 frames) { while (frames--) Step(g, 0); }

static void Begin(struct SushiGame *g)
{
    SushiLogic_Init(g, 12345);
    Step(g, 0);
}

// 自動の来店を止めて、決まった客だけで試すとき用
static void BeginAlone(struct SushiGame *g)
{
    Begin(g);
    g->arrivalTimer = 0xFFFF;
}

static struct SushiCustomer *Seat(struct SushiGame *g, u32 seat, u8 a, u8 b, u8 c)
{
    struct SushiCustomer *p = &g->seat[seat];

    memset(p, 0, sizeof(*p));
    p->state = SUSHI_SEAT_WAITING;
    p->visitId = g->nextVisitId++;
    p->order[0] = a;
    p->order[1] = b;
    p->order[2] = c;
    p->orderCount = 1 + (b != 0) + (c != 0);
    p->patience = p->patienceMax = SUSHI_PATIENCE_FRAMES;
    g->stats.visitors++;
    g->stats.sushiOrdered += p->orderCount;
    return p;
}

static void Plate(struct SushiGame *g, u32 plate, u8 kind)
{
    g->plate[plate] = kind;
    g->kitchen.shariPlaced++;
    g->kitchen.cookStarted++;
    g->kitchen.cookFinished++;
    g->kitchen.plated++;
}

static u32 ServeAt(struct SushiGame *g, u32 plate, u32 seat)
{
    return SushiLogic_Serve(g, plate, seat, g->seat[seat].visitId);
}

// 客・調理場・成績・乱数がすべて同じか
static int SameService(const struct SushiGame *a, const struct SushiGame *b)
{
    return memcmp(a->seat, b->seat, sizeof(a->seat)) == 0 && memcmp(&a->stats, &b->stats, sizeof(a->stats)) == 0
        && memcmp(a->plate, b->plate, sizeof(a->plate)) == 0 && memcmp(a->cook, b->cook, sizeof(a->cook)) == 0
        && memcmp(&a->kitchen, &b->kitchen, sizeof(a->kitchen)) == 0
        && a->arrivalTimer == b->arrivalTimer && a->rngState == b->rngState && a->nextVisitId == b->nextVisitId;
}

static u32 CountState(const struct SushiGame *g, u8 state)
{
    u32 i, n = 0;

    for (i = 0; i < SUSHI_SEATS; i++)
        n += g->seat[i].state == state;
    return n;
}

static void Test_ArrivalTiming(void)
{
    struct SushiGame g;
    u32 seed, frame, last, arrivals = 0, bad = 0, min = 9999, max = 0;

    printf("Test_ArrivalTiming\n");
    SushiLogic_Init(&g, 5);
    for (frame = 1; !(g.events & SUSHI_EV_ARRIVED) && frame < 1000; frame++)
        Step(&g, 0);
    CHECK(g.frameCount == SUSHI_FIRST_ARRIVAL_FRAMES && g.stats.visitors == 1);
    CHECK(g.seat[0].state == SUSHI_SEAT_ARRIVING && g.seat[0].orderCount == 0 && g.seat[0].visitId == 1);
    CHECK(g.stats.sushiOrdered == 0);
    Idle(&g, SUSHI_ARRIVE_FRAMES - 1);
    CHECK(g.seat[0].state == SUSHI_SEAT_ARRIVING);
    Step(&g, 0);
    CHECK((g.events & SUSHI_EV_ORDERED) && g.seat[0].state == SUSHI_SEAT_WAITING);
    CHECK(g.seat[0].patience == SUSHI_PATIENCE_FRAMES && g.stats.sushiOrdered == g.seat[0].orderCount);
    // 来店間隔は、席が空いている限り 180〜300 フレーム
    for (seed = 1; seed <= 300; seed++)
    {
        SushiLogic_Init(&g, seed);
        last = 0;
        while (g.phase == SUSHI_PHASE_PLAYING)
        {
            u32 i;

            Step(&g, 0);
            for (i = 0; i < SUSHI_SEATS; i++) // 席を空け続ける
                if (g.seat[i].state == SUSHI_SEAT_WAITING)
                    memset(&g.seat[i], 0, sizeof(g.seat[i]));
            if (!(g.events & SUSHI_EV_ARRIVED))
                continue;
            if (last != 0)
            {
                u32 gap = g.frameCount - last;

                arrivals++;
                bad += gap < 180 || gap > 300;
                min = gap < min ? gap : min;
                max = gap > max ? gap : max;
            }
            last = g.frameCount;
        }
    }
    CHECK(arrivals > 5000 && bad == 0 && min == 180 && max == 300);
}

static void Test_ThreeSeatsAndFullHouse(void)
{
    struct SushiGame g;
    struct SushiCustomer before[SUSHI_SEATS];
    u32 i, over = 0, waited = 0;

    printf("Test_ThreeSeatsAndFullHouse\n");
    Begin(&g);
    while (g.stats.visitors < 3)
        Step(&g, 0);
    Idle(&g, SUSHI_ARRIVE_FRAMES);
    CHECK(CountState(&g, SUSHI_SEAT_WAITING) == 3);
    // 満席の間は、既存の客を上書きせずに待つ
    for (i = 0; i < SUSHI_SEATS; i++)
        g.seat[i].patience = g.seat[i].patienceMax = 60000;
    memcpy(before, g.seat, sizeof(before));
    for (i = 0; i < 1000; i++)
    {
        Step(&g, 0);
        over += g.stats.visitors != 3 || (g.events & SUSHI_EV_ARRIVED);
        waited += g.arrivalTimer == 0;
    }
    CHECK(over == 0 && waited > 600);
    for (i = 0; i < SUSHI_SEATS; i++)
    {
        before[i].patience = g.seat[i].patience;
        CHECK(memcmp(&before[i], &g.seat[i], sizeof(before[i])) == 0);
    }
    // 席が空いたら、待っていた客が次のフレームに来る。次の間隔はそこから数える
    g.seat[1].patience = 1;
    Step(&g, 0);
    CHECK((g.events & SUSHI_EV_TIMED_OUT) && g.seat[1].state == SUSHI_SEAT_TIMED_OUT);
    Idle(&g, SUSHI_TIMEOUT_FRAMES + SUSHI_LEAVE_FRAMES);
    CHECK(g.seat[1].state == SUSHI_SEAT_EMPTY && g.stats.visitors == 3);
    Step(&g, 0);
    CHECK((g.events & SUSHI_EV_ARRIVED) && g.seat[1].state == SUSHI_SEAT_ARRIVING && g.seat[1].visitId == 4);
    CHECK(g.arrivalTimer >= 180 && g.arrivalTimer <= 300);
}

static void Test_OrdersAreReproducibleAndUniform(void)
{
    static struct SushiGame a, b;
    u32 kinds[SUSHI_KIND_COUNT] = { 0 }, counts[SUSHI_MAX_ORDER + 1] = { 0 }, looks[SUSHI_LOOK_COUNT] = { 0 };
    u32 i, j, seed, different = 0, repeated = 0, total = 0, orders = 0, bad = 0, same = 1;

    printf("Test_OrdersAreReproducibleAndUniform\n");
    SushiLogic_Init(&a, 777);
    SushiLogic_Init(&b, 777);
    for (i = 0; i < SUSHI_BUSINESS_FRAMES; i++)
    {
        // 食材を選ぶ操作が違っても、同じシードなら来る客と注文は変わらない
        Step(&a, 0);
        Step(&b, (i / 3) % 2 ? SUSHI_KEY_RIGHT : 0);
        same &= memcmp(a.seat, b.seat, sizeof(a.seat)) == 0;
    }
    CHECK(same && a.stats.visitors >= 10);
    for (seed = 1; seed <= 2000; seed++)
    {
        SushiLogic_Init(&a, seed);
        Idle(&a, 700);
        SushiLogic_Init(&b, seed + 1);
        Idle(&b, 700);
        different += memcmp(a.seat, b.seat, sizeof(a.seat)) != 0;
        for (i = 0; i < SUSHI_SEATS; i++)
        {
            const struct SushiCustomer *c = &a.seat[i];

            if (c->state != SUSHI_SEAT_WAITING)
                continue;
            orders++;
            if (c->orderCount < 1 || c->orderCount > 3 || c->look >= SUSHI_LOOK_COUNT)
            {
                bad++;
                continue;
            }
            counts[c->orderCount]++;
            looks[c->look]++;
            for (j = 0; j < c->orderCount; j++)
            {
                bad += c->order[j] == SUSHI_KIND_NONE || c->order[j] >= SUSHI_KIND_COUNT;
                kinds[c->order[j] % SUSHI_KIND_COUNT]++;
                total++;
            }
            for (; j < SUSHI_MAX_ORDER; j++)
                bad += c->order[j] != SUSHI_KIND_NONE;
            repeated += c->orderCount >= 2 && c->order[0] == c->order[1];
        }
    }
    CHECK(bad == 0 && different > 1990 && repeated > 100);
    for (i = 1; i < SUSHI_KIND_COUNT; i++)
        CHECK(kinds[i] * 100 > total * 18 && kinds[i] * 100 < total * 22);      // 均等（20%±2）
    for (i = 1; i <= SUSHI_MAX_ORDER; i++)
        CHECK(counts[i] * 100 > orders * 30 && counts[i] * 100 < orders * 37);  // 1〜3貫も均等
    for (i = 0; i < SUSHI_LOOK_COUNT; i++)
        CHECK(looks[i] > 0);
}

// 皿を選ぶ → A → 客を選ぶ → A の実際の操作で提供する
static void Test_ServeByButtons(void)
{
    struct SushiGame g;
    u32 i;

    printf("Test_ServeByButtons\n");
    BeginAlone(&g);
    Seat(&g, 0, SUSHI_KIND_MAGURO, 0, 0);
    Seat(&g, 2, SUSHI_KIND_IKA, SUSHI_KIND_TAMAGO, 0);
    Plate(&g, 0, SUSHI_KIND_TAMAGO);
    Press(&g, SUSHI_KEY_R);
    Step(&g, SUSHI_KEY_A);
    CHECK((g.events & SUSHI_EV_PLATE_PICKED) && g.focus == SUSHI_FOCUS_SEAT && g.seatCursor == 2); // 待っている客へ合う
    Step(&g, 0);
    Press(&g, SUSHI_KEY_RIGHT);
    CHECK(g.seatCursor == 0);                        // 空席（席1）は飛ばす
    Press(&g, SUSHI_KEY_LEFT);
    CHECK(g.seatCursor == 2);
    Press(&g, SUSHI_KEY_B);                          // 取り消しても何も減らない
    CHECK(g.focus == SUSHI_FOCUS_PLATE && g.plate[0] == SUSHI_KIND_TAMAGO && g.stats.sushiServed == 0);
    Press(&g, SUSHI_KEY_A);
    Step(&g, SUSHI_KEY_A);
    CHECK((g.events & SUSHI_EV_SERVED) && !(g.events & (SUSHI_EV_ORDER_COMPLETE | SUSHI_EV_SERVE_WRONG)));
    CHECK(g.eventArg == 0 && g.eventArg2 == 2 && g.focus == SUSHI_FOCUS_PLATE);
    CHECK(g.plate[0] == SUSHI_KIND_NONE && g.seat[2].servedMask == 2 && g.seat[2].state == SUSHI_SEAT_WAITING);
    CHECK(g.stats.sushiServed == 1 && g.stats.sales == 0 && g.kitchen.served == 1);
    // A と十字が重なっても、画面で指している客に出す
    Plate(&g, 0, SUSHI_KIND_MAGURO);
    Step(&g, 0);
    Press(&g, SUSHI_KEY_A);
    CHECK(g.seatCursor == 0);
    Step(&g, SUSHI_KEY_A | SUSHI_KEY_RIGHT);
    CHECK((g.events & SUSHI_EV_ORDER_COMPLETE) && g.seat[0].state == SUSHI_SEAT_COMPLETED && g.stats.sales == 150);
    // A を押しっぱなしにしても、「持つ」と「出す」が1回の押下で続けて起きない
    Plate(&g, 0, SUSHI_KIND_IKA);
    Step(&g, 0);
    for (i = 0; i < 200; i++)
        Step(&g, SUSHI_KEY_A);
    CHECK(g.focus == SUSHI_FOCUS_SEAT && g.plate[0] == SUSHI_KIND_IKA);
}

static void Test_CursorPicksMostUrgent(void)
{
    struct SushiGame g;

    printf("Test_CursorPicksMostUrgent\n");
    BeginAlone(&g);
    Seat(&g, 0, SUSHI_KIND_IKA, 0, 0)->patience = 900;
    Seat(&g, 1, SUSHI_KIND_IKA, 0, 0)->patience = 300;
    Seat(&g, 2, SUSHI_KIND_MAGURO, 0, 0)->patience = 50;
    Plate(&g, 0, SUSHI_KIND_IKA);
    Plate(&g, 1, SUSHI_KIND_MENEGI);
    Press(&g, SUSHI_KEY_R);
    Press(&g, SUSHI_KEY_A);
    CHECK(g.seatCursor == 1);       // イカを待つ客のうち、急いでいる方
    Press(&g, SUSHI_KEY_B);
    g.seat[0].patience = g.seat[1].patience;
    Press(&g, SUSHI_KEY_A);
    CHECK(g.seatCursor == 0);       // 同じなら左
    Press(&g, SUSHI_KEY_B);
    Press(&g, SUSHI_KEY_RIGHT);
    Press(&g, SUSHI_KEY_A);         // 誰も待っていない鮨
    CHECK(g.focus == SUSHI_FOCUS_SEAT && g.seatCursor == 0);
}

static void Test_WrongServe(void)
{
    struct SushiGame g, before;
    u32 i;

    printf("Test_WrongServe\n");
    BeginAlone(&g);
    Seat(&g, 0, SUSHI_KIND_MAGURO, SUSHI_KIND_IKA, 0);
    Plate(&g, 0, SUSHI_KIND_SALMON);
    before = g;
    for (i = 1; i <= 3; i++)
    {
        CHECK(ServeAt(&g, 0, 0) == SUSHI_NG_WRONG_ORDER && (g.events & SUSHI_EV_SERVE_WRONG));
        CHECK(g.stats.mistakes == i && g.plate[0] == SUSHI_KIND_SALMON);
    }
    before.stats.mistakes = 3;
    CHECK(SameService(&g, &before));     // 回数のほかは何も変わらない（待ち時間も減らない）
    // 提供済みの鮨と同じ種類をもう一度出すのも注文ミス
    Plate(&g, 1, SUSHI_KIND_IKA);
    Plate(&g, 2, SUSHI_KIND_IKA);
    CHECK(ServeAt(&g, 1, 0) == SUSHI_OK);
    CHECK(ServeAt(&g, 2, 0) == SUSHI_NG_WRONG_ORDER && g.plate[2] == SUSHI_KIND_IKA && g.stats.sushiServed == 1);
    // 操作で出した場合は皿の選択へ戻り、鮨は残る
    Press(&g, SUSHI_KEY_R);
    Press(&g, SUSHI_KEY_A);
    Step(&g, SUSHI_KEY_A);
    CHECK((g.events & SUSHI_EV_SERVE_WRONG) && !(g.events & SUSHI_EV_INVALID));
    CHECK(g.focus == SUSHI_FOCUS_PLATE && g.plate[0] == SUSHI_KIND_SALMON && g.stats.mistakes == 5 && g.stats.sales == 0);
}

static void Test_InvalidServe(void)
{
    struct SushiGame g, before;
    static const u8 sStates[] = { SUSHI_SEAT_EMPTY, SUSHI_SEAT_ARRIVING, SUSHI_SEAT_COMPLETED, SUSHI_SEAT_TIMED_OUT, SUSHI_SEAT_LEAVING };
    u32 i;

    printf("Test_InvalidServe\n");
    BeginAlone(&g);
    Plate(&g, 0, SUSHI_KIND_MAGURO);
    Seat(&g, 1, SUSHI_KIND_MAGURO, 0, 0);
    // 提供待ち以外の席（空席・来店中・会計後・時間切れ・退店中）
    for (i = 0; i < ARRAY_COUNT(sStates); i++)
    {
        g.seat[1].state = sStates[i];
        g.seat[1].timer = 5;
        before = g;
        CHECK(ServeAt(&g, 0, 1) == SUSHI_NG_NO_CUSTOMER && (g.events & SUSHI_EV_NO_CUSTOMER));
        CHECK(SameService(&g, &before) && g.stats.mistakes == 0);
    }
    g.seat[1].state = SUSHI_SEAT_WAITING;
    before = g;
    CHECK(ServeAt(&g, 1, 1) == SUSHI_NG_EMPTY);                                     // 空の皿
    CHECK(SushiLogic_Serve(&g, SUSHI_PLATES, 1, 2) == SUSHI_NG_BAD_TARGET);
    CHECK(SushiLogic_Serve(&g, 0, SUSHI_SEATS, 2) == SUSHI_NG_BAD_TARGET);
    CHECK(SushiLogic_Serve(&g, 0, 0xFFFFFFFF, 0) == SUSHI_NG_BAD_TARGET);
    CHECK(SushiLogic_Serve(&g, 0, 1, g.seat[1].visitId + 1) == SUSHI_NG_NO_CUSTOMER); // 別の客の番号
    CHECK(SameService(&g, &before));
    g.phase = SUSHI_PHASE_CLOSED;
    CHECK(ServeAt(&g, 0, 1) == SUSHI_NG_NOT_PLAYING && SameService(&g, &before));
    g.phase = SUSHI_PHASE_PAUSED;
    CHECK(ServeAt(&g, 0, 1) == SUSHI_NG_NOT_PLAYING && SameService(&g, &before));
    g.phase = SUSHI_PHASE_PLAYING;
    // 提供待ちの客がいなければ、皿で A を押しても客席選択へ入らない
    memset(&g.seat[1], 0, sizeof(g.seat[1]));
    Press(&g, SUSHI_KEY_R);
    Step(&g, SUSHI_KEY_A);
    CHECK((g.events & SUSHI_EV_INVALID) && (g.events & SUSHI_EV_NO_CUSTOMER) && g.focus == SUSHI_FOCUS_PLATE);
    CHECK(g.plate[0] == SUSHI_KIND_MAGURO && g.stats.mistakes == 0);
}

static void Test_SameKindOrders(void)
{
    struct SushiGame g;

    printf("Test_SameKindOrders\n");
    BeginAlone(&g);
    Seat(&g, 0, SUSHI_KIND_TAMAGO, SUSHI_KIND_TAMAGO, SUSHI_KIND_TAMAGO);
    Plate(&g, 0, SUSHI_KIND_TAMAGO);
    Plate(&g, 1, SUSHI_KIND_TAMAGO);
    Plate(&g, 2, SUSHI_KIND_TAMAGO);
    CHECK(ServeAt(&g, 1, 0) == SUSHI_OK);       // 1回で完了するのは1貫だけ
    CHECK(g.seat[0].servedMask == 1 && g.plate[0] && !g.plate[1] && g.plate[2] && g.stats.sales == 0);
    CHECK(ServeAt(&g, 0, 0) == SUSHI_OK && g.seat[0].servedMask == 3 && g.seat[0].state == SUSHI_SEAT_WAITING);
    CHECK(ServeAt(&g, 2, 0) == SUSHI_OK && g.seat[0].servedMask == 7 && g.seat[0].state == SUSHI_SEAT_COMPLETED);
    CHECK(g.stats.sales == 300 && g.stats.completed == 1 && g.stats.sushiServed == 3);
}

static void Test_ParallelCustomers(void)
{
    struct SushiGame g;

    printf("Test_ParallelCustomers\n");
    BeginAlone(&g);
    Seat(&g, 0, SUSHI_KIND_MAGURO, SUSHI_KIND_IKA, 0);
    Seat(&g, 1, SUSHI_KIND_IKA, SUSHI_KIND_MENEGI, 0);
    Seat(&g, 2, SUSHI_KIND_IKA, 0, 0);
    Plate(&g, 0, SUSHI_KIND_IKA);
    Plate(&g, 1, SUSHI_KIND_IKA);
    Plate(&g, 2, SUSHI_KIND_MENEGI);
    CHECK(ServeAt(&g, 0, 1) == SUSHI_OK);
    CHECK(g.seat[0].servedMask == 0 && g.seat[1].servedMask == 1 && g.seat[2].servedMask == 0); // 同じ鮨を待つ他の客は不変
    CHECK(ServeAt(&g, 1, 2) == SUSHI_OK && g.seat[2].state == SUSHI_SEAT_COMPLETED && g.stats.sales == 120);
    CHECK(ServeAt(&g, 2, 1) == SUSHI_OK && g.seat[1].state == SUSHI_SEAT_COMPLETED && g.stats.sales == 420);
    CHECK(g.seat[0].state == SUSHI_SEAT_WAITING && g.seat[0].servedMask == 0 && g.stats.completed == 2);
}

static void Test_SalesForEveryOrder(void)
{
    static const u16 sPrices[SUSHI_KIND_COUNT] = { 0, 150, 150, 120, 100, 180 };
    struct SushiGame g;
    u32 a, b, c, bad = 0, patterns = 0;

    printf("Test_SalesForEveryOrder\n");
    for (a = 1; a < SUSHI_KIND_COUNT; a++)
        for (b = 0; b < SUSHI_KIND_COUNT; b++)
            for (c = 0; c < (b ? SUSHI_KIND_COUNT : 1u); c++)
            {
                u32 n = 1 + (b != 0) + (c != 0), i;

                patterns++;
                BeginAlone(&g);
                Seat(&g, 1, a, b, c);
                for (i = 0; i < n; i++)
                    Plate(&g, i, g.seat[1].order[i]);
                for (i = n; i-- > 0;)           // 注文と逆の順に出しても同じ
                {
                    bad += g.stats.sales != 0;  // 途中では確定しない
                    bad += ServeAt(&g, i, 1) != SUSHI_OK;
                }
                bad += g.stats.sales != (u32)sPrices[a] + sPrices[b] + sPrices[c] || g.stats.completed != 1;
            }
    CHECK(bad == 0 && patterns == 5 + 25 + 125);
}

static void Test_PaidOnlyOnceThenLeaves(void)
{
    struct SushiGame g;
    u16 visitId;
    u32 i;

    printf("Test_PaidOnlyOnceThenLeaves\n");
    BeginAlone(&g);
    visitId = Seat(&g, 0, SUSHI_KIND_MENEGI, 0, 0)->visitId;
    Plate(&g, 0, SUSHI_KIND_MENEGI);
    Plate(&g, 1, SUSHI_KIND_MENEGI);
    CHECK(ServeAt(&g, 0, 0) == SUSHI_OK && g.stats.sales == 180);
    for (i = 0; i < SUSHI_COMPLETE_FRAMES + SUSHI_LEAVE_FRAMES; i++)
    {
        if (SushiLogic_Serve(&g, 1, 0, visitId) != SUSHI_NG_NO_CUSTOMER)
            break;
        Step(&g, 0);
        if (i == SUSHI_COMPLETE_FRAMES - 2)
            CHECK(g.seat[0].state == SUSHI_SEAT_COMPLETED);
        if (i == SUSHI_COMPLETE_FRAMES - 1)
            CHECK(g.seat[0].state == SUSHI_SEAT_LEAVING && g.seat[0].paid);
    }
    CHECK(i == SUSHI_COMPLETE_FRAMES + SUSHI_LEAVE_FRAMES && g.seat[0].state == SUSHI_SEAT_EMPTY);
    CHECK(g.stats.sales == 180 && g.stats.completed == 1 && g.stats.timeouts == 0 && g.plate[1] == SUSHI_KIND_MENEGI);
    // 空いた席に次の客が来る
    g.arrivalTimer = 1;
    Step(&g, 0);
    CHECK(g.seat[0].state == SUSHI_SEAT_ARRIVING && g.seat[0].visitId == visitId + 1 && g.seat[0].servedMask == 0 && !g.seat[0].paid);
}

static void Test_Timeout(void)
{
    struct SushiGame g;
    u32 frames = 0;

    printf("Test_Timeout\n");
    BeginAlone(&g);
    Seat(&g, 0, SUSHI_KIND_MAGURO, SUSHI_KIND_MENEGI, 0);
    Seat(&g, 1, SUSHI_KIND_IKA, 0, 0)->patience = 1000; // 待ち時間は客ごとに独立
    Plate(&g, 0, SUSHI_KIND_MAGURO);
    CHECK(ServeAt(&g, 0, 0) == SUSHI_OK);               // 1貫だけ出しておく
    while (g.seat[0].state == SUSHI_SEAT_WAITING && frames < 5000)
    {
        Step(&g, 0);
        frames++;
        if (frames == 1000)
            CHECK(g.seat[1].state == SUSHI_SEAT_TIMED_OUT && g.seat[0].patience == 200);
    }
    CHECK(frames == SUSHI_PATIENCE_FRAMES && (g.events & SUSHI_EV_TIMED_OUT));
    CHECK(g.stats.timeouts == 2 && g.stats.completed == 0 && g.stats.sales == 0);
    CHECK(g.stats.sushiServed == 1 && g.plate[0] == SUSHI_KIND_NONE);   // 出した鮨は戻らない
    Idle(&g, SUSHI_TIMEOUT_FRAMES);
    CHECK(g.seat[0].state == SUSHI_SEAT_LEAVING && !g.seat[0].paid);
    Idle(&g, SUSHI_LEAVE_FRAMES);
    CHECK(g.seat[0].state == SUSHI_SEAT_EMPTY && g.stats.timeouts == 2 && g.stats.sales == 0);
}

// 提供先を選んでいる間に客が帰り、同じ席に別の客が座る
static void Test_TargetLeavesWhileSelecting(void)
{
    struct SushiGame g;
    u16 oldVisit;
    u32 early = 0;

    printf("Test_TargetLeavesWhileSelecting\n");
    BeginAlone(&g);
    oldVisit = Seat(&g, 1, SUSHI_KIND_MAGURO, 0, 0)->visitId;
    Seat(&g, 2, SUSHI_KIND_IKA, 0, 0);
    Plate(&g, 0, SUSHI_KIND_MAGURO);
    g.seat[1].patience = 10;
    Press(&g, SUSHI_KEY_R);
    Press(&g, SUSHI_KEY_A);
    CHECK(g.focus == SUSHI_FOCUS_SEAT && g.seatCursor == 1 && g.targetVisitId == oldVisit);
    while (g.seat[1].state == SUSHI_SEAT_WAITING)
    {
        early += g.focus != SUSHI_FOCUS_SEAT;
        Step(&g, 0);
    }
    CHECK(early == 0 && (g.events & SUSHI_EV_TARGET_LOST) && g.focus == SUSHI_FOCUS_PLATE);
    CHECK(g.plate[0] == SUSHI_KIND_MAGURO);
    Step(&g, SUSHI_KEY_A);          // 直後の A は、鮨を持ち直すだけ（ほかの客へは出ない）
    CHECK((g.events & SUSHI_EV_PLATE_PICKED) && !(g.events & SUSHI_EV_SERVE_TRY));
    CHECK(g.plate[0] == SUSHI_KIND_MAGURO && g.stats.mistakes == 0 && g.seatCursor == 2);
    Step(&g, 0);
    Press(&g, SUSHI_KEY_B);
    Idle(&g, SUSHI_TIMEOUT_FRAMES + SUSHI_LEAVE_FRAMES);
    // 同じ席に、同じ鮨を頼む別の客が座っても、前の客の番号では出せない
    Seat(&g, 1, SUSHI_KIND_MAGURO, 0, 0);
    CHECK(SushiLogic_Serve(&g, 0, 1, oldVisit) == SUSHI_NG_NO_CUSTOMER && g.plate[0] == SUSHI_KIND_MAGURO);
    g.focus = SUSHI_FOCUS_SEAT;     // 選択が古いまま残っていたとしても、客の番号で止まる
    g.seatCursor = 1;
    g.targetVisitId = oldVisit;
    Step(&g, 0);
    CHECK((g.events & SUSHI_EV_TARGET_LOST) && g.focus == SUSHI_FOCUS_PLATE);
    g.focus = SUSHI_FOCUS_SEAT;
    Step(&g, SUSHI_KEY_A);
    CHECK((g.events & SUSHI_EV_NO_CUSTOMER) && g.seat[1].servedMask == 0 && g.plate[0] == SUSHI_KIND_MAGURO);
    CHECK(g.stats.sales == 0 && g.stats.sushiServed == 0 && g.stats.mistakes == 0);
}

static void Test_PauseFreezesService(void)
{
    static struct SushiGame g, before;
    u32 i;

    printf("Test_PauseFreezesService\n");
    Begin(&g);
    while (g.stats.visitors < 2)
        Step(&g, 0);
    Idle(&g, 8);                    // 1人は提供待ち、1人は来店中
    Press(&g, SUSHI_KEY_A);         // シャリ
    g.ingredientCursor = SUSHI_ING_IKA;
    Press(&g, SUSHI_KEY_A);         // 調理中
    Plate(&g, 0, SUSHI_KIND_MAGURO);
    Press(&g, SUSHI_KEY_R);
    Press(&g, SUSHI_KEY_A);         // 提供先を選んでいる
    CHECK(CountState(&g, SUSHI_SEAT_WAITING) == 1 && CountState(&g, SUSHI_SEAT_ARRIVING) == 1 && g.focus == SUSHI_FOCUS_SEAT);
    CHECK(g.cook[0].state == SUSHI_COOK_COOKING);
    before = g;
    Step(&g, SUSHI_KEY_START);
    CHECK(g.phase == SUSHI_PHASE_PAUSED);
    for (i = 0; i < 3000; i++)
        Step(&g, i % 7 == 0 ? (SUSHI_KEY_A | SUSHI_KEY_RIGHT) : 0);
    Step(&g, 0);
    CHECK(SameService(&g, &before) && g.framesLeft == before.framesLeft && g.focus == SUSHI_FOCUS_SEAT);
    Step(&g, SUSHI_KEY_START);
    CHECK(g.phase == SUSHI_PHASE_PLAYING && SameService(&g, &before)); // 再開のフレームも進まない
    Step(&g, 0);
    CHECK(g.seat[0].patience == before.seat[0].patience - 1 && g.cook[0].timer == before.cook[0].timer - 1);
    CHECK(g.arrivalTimer == before.arrivalTimer - 1 && g.seat[1].timer == before.seat[1].timer - 1);
}

// 提供・待ち時間切れ・閉店が同じフレームに重なる場合。順序は 提供 → 待ち時間切れ → 閉店
static void SetUpServe(struct SushiGame *g, u8 second, u16 patience, u32 framesLeft)
{
    BeginAlone(g);
    Seat(g, 0, SUSHI_KIND_MAGURO, second, 0);
    Plate(g, 0, SUSHI_KIND_MAGURO);
    Press(g, SUSHI_KEY_R);
    Press(g, SUSHI_KEY_A);
    g->seat[0].patience = patience;
    g->framesLeft = framesLeft;
}

static void Test_SameFrameOrder(void)
{
    struct SushiGame g;

    printf("Test_SameFrameOrder\n");
    // 提供 ＋ 待ち時間の最後のフレーム: 間に合う
    SetUpServe(&g, 0, 1, 100);
    Step(&g, SUSHI_KEY_A);
    CHECK(g.seat[0].state == SUSHI_SEAT_COMPLETED && g.stats.sales == 150 && g.stats.timeouts == 0);
    // 1フレーム遅れたら間に合わない。鮨は皿に残り、注文ミスにもならない
    SetUpServe(&g, 0, 1, 100);
    Step(&g, 0);
    Step(&g, SUSHI_KEY_A);
    CHECK(g.stats.sales == 0 && g.stats.timeouts == 1 && g.stats.mistakes == 0 && g.plate[0] == SUSHI_KIND_MAGURO);
    // 部分提供 ＋ 待ち時間の最後のフレーム: 出した鮨は消え、客は時間切れ
    SetUpServe(&g, SUSHI_KIND_IKA, 1, 100);
    Step(&g, SUSHI_KEY_A);
    CHECK((g.events & SUSHI_EV_SERVED) && (g.events & SUSHI_EV_TIMED_OUT) && g.seat[0].state == SUSHI_SEAT_TIMED_OUT);
    CHECK(g.stats.sushiServed == 1 && g.stats.sales == 0 && g.plate[0] == SUSHI_KIND_NONE);
    // 提供 ＋ 閉店: 会計してから閉まる
    SetUpServe(&g, 0, 500, 1);
    Step(&g, SUSHI_KEY_A);
    CHECK(g.phase == SUSHI_PHASE_CLOSED && g.stats.sales == 150 && g.stats.completed == 1 && g.stats.unfinished == 0);
    // 提供 ＋ 待ち時間の最後 ＋ 閉店
    SetUpServe(&g, 0, 1, 1);
    Step(&g, SUSHI_KEY_A);
    CHECK(g.phase == SUSHI_PHASE_CLOSED && g.stats.sales == 150 && g.stats.timeouts == 0 && g.stats.unfinished == 0);
    // 待ち時間切れ ＋ 閉店: 時間切れに数え、未完了には数えない
    SetUpServe(&g, 0, 1, 1);
    Step(&g, 0);
    CHECK(g.phase == SUSHI_PHASE_CLOSED && g.stats.timeouts == 1 && g.stats.unfinished == 0 && g.stats.sales == 0);
    // 閉店の次のフレームの提供は無効
    SetUpServe(&g, 0, 500, 1);
    Step(&g, 0);
    Step(&g, SUSHI_KEY_A);
    CHECK(g.stats.sales == 0 && g.plate[0] == SUSHI_KIND_MAGURO && g.stats.unfinished == 1 && g.stats.timeouts == 0);
}

static void Test_ClosingCountsUnfinished(void)
{
    static struct SushiGame g, before;

    printf("Test_ClosingCountsUnfinished\n");
    BeginAlone(&g);
    Seat(&g, 0, SUSHI_KIND_MAGURO, 0, 0);
    Seat(&g, 1, SUSHI_KIND_IKA, 0, 0);
    Plate(&g, 0, SUSHI_KIND_IKA);
    CHECK(ServeAt(&g, 0, 1) == SUSHI_OK);       // 会計の演出中に閉店 → 完了済み
    // 来店中のまま閉店 → 未完了。Phase 5F でラストオーダー（閉店300フレーム前）を標準にしたので、標準の営業では閉店5フレーム前に客は来ない。
    // 来店中の客の数え方は、ラストオーダーなし（0）の営業の値で確かめる。標準での動きは下と test_sushi_closing.c で確かめる。
    before = g;
    g.params.lastOrderFrames = 0;
    g.arrivalTimer = 3;
    g.framesLeft = 5;
    Idle(&g, 5);
    CHECK(g.phase == SUSHI_PHASE_CLOSED && g.stats.visitors == 3);
    CHECK(g.stats.completed == 1 && g.stats.unfinished == 2 && g.stats.timeouts == 0 && g.stats.sales == 120);
    // 標準（ラストオーダー300）では、同じ場面で新しい客は来ず、残っていた1人だけが未完了になる
    {
        static struct SushiGame s;
        s = before;
        CHECK(s.params.lastOrderFrames == SUSHI_LAST_ORDER_FRAMES);
        s.arrivalTimer = 3;
        s.framesLeft = 5;
        Idle(&s, 5);
        CHECK(s.phase == SUSHI_PHASE_CLOSED && s.stats.visitors == 2);
        CHECK(s.stats.completed == 1 && s.stats.unfinished == 1 && s.stats.timeouts == 0 && s.stats.sales == 120);
    }
    before = g;
    Idle(&g, 3000);
    CHECK(SameService(&g, &before) && g.phase == SUSHI_PHASE_CLOSED);   // 閉店後は誰の待ち時間も進まない
}

static void Test_CloseScreenIgnoresMashing(void)
{
    struct SushiGame g;
    u32 i, frames, ready = 0;

    printf("Test_CloseScreenIgnoresMashing\n");
    // A の連打（2フレーム押して2フレーム離す）
    Begin(&g);
    g.framesLeft = 20;
    for (i = 0, frames = 0; g.phase != SUSHI_PHASE_EXIT && i < 1000; i++)
    {
        Step(&g, i % 4 < 2 ? SUSHI_KEY_A : 0);
        if (g.phase == SUSHI_PHASE_CLOSED)
            frames++;
        ready += (g.events & SUSHI_EV_CLOSE_READY) != 0;
    }
    CHECK(frames >= SUSHI_CLOSE_LOCK_FRAMES && frames < SUSHI_CLOSE_LOCK_FRAMES + 10 && ready == 1);
    // A の長押しでは、いつまでも閉じない。離して押し直すと閉じる
    Begin(&g);
    g.framesLeft = 20;
    for (i = 0; i < 1000; i++)
        Step(&g, SUSHI_KEY_A);
    CHECK(g.phase == SUSHI_PHASE_CLOSED && SushiLogic_CanClose(&g));
    Step(&g, 0);
    CHECK(g.phase == SUSHI_PHASE_CLOSED);
    Step(&g, SUSHI_KEY_A);
    CHECK(g.phase == SUSHI_PHASE_EXIT && g.exitReason == SUSHI_EXIT_FINISHED);
    // 受付開始の境目: 60フレーム目の A は無効、61フレーム目の A は有効
    for (i = 0; i < 2; i++)
    {
        Begin(&g);
        g.framesLeft = 1;
        Step(&g, 0);
        Idle(&g, SUSHI_CLOSE_LOCK_FRAMES - 1 + i);
        Step(&g, SUSHI_KEY_A);
        CHECK(g.phase == (i ? SUSHI_PHASE_EXIT : SUSHI_PHASE_CLOSED));
    }
}

static void Test_ReentryStartsClean(void)
{
    static struct SushiGame g, fresh;
    struct SushiBot bot;

    printf("Test_ReentryStartsClean\n");
    SushiLogic_Init(&fresh, 99);
    SushiLogic_Init(&g, 4);
    SushiBot_Init(&bot, 6, 0, 0, 1);
    while (g.phase == SUSHI_PHASE_PLAYING)
        Step(&g, SushiBot_NextKeys(&bot, &g));
    CHECK(g.stats.sales > 0 && g.stats.completed > 0);
    SushiLogic_Init(&g, 99);
    CHECK(memcmp(&g, &fresh, sizeof(g)) == 0);
    CHECK(CountState(&g, SUSHI_SEAT_EMPTY) == 3 && g.stats.sales == 0 && g.stats.visitors == 0 && g.nextVisitId == 1 && g.closedFrames == 0);
}

// ---------------- ランダム入力 ----------------
static u32 sRng;

static u32 Rand(u32 n)
{
    sRng ^= sRng << 13;
    sRng ^= sRng >> 17;
    sRng ^= sRng << 5;
    return (sRng >> 7) % n;
}

// 試験側で独立に付ける帳簿。ロジックの集計は見ずに、客の状態の変化だけから数える。
struct Ledger
{
    u32 sales, visitors, completed, ordered, served, mistakes, timeouts, left;
    u8 done[65536];     // 来店番号ごと: 1 完了, 2 時間切れ, 4 退店
};

static u32 Price(const struct SushiCustomer *c)
{
    static const u16 sPrices[SUSHI_KIND_COUNT] = { 0, 150, 150, 120, 100, 180 };
    u32 i, price = 0;

    for (i = 0; i < c->orderCount; i++)
        price += sPrices[c->order[i]];
    return price;
}

static u32 Bits(u8 mask)
{
    return (mask & 1) + (mask >> 1 & 1) + (mask >> 2 & 1);
}

static int SeatIsSane(const struct SushiCustomer *c)
{
    static const struct SushiCustomer sEmpty;
    u32 i;

    if (c->state == SUSHI_SEAT_EMPTY)
        return memcmp(c, &sEmpty, sizeof(*c)) == 0;
    if (c->state > SUSHI_SEAT_LEAVING || c->visitId == 0 || c->look >= SUSHI_LOOK_COUNT)
        return 0;
    if (c->state == SUSHI_SEAT_ARRIVING)
        return c->orderCount == 0 && c->servedMask == 0 && c->timer > 0;
    if (c->orderCount < 1 || c->orderCount > SUSHI_MAX_ORDER || c->servedMask >= 1 << c->orderCount)
        return 0;
    for (i = 0; i < SUSHI_MAX_ORDER; i++)
        if (c->order[i] >= SUSHI_KIND_COUNT || (c->order[i] != 0) != (i < c->orderCount))
            return 0;
    if (c->state == SUSHI_SEAT_WAITING)
        return c->patience > 0 && c->patience <= c->patienceMax && c->servedMask != (1 << c->orderCount) - 1 && !c->paid;
    if (c->timer == 0)
        return 0;
    return c->paid == (c->servedMask == (1 << c->orderCount) - 1);
}

// 1フレーム分の前後を比べる。0 なら正常、ほかは違反の番号。
static int CheckTransition(const struct SushiGame *a, const struct SushiGame *b, u16 held, struct Ledger *l)
{
    u16 newKeys = held & ~a->prevHeld;
    bool32 running = a->phase == SUSHI_PHASE_PLAYING && !(newKeys & SUSHI_KEY_START);
    u32 i, j, plates = 0, arriving = 0, waiting = 0, newlyServed = 0;
    const struct SushiKitchenStats *k = &b->kitchen;

    for (i = 0; i < SUSHI_PLATES; i++)
        plates += b->plate[i] != SUSHI_KIND_NONE;
    if (k->plated != (u16)(k->served + k->discardedPlate + k->debugConsumed + plates) || k->debugConsumed != 0)
        return 1;   // 鮨の消失・複製
    if (b->seatCursor >= SUSHI_SEATS || b->plateCursor >= SUSHI_PLATES)
        return 2;
    if (!running)
        return SameService(a, b) && a->framesLeft == b->framesLeft ? 0 : 3;

    for (i = 0; i < SUSHI_SEATS; i++)
    {
        const struct SushiCustomer *s = &a->seat[i], *t = &b->seat[i];

        if (!SeatIsSane(t))
            return 4;
        for (j = 0; j < i; j++)
            if (t->visitId != 0 && t->visitId == b->seat[j].visitId)
                return 5;
        arriving += t->state == SUSHI_SEAT_ARRIVING;
        waiting += t->state == SUSHI_SEAT_WAITING;

        if (s->visitId != t->visitId)
        {
            if (s->state == SUSHI_SEAT_EMPTY)
            {
                if (t->state != SUSHI_SEAT_ARRIVING || t->visitId != a->nextVisitId || !(b->events & SUSHI_EV_ARRIVED))
                    return 6;
                l->visitors++;
                l->done[t->visitId] = 0;
            }
            else
            {
                // 席から消えるのは退店が終わったときだけで、その席に同じフレームで次の客は座らない
                if (s->state != SUSHI_SEAT_LEAVING || t->state != SUSHI_SEAT_EMPTY || (l->done[s->visitId] & 4))
                    return 7;
                l->done[s->visitId] |= 4;
                l->left++;
            }
            continue;
        }
        if (s->state == SUSHI_SEAT_EMPTY)
            continue;
        if (s->state == SUSHI_SEAT_ARRIVING && t->state == SUSHI_SEAT_WAITING)
            l->ordered += t->orderCount;
        else if (memcmp(s->order, t->order, sizeof(s->order)) || s->orderCount != t->orderCount || s->look != t->look)
            return 8;   // 注文が途中で変わった
        if (t->servedMask != s->servedMask)
        {
            u8 added = t->servedMask ^ s->servedMask;

            // 出せるのは、A を押し、選んでいた客へ、選んでいた皿の、注文にある鮨を1貫だけ
            if ((t->servedMask & s->servedMask) != s->servedMask || Bits(added) != 1 || s->state != SUSHI_SEAT_WAITING)
                return 9;
            if (!(newKeys & SUSHI_KEY_A) || a->focus != SUSHI_FOCUS_SEAT || a->seatCursor != i || a->targetVisitId != s->visitId)
                return 10;
            if (a->plate[a->plateCursor] != s->order[added == 1 ? 0 : added == 2 ? 1 : 2])
                return 11;
            newlyServed++;
        }
        if (s->state == SUSHI_SEAT_WAITING)
        {
            if (t->state == SUSHI_SEAT_WAITING ? t->patience != s->patience - 1
              : t->state == SUSHI_SEAT_TIMED_OUT ? s->patience != 1
              : t->state != SUSHI_SEAT_COMPLETED)
                return 12;
        }
        if (s->state != t->state)
        {
            if (t->state == SUSHI_SEAT_COMPLETED)
            {
                if (s->state != SUSHI_SEAT_WAITING || t->servedMask != (1 << t->orderCount) - 1 || l->done[t->visitId])
                    return 13;
                l->done[t->visitId] |= 1;
                l->completed++;
                l->sales += Price(t);
            }
            else if (t->state == SUSHI_SEAT_TIMED_OUT)
            {
                if (s->state != SUSHI_SEAT_WAITING || l->done[t->visitId])
                    return 14;
                l->done[t->visitId] |= 2;
                l->timeouts++;
            }
            else if (t->state == SUSHI_SEAT_LEAVING)
            {
                if ((s->state != SUSHI_SEAT_COMPLETED && s->state != SUSHI_SEAT_TIMED_OUT)
                 || l->done[t->visitId] != (t->paid ? 1 : 2))
                    return 15;
            }
            else if (t->state != SUSHI_SEAT_WAITING || s->state != SUSHI_SEAT_ARRIVING)
                return 16;
        }
    }
    l->served += newlyServed;
    if (((b->events & SUSHI_EV_SERVED) != 0) != (newlyServed == 1) || (u16)(k->served - a->kitchen.served) != newlyServed)
        return 17;
    if (b->events & SUSHI_EV_SERVE_WRONG)
    {
        // 注文ミスでは鮨が残る
        if (newlyServed || !(newKeys & SUSHI_KEY_A) || a->plate[a->plateCursor] != b->plate[a->plateCursor]
         || SushiLogic_CustomerWants(&a->seat[a->seatCursor], a->plate[a->plateCursor]))
            return 18;
        l->mistakes++;
    }
    if (b->focus == SUSHI_FOCUS_SEAT && (b->seat[b->seatCursor].state != SUSHI_SEAT_WAITING
     || b->seat[b->seatCursor].visitId != b->targetVisitId || b->plate[b->plateCursor] == SUSHI_KIND_NONE))
        return 19;
    if (b->stats.sales != l->sales || b->stats.visitors != (u16)l->visitors || b->stats.completed != (u16)l->completed
     || b->stats.sushiOrdered != (u16)l->ordered || b->stats.sushiServed != (u16)l->served
     || b->stats.mistakes != (u16)l->mistakes || b->stats.timeouts != (u16)l->timeouts
     || b->stats.discarded != (u16)(k->discardedPlate + k->discardedSlot))
        return 20;
    if (l->visitors != l->completed + l->timeouts + arriving + waiting)
        return 21;
    if (b->phase == SUSHI_PHASE_CLOSED && b->stats.unfinished != arriving + waiting)
        return 22;
    return 0;
}

static u16 RandomKeys(u16 held)
{
    u32 r = Rand(100);

    if (r < 45)
        return held;
    if (r < 65)
        return 0;
    if (r < 80)
        return SUSHI_KEY_A;
    if (r < 93)
        return 1 << Rand(10);
    return Rand(1024);
}

struct Mixer
{
    struct SushiBot bot;
    u16 held;
    u32 chaos;      // でたらめな入力を続ける残りフレーム
    u32 chaosRate;  // 1/n の確率で、でたらめな入力に切り替わる
};

// 上手な操作と、でたらめな操作・休憩を混ぜる（提供や会計まで届くように）
static u16 MixedKeys(struct Mixer *m, const struct SushiGame *g, bool32 allowQuit)
{
    u16 keys;

    if (m->chaos > 0)
        m->chaos--;
    else if (Rand(m->chaosRate) == 0)
        m->chaos = Rand(120);
    if (m->chaos > 0 || g->phase != SUSHI_PHASE_PLAYING)
        keys = m->held = RandomKeys(m->held);
    else
        keys = SushiBot_NextKeys(&m->bot, g);
    if (g->phase == SUSHI_PHASE_PAUSED && (!allowQuit || Rand(200) != 0))
        keys &= ~SUSHI_KEY_SELECT;
    return keys;
}

static void Test_RandomService(void)
{
    static struct SushiGame g, before;
    static struct Ledger l;
    static const u16 sChaos[] = { 1, 60, 300, 1500 };
    u32 seed, frames = 0, violations = 0, closed = 0, quit = 0;
    u32 served = 0, completed = 0, timeouts = 0, mistakes = 0, lost = 0, unfinished = 0, discarded = 0;

    printf("Test_RandomService\n");
    for (seed = 1; seed <= 2000 && violations == 0; seed++)
    {
        struct Mixer m = { .chaosRate = sChaos[seed % 4] };

        memset(&l, 0, sizeof(l));
        sRng = seed * 2654435761u | 1;
        SushiBot_Init(&m.bot, 3 + seed % 15, seed % 40, seed % 7, seed);
        SushiLogic_Init(&g, seed);
        while (g.phase != SUSHI_PHASE_EXIT)
        {
            u16 held = MixedKeys(&m, &g, TRUE);
            int bad;

            before = g;
            Step(&g, held);
            frames++;
            lost += (g.events & SUSHI_EV_TARGET_LOST) != 0;
            bad = CheckTransition(&before, &g, held, &l);
            if (bad)
            {
                violations++;
                printf("  seed %u frame %u: 違反 %d (keys %03x)\n", seed, g.frameCount, bad, held);
                break;
            }
        }
        closed += g.exitReason == SUSHI_EXIT_FINISHED;
        quit += g.exitReason == SUSHI_EXIT_QUIT;
        served += g.stats.sushiServed;
        completed += g.stats.completed;
        timeouts += g.stats.timeouts;
        mistakes += g.stats.mistakes;
        unfinished += g.stats.unfinished;
        discarded += g.stats.discarded;
    }
    printf("  %u 回の営業（閉店 %u、中断 %u）、%u フレーム: 提供 %u、会計 %u、時間切れ %u、注文ミス %u、廃棄 %u、未完了 %u、選択中の退店 %u\n",
           seed - 1, closed, quit, frames, served, completed, timeouts, mistakes, discarded, unfinished, lost);
    CHECK(violations == 0);
    // 試験が実際に各経路を通ったこと
    CHECK(closed > 500 && quit > 100 && served > 10000 && completed > 5000 && timeouts > 1000);
    CHECK(mistakes > 100 && discarded > 100 && unfinished > 500 && lost > 10);
}

static void Test_RandomServiceLongRun(void)
{
    static struct SushiGame g, before;
    static struct Ledger l;
    struct Mixer m = { .chaosRate = 200 };
    u32 i, violations = 0;

    printf("Test_RandomServiceLongRun\n");
    sRng = 20261211;
    SushiBot_Init(&m.bot, 8, 10, 3, 1);
    SushiLogic_Init(&g, 1);
    for (i = 0; i < 3000000 && violations == 0; i++)
    {
        u16 held = MixedKeys(&m, &g, FALSE);
        int bad;

        g.framesLeft = SUSHI_BUSINESS_FRAMES; // 閉店させない
        before = g;
        Step(&g, held);
        bad = CheckTransition(&before, &g, held, &l);
        if (bad)
        {
            violations++;
            printf("  frame %u: 違反 %d\n", i, bad);
        }
    }
    printf("  連続 %u フレーム: 来店 %u、会計 %u、時間切れ %u、売上 %u\n", i, l.visitors, l.completed, l.timeouts, g.stats.sales);
    CHECK(violations == 0 && i == 3000000 && l.completed > 1000 && g.stats.sales == l.sales);
}

int main(void)
{
    Test_ArrivalTiming();
    Test_ThreeSeatsAndFullHouse();
    Test_OrdersAreReproducibleAndUniform();
    Test_ServeByButtons();
    Test_CursorPicksMostUrgent();
    Test_WrongServe();
    Test_InvalidServe();
    Test_SameKindOrders();
    Test_ParallelCustomers();
    Test_SalesForEveryOrder();
    Test_PaidOnlyOnceThenLeaves();
    Test_Timeout();
    Test_TargetLeavesWhileSelecting();
    Test_PauseFreezesService();
    Test_SameFrameOrder();
    Test_ClosingCountsUnfinished();
    Test_CloseScreenIgnoresMashing();
    Test_ReentryStartsClean();
    Test_RandomService();
    Test_RandomServiceLongRun();
    printf("%d checks, %d failures\n", sChecks, sFailures);
    return sFailures ? 1 : 0;
}
