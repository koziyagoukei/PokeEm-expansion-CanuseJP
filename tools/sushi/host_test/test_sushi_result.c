// 鮨屋ミニゲームの肉声・コンボ・ボーナス・成績・再挑戦をPC上で試験する（Phase 4）。
//   sh tools/sushi/host_test/run.sh
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_session.h"
#include "sushi_bot.h"

static int sFailures;
static int sChecks;

#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const u16 sPrice[SUSHI_KIND_COUNT] = { 0, 150, 150, 120, 100, 180 };

static void Step(struct SushiGame *g, u16 held) { SushiLogic_Step(g, held); }
static void Press(struct SushiGame *g, u16 key) { Step(g, key); Step(g, 0); }
static void Idle(struct SushiGame *g, u32 frames) { while (frames--) Step(g, 0); }

// 自動の来店を止めて、決まった客だけで試す
static void BeginAlone(struct SushiGame *g)
{
    SushiLogic_Init(g, 12345);
    Step(g, 0);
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

// 皿に鮨を置いて、その席へ出す
static u32 Give(struct SushiGame *g, u32 seat, u8 kind)
{
    g->plate[0] = kind;
    g->events = 0;
    return SushiLogic_Serve(g, 0, seat, g->seat[seat].visitId);
}

// ---------------- 肉声 ----------------
static void Test_VoiceNotOnCooking(void)
{
    struct SushiGame g;
    struct SushiVoiceDirector v;
    u32 ing, i;

    printf("Test_VoiceNotOnCooking\n");
    for (ing = SUSHI_ING_MAGURO; ing < SUSHI_ING_COUNT; ing++)
    {
        u32 voices = 0, shari = 0, neta = 0, done = 0;

        BeginAlone(&g);
        SushiVoice_Init(&v, 1);
        for (i = 0; i < 80; i++)
        {
            if (i == 1)
                g.ingredientCursor = SUSHI_ING_SHARI;
            if (i == 4)
                g.ingredientCursor = ing;
            Step(&g, (i == 2 || i == 5) ? SUSHI_KEY_A : 0);
            shari += (g.events & SUSHI_EV_PICK_SHARI) != 0;
            neta += (g.events & SUSHI_EV_PICK_NETA) != 0;
            done += (g.events & SUSHI_EV_COOK_DONE) != 0;
            voices += SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) != SUSHI_VOICE_NONE;
        }
        CHECK(shari == 1 && neta == 1 && done == 1);
        CHECK(voices == 0 && v.requested == 0);
    }
}

static void Test_VoiceOnServe(void)
{
    static const s32 voices[SUSHI_KIND_COUNT] = { -1, SUSHI_VOICE_MAGURO, SUSHI_VOICE_SALMON, SUSHI_VOICE_IKA, SUSHI_VOICE_TAMAGO, SUSHI_VOICE_MENEGI };
    struct SushiGame g;
    struct SushiVoiceDirector v;
    u32 kind;

    printf("Test_VoiceOnServe\n");
    for (kind = 1; kind < SUSHI_KIND_COUNT; kind++)
    {
        u8 other = kind % 5 + 1;

        BeginAlone(&g);
        SushiVoice_Init(&v, 1);
        Seat(&g, 1, kind, other, 0);
        // 注文の途中でも、会計になる提供でも、その鮨の声
        CHECK(Give(&g, 1, kind) == SUSHI_OK && g.eventKind == kind);
        CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == voices[kind]);
        SushiVoice_Init(&v, 1);
        CHECK(Give(&g, 1, other) == SUSHI_OK && (g.events & SUSHI_EV_ORDER_COMPLETE));
        CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == voices[other]);
        // ボタン操作で出しても同じ
        SushiVoice_Init(&v, 1);
        Seat(&g, 0, kind, 0, 0);
        g.plate[0] = kind;
        g.focus = SUSHI_FOCUS_PLATE;
        Press(&g, SUSHI_KEY_A);
        CHECK(g.focus == SUSHI_FOCUS_SEAT);
        Step(&g, SUSHI_KEY_A);
        CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == voices[kind]);
    }
}

static void Test_VoiceNotOnFailure(void)
{
    struct SushiGame g;
    struct SushiVoiceDirector v;

    printf("Test_VoiceNotOnFailure\n");
    BeginAlone(&g);
    SushiVoice_Init(&v, 1);
    Seat(&g, 0, SUSHI_KIND_IKA, 0, 0);
    CHECK(Give(&g, 0, SUSHI_KIND_TAMAGO) == SUSHI_NG_WRONG_ORDER);
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == SUSHI_VOICE_NONE);
    CHECK(Give(&g, 1, SUSHI_KIND_TAMAGO) == SUSHI_NG_NO_CUSTOMER);
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == SUSHI_VOICE_NONE);
    CHECK(Give(&g, 0, SUSHI_KIND_NONE) == SUSHI_NG_EMPTY);
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == SUSHI_VOICE_NONE);
    CHECK(v.requested == 0 && v.started == 0);
}

static void Test_VoiceInterval(void)
{
    struct SushiGame g;
    struct SushiVoiceDirector v;
    u32 f, last = 0, starts = 0, bad = 0, late = 0;

    printf("Test_VoiceInterval\n");
    memset(&g, 0, sizeof(g));
    SushiVoice_Init(&v, 1);
    // 毎フレーム提供しても、120フレームに1回だけ
    g.eventKind = SUSHI_KIND_MAGURO;
    for (f = 1; f <= 1200; f++)
    {
        g.events = SUSHI_EV_SERVED;
        if (SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == SUSHI_VOICE_NONE)
            continue;
        bad += starts > 0 && f - last != SUSHI_VOICE_INTERVAL_FRAMES;
        last = f;
        starts++;
    }
    CHECK(starts == 10 && bad == 0 && v.started == 10 && v.requested == 1200 && v.skipped == 1190);
    // 見送った声は、提供が止まったあとに鳴らない
    g.events = 0;
    for (f = 0; f < 2000; f++)
        late += SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) != SUSHI_VOICE_NONE;
    CHECK(late == 0);
    // 間隔が明けても、前の声が鳴っている間は見送る。鳴り終われば次の提供で鳴る
    g.events = SUSHI_EV_SERVED;
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, TRUE) == SUSHI_VOICE_NONE);
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == SUSHI_VOICE_MAGURO);
    // 境界: 119フレーム後は見送り、120フレーム後は鳴る
    g.events = 0;
    for (f = 0; f < SUSHI_VOICE_INTERVAL_FRAMES - 2; f++)
        SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE);
    g.events = SUSHI_EV_SERVED;
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == SUSHI_VOICE_NONE);
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == SUSHI_VOICE_MAGURO);
    // 開店の声からも間隔を空ける
    SushiVoice_Init(&v, 1);
    SushiVoice_Open(&v, SUSHI_VOICE_MODE_NORMAL);
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == SUSHI_VOICE_NONE);
}

static void Test_VoiceOkanjou(void)
{
    struct SushiGame g;
    struct SushiVoiceDirector v;
    u32 f, okanjou = 0, completed = 0;

    printf("Test_VoiceOkanjou\n");
    // 客ごとの会計では鳴らない
    BeginAlone(&g);
    SushiVoice_Init(&v, 1);
    for (f = 0; f < 20; f++)
    {
        Seat(&g, 0, SUSHI_KIND_IKA, 0, 0);
        Give(&g, 0, SUSHI_KIND_IKA);
        completed += (g.events & SUSHI_EV_ORDER_COMPLETE) != 0;
        v.cooldown = 0;
        okanjou += SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == SUSHI_VOICE_OKANJOU;
    }
    CHECK(completed == 20 && okanjou == 0);
    // 閉店しただけではまだ鳴らず、成績画面へ移るときに1回。提供の声の直後でも鳴る
    g.framesLeft = 1;
    Step(&g, 0);
    CHECK((g.events & SUSHI_EV_TIME_UP) && SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == SUSHI_VOICE_NONE);
    CHECK(SushiVoice_Close(&v, &g, SUSHI_VOICE_MODE_NORMAL) == SUSHI_VOICE_NONE);
    Idle(&g, SUSHI_CLOSE_LOCK_FRAMES);
    v.cooldown = SUSHI_VOICE_INTERVAL_FRAMES;
    Step(&g, SUSHI_KEY_A);
    CHECK(g.phase == SUSHI_PHASE_EXIT && SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, TRUE) == SUSHI_VOICE_NONE);
    CHECK(SushiVoice_Close(&v, &g, SUSHI_VOICE_MODE_NORMAL) == SUSHI_VOICE_OKANJOU);
    // 途中で中断したときは鳴らない
    BeginAlone(&g);
    Press(&g, SUSHI_KEY_START);
    Step(&g, SUSHI_KEY_SELECT);
    CHECK(g.phase == SUSHI_PHASE_EXIT && g.exitReason == SUSHI_EXIT_QUIT);
    CHECK(SushiVoice_Close(&v, &g, SUSHI_VOICE_MODE_NORMAL) == SUSHI_VOICE_NONE);
}

static void Test_VoiceModes(void)
{
    struct SushiGame g;
    struct SushiVoiceDirector v;
    struct SushiSession s;
    u32 mode;

    printf("Test_VoiceModes\n");
    for (mode = 0; mode < SUSHI_VOICE_MODE_COUNT; mode++)
    {
        memset(&g, 0, sizeof(g));
        SushiVoice_Init(&v, 7);
        CHECK((SushiVoice_Open(&v, mode) != SUSHI_VOICE_NONE) == (mode != SUSHI_VOICE_MODE_OFF));
        v.cooldown = 0;
        g.events = SUSHI_EV_SERVED;
        g.eventKind = SUSHI_KIND_IKA;
        // Phase 5B: 提供の声は「ふつう」に加えて「にぎやか」でも鳴る（Phase 4 では「ふつう」だけ）
        CHECK((SushiVoice_Step(&v, &g, mode, FALSE) == SUSHI_VOICE_IKA) == (mode == SUSHI_VOICE_MODE_NORMAL || mode == SUSHI_VOICE_MODE_LIVELY));
        g.exitReason = SUSHI_EXIT_FINISHED;
        CHECK((SushiVoice_Close(&v, &g, mode) == SUSHI_VOICE_OKANJOU) == (mode != SUSHI_VOICE_MODE_OFF));
    }
    SushiSession_Init(&s);
    CHECK(s.voiceMode == SUSHI_VOICE_MODE_NORMAL);
    SushiSession_ChangeVoiceMode(&s, 1);
    CHECK(s.voiceMode == SUSHI_VOICE_MODE_QUIET);
    SushiSession_ChangeVoiceMode(&s, 1);
    CHECK(s.voiceMode == SUSHI_VOICE_MODE_OFF);
    // Phase 5B: 「なし」の右は「にぎやか」、その右が「ふつう」（Phase 4 では「なし」の右が「ふつう」）
    SushiSession_ChangeVoiceMode(&s, 1);
    CHECK(s.voiceMode == SUSHI_VOICE_MODE_LIVELY);
    SushiSession_ChangeVoiceMode(&s, 1);
    CHECK(s.voiceMode == SUSHI_VOICE_MODE_NORMAL);
    // Phase 5B: 「ふつう」の左は「にぎやか」、その左が「なし」（Phase 4 では「ふつう」の左が「なし」）
    SushiSession_ChangeVoiceMode(&s, -1);
    CHECK(s.voiceMode == SUSHI_VOICE_MODE_LIVELY);
    SushiSession_ChangeVoiceMode(&s, -1);
    CHECK(s.voiceMode == SUSHI_VOICE_MODE_OFF);
    // 設定の切り替えは休憩中だけ。営業の状態は変わらない
    BeginAlone(&g);
    Step(&g, SUSHI_KEY_RIGHT);
    CHECK((g.events & SUSHI_EV_CURSOR_MOVED) && !(g.events & (SUSHI_EV_OPTION_PREV | SUSHI_EV_OPTION_NEXT)));
    Step(&g, 0);
    Press(&g, SUSHI_KEY_START);
    {
        struct SushiGame before = g;

        Step(&g, SUSHI_KEY_RIGHT);
        CHECK(g.events == SUSHI_EV_OPTION_NEXT && g.phase == SUSHI_PHASE_PAUSED);
        Step(&g, SUSHI_KEY_RIGHT);
        CHECK(g.events == 0); // 押しっぱなしでは進まない
        Step(&g, 0);
        Step(&g, SUSHI_KEY_LEFT);
        CHECK(g.events == SUSHI_EV_OPTION_PREV);
        Step(&g, 0);
        g.events = before.events;
        CHECK(memcmp(&g, &before, sizeof(g)) == 0);
    }
}

static void Test_VoiceRandomIsSeparate(void)
{
    static struct SushiGame a, b;
    struct SushiBot bot;
    struct SushiVoiceDirector v;
    u32 seed, rice = 0, other = 0, diff = 0;

    printf("Test_VoiceRandomIsSeparate\n");
    // 肉声を決める処理を挟んでも挟まなくても、注文を含む営業の全状態が同じ
    for (seed = 1; seed <= 100; seed++)
    {
        SushiLogic_Init(&a, seed);
        SushiLogic_Init(&b, seed);
        SushiVoice_Init(&v, seed);
        SushiVoice_Open(&v, SUSHI_VOICE_MODE_NORMAL);
        SushiBot_Init(&bot, 8, 5, 5, seed);
        while (a.phase == SUSHI_PHASE_PLAYING)
        {
            u16 keys = SushiBot_NextKeys(&bot, &a);

            Step(&a, keys);
            SushiVoice_Step(&v, &a, seed % 3, FALSE);
            Step(&b, keys);
            diff += memcmp(&a, &b, sizeof(a)) != 0;
        }
    }
    CHECK(diff == 0);
    // 特別な開店の声は約10%。連続したシードでも偏らない
    for (seed = 0; seed < 100000; seed++)
    {
        s32 voice;

        SushiVoice_Init(&v, seed);
        voice = SushiVoice_Open(&v, SUSHI_VOICE_MODE_NORMAL);
        rice += voice == SUSHI_VOICE_RICE;
        other += voice != SUSHI_VOICE_RICE && voice != SUSHI_VOICE_IRASSHAI;
    }
    printf("  特別な開店の声: 100000 回中 %u 回\n", rice);
    CHECK(rice > 9500 && rice < 10500 && other == 0);
}

// ---------------- コンボ ----------------
static void Test_ComboCounts(void)
{
    struct SushiGame g;

    printf("Test_ComboCounts\n");
    BeginAlone(&g);
    Seat(&g, 0, SUSHI_KIND_IKA, SUSHI_KIND_IKA, SUSHI_KIND_TAMAGO);
    Seat(&g, 1, SUSHI_KIND_MAGURO, SUSHI_KIND_MENEGI, 0);
    Give(&g, 0, SUSHI_KIND_IKA);
    CHECK(g.stats.combo == 1 && g.stats.maxCombo == 1);
    Give(&g, 0, SUSHI_KIND_IKA);              // 同じ客へ続けて
    Give(&g, 1, SUSHI_KIND_MAGURO);           // 別の客へ
    CHECK(g.stats.combo == 3 && g.stats.maxCombo == 3);
    Give(&g, 1, SUSHI_KIND_IKA);              // 注文ミス
    CHECK(g.stats.combo == 0 && g.stats.maxCombo == 3 && g.stats.mistakes == 1);
    Give(&g, 1, SUSHI_KIND_MENEGI);
    CHECK(g.stats.combo == 1 && g.stats.maxCombo == 3);
    Give(&g, 0, SUSHI_KIND_TAMAGO);
    Seat(&g, 2, SUSHI_KIND_IKA, 0, 0)->patience = 2;
    Step(&g, 0);
    CHECK(g.stats.combo == 2);
    Step(&g, 0);                              // 待ち時間切れ
    CHECK((g.events & SUSHI_EV_TIMED_OUT) && g.stats.combo == 0 && g.stats.maxCombo == 3);
}

static void Test_ComboKept(void)
{
    struct SushiGame g;
    u32 i;

    printf("Test_ComboKept\n");
    BeginAlone(&g);
    Seat(&g, 0, SUSHI_KIND_IKA, SUSHI_KIND_IKA, SUSHI_KIND_IKA);
    Give(&g, 0, SUSHI_KIND_IKA);
    Give(&g, 0, SUSHI_KIND_IKA);
#define KEPT() CHECK(g.stats.combo == 2)
    CHECK(Give(&g, 2, SUSHI_KIND_MAGURO) == SUSHI_NG_NO_CUSTOMER); KEPT();     // 空席
    CHECK(SushiLogic_Serve(&g, 2, 0, g.seat[0].visitId) == SUSHI_NG_EMPTY); KEPT(); // 空の皿
    CHECK(SushiLogic_DiscardPlate(&g, 0) == SUSHI_OK); KEPT();                 // 完成品の廃棄
    g.focus = SUSHI_FOCUS_PLATE;
    Press(&g, SUSHI_KEY_A); KEPT();                                            // 空の皿の選択
    CHECK(SushiLogic_AddNeta(&g, SUSHI_ING_IKA) == SUSHI_NG_NO_SHARI); KEPT(); // 食材選択の失敗
    SushiLogic_PlaceShari(&g);
    SushiLogic_PlaceShari(&g);
    CHECK(SushiLogic_PlaceShari(&g) == SUSHI_NG_NO_SLOT); KEPT();
    SushiLogic_AddNeta(&g, SUSHI_ING_IKA);
    CHECK(SushiLogic_ClearCookSlot(&g, 0) == SUSHI_OK); KEPT();                // 調理中の取り消し
    CHECK(SushiLogic_ClearCookSlot(&g, 1) == SUSHI_OK); KEPT();
    Press(&g, SUSHI_KEY_START);
    for (i = 0; i < 3000; i++)
        Step(&g, 0);
    Press(&g, SUSHI_KEY_START); KEPT();                                        // 一時停止
    g.framesLeft = 1;
    Step(&g, 0); KEPT();
    CHECK(g.phase == SUSHI_PHASE_CLOSED && g.stats.maxCombo == 2);
#undef KEPT
}

static void Test_ComboTiers(void)
{
    static const struct { u16 combo, percent; } cases[] =
    {
        { 0, 0 }, { 1, 0 }, { 4, 0 }, { 5, 5 }, { 9, 5 }, { 10, 10 }, { 19, 10 }, { 20, 15 }, { 29, 15 }, { 30, 20 }, { 31, 20 }, { 65535, 20 },
    };
    struct SushiGame g;
    u32 i, kind, bad = 0;

    printf("Test_ComboTiers\n");
    for (i = 0; i < ARRAY_COUNT(cases); i++)
        CHECK(Sushi_ComboBonusPercent(cases[i].combo) == cases[i].percent);
    // 増やした後のコンボ数で決まり、端数は1貫ごとに切り捨てる
    for (i = 1; i < ARRAY_COUNT(cases) - 1; i++)
    {
        for (kind = 1; kind < SUSHI_KIND_COUNT; kind++)
        {
            BeginAlone(&g);
            Seat(&g, 0, kind, SUSHI_KIND_IKA, 0);
            g.stats.combo = cases[i].combo - 1;
            Give(&g, 0, kind);
            bad += g.stats.combo != cases[i].combo || g.seat[0].pendingBonus != sPrice[kind] * cases[i].percent / 100;
        }
    }
    CHECK(bad == 0);
}

static void Test_ComboBonusRounding(void)
{
    struct SushiGame g;

    printf("Test_ComboBonusRounding\n");
    // 150円の5%は7.5円。2貫なら 7+7=14 円で、合計してから切り捨てた15円にはならない
    BeginAlone(&g);
    Seat(&g, 0, SUSHI_KIND_MAGURO, SUSHI_KIND_SALMON, 0)->patience = 100;
    g.stats.combo = 4;
    Give(&g, 0, SUSHI_KIND_MAGURO);
    CHECK(g.seat[0].pendingBonus == 7);
    Give(&g, 0, SUSHI_KIND_SALMON);
    CHECK(g.stats.comboBonus == 14 && g.stats.sales == 300 && g.stats.speedBonus == 0);
    // 150円の15%は22.5円
    Seat(&g, 1, SUSHI_KIND_MAGURO, 0, 0)->patience = 100;
    g.stats.combo = 19;
    Give(&g, 1, SUSHI_KIND_MAGURO);
    CHECK(g.stats.comboBonus == 14 + 22);
}

// ---------------- 売上の確定 ----------------
static void Test_PendingBonus(void)
{
    struct SushiGame g;
    struct SushiCustomer *c;

    printf("Test_PendingBonus\n");
    BeginAlone(&g);
    c = Seat(&g, 0, SUSHI_KIND_TAMAGO, SUSHI_KIND_MENEGI, SUSHI_KIND_IKA);
    g.stats.combo = 9;
    Give(&g, 0, SUSHI_KIND_TAMAGO);
    Give(&g, 0, SUSHI_KIND_MENEGI);
    // 部分提供では何も確定しない
    CHECK(c->pendingBonus == 28 && g.stats.sales == 0 && g.stats.comboBonus == 0 && g.stats.speedBonus == 0);
    CHECK(SushiLogic_TotalSales(&g.stats) == 0);
    Give(&g, 0, SUSHI_KIND_IKA);
    CHECK(g.stats.sales == 400 && g.stats.comboBonus == 40 && g.stats.speedBonus == 40 && c->pendingBonus == 0);
    CHECK(SushiLogic_TotalSales(&g.stats) == 480);
    // 会計後の客へもう一度出しても、会計の演出が終わっても増えない
    CHECK(Give(&g, 0, SUSHI_KIND_IKA) == SUSHI_NG_NO_CUSTOMER);
    Idle(&g, 200);
    CHECK(g.stats.sales == 400 && g.stats.comboBonus == 40 && g.stats.speedBonus == 40 && g.stats.completed == 1);
    // 待ち時間切れでは捨てる
    c = Seat(&g, 1, SUSHI_KIND_TAMAGO, SUSHI_KIND_MENEGI, 0);
    g.stats.combo = 29;
    Give(&g, 1, SUSHI_KIND_TAMAGO);
    CHECK(c->pendingBonus == 20);
    c->patience = 1;
    Step(&g, 0);
    CHECK((g.events & SUSHI_EV_TIMED_OUT) && c->pendingBonus == 0);
    Idle(&g, 200);
    CHECK(SushiLogic_TotalSales(&g.stats) == 480);
    // 閉店で未完了になった分も入らない
    Seat(&g, 2, SUSHI_KIND_TAMAGO, SUSHI_KIND_MENEGI, 0);
    g.stats.combo = 29;
    Give(&g, 2, SUSHI_KIND_TAMAGO);
    g.framesLeft = 1;
    Step(&g, 0);
    CHECK(g.phase == SUSHI_PHASE_CLOSED && g.stats.unfinished == 1 && g.stats.timeouts == 1);
    CHECK(SushiLogic_TotalSales(&g.stats) == 480);
    Idle(&g, 300);
    CHECK(SushiLogic_TotalSales(&g.stats) == 480);
}

static void Test_SpeedBonus(void)
{
    static const struct { u16 patience; bool8 bonus; } cases[] = { { 1200, TRUE }, { 901, TRUE }, { 900, TRUE }, { 899, FALSE }, { 1, FALSE } };
    struct SushiGame g;
    u32 i;

    printf("Test_SpeedBonus\n");
    for (i = 0; i < ARRAY_COUNT(cases); i++)
    {
        BeginAlone(&g);
        Seat(&g, 0, SUSHI_KIND_MAGURO, SUSHI_KIND_MENEGI, 0);
        g.stats.combo = 29;
        Give(&g, 0, SUSHI_KIND_MAGURO);
        g.seat[0].patience = cases[i].patience;   // 見るのは会計のときの残りだけ
        Give(&g, 0, SUSHI_KIND_MENEGI);
        CHECK(g.stats.speedBonus == (cases[i].bonus ? 33u : 0u) && g.seat[0].speedBonus == g.stats.speedBonus);
        CHECK(g.stats.sales == 330 && g.stats.comboBonus == 30 + 36); // コンボの分には掛からない
    }
    // 割り切れない待ち時間でも、75%未満には付かない
    BeginAlone(&g);
    Seat(&g, 0, SUSHI_KIND_IKA, 0, 0)->patienceMax = 1001;
    g.seat[0].patience = 750;
    Give(&g, 0, SUSHI_KIND_IKA);
    CHECK(g.stats.speedBonus == 0);
    Seat(&g, 1, SUSHI_KIND_IKA, 0, 0)->patienceMax = 1001;
    g.seat[1].patience = 751;
    Give(&g, 1, SUSHI_KIND_IKA);
    CHECK(g.stats.speedBonus == 12);
}

// ---------------- 成績 ----------------
static void Test_RankBoundaries(void)
{
    u32 v, c, bad = 0;

    printf("Test_RankBoundaries\n");
    CHECK(SushiReport_Rank(90, 100, 0, 0) == SUSHI_RANK_S);
    CHECK(SushiReport_Rank(899, 1000, 0, 0) == SUSHI_RANK_A);   // 89.9% は S にならない
    CHECK(SushiReport_Rank(100, 100, 1, 0) == SUSHI_RANK_A);
    CHECK(SushiReport_Rank(99, 100, 0, 1) == SUSHI_RANK_A);
    CHECK(SushiReport_Rank(80, 100, 50, 20) == SUSHI_RANK_A);
    CHECK(SushiReport_Rank(799, 1000, 0, 0) == SUSHI_RANK_B);
    CHECK(SushiReport_Rank(65, 100, 0, 0) == SUSHI_RANK_B);
    CHECK(SushiReport_Rank(649, 1000, 0, 0) == SUSHI_RANK_C);
    CHECK(SushiReport_Rank(40, 100, 0, 0) == SUSHI_RANK_C);
    CHECK(SushiReport_Rank(399, 1000, 0, 0) == SUSHI_RANK_D);
    CHECK(SushiReport_Rank(0, 10, 0, 0) == SUSHI_RANK_D);
    CHECK(SushiReport_Rank(0, 0, 0, 0) == SUSHI_RANK_NONE);
    for (v = 1; v <= 60; v++)
    {
        for (c = 0; c <= v; c++)
        {
            double p = (double)c / v;
            u32 want = p >= .9 ? SUSHI_RANK_S : p >= .8 ? SUSHI_RANK_A : p >= .65 ? SUSHI_RANK_B : p >= .4 ? SUSHI_RANK_C : SUSHI_RANK_D;

            bad += SushiReport_Rank(c, v, 0, 0) != want && c * 100 % v != 0; // 割り切れる境目は上で確かめた
        }
    }
    CHECK(bad == 0);
}

static void Close(struct SushiGame *g)
{
    g->framesLeft = 1;
    Step(g, 0);
    Idle(g, SUSHI_CLOSE_LOCK_FRAMES);
    Step(g, SUSHI_KEY_A);
}

static void Test_Report(void)
{
    struct SushiGame g;
    struct SushiReport r;

    printf("Test_Report\n");
    BeginAlone(&g);
    Seat(&g, 0, SUSHI_KIND_IKA, 0, 0);
    Seat(&g, 1, SUSHI_KIND_IKA, SUSHI_KIND_IKA, 0);
    Seat(&g, 2, SUSHI_KIND_TAMAGO, 0, 0);
    Give(&g, 0, SUSHI_KIND_IKA);
    Give(&g, 2, SUSHI_KIND_TAMAGO);
    Give(&g, 1, SUSHI_KIND_MAGURO);
    SushiLogic_DiscardPlate(&g, 0);
    g.plate[1] = SUSHI_KIND_IKA;               // 閉店時に残った鮨は、廃棄とは別に数える
    g.plate[2] = SUSHI_KIND_IKA;
    g.cook[0].state = SUSHI_COOK_DONE;
    g.cook[0].kind = SUSHI_KIND_IKA;
    g.cook[1].state = SUSHI_COOK_SHARI;
    g.plate[0] = SUSHI_KIND_IKA;
    Close(&g);
    SushiReport_Make(&r, &g);
    CHECK(r.finished && r.stats.visitors == 3 && r.stats.completed == 2 && r.stats.unfinished == 1 && r.stats.timeouts == 0);
    CHECK(r.achievement == 66 && r.rank == SUSHI_RANK_B);
    CHECK(r.stats.discarded == 1 && r.stats.leftover == 4);
    CHECK(r.stats.sushiOrdered == 4 && r.stats.sushiServed == 2 && r.stats.mistakes == 1 && r.stats.maxCombo == 2);
    CHECK(r.stats.sales == 220 && r.stats.speedBonus == 22 && r.totalSales == 242);
    // 来店客数0
    BeginAlone(&g);
    Close(&g);
    SushiReport_Make(&r, &g);
    CHECK(r.finished && r.achievement == 0 && r.rank == SUSHI_RANK_NONE && r.totalSales == 0);
    // 途中中断
    BeginAlone(&g);
    Seat(&g, 0, SUSHI_KIND_IKA, 0, 0);
    Give(&g, 0, SUSHI_KIND_IKA);
    Press(&g, SUSHI_KEY_START);
    Press(&g, SUSHI_KEY_SELECT);
    SushiReport_Make(&r, &g);
    CHECK(!r.finished && r.rank == SUSHI_RANK_NONE && r.totalSales == 132);
}

static void Test_HighScore(void)
{
    struct SushiRecord record;
    struct SushiReport r;

    printf("Test_HighScore\n");
    memset(&r, 0, sizeof(r));
    r.difficulty = SUSHI_DIFFICULTY_NORMAL;           // Phase 5A: 記録は難易度ごと。この試験は中級の記録を見る
    SushiRecord_Init(&record);
    CHECK(record.bestSales[SUSHI_DIFFICULTY_NORMAL] == 0);
    r.finished = TRUE;
    CHECK(!SushiRecord_Submit(&record, &r));          // 売上0は更新としない
    r.totalSales = 500;
    CHECK(SushiRecord_Submit(&record, &r) && record.bestSales[SUSHI_DIFFICULTY_NORMAL] == 500);
    CHECK(!SushiRecord_Submit(&record, &r));          // 同額
    r.totalSales = 499;
    CHECK(!SushiRecord_Submit(&record, &r) && record.bestSales[SUSHI_DIFFICULTY_NORMAL] == 500);
    r.totalSales = 9999;
    r.finished = FALSE;                               // 途中中断
    CHECK(!SushiRecord_Submit(&record, &r) && record.bestSales[SUSHI_DIFFICULTY_NORMAL] == 500);
    r.finished = TRUE;
    CHECK(SushiRecord_Submit(&record, &r) && record.bestSales[SUSHI_DIFFICULTY_NORMAL] == 9999);
}

static void Test_ResultMenu(void)
{
    struct SushiResultMenu m;
    u32 i, n;

    printf("Test_ResultMenu\n");
    // 長押しのまま入っても選ばない
    SushiResultMenu_Init(&m);
    for (i = 0, n = 0; i < 1000; i++)
        n += SushiResultMenu_Step(&m, SUSHI_KEY_A) != SUSHI_MENU_ACTION_NONE;
    CHECK(n == 0);
    SushiResultMenu_Step(&m, 0);
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_A) == SUSHI_MENU_ACTION_RETRY);
    CHECK(SushiResultMenu_Step(&m, 0) == SUSHI_MENU_ACTION_NONE && SushiResultMenu_Step(&m, SUSHI_KEY_A) == SUSHI_MENU_ACTION_NONE);
    // 押したまま入った十字キーも無視する
    SushiResultMenu_Init(&m);
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_RIGHT | SUSHI_KEY_DOWN) == SUSHI_MENU_ACTION_NONE && m.page == SUSHI_PAGE_SUMMARY && m.cursor == SUSHI_MENU_RETRY);
    // 連打が続いている間は選ばず、止まってから押すと選ぶ
    SushiResultMenu_Init(&m);
    for (i = 0, n = 0; i < 1000; i++)
        n += SushiResultMenu_Step(&m, (i % 8 < 2) ? SUSHI_KEY_A : 0) != SUSHI_MENU_ACTION_NONE;
    CHECK(n == 0);
    for (i = 0; i < SUSHI_RESULT_QUIET_FRAMES; i++)
        SushiResultMenu_Step(&m, 0);
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_A) == SUSHI_MENU_ACTION_RETRY);
    // 最初の60フレームは受け付けない
    for (i = 1; i <= 62; i++)
    {
        u32 f;

        SushiResultMenu_Init(&m);
        for (f = 1; f < i; f++)
            SushiResultMenu_Step(&m, 0);
        n += SushiResultMenu_Step(&m, SUSHI_KEY_A) == SUSHI_MENU_ACTION_RETRY;
        CHECK(n == (i > SUSHI_RESULT_LOCK_FRAMES ? i - SUSHI_RESULT_LOCK_FRAMES : 0));
    }
    // カーソルとページ
    SushiResultMenu_Init(&m);
    for (i = 0; i < SUSHI_RESULT_LOCK_FRAMES; i++)
        SushiResultMenu_Step(&m, 0);
    CHECK(m.lock == 0 && m.cursor == SUSHI_MENU_RETRY && m.page == SUSHI_PAGE_SUMMARY);
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_RIGHT) == SUSHI_MENU_ACTION_PAGE && m.page == SUSHI_PAGE_DETAIL);
    SushiResultMenu_Step(&m, 0);
    // Phase 5A: 選択肢が3つになり、下1回では「なんいどを かえる」、下2回で「おみせをでる」（Phase 4 では下1回で「おみせをでる」）
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_DOWN) == SUSHI_MENU_ACTION_CURSOR && m.cursor == SUSHI_MENU_DIFFICULTY);
    SushiResultMenu_Step(&m, 0);
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_DOWN) == SUSHI_MENU_ACTION_CURSOR && m.cursor == SUSHI_MENU_LEAVE);
    SushiResultMenu_Step(&m, 0);
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_B | SUSHI_KEY_START | SUSHI_KEY_SELECT) == SUSHI_MENU_ACTION_NONE);
    SushiResultMenu_Step(&m, 0);
    CHECK(SushiResultMenu_Step(&m, SUSHI_KEY_A) == SUSHI_MENU_ACTION_LEAVE);
}

static void Test_Retry(void)
{
    static struct SushiGame used, fresh;
    struct SushiSession s, s2;
    struct SushiRecord record;
    struct SushiVoiceDirector v, v2;
    struct SushiReport r;
    u32 seeds[50], i, j, same = 0, orders[2][4];

    printf("Test_Retry\n");
    SushiRecord_Init(&record);
    SushiSession_Init(&s);
    SushiLogic_Init(&used, SushiSession_NextSeed(&s, 1));
    SushiVoice_Init(&v, 1);
    SushiVoice_Open(&v, SUSHI_VOICE_MODE_NORMAL);
    used.arrivalTimer = 0xFFFF;
    Seat(&used, 0, SUSHI_KIND_IKA, 0, 0);
    Give(&used, 0, SUSHI_KIND_IKA);
    Close(&used);
    SushiReport_Make(&r, &used);
    r.newRecord = SushiRecord_Submit(&record, &r);
    SushiSession_ChangeVoiceMode(&s, 1);
    // 使い終わった状態からでも、まっさらな状態からでも、初期化の結果は1バイトも違わない
    memset(&fresh, 0xA5, sizeof(fresh));
    SushiLogic_Init(&used, 777);
    SushiLogic_Init(&fresh, 777);
    CHECK(memcmp(&used, &fresh, sizeof(used)) == 0);
    CHECK(used.stats.combo == 0 && used.stats.maxCombo == 0 && SushiLogic_TotalSales(&used.stats) == 0 && used.prevHeld == 0xFFFF);
    memset(&v2, 0, sizeof(v2));
    SushiVoice_Init(&v, 777);
    SushiVoice_Init(&v2, 777);
    CHECK(memcmp(&v, &v2, sizeof(v)) == 0 && v.cooldown == 0);
    // ハイスコアと肉声の設定は残る
    CHECK(r.newRecord && record.bestSales[SUSHI_DIFFICULTY_NORMAL] == 132 && s.voiceMode == SUSHI_VOICE_MODE_QUIET);
    // 入り直すと肉声の設定は初期値に戻り、ハイスコアは残る。売上が届かなければ更新しない
    SushiSession_Init(&s);
    CHECK(record.bestSales[SUSHI_DIFFICULTY_NORMAL] == 132 && s.voiceMode == SUSHI_VOICE_MODE_NORMAL && s.round == 0);
    CHECK(!SushiRecord_Submit(&record, &r) && record.bestSales[SUSHI_DIFFICULTY_NORMAL] == 132);
    // 元の値が毎回同じでも、営業ごとに違うシード。並びは再現できる
    SushiSession_Init(&s2);
    for (i = 0; i < ARRAY_COUNT(seeds); i++)
    {
        seeds[i] = SushiSession_NextSeed(&s, 20261211);
        CHECK(seeds[i] == SushiSession_NextSeed(&s2, 20261211));
        for (j = 0; j < i; j++)
            same += seeds[i] == seeds[j];
    }
    CHECK(seeds[0] == 20261211 && same == 0);
    for (i = 0; i < 2; i++)
    {
        SushiLogic_Init(&used, seeds[i]);
        for (j = 0; j < 4; )
        {
            Step(&used, 0);
            if (!(used.events & SUSHI_EV_ORDERED))
                continue;
            orders[i][j++] = used.frameCount;
        }
    }
    CHECK(memcmp(orders[0], orders[1], sizeof(orders[0])) != 0);
}

// ---------------- ランダム入力 ----------------
static u32 sRng;

static u32 Random(u32 n)
{
    sRng ^= sRng << 13;
    sRng ^= sRng >> 17;
    sRng ^= sRng << 5;
    return (sRng >> 8) % n;
}

// 注文・提供を1貫ずつ記録し、コンボ・売上・ボーナスを別の方法で計算し直して毎フレーム照合する。
static void Test_RandomResult(void)
{
    static struct SushiGame g, before;
    struct SushiSession session;
    struct SushiRecord record;
    u32 seed, i, frames = 0, violations = 0, best = 0, quits = 0, closed = 0;
    u32 ranks[SUSHI_RANK_COUNT] = { 0 }, voices = 0, skipped = 0, comboSum = 0, speedSum = 0, maxCombo = 0, resets = 0;

    printf("Test_RandomResult\n");
    sRng = 0x4D415A;
    SushiRecord_Init(&record);
    SushiSession_Init(&session);
    for (seed = 1; seed <= 2000 && violations == 0; seed++)
    {
        struct SushiBot bot;
        struct SushiVoiceDirector v;
        struct SushiReport r;
        u32 combo = 0, max = 0, sales = 0, comboBonus = 0, speedBonus = 0, chaos = 0, lastVoice = 0, f = 0, playUntil;
        u32 pending[SUSHI_SEATS] = { 0 };
        u16 held = 0;

        SushiLogic_Init(&g, SushiSession_NextSeed(&session, seed));
        SushiVoice_Init(&v, seed);
        SushiVoice_Open(&v, SUSHI_VOICE_MODE_NORMAL);
        SushiBot_Init(&bot, 4 + seed % 30, seed % 40, seed % 8, seed);
        playUntil = 60;
        while (g.phase != SUSHI_PHASE_EXIT && violations == 0)
        {
            bool32 ok = TRUE, timedOut = FALSE;
            s32 voice;

            if (chaos > 0)
                chaos--;
            else if (Random(400) == 0)
                chaos = Random(100);
            if (chaos > 0 || g.phase != SUSHI_PHASE_PLAYING)
            {
                if (Random(4) == 0)
                    held = Random(3) == 0 ? 0 : 1 << Random(10);
                if ((held & SUSHI_KEY_SELECT) && Random(50) != 0)
                    held = 0;
            }
            else
            {
                held = SushiBot_NextKeys(&bot, &g);
            }
            before = g;
            Step(&g, held);
            f++;
            frames++;
            if (g.events & SUSHI_EV_SERVED)
            {
                u32 seat = g.eventArg2, kind = before.plate[g.eventArg];
                struct SushiCustomer *c = &g.seat[seat];
                u32 price = 0, pct;

                if (kind == SUSHI_KIND_NONE) // 同じフレームに皿へ移った品
                    kind = g.eventKind;
                ok &= g.eventKind == kind;
                combo++;
                if (combo > max)
                    max = combo;
                pct = combo >= 30 ? 20 : combo >= 20 ? 15 : combo >= 10 ? 10 : combo >= 5 ? 5 : 0;
                pending[seat] += sPrice[kind] * pct / 100;
                if (g.events & SUSHI_EV_ORDER_COMPLETE)
                {
                    for (i = 0; i < c->orderCount; i++)
                        price += sPrice[c->order[i]];
                    sales += price;
                    comboBonus += pending[seat];
                    pending[seat] = 0;
                    if (before.seat[seat].patience >= 900)
                        speedBonus += price / 10;
                }
            }
            if (g.events & SUSHI_EV_SERVE_WRONG)
                combo = 0;
            for (i = 0; i < SUSHI_SEATS; i++)
            {
                if (before.seat[i].state == SUSHI_SEAT_WAITING && g.seat[i].state == SUSHI_SEAT_TIMED_OUT)
                {
                    timedOut = TRUE;
                    pending[i] = 0;
                }
                ok &= g.seat[i].pendingBonus == pending[i];
            }
            if (timedOut)
            {
                resets += combo > 0;
                combo = 0;
            }
            ok &= g.stats.combo == combo && g.stats.maxCombo == max && g.stats.sales == sales;
            ok &= g.stats.comboBonus == comboBonus && g.stats.speedBonus == speedBonus;
            ok &= SushiLogic_TotalSales(&g.stats) == sales + comboBonus + speedBonus;
            // 肉声: 正しい提供のときだけ、間隔を空け、鳴っている声に重ねない
            voice = SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, f < playUntil);
            if (voice != SUSHI_VOICE_NONE)
            {
                ok &= (g.events & SUSHI_EV_SERVED) && voice == SUSHI_VOICE_MAGURO + g.eventKind - SUSHI_KIND_MAGURO;
                ok &= f - lastVoice >= SUSHI_VOICE_INTERVAL_FRAMES && f >= playUntil;
                lastVoice = f;
                playUntil = f + 40 + Random(120);
            }
            if (!ok)
            {
                violations++;
                printf("  seed %u frame %u: 違反 (combo %u/%u sales %u/%u combo+ %u/%u speed+ %u/%u)\n", seed, g.frameCount, g.stats.combo, combo,
                       g.stats.sales, sales, g.stats.comboBonus, comboBonus, g.stats.speedBonus, speedBonus);
            }
        }
        SushiReport_Make(&r, &g);
        r.newRecord = SushiRecord_Submit(&record, &r);
        CHECK(v.requested == v.skipped + v.started - 1);
        if (r.finished)
        {
            CHECK(r.newRecord == (r.totalSales > best));
            best = r.totalSales > best ? r.totalSales : best;
            CHECK(r.stats.visitors == r.stats.completed + r.stats.timeouts + r.stats.unfinished);
            CHECK(r.rank != SUSHI_RANK_NONE);
            closed++;
        }
        else
        {
            CHECK(!r.newRecord && r.rank == SUSHI_RANK_NONE);
            quits++;
        }
        CHECK(record.bestSales[SUSHI_DIFFICULTY_NORMAL] == best);
        ranks[r.rank]++;
        voices += v.started;
        skipped += v.skipped;
        comboSum += comboBonus;
        speedSum += speedBonus;
        maxCombo = max > maxCombo ? max : maxCombo;
    }
    printf("  %u 回の営業（閉店 %u、中断 %u）、%u フレーム: 評価 S%u A%u B%u C%u D%u なし%u、コンボ分 %u円、はやさ分 %u円、最大コンボ %u、時間切れでの解除 %u、声 %u（見送り %u）、最高 %u円\n",
           seed - 1, closed, quits, frames, ranks[5], ranks[4], ranks[3], ranks[2], ranks[1], ranks[0], comboSum, speedSum, maxCombo, resets, voices, skipped, best);
    CHECK(violations == 0);
    CHECK(closed > 500 && quits > 100 && comboSum > 10000 && speedSum > 10000 && maxCombo >= 30 && resets > 100 && skipped > 1000);
}

int main(void)
{
    Test_VoiceNotOnCooking();
    Test_VoiceOnServe();
    Test_VoiceNotOnFailure();
    Test_VoiceInterval();
    Test_VoiceOkanjou();
    Test_VoiceModes();
    Test_VoiceRandomIsSeparate();
    Test_ComboCounts();
    Test_ComboKept();
    Test_ComboTiers();
    Test_ComboBonusRounding();
    Test_PendingBonus();
    Test_SpeedBonus();
    Test_RankBoundaries();
    Test_Report();
    Test_HighScore();
    Test_ResultMenu();
    Test_Retry();
    Test_RandomResult();
    printf("%d checks, %d failures\n", sChecks, sFailures);
    return sFailures ? 1 : 0;
}
