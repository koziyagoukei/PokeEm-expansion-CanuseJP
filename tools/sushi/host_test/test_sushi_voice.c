// Phase 5B の試験: 肉声の設定「にぎやか」、既存の設定（ふつう・ひかえめ・なし）が Phase 4 と同じに判断すること、
// 再生間隔の境界、重ねて鳴らさないこと、営業の終わりの「お勘定」、設定を変えたあとの動き。
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_session.h"
#include "sushi_voice_trace.h"

static u32 sChecks, sFailures;
#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

// Phase 4 公開版（3adf5d71）の sushi_voice.c で、下の RunAll を流したときの値。
// 「ふつう」「ひかえめ」「なし」の判断を変えたらここが合わなくなる。
// Phase 5F でラストオーダー（閉店300フレーム前）を標準にして営業の並びが変わったので、この値と比べるときは
// ラストオーダーを 0 にした営業で流す（声の判断そのものは変えていない）。標準の営業での値は sPhase5FVoiceTrace に記録した。
// 「ひかえめ」「なし」は客の並びに関わらないので、標準の営業でも Phase 4 と同じ値になる。
static const u32 sPhase5FVoiceTrace[3] = { 0x62099575, 0x5CA7A065, 0x2E2AEC85 };
static const u32 sPhase4VoiceTrace[3] = { 0x080C1F75, 0x5CA7A065, 0x2E2AEC85 };

struct Totals
{
    u32 hash, started, skipped, serves, minGap, overlap, okanjou, sessions, playingFrames;
};

// 4種類の操作 × 300シード × 2つの難易度。noLastOrder なら、ラストオーダーだけ 0 にした営業で流す
static void RunAllWith(struct Totals *t, u32 mode, bool32 noLastOrder);
static void RunAll(struct Totals *t, u32 mode) { RunAllWith(t, mode, FALSE); }
static void RunAllWith(struct Totals *t, u32 mode, bool32 noLastOrder)
{
    u32 style, seed, d;

    memset(t, 0, sizeof(*t));
    t->hash = 2166136261u;
    t->minGap = 0xFFFF;
    for (style = 0; style < 4; style++)
    for (seed = 1; seed <= 300; seed++)
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    {
        static struct SushiGame g;
        struct SushiVoiceTrace r;

        if (noLastOrder)
        {
            struct SushiDifficultyParams p = gSushiDifficulties[d];
            p.lastOrderFrames = 0;
            SushiLogic_InitWithParams(&g, seed, d, &p);
        }
        else
        {
            SushiLogic_InitDifficulty(&g, seed, d);
        }
        SushiVoiceTrace_Run(&r, &g, seed, style, mode);
        t->hash = SushiTrace_Mix(t->hash, r.hash);
        t->started += r.started;
        t->skipped += r.skipped;
        t->serves += r.serves;
        t->overlap += r.overlap;
        t->okanjou += r.okanjou;
        t->playingFrames += r.playingFrames;
        t->minGap = r.minGap < t->minGap ? r.minGap : t->minGap;
        t->sessions++;
    }
}

static void Test_ModeRules(void)
{
    const struct SushiVoiceModeRule *n = SushiVoice_ModeRule(SUSHI_VOICE_MODE_NORMAL);
    const struct SushiVoiceModeRule *q = SushiVoice_ModeRule(SUSHI_VOICE_MODE_QUIET);
    const struct SushiVoiceModeRule *o = SushiVoice_ModeRule(SUSHI_VOICE_MODE_OFF);
    const struct SushiVoiceModeRule *l = SushiVoice_ModeRule(SUSHI_VOICE_MODE_LIVELY);

    printf("Test_ModeRules\n");
    // 番号は Phase 4 と同じ。にぎやかは末尾
    CHECK(SUSHI_VOICE_MODE_NORMAL == 0 && SUSHI_VOICE_MODE_QUIET == 1 && SUSHI_VOICE_MODE_OFF == 2 && SUSHI_VOICE_MODE_LIVELY == 3 && SUSHI_VOICE_MODE_COUNT == 4);
    CHECK(n->openClose && n->serve && n->interval == 120 && n->interval == SUSHI_VOICE_INTERVAL_FRAMES);
    CHECK(q->openClose && !q->serve);
    CHECK(!o->openClose && !o->serve);
    CHECK(l->openClose && l->serve && l->interval == 60 && l->interval == SUSHI_VOICE_LIVELY_INTERVAL_FRAMES);
    // 範囲外は「なし」
    CHECK(SushiVoice_ModeRule(4) == o && SushiVoice_ModeRule(0xFF) == o && SushiVoice_ModeRule(0xFFFFFFFF) == o);
}

// 「ふつう」「ひかえめ」「なし」は Phase 4 と1フレームも違わずに判断する
static void Test_ExistingModesMatchPhase4(void)
{
    struct Totals t;
    u32 mode;

    printf("Test_ExistingModesMatchPhase4\n");
    for (mode = 0; mode < 3; mode++)
    {
        RunAllWith(&t, mode, TRUE);
        CHECK(t.hash == sPhase4VoiceTrace[mode]);
        CHECK(t.overlap == 0);
        RunAll(&t, mode);
        CHECK(t.hash == sPhase5FVoiceTrace[mode] && (t.hash != sPhase4VoiceTrace[mode]) == (mode == SUSHI_VOICE_MODE_NORMAL));
        printf("  標準の営業 0x%08X\n", t.hash);
        CHECK(t.overlap == 0);
        printf("  %u: 声 %u、見送り %u、提供 %u、最短の間隔 %u\n", mode, t.started, t.skipped, t.serves, t.minGap == 0xFFFF ? 0 : t.minGap);
    }
}

static void Test_LivelyInterval(void)
{
    struct SushiGame g;
    struct SushiVoiceDirector v;
    u32 f, last = 0, starts = 0, bad = 0;

    printf("Test_LivelyInterval\n");
    memset(&g, 0, sizeof(g));
    SushiVoice_Init(&v, 1);
    // 毎フレーム提供しても、60フレームに1回だけ
    g.eventKind = SUSHI_KIND_SALMON;
    for (f = 1; f <= 1200; f++)
    {
        g.events = SUSHI_EV_SERVED;
        if (SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_LIVELY, FALSE) == SUSHI_VOICE_NONE)
            continue;
        bad += starts > 0 && f - last != SUSHI_VOICE_LIVELY_INTERVAL_FRAMES;
        last = f;
        starts++;
    }
    CHECK(starts == 20 && bad == 0 && v.requested == 1200 && v.skipped == 1180);
    // 間隔が明けても、前の声が鳴っている間は見送る（同時に鳴らすのは1本）
    g.events = 0;
    for (f = 0; f < 200; f++)
        SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_LIVELY, FALSE);
    g.events = SUSHI_EV_SERVED;
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_LIVELY, TRUE) == SUSHI_VOICE_NONE);
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_LIVELY, FALSE) == SUSHI_VOICE_SALMON);
    // 境界: 声の開始から59フレーム後は見送り、60フレーム後は鳴る
    g.events = 0;
    for (f = 1; f < SUSHI_VOICE_LIVELY_INTERVAL_FRAMES - 1; f++)
        SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_LIVELY, FALSE);
    g.events = SUSHI_EV_SERVED;
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_LIVELY, FALSE) == SUSHI_VOICE_NONE);   // 59フレーム後
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_LIVELY, FALSE) == SUSHI_VOICE_SALMON); // 60フレーム後
    // 開店の声からも60フレームあける
    SushiVoice_Init(&v, 3);
    CHECK(SushiVoice_Open(&v, SUSHI_VOICE_MODE_LIVELY) != SUSHI_VOICE_NONE && v.cooldown == 60);
    for (f = 1; f < 60; f++)
        CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_LIVELY, FALSE) == SUSHI_VOICE_NONE);
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_LIVELY, FALSE) == SUSHI_VOICE_SALMON);
    // 開店の声の選び方（ライスイズビューティフルの抽選）は「ふつう」と同じ
    for (f = 1; f <= 500; f++)
    {
        struct SushiVoiceDirector a, b;

        SushiVoice_Init(&a, f);
        SushiVoice_Init(&b, f);
        CHECK(SushiVoice_Open(&a, SUSHI_VOICE_MODE_LIVELY) == SushiVoice_Open(&b, SUSHI_VOICE_MODE_NORMAL));
    }
}

// にぎやかでも、シャリ・ネタ・完成・注文ミス・時間切れ・会計では鳴らさない。鳴るのは開店・正しい提供・お勘定だけ
static void Test_LivelyOnlyThreeScenes(void)
{
    static struct SushiGame g;
    struct SushiVoiceDirector v;
    u32 seed, f, bad = 0, serveVoices = 0, others = 0;

    printf("Test_LivelyOnlyThreeScenes\n");
    for (seed = 1; seed <= 200; seed++)
    {
        struct SushiBot bot;

        SushiLogic_InitDifficulty(&g, seed, seed & 1);
        SushiVoice_Init(&v, seed);
        SushiBot_Init(&bot, 4 + seed % 20, 0, seed % 3 == 0 ? 10 : 0, seed);
        SushiVoice_Open(&v, SUSHI_VOICE_MODE_LIVELY);
        for (f = 0; g.phase == SUSHI_PHASE_PLAYING; f++)
        {
            s32 voice;

            SushiLogic_Step(&g, SushiBot_NextKeys(&bot, &g));
            voice = SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_LIVELY, FALSE);
            if (voice == SUSHI_VOICE_NONE)
                continue;
            if (!(g.events & SUSHI_EV_SERVED))
                bad++;
            else if (voice >= SUSHI_VOICE_MAGURO && voice <= SUSHI_VOICE_MENEGI)
                serveVoices++;
            else
                others++;
        }
    }
    CHECK(bad == 0 && others == 0 && serveVoices > 1000);
}

// 1営業を通して: 重ならない、間隔は60以上、ふつうより多く鳴る、お勘定は1回
static void Test_LivelySessions(void)
{
    struct Totals lively, normal;
    u32 d;

    printf("Test_LivelySessions\n");
    RunAll(&lively, SUSHI_VOICE_MODE_LIVELY);
    RunAll(&normal, SUSHI_VOICE_MODE_NORMAL);
    CHECK(lively.overlap == 0);
    CHECK(lively.minGap >= SUSHI_VOICE_LIVELY_INTERVAL_FRAMES);
    CHECK(lively.serves == normal.serves);                 // 声の設定はゲームの進行を変えない
    CHECK(lively.started > normal.started && lively.skipped < normal.skipped);
    printf("  にぎやか: 開店を含む声 %u（1営業 %.1f）、見送り %u、最短の間隔 %u、鳴っている時間 %.1f%%\n", lively.started, (double)lively.started / lively.sessions,
           lively.skipped, lively.minGap, 100.0 * lively.playingFrames / (lively.sessions * 5377.0));
    printf("  ふつう:   開店を含む声 %u（1営業 %.1f）、見送り %u、最短の間隔 %u、鳴っている時間 %.1f%%\n", normal.started, (double)normal.started / normal.sessions,
           normal.skipped, normal.minGap, 100.0 * normal.playingFrames / (normal.sessions * 5377.0));
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    {
        u32 seed, started = 0, sessions = 0, minGap = 0xFFFF, overlap = 0;

        for (seed = 1; seed <= 300; seed++)
        {
            static struct SushiGame g;
            struct SushiVoiceTrace r;

            SushiLogic_InitDifficulty(&g, seed, d);
            SushiVoiceTrace_Run(&r, &g, seed, 0, SUSHI_VOICE_MODE_LIVELY);
            started += r.started;
            overlap += r.overlap;
            minGap = r.minGap < minGap ? r.minGap : minGap;
            sessions++;
        }
        CHECK(overlap == 0 && minGap >= 60);
        printf("  にぎやか・難易度%u・高速: 1営業の開店を含む声 %.1f、最短の間隔 %u\n", d, (double)started / sessions, minGap);
    }
}

// お勘定: 正常に閉店したときだけ1回。提供の声が鳴っていても、間隔の途中でも鳴る
static void Test_LivelyOkanjou(void)
{
    struct SushiGame g;
    struct SushiVoiceDirector v;

    printf("Test_LivelyOkanjou\n");
    memset(&g, 0, sizeof(g));
    SushiVoice_Init(&v, 1);
    g.events = SUSHI_EV_SERVED;
    g.eventKind = SUSHI_KIND_IKA;
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_LIVELY, FALSE) == SUSHI_VOICE_IKA && v.cooldown > 0);
    g.exitReason = SUSHI_EXIT_FINISHED;
    CHECK(SushiVoice_Close(&v, &g, SUSHI_VOICE_MODE_LIVELY) == SUSHI_VOICE_OKANJOU);
    g.exitReason = SUSHI_EXIT_QUIT;
    CHECK(SushiVoice_Close(&v, &g, SUSHI_VOICE_MODE_LIVELY) == SUSHI_VOICE_NONE);
    // 実際の営業: 会計が何回あっても、営業中は「お勘定」を鳴らさず、閉店して成績画面へ移るときの1回だけ
    {
        u32 seed, okanjou = 0, during = 0, payments = 0;

        for (seed = 1; seed <= 60; seed++)
        {
            static struct SushiGame day;
            struct SushiBot bot;
            u32 f = 0;

            SushiLogic_InitDifficulty(&day, seed, seed & 1);
            SushiVoice_Init(&v, seed);
            SushiBot_Init(&bot, 4, 0, 0, seed);
            SushiVoice_Open(&v, SUSHI_VOICE_MODE_LIVELY);
            while (day.phase == SUSHI_PHASE_PLAYING)
            {
                SushiLogic_Step(&day, SushiBot_NextKeys(&bot, &day));
                payments += (day.events & SUSHI_EV_ORDER_COMPLETE) != 0;
                during += SushiVoice_Step(&v, &day, SUSHI_VOICE_MODE_LIVELY, FALSE) == SUSHI_VOICE_OKANJOU;
            }
            while (day.phase != SUSHI_PHASE_EXIT && f++ < 400)
            {
                SushiLogic_Step(&day, (f % 4 == 0) ? SUSHI_KEY_A : 0);
                during += SushiVoice_Step(&v, &day, SUSHI_VOICE_MODE_LIVELY, FALSE) == SUSHI_VOICE_OKANJOU;
            }
            CHECK(day.phase == SUSHI_PHASE_EXIT && day.exitReason == SUSHI_EXIT_FINISHED);
            okanjou += SushiVoice_Close(&v, &day, SUSHI_VOICE_MODE_LIVELY) == SUSHI_VOICE_OKANJOU;
        }
        CHECK(okanjou == 60 && during == 0 && payments > 600);
    }
    // 範囲外の設定では鳴らさない
    g.exitReason = SUSHI_EXIT_FINISHED;
    CHECK(SushiVoice_Close(&v, &g, 7) == SUSHI_VOICE_NONE && SushiVoice_Open(&v, 7) == SUSHI_VOICE_NONE);
    g.events = SUSHI_EV_SERVED;
    v.cooldown = 0;
    CHECK(SushiVoice_Step(&v, &g, 7, FALSE) == SUSHI_VOICE_NONE);
}

// 営業の途中で設定を変えても、その時点から新しい設定で判断する
static void Test_ModeChange(void)
{
    struct SushiGame g;
    struct SushiVoiceDirector v;
    struct SushiSession s;
    u32 f, mode;

    printf("Test_ModeChange\n");
    memset(&g, 0, sizeof(g));
    g.eventKind = SUSHI_KIND_TAMAGO;
    // ふつうで鳴らした直後ににぎやかへ: 残りの間隔（119）はそのまま。新しい声からは60
    SushiVoice_Init(&v, 1);
    g.events = SUSHI_EV_SERVED;
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == SUSHI_VOICE_TAMAGO && v.cooldown == 120);
    for (f = 1; f < 120; f++)
        CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_LIVELY, FALSE) == SUSHI_VOICE_NONE);
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_LIVELY, FALSE) == SUSHI_VOICE_TAMAGO && v.cooldown == 60);
    // にぎやかで鳴らした直後にふつうへ: 残りの60が明ければ鳴り、次からは120
    g.events = 0;
    for (f = 1; f < 60; f++)
        SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE);
    g.events = SUSHI_EV_SERVED;
    CHECK(SushiVoice_Step(&v, &g, SUSHI_VOICE_MODE_NORMAL, FALSE) == SUSHI_VOICE_TAMAGO && v.cooldown == 120);
    // ひかえめ・なしへ変えると、提供の声は鳴らない
    for (mode = SUSHI_VOICE_MODE_QUIET; mode <= SUSHI_VOICE_MODE_OFF; mode++)
    {
        v.cooldown = 0;
        CHECK(SushiVoice_Step(&v, &g, mode, FALSE) == SUSHI_VOICE_NONE);
    }
    // 休憩中の左右で4つを回る。店を出ると「ふつう」に戻る
    SushiSession_Init(&s);
    for (f = 0; f < 4; f++)
        SushiSession_ChangeVoiceMode(&s, 1);
    CHECK(s.voiceMode == SUSHI_VOICE_MODE_NORMAL);
    for (f = 0; f < 4; f++)
        SushiSession_ChangeVoiceMode(&s, -1);
    CHECK(s.voiceMode == SUSHI_VOICE_MODE_NORMAL);
    SushiSession_ChangeVoiceMode(&s, -1);
    CHECK(s.voiceMode == SUSHI_VOICE_MODE_LIVELY);
    SushiSession_Init(&s);
    CHECK(s.voiceMode == SUSHI_VOICE_MODE_NORMAL);
}

int main(void)
{
    Test_ModeRules();
    Test_ExistingModesMatchPhase4();
    Test_LivelyInterval();
    Test_LivelyOnlyThreeScenes();
    Test_LivelySessions();
    Test_LivelyOkanjou();
    Test_ModeChange();
    printf("%u checks, %u failures\n", sChecks, sFailures);
    return sFailures != 0;
}
