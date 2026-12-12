// Phase 5C の試験: 操作案内。表示する条件（初めての入店だけ）、見たことの記録、ページの前後と端、
// 最後のページから戻る、スキップと取り消し、画面をまたぐ押しっぱなし・連打の保護、難易度の画面からの入口、
// 案内が営業（時間・客・注文・乱数）に影響しないこと。
// 画面の流れ（入店 → 案内 → 難易度の画面 → 営業、もういちど、店を出て入り直す）は sushi_minigame.c と同じ判断を、
// 下の Visit で関数を同じ順に呼んで確かめる。実際の ROM での流れは mGBA の受入試験で確かめる。
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_session.h"
#include "sushi_trace.h"

static u32 sChecks, sFailures;
#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

#define LAST (SUSHI_HELP_PAGE_COUNT - 1)

// 案内を出して、操作を受け付けるまで待つ
static void Ready(struct SushiHelpMenu *m)
{
    u32 i;

    SushiHelpMenu_Init(m);
    for (i = 0; i < SUSHI_HELP_LOCK_FRAMES + 1; i++)
        CHECK(SushiHelpMenu_Step(m, 0) == SUSHI_HELP_ACTION_NONE);
}

static enum SushiHelpAction Tap(struct SushiHelpMenu *m, u16 key)
{
    enum SushiHelpAction a = SushiHelpMenu_Step(m, key);

    CHECK(SushiHelpMenu_Step(m, 0) == SUSHI_HELP_ACTION_NONE);
    return a;
}

static void Test_Pages(void)
{
    struct SushiHelpMenu m;
    u32 i;

    printf("Test_Pages\n");
    CHECK(SUSHI_HELP_PAGE_COUNT >= 2);
    Ready(&m);
    CHECK(m.page == 0 && !m.closed);
    // A で次のページ、最後のページの A で終える
    for (i = 1; i <= LAST; i++)
        CHECK(Tap(&m, SUSHI_KEY_A) == SUSHI_HELP_ACTION_PAGE && m.page == i);
    CHECK(Tap(&m, SUSHI_KEY_A) == SUSHI_HELP_ACTION_CLOSE && m.closed && m.page == LAST);
    // 左右で前後。端では止まり、回り込まない
    Ready(&m);
    CHECK(Tap(&m, SUSHI_KEY_LEFT) == SUSHI_HELP_ACTION_NONE && m.page == 0);
    for (i = 1; i <= LAST; i++)
        CHECK(Tap(&m, SUSHI_KEY_RIGHT) == SUSHI_HELP_ACTION_PAGE && m.page == i);
    CHECK(Tap(&m, SUSHI_KEY_RIGHT) == SUSHI_HELP_ACTION_NONE && m.page == LAST && !m.closed);
    for (i = LAST; i > 0; i--)
        CHECK(Tap(&m, SUSHI_KEY_LEFT) == SUSHI_HELP_ACTION_PAGE && m.page == i - 1);
    CHECK(Tap(&m, SUSHI_KEY_LEFT) == SUSHI_HELP_ACTION_NONE && m.page == 0);
    // 戻ったあとも A で進める
    CHECK(Tap(&m, SUSHI_KEY_A) == SUSHI_HELP_ACTION_PAGE && m.page == 1);
    // 左右を同時に押しても動かない
    CHECK(Tap(&m, SUSHI_KEY_LEFT | SUSHI_KEY_RIGHT) == SUSHI_HELP_ACTION_NONE && m.page == 1);
    // 押しっぱなしでは1つしか進まない（右も A も）
    CHECK(Tap(&m, SUSHI_KEY_LEFT) == SUSHI_HELP_ACTION_PAGE && m.page == 0);
    CHECK(SushiHelpMenu_Step(&m, SUSHI_KEY_RIGHT) == SUSHI_HELP_ACTION_PAGE);
    for (i = 0; i < 100; i++)
        CHECK(SushiHelpMenu_Step(&m, SUSHI_KEY_RIGHT) == SUSHI_HELP_ACTION_NONE);
    CHECK(m.page == 1);
    CHECK(Tap(&m, SUSHI_KEY_LEFT) == SUSHI_HELP_ACTION_PAGE && m.page == 0);
    CHECK(SushiHelpMenu_Step(&m, SUSHI_KEY_A) == SUSHI_HELP_ACTION_PAGE);
    for (i = 0; i < 100; i++)
        CHECK(SushiHelpMenu_Step(&m, SUSHI_KEY_A) == SUSHI_HELP_ACTION_NONE);
    CHECK(m.page == 1 && !m.closed);
    // 上下・L・R・SELECT では何も起きない
    SushiHelpMenu_Step(&m, 0);
    for (i = 0; i < 100; i++)
        CHECK(SushiHelpMenu_Step(&m, (i & 1) ? (SUSHI_KEY_UP | SUSHI_KEY_DOWN | SUSHI_KEY_L | SUSHI_KEY_R | SUSHI_KEY_SELECT) : 0) == SUSHI_HELP_ACTION_NONE);
}

static void Test_SkipAndCancel(void)
{
    struct SushiHelpMenu m;
    u32 page, i, n;

    printf("Test_SkipAndCancel\n");
    for (page = 0; page <= LAST; page++)
    {
        static const u16 keys[] = { SUSHI_KEY_B, SUSHI_KEY_START, SUSHI_KEY_A | SUSHI_KEY_B, SUSHI_KEY_START | SUSHI_KEY_RIGHT };
        for (i = 0; i < ARRAY_COUNT(keys); i++)
        {
            Ready(&m);
            while (m.page < page)
                Tap(&m, SUSHI_KEY_RIGHT);
            // B（閉じる）と START（スキップ）は、どのページでもすぐ終える。A と同時でも先に進まない
            CHECK(Tap(&m, keys[i]) == SUSHI_HELP_ACTION_CLOSE && m.closed && m.page == page);
            // 閉じたあとは何も受け付けない
            for (n = 0; n < 50; n++)
                CHECK(SushiHelpMenu_Step(&m, (n & 1) ? 0x3FF : 0) == SUSHI_HELP_ACTION_NONE);
            CHECK(m.page == page);
        }
    }
}

static void Test_InputGuard(void)
{
    struct SushiHelpMenu m;
    struct SushiDifficultyMenu d;
    u32 i, n, closeAt;

    printf("Test_InputGuard\n");
    // 前の画面から押しっぱなしの A・B・START は、離すまで効かない
    SushiHelpMenu_Init(&m);
    for (i = 0, n = 0; i < 300; i++)
        n += SushiHelpMenu_Step(&m, SUSHI_KEY_A | SUSHI_KEY_B | SUSHI_KEY_START) != SUSHI_HELP_ACTION_NONE;
    CHECK(n == 0 && m.page == 0 && !m.closed);
    // 出してからしばらくは受け付けない
    SushiHelpMenu_Init(&m);
    SushiHelpMenu_Step(&m, 0);
    for (i = 1, n = 0; i < SUSHI_HELP_LOCK_FRAMES; i++)
        n += SushiHelpMenu_Step(&m, (i & 1) ? SUSHI_KEY_RIGHT : 0) != SUSHI_HELP_ACTION_NONE;
    CHECK(n == 0 && m.page == 0);
    // 入店のときの A 連打は、止まってから待つ（読まずに進まない）
    SushiHelpMenu_Init(&m);
    for (i = 0, n = 0; i < 600; i++)
        n += SushiHelpMenu_Step(&m, (i % 6 < 2) ? SUSHI_KEY_A : 0) != SUSHI_HELP_ACTION_NONE;
    CHECK(n == 0 && m.page == 0);
    for (i = 0; i < SUSHI_RESULT_QUIET_FRAMES; i++)
        CHECK(SushiHelpMenu_Step(&m, 0) == SUSHI_HELP_ACTION_NONE);
    CHECK(SushiHelpMenu_Step(&m, SUSHI_KEY_A) == SUSHI_HELP_ACTION_PAGE);
    // 最後のページで A を押したまま難易度の画面へ移っても、押しっぱなしでは営業を始めない。
    // A の連打を続けても、止まるまでは決めない
    Ready(&m);
    for (i = 0; i <= SUSHI_HELP_PAGE_COUNT && !m.closed; i++)
        Tap(&m, SUSHI_KEY_A);
    CHECK(m.closed);
    SushiDifficultyMenu_Init(&d, SUSHI_DIFFICULTY_NORMAL);
    for (i = 0, n = 0; i < 300; i++)
        n += SushiDifficultyMenu_Step(&d, SUSHI_KEY_A) != SUSHI_DIFFICULTY_ACTION_NONE;
    CHECK(n == 0);
    SushiDifficultyMenu_Init(&d, SUSHI_DIFFICULTY_NORMAL);
    for (i = 0, n = 0, closeAt = 0; i < 300; i++)
        n += SushiDifficultyMenu_Step(&d, (i % 6 < 2) ? SUSHI_KEY_A : 0) != SUSHI_DIFFICULTY_ACTION_NONE;
    CHECK(n == 0 && !d.decided);
    (void)closeAt;
    // B（閉じる）の押しっぱなしで、難易度の画面から店を出てしまわない
    SushiDifficultyMenu_Init(&d, SUSHI_DIFFICULTY_NORMAL);
    for (i = 0, n = 0; i < 300; i++)
        n += SushiDifficultyMenu_Step(&d, SUSHI_KEY_B | SUSHI_KEY_START) != SUSHI_DIFFICULTY_ACTION_NONE;
    CHECK(n == 0);
}

static void Test_HelpEntry(void)
{
    struct SushiDifficultyMenu d;
    struct SushiHelpMenu m;
    u32 i, n;

    printf("Test_HelpEntry\n");
    // 難易度の画面の SELECT で案内へ。カーソルの位置は変えない
    SushiDifficultyMenu_Init(&d, SUSHI_DIFFICULTY_EASY);
    for (i = 0; i < SUSHI_DIFFICULTY_LOCK_FRAMES + 1; i++)
        SushiDifficultyMenu_Step(&d, 0);
    CHECK(SushiDifficultyMenu_Step(&d, SUSHI_KEY_SELECT) == SUSHI_DIFFICULTY_ACTION_HELP && d.cursor == SUSHI_DIFFICULTY_EASY && d.decided);
    for (i = 0, n = 0; i < 50; i++)
        n += SushiDifficultyMenu_Step(&d, (i & 1) ? SUSHI_KEY_A | SUSHI_KEY_SELECT : 0) != SUSHI_DIFFICULTY_ACTION_NONE;
    CHECK(n == 0);
    // 出してすぐの SELECT と、押しっぱなしの SELECT は効かない
    SushiDifficultyMenu_Init(&d, SUSHI_DIFFICULTY_NORMAL);
    for (i = 0, n = 0; i < SUSHI_DIFFICULTY_LOCK_FRAMES; i++)
        n += SushiDifficultyMenu_Step(&d, (i & 1) ? SUSHI_KEY_SELECT : 0) != SUSHI_DIFFICULTY_ACTION_NONE;
    CHECK(n == 0);
    SushiDifficultyMenu_Init(&d, SUSHI_DIFFICULTY_NORMAL);
    for (i = 0, n = 0; i < 200; i++)
        n += SushiDifficultyMenu_Step(&d, SUSHI_KEY_SELECT) != SUSHI_DIFFICULTY_ACTION_NONE;
    CHECK(n == 0);
    // 案内に入るときの SELECT の押しっぱなしでは、案内は進まない
    SushiHelpMenu_Init(&m);
    for (i = 0, n = 0; i < 200; i++)
        n += SushiHelpMenu_Step(&m, SUSHI_KEY_SELECT) != SUSHI_HELP_ACTION_NONE;
    CHECK(n == 0 && m.page == 0);
}

// 店に1回入って出るまでを、sushi_minigame.c と同じ判断で進める。
// 返り値: 案内を出したか。営業のシードは seeds に入れる
struct Visit
{
    bool8 helpShown;
    bool8 helpFromDifficulty;   // 難易度の画面から案内を開く
    u8 retries;                 // 成績画面から「もういちど」を選ぶ回数
    u8 helpFrames;              // 案内を見ている時間（フレーム）
    u32 seeds[8];
    u32 traces[8];
    u32 days;
};

static void PlayDay(struct Visit *v, struct SushiSession *s, u32 entropy)
{
    static struct SushiGame g;
    u32 seed = SushiSession_NextSeed(s, entropy);

    SushiLogic_InitDifficulty(&g, seed, s->difficulty);
    v->seeds[v->days] = seed;
    v->traces[v->days] = SushiTrace_Run(&g, seed, v->days % 3);
    v->days++;
}

static void ReadHelp(struct SushiHelpMenu *m, struct SushiRecord *r, u32 frames)
{
    u32 i;

    SushiHelpMenu_Init(m);
    for (i = 0; i < frames; i++)
        SushiHelpMenu_Step(m, (i % 7 == 3) ? SUSHI_KEY_RIGHT : (i % 11 == 5) ? SUSHI_KEY_LEFT : 0);
    for (i = 0; i < SUSHI_HELP_LOCK_FRAMES; i++)
        SushiHelpMenu_Step(m, 0);
    // A を1つずつ押して最後まで読む（ページ数より多くは押さない）
    for (i = 0; i <= SUSHI_HELP_PAGE_COUNT && !m->closed; i++)
    {
        SushiHelpMenu_Step(m, SUSHI_KEY_A);
        SushiHelpMenu_Step(m, 0);
    }
    CHECK(m->closed);
    SushiRecord_MarkHelpSeen(r);
}

static void DoVisit(struct Visit *v, struct SushiRecord *r, u32 entropy)
{
    struct SushiSession s;
    struct SushiHelpMenu m;
    u32 i;

    SushiRecord_Prepare(r);
    SushiSession_Init(&s);
    SushiSession_SetDifficulty(&s, r, r->lastDifficulty);
    v->helpShown = SushiRecord_ShouldShowHelp(r);
    v->days = 0;
    if (v->helpShown)
        ReadHelp(&m, r, v->helpFrames);
    if (v->helpFromDifficulty)
        ReadHelp(&m, r, v->helpFrames);
    PlayDay(v, &s, entropy);
    for (i = 0; i < v->retries; i++)
        PlayDay(v, &s, entropy);   // もういちど: 案内は出さない
}

static void Test_ShowOnlyFirstVisit(void)
{
    static struct SushiRecord r;   // EWRAM と同じく0で始まる
    struct Visit v = {0};
    u32 i;

    printf("Test_ShowOnlyFirstVisit\n");
    CHECK(SushiRecord_ShouldShowHelp(&r));
    // 初めての入店で出す。閉じたら見たことになる
    v.retries = 3;
    DoVisit(&v, &r, 1);
    CHECK(v.helpShown && !SushiRecord_ShouldShowHelp(&r) && r.helpSeen);
    // 再挑戦では出さない（Visit の中で ShouldShowHelp を見るのは入店のときだけ）。入り直しても出さない
    for (i = 0; i < 20; i++)
    {
        memset(&v, 0, sizeof(v));
        v.retries = i % 4;
        DoVisit(&v, &r, i);
        CHECK(!v.helpShown);
    }
    // 難易度の画面から見直しても、見たままで変わらない
    v.helpFromDifficulty = TRUE;
    DoVisit(&v, &r, 3);
    CHECK(!v.helpShown && r.helpSeen);
    // 見たことは、記録や最後の難易度を変えない。記録の更新でも消えない
    {
        struct SushiReport rep = {0};
        u32 before = r.bestSales[1];

        rep.finished = TRUE;
        rep.difficulty = SUSHI_DIFFICULTY_NORMAL;
        rep.totalSales = before + 100;
        CHECK(SushiRecord_Submit(&r, &rep) && r.helpSeen);
        SushiRecord_MarkHelpSeen(&r);
        CHECK(r.bestSales[1] == before + 100 && r.lastDifficulty == SUSHI_DIFFICULTY_NORMAL);
    }
    // ゲームのリセット（EWRAM が0に戻る）のあとは、また出す
    memset(&r, 0, sizeof(r));
    memset(&v, 0, sizeof(v));
    DoVisit(&v, &r, 5);
    CHECK(v.helpShown);
    // 案内を閉じずに店を出た（メモリ不足などで案内の画面を作れなかった）ときは、次も出す
    memset(&r, 0, sizeof(r));
    SushiRecord_Prepare(&r);
    CHECK(SushiRecord_ShouldShowHelp(&r));
    SushiRecord_Prepare(&r);
    CHECK(SushiRecord_ShouldShowHelp(&r));
    // 初期化しても記録の大きさは変わらない（セーブデータには入れていない）
    CHECK(sizeof(struct SushiRecord) == 12);
}

// 案内を見ても見なくても、同じ入口の値からは同じ営業になる。案内は営業のシードの数え方（round）も変えない
static void Test_NoEffectOnGame(void)
{
    static struct SushiRecord a, b;
    u32 i, frames;

    printf("Test_NoEffectOnGame\n");
    for (frames = 0; frames < 600; frames += 37)
    {
        struct Visit va = {0}, vb = {0};

        memset(&a, 0, sizeof(a));
        memset(&b, 0, sizeof(b));
        SushiRecord_Prepare(&a);
        SushiRecord_MarkHelpSeen(&a);   // a は案内を出さない
        va.retries = vb.retries = 4;
        vb.helpFrames = frames;
        vb.helpFromDifficulty = frames % 2;
        DoVisit(&va, &a, 0x1234 + frames);
        DoVisit(&vb, &b, 0x1234 + frames);
        CHECK(!va.helpShown && vb.helpShown && va.days == vb.days);
        for (i = 0; i < va.days; i++)
            CHECK(va.seeds[i] == vb.seeds[i] && va.traces[i] == vb.traces[i]);
    }
    // 案内の操作は、営業の状態を読まず、書き換えもしない（案内の間、営業はまだ用意されていない）
    {
        static struct SushiGame g, before;
        struct SushiHelpMenu m;
        struct SushiSession s, sb;

        SushiLogic_InitDifficulty(&g, 99, SUSHI_DIFFICULTY_NORMAL);
        before = g;
        SushiSession_Init(&s);
        sb = s;
        SushiHelpMenu_Init(&m);
        for (i = 0; i < 3000; i++)
            SushiHelpMenu_Step(&m, (u16)(i * 2654435761u >> 22));
        CHECK(memcmp(&g, &before, sizeof(g)) == 0 && memcmp(&s, &sb, sizeof(s)) == 0);
        CHECK(g.framesLeft == g.params.businessFrames && g.stats.visitors == 0);
    }
}

// でたらめな入力でも、ページは範囲の中にあり、閉じるのは1回だけ
static void Test_Random(void)
{
    u32 seed, i, closes, bad = 0, pages = 0;

    printf("Test_Random\n");
    for (seed = 1; seed <= 2000; seed++)
    {
        struct SushiHelpMenu m;
        u32 x = seed * 2654435761u;
        u8 prev = 0;

        SushiHelpMenu_Init(&m);
        for (i = 0, closes = 0; i < 400; i++)
        {
            enum SushiHelpAction a;

            static const u16 keys[] = { SUSHI_KEY_A, SUSHI_KEY_RIGHT, SUSHI_KEY_LEFT, SUSHI_KEY_UP, SUSHI_KEY_DOWN, SUSHI_KEY_SELECT,
                                        SUSHI_KEY_RIGHT | SUSHI_KEY_LEFT, SUSHI_KEY_A | SUSHI_KEY_RIGHT, SUSHI_KEY_L | SUSHI_KEY_R };
            u16 key = 0;

            // 4フレームに1回ほど、1つ（たまに2つ）のキーを押す。B・START は200回に1回ほど
            x = x * 1103515245 + 12345;
            if ((x >> 16) % 200 == 0)
                key = (x & 1) ? SUSHI_KEY_B : SUSHI_KEY_START;
            else if ((x >> 20) % 4 == 0)
                key = keys[(x >> 24) % ARRAY_COUNT(keys)];
            a = SushiHelpMenu_Step(&m, key);
            bad += m.page >= SUSHI_HELP_PAGE_COUNT;
            closes += a == SUSHI_HELP_ACTION_CLOSE;
            if (a == SUSHI_HELP_ACTION_PAGE)
            {
                bad += m.page != prev + 1 && m.page + 1 != prev;
                pages++;
            }
            else
            {
                bad += m.page != prev;
            }
            prev = m.page;
        }
        bad += closes > 1 || (closes == 1) != m.closed;
    }
    printf("  ページ移動 %u、不正 %u\n", pages, bad);
    CHECK(bad == 0 && pages > 1000);
}

int main(void)
{
    Test_Pages();
    Test_SkipAndCancel();
    Test_InputGuard();
    Test_HelpEntry();
    Test_ShowOnlyFirstVisit();
    Test_NoEffectOnGame();
    Test_Random();
    printf("%u checks, %u failures\n", sChecks, sFailures);
    return sFailures != 0;
}
