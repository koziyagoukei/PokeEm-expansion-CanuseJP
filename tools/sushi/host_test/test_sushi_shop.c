// Phase 6A の試験: 店舗経営のデータ（初期化、資金、営業結果の反映、二重の反映の防止、スコアアタックとの独立、営業の値）。
// 経営のデータは RAM だけに置く試作で、セーブデータには触れない。
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_shop.h"
#include "sushi/sushi_session.h"
#include "sushi_trace.h"

static u32 sChecks, sFailures;
#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static bool32 SameShop(const struct SushiShop *a, const struct SushiShop *b)
{
    return memcmp(a, b, sizeof(*a)) == 0;
}

// 営業1回を最後まで行う。quitAt が 0 でなければ、残りがそれより少なくなったところで休憩から店じまいする。
// style: 0 速い自動操作、1 ふつうの自動操作、2 何も押さない（客は全員時間切れで、売上は0円）
static void PlayDay(struct SushiGame *g, u32 seed, u32 difficulty, u32 style, u32 quitAt)
{
    struct SushiBot bot;
    u32 i;

    SushiLogic_InitDifficulty(g, seed, difficulty);
    SushiBot_Init(&bot, style == 0 ? 4 : 12, style == 0 ? 0 : 15, 0, seed);
    while (g->phase == SUSHI_PHASE_PLAYING)
    {
        if (quitAt != 0 && g->framesLeft < quitAt)
        {
            SushiLogic_Step(g, 0);
            SushiLogic_Step(g, SUSHI_KEY_START);
            SushiLogic_Step(g, 0);
            SushiLogic_Step(g, SUSHI_KEY_SELECT);
            return;
        }
        SushiLogic_Step(g, style == 2 ? 0 : SushiBot_NextKeys(&bot, g));
    }
    for (i = 0; i < SUSHI_CLOSE_LOCK_FRAMES + 10; i++)
        SushiLogic_Step(g, 0);
    SushiLogic_Step(g, SUSHI_KEY_A);
}

// 入店から店を出るまでの流れを、sushi_minigame.c と同じ順で行う（GBA の画面の部分を除いたもの）。
struct Visit
{
    struct SushiSession session;
    struct SushiReport result;
    u32 ticket;
};

static void Visit_Enter(struct Visit *v, struct SushiShop *shop, u32 mode)
{
    SushiSession_Init(&v->session);
    if (mode == SUSHI_MODE_SHOP)
    {
        SushiShop_Prepare(shop);
        v->session.mode = SUSHI_MODE_SHOP;
    }
    v->ticket = 0;
}

// 営業を始めて終える。sushi_minigame.c の LoadScreen と RunGame の該当箇所に合わせてある
static void Visit_Day(struct Visit *v, struct SushiShop *shop, struct SushiRecord *record, struct SushiGame *g,
                      u32 seed, u32 style, u32 quitAt)
{
    v->ticket = v->session.mode == SUSHI_MODE_SHOP ? SushiShop_BeginDay(shop) : 0;   // 営業画面を用意するとき
    PlayDay(g, seed, v->session.difficulty, style, quitAt);
    if (g->exitReason == SUSHI_EXIT_FINISHED)
    {
        SushiReport_Make(&v->result, g);
        if (v->session.mode == SUSHI_MODE_SHOP)
        {
            v->result.mode = SUSHI_MODE_SHOP;
            SushiShop_ApplyReport(shop, &v->result, v->ticket);
            v->ticket = 0;
        }
        else
        {
            v->result.newRecord = SushiRecord_Submit(record, &v->result);
        }
    }
    else
    {
        SushiShop_CancelDay(shop, v->ticket);
        v->ticket = 0;
    }
}

static void Test_Init(void)
{
    static struct SushiShop shop, copy;
    u32 k, e;

    printf("Test_Init\n");
    // EWRAM は起動時に0。0 の店はまだ始めていない
    memset(&shop, 0, sizeof(shop));
    CHECK(!SushiShop_IsReady(&shop));
    CHECK(SushiShop_Funds(&shop) == 0 && SushiShop_CurrentDay(&shop) == 1);
    CHECK(SushiShop_BeginDay(&shop) == 0 && SushiShop_AddFunds(&shop, 100) == 0 && !SushiShop_Pay(&shop, 1));
    CHECK(!SushiShop_IsRecipeUnlocked(&shop, SUSHI_KIND_MAGURO) && !SushiShop_UnlockRecipe(&shop, SUSHI_KIND_IKA));
    CHECK(memcmp(&shop, &(struct SushiShop){0}, sizeof(shop)) == 0);   // 始めていない店は何も変わらない

    CHECK(SushiShop_Prepare(&shop));
    CHECK(SushiShop_IsReady(&shop) && shop.version == SUSHI_SHOP_DATA_VERSION && shop.initialized);
    CHECK(SushiShop_Funds(&shop) == 0 && shop.funds == 0);
    CHECK(shop.daysCompleted == 0 && SushiShop_CurrentDay(&shop) == 1);   // 画面では「1にちめ」
    CHECK(shop.totalSales == 0 && !shop.lastDay.valid && shop.openTicket == 0 && shop.lastTicket == 0);
    for (k = 0; k < SUSHI_KIND_COUNT; k++)
        CHECK(SushiShop_IsRecipeUnlocked(&shop, k) == (k == SUSHI_KIND_MAGURO || k == SUSHI_KIND_TAMAGO));
    for (e = 0; e < SUSHI_EQUIP_COUNT; e++)
        CHECK(SushiShop_EquipmentLevel(&shop, e) == 0 && shop.equipLevel[e] == 0);
    CHECK(SushiShop_EquipmentLevel(&shop, SUSHI_EQUIP_COUNT) == 0);

    // 始めた店は、何度 Prepare しても初期化し直さない
    SushiShop_AddFunds(&shop, 1234);
    SushiShop_UnlockRecipe(&shop, SUSHI_KIND_SALMON);
    shop.daysCompleted = 7;
    copy = shop;
    for (k = 0; k < 5; k++)
        CHECK(!SushiShop_Prepare(&shop));
    CHECK(SameShop(&shop, &copy));
    // 版の違う（壊れた）データは使わず、新しい店にする
    shop.version = SUSHI_SHOP_DATA_VERSION + 1;
    CHECK(!SushiShop_IsReady(&shop) && SushiShop_Funds(&shop) == 0);
    CHECK(SushiShop_Prepare(&shop) && shop.funds == 0 && shop.daysCompleted == 0 && !SushiShop_IsRecipeUnlocked(&shop, SUSHI_KIND_SALMON));
    // NULL でも止まらない
    CHECK(!SushiShop_Prepare(NULL) && !SushiShop_IsReady(NULL) && SushiShop_Funds(NULL) == 0 && SushiShop_CurrentDay(NULL) == 1);
    CHECK(SushiShop_AddFunds(NULL, 1) == 0 && !SushiShop_Pay(NULL, 1) && !SushiShop_CanPay(NULL, 1) && SushiShop_BeginDay(NULL) == 0);
    SushiShop_CancelDay(NULL, 1);
    CHECK(SushiShop_ApplyReport(NULL, NULL, 1) == SUSHI_SHOP_REJECT_INVALID);
}

static void Test_Recipes(void)
{
    static struct SushiShop shop, copy;
    u32 k;

    printf("Test_Recipes\n");
    SushiShop_Init(&shop);
    CHECK(!SushiShop_UnlockRecipe(&shop, SUSHI_KIND_MAGURO));   // もう解放している
    CHECK(!SushiShop_UnlockRecipe(&shop, SUSHI_KIND_NONE) && !SushiShop_UnlockRecipe(&shop, SUSHI_KIND_COUNT) && !SushiShop_UnlockRecipe(&shop, 0xFFFFFFFF));
    CHECK(!SushiShop_IsRecipeUnlocked(&shop, SUSHI_KIND_NONE) && !SushiShop_IsRecipeUnlocked(&shop, SUSHI_KIND_COUNT));
    copy = shop;
    CHECK(SushiShop_UnlockRecipe(&shop, SUSHI_KIND_SALMON) && SushiShop_IsRecipeUnlocked(&shop, SUSHI_KIND_SALMON));
    CHECK(!SushiShop_UnlockRecipe(&shop, SUSHI_KIND_SALMON));
    // 解放しても資金・日数・設備は変わらない（値段の支払いは 6C で別に行う）
    CHECK(shop.funds == copy.funds && shop.daysCompleted == copy.daysCompleted && memcmp(shop.equipLevel, copy.equipLevel, sizeof(shop.equipLevel)) == 0);
    for (k = SUSHI_KIND_NONE + 1; k < SUSHI_KIND_COUNT; k++)
        SushiShop_UnlockRecipe(&shop, k);
    for (k = SUSHI_KIND_NONE + 1; k < SUSHI_KIND_COUNT; k++)
        CHECK(SushiShop_IsRecipeUnlocked(&shop, k));
    // 経営のレシピは、営業の注文にも、スコアアタックの5種類にも影響しない（表は変わらない）
    CHECK(gSushiRecipes[SUSHI_KIND_SALMON].price == 150 && gSushiRecipes[SUSHI_KIND_MENEGI].price == 180);
}

static void Test_Funds(void)
{
    static struct SushiShop shop, copy;
    static const u32 kBad[] = { 0, SUSHI_SHOP_FUNDS_MAX + 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, (u32)-1, (u32)-150 };
    u32 i;

    printf("Test_Funds\n");
    SushiShop_Init(&shop);
    // 加算
    CHECK(SushiShop_AddFunds(&shop, 500) == 500 && SushiShop_Funds(&shop) == 500);
    CHECK(SushiShop_AddFunds(&shop, 1) == 1 && SushiShop_Funds(&shop) == 501);
    // 支払い
    CHECK(SushiShop_CanPay(&shop, 200) && SushiShop_Pay(&shop, 200) && shop.funds == 301);
    // 残高ちょうど
    CHECK(SushiShop_CanPay(&shop, 301) && SushiShop_Pay(&shop, 301) && shop.funds == 0);
    // 資金不足: 状態は変わらない
    SushiShop_AddFunds(&shop, 100);
    copy = shop;
    CHECK(!SushiShop_CanPay(&shop, 101) && !SushiShop_Pay(&shop, 101) && SameShop(&shop, &copy));
    // 不正な額: 0、上限より大きい額、負の数を u32 にしたもの。どれも何も変えない
    for (i = 0; i < ARRAY_COUNT(kBad); i++)
    {
        CHECK(SushiShop_AddFunds(&shop, kBad[i]) == 0 && SameShop(&shop, &copy));
        CHECK(!SushiShop_CanPay(&shop, kBad[i]) && !SushiShop_Pay(&shop, kBad[i]) && SameShop(&shop, &copy));
    }
    // 上限: 入りきる分だけ入り、残りは捨てる。上限に着いたら、それ以上は入らない
    shop.funds = SUSHI_SHOP_FUNDS_MAX - 10;
    CHECK(SushiShop_AddFunds(&shop, 25) == 10 && shop.funds == SUSHI_SHOP_FUNDS_MAX);
    CHECK(SushiShop_AddFunds(&shop, 1) == 0 && shop.funds == SUSHI_SHOP_FUNDS_MAX);
    CHECK(SushiShop_AddFunds(&shop, SUSHI_SHOP_FUNDS_MAX) == 0 && shop.funds == SUSHI_SHOP_FUNDS_MAX);
    // 上限の額をちょうど払える
    CHECK(SushiShop_Pay(&shop, SUSHI_SHOP_FUNDS_MAX) && shop.funds == 0);
    CHECK(SushiShop_AddFunds(&shop, SUSHI_SHOP_FUNDS_MAX) == SUSHI_SHOP_FUNDS_MAX && shop.funds == SUSHI_SHOP_FUNDS_MAX);
    // 壊れた資金（上限より大きい）には足さない。払うのは残高以下なら通る（減って範囲に戻る方向）
    shop.funds = 0xFFFFFFF0;
    CHECK(SushiShop_AddFunds(&shop, 100) == 0 && shop.funds == 0xFFFFFFF0);
    // 加算と支払いをランダムに繰り返しても、資金はいつも 0〜上限で、増減が合う
    {
        u32 rng = 12345, n, expect = 0;

        SushiShop_Init(&shop);
        for (n = 0; n < 200000; n++)
        {
            u32 amount, before = shop.funds;

            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            amount = (rng >> 4) % 300000;
            if (rng & 1)
            {
                u32 added = SushiShop_AddFunds(&shop, amount);
                expect = amount == 0 ? before : (before + amount > SUSHI_SHOP_FUNDS_MAX ? SUSHI_SHOP_FUNDS_MAX : before + amount);
                CHECK(added == expect - before || sFailures > 50);
            }
            else
            {
                bool32 paid = SushiShop_Pay(&shop, amount);
                expect = paid ? before - amount : before;
                CHECK(paid == (amount != 0 && amount <= before) || sFailures > 50);
            }
            CHECK((shop.funds == expect && shop.funds <= SUSHI_SHOP_FUNDS_MAX) || sFailures > 50);
        }
    }
}

// 営業結果の反映
static void Test_Apply(void)
{
    static struct SushiShop shop, copy;
    static struct SushiGame g;
    struct SushiReport r;
    u32 ticket, d, seed, sumSales = 0, sumBonus = 0;

    printf("Test_Apply\n");
    // 前回の成績が無い店、始めていない店、出し先が無いときは取り出せない（Phase 6B）
    memset(&shop, 0, sizeof(shop));
    CHECK(!SushiShop_LastReport(&shop, &r) && !SushiShop_LastReport(NULL, &r));
    SushiShop_Init(&shop);
    CHECK(!SushiShop_LastReport(&shop, &r) && !SushiShop_LastReport(&shop, NULL));
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
        for (seed = 1; seed <= 20; seed++)
        {
            u32 fundsBefore = shop.funds, totalBefore = shop.totalSales, daysBefore = shop.daysCompleted;

            ticket = SushiShop_BeginDay(&shop);
            CHECK(ticket != 0 && shop.openTicket == ticket);
            PlayDay(&g, seed, d, seed % 2, 0);
            SushiReport_Make(&r, &g);
            CHECK(r.finished && r.mode == SUSHI_MODE_SCORE_ATTACK);
            r.mode = SUSHI_MODE_SHOP;
            CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_APPLIED);
            // 最終売上（基本＋コンボ＋はやさ）がそのまま資金と累計に入り、日数が1増える
            CHECK(r.totalSales == r.stats.sales + r.stats.comboBonus + r.stats.speedBonus);
            CHECK(shop.funds == fundsBefore + r.totalSales && shop.totalSales == totalBefore + r.totalSales);
            CHECK(shop.daysCompleted == daysBefore + 1 && SushiShop_CurrentDay(&shop) == daysBefore + 2u);
            // 前回の成績
            CHECK(shop.lastDay.valid && shop.lastDay.day == daysBefore + 1 && shop.lastDay.totalSales == r.totalSales);
            CHECK(memcmp(&shop.lastDay.stats, &r.stats, sizeof(r.stats)) == 0);   // 基本売上・ボーナス・来店・会計・ミスなど（Phase 6B で丸ごと持つ）
            CHECK(shop.lastDay.fundsAdded == r.totalSales && shop.lastDay.rank == r.rank && shop.lastDay.difficulty == d);
            CHECK(shop.lastDay.achievement == r.achievement && shop.lastDay.fundsAfter == shop.funds);
            // 前回の成績の取り出し（Phase 6B）: 閉店のときの成績と、ハイスコアの印と遊ぶ形を除いて同じ
            {
                struct SushiReport view;

                memset(&view, 0xCC, sizeof(view));
                CHECK(SushiShop_LastReport(&shop, &view));
                CHECK(memcmp(&view.stats, &r.stats, sizeof(r.stats)) == 0 && view.totalSales == r.totalSales);
                CHECK(view.rank == r.rank && view.achievement == r.achievement && view.difficulty == r.difficulty);
                CHECK(view.finished && !view.newRecord && view.mode == SUSHI_MODE_SHOP);
            }
            sumSales += r.stats.sales;
            sumBonus += r.stats.comboBonus + r.stats.speedBonus;
            // 二重の反映: 同じ番号、同じ結果をもう一度渡しても何も変わらない
            copy = shop;
            CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_REJECT_TICKET && SameShop(&shop, &copy));
            CHECK(SushiShop_ApplyReport(&shop, &r, 0) == SUSHI_SHOP_REJECT_TICKET && SameShop(&shop, &copy));
            CHECK(SushiShop_ApplyReport(&shop, &r, ticket + 1) == SUSHI_SHOP_REJECT_TICKET && SameShop(&shop, &copy));
        }
    CHECK(shop.daysCompleted == 40 && sumBonus > 0 && shop.totalSales == sumSales + sumBonus);

    // 売上0円の正常な営業も、1日として数える
    copy = shop;
    ticket = SushiShop_BeginDay(&shop);
    PlayDay(&g, 3, SUSHI_DIFFICULTY_NORMAL, 2, 0);
    SushiReport_Make(&r, &g);
    r.mode = SUSHI_MODE_SHOP;
    CHECK(r.finished && r.totalSales == 0 && r.stats.visitors > 0);
    CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_APPLIED);
    CHECK(shop.funds == copy.funds && shop.totalSales == copy.totalSales && shop.daysCompleted == copy.daysCompleted + 1);
    CHECK(shop.lastDay.valid && shop.lastDay.totalSales == 0 && shop.lastDay.fundsAdded == 0 && shop.lastDay.day == copy.daysCompleted + 1);

    // 途中の店じまい: 資金・累計・日数・前回の成績は変わらない
    copy = shop;
    ticket = SushiShop_BeginDay(&shop);
    PlayDay(&g, 5, SUSHI_DIFFICULTY_NORMAL, 0, 2000);
    CHECK(g.phase == SUSHI_PHASE_EXIT && g.exitReason == SUSHI_EXIT_QUIT && g.stats.sales > 0);
    SushiReport_Make(&r, &g);
    r.mode = SUSHI_MODE_SHOP;
    CHECK(!r.finished && SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_REJECT_NOT_FINISHED);
    CHECK(shop.funds == copy.funds && shop.totalSales == copy.totalSales && shop.daysCompleted == copy.daysCompleted);
    CHECK(memcmp(&shop.lastDay, &copy.lastDay, sizeof(shop.lastDay)) == 0);
    // 店じまいしたら番号を閉じる。あとから正常な結果を持ってきても使えない
    SushiShop_CancelDay(&shop, ticket);
    CHECK(shop.openTicket == 0);
    PlayDay(&g, 5, SUSHI_DIFFICULTY_NORMAL, 0, 0);
    SushiReport_Make(&r, &g);
    r.mode = SUSHI_MODE_SHOP;
    copy = shop;
    CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_REJECT_TICKET && SameShop(&shop, &copy));
    // 違う番号の Cancel は、開いている営業を閉じない
    ticket = SushiShop_BeginDay(&shop);
    SushiShop_CancelDay(&shop, ticket + 7);
    SushiShop_CancelDay(&shop, 0);
    CHECK(shop.openTicket == ticket);
    // 前に始めた営業の番号は、新しく始めると使えない（再挑戦）
    {
        u32 old = ticket, now = SushiShop_BeginDay(&shop);

        CHECK(now != old && now != 0);
        copy = shop;
        CHECK(SushiShop_ApplyReport(&shop, &r, old) == SUSHI_SHOP_REJECT_TICKET && SameShop(&shop, &copy));
        CHECK(SushiShop_ApplyReport(&shop, &r, now) == SUSHI_SHOP_APPLIED);
    }
    // スコアアタックの結果は、番号が合っていても反映しない
    ticket = SushiShop_BeginDay(&shop);
    SushiReport_Make(&r, &g);
    copy = shop;
    CHECK(r.mode == SUSHI_MODE_SCORE_ATTACK && SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_REJECT_MODE && SameShop(&shop, &copy));
    r.mode = SUSHI_MODE_COUNT;
    CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_REJECT_MODE && SameShop(&shop, &copy));
    // 中身の合わない結果（内訳の合計が違う、1日で上限を超える）は反映しない
    r.mode = SUSHI_MODE_SHOP;
    r.totalSales += 1;
    CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_REJECT_INVALID && SameShop(&shop, &copy));
    r.totalSales = SUSHI_SHOP_FUNDS_MAX + 1;
    r.stats.sales = r.totalSales;
    r.stats.comboBonus = r.stats.speedBonus = 0;
    CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_REJECT_INVALID && SameShop(&shop, &copy));
    r.stats.sales = 0xFFFFFFFF; r.stats.comboBonus = 2; r.stats.speedBonus = 0; r.totalSales = 1;   // 足すと回り込む内訳
    CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_REJECT_INVALID && SameShop(&shop, &copy));
    CHECK(shop.openTicket == ticket);   // 断ったときは番号も閉じない
}

// 上限: 資金は上限で止まり、累計売上はその先も数える。日数も上限で止まる
static void Test_Limits(void)
{
    static struct SushiShop shop;
    struct SushiReport r;
    u32 ticket;

    printf("Test_Limits\n");
    SushiShop_Init(&shop);
    memset(&r, 0, sizeof(r));
    r.finished = TRUE;
    r.mode = SUSHI_MODE_SHOP;
    r.stats.sales = 5000; r.stats.comboBonus = 300; r.stats.speedBonus = 200; r.totalSales = 5500;
    shop.funds = SUSHI_SHOP_FUNDS_MAX - 1000;
    shop.totalSales = 123;
    ticket = SushiShop_BeginDay(&shop);
    CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_APPLIED);
    CHECK(shop.funds == SUSHI_SHOP_FUNDS_MAX && shop.lastDay.fundsAdded == 1000 && shop.lastDay.totalSales == 5500);
    CHECK(shop.totalSales == 123 + 5500);
    // 資金が上限のまま営業しても、日数と累計は進む
    ticket = SushiShop_BeginDay(&shop);
    CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_APPLIED);
    CHECK(shop.funds == SUSHI_SHOP_FUNDS_MAX && shop.lastDay.fundsAdded == 0 && shop.totalSales == 123 + 11000 && shop.daysCompleted == 2);
    // 累計売上の上限
    shop.totalSales = SUSHI_SHOP_TOTAL_SALES_MAX - 100;
    ticket = SushiShop_BeginDay(&shop);
    CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_APPLIED && shop.totalSales == SUSHI_SHOP_TOTAL_SALES_MAX);
    ticket = SushiShop_BeginDay(&shop);
    CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_APPLIED && shop.totalSales == SUSHI_SHOP_TOTAL_SALES_MAX);
    // 日数の上限。画面の日は上限で止まる
    shop.daysCompleted = SUSHI_SHOP_DAYS_MAX - 1;
    CHECK(SushiShop_CurrentDay(&shop) == SUSHI_SHOP_DAYS_MAX);
    ticket = SushiShop_BeginDay(&shop);
    CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_APPLIED && shop.daysCompleted == SUSHI_SHOP_DAYS_MAX && shop.lastDay.day == SUSHI_SHOP_DAYS_MAX);
    ticket = SushiShop_BeginDay(&shop);
    CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_APPLIED && shop.daysCompleted == SUSHI_SHOP_DAYS_MAX && SushiShop_CurrentDay(&shop) == SUSHI_SHOP_DAYS_MAX);
    // 営業の番号が一周しても 0 は出さない
    shop.lastTicket = 0xFFFFFFFF;
    ticket = SushiShop_BeginDay(&shop);
    CHECK(ticket == 1 && shop.openTicket == 1);
    CHECK(SushiShop_ApplyReport(&shop, &r, ticket) == SUSHI_SHOP_APPLIED);
}

// スコアアタックと経営の独立。入店から店を出るまでの流れで確かめる
static void Test_Independence(void)
{
    static struct SushiShop shop, copy;
    static struct SushiRecord record, recordCopy;
    static struct SushiGame g;
    struct Visit v;
    u32 n;

    printf("Test_Independence\n");
    memset(&shop, 0, sizeof(shop));
    SushiRecord_Init(&record);
    // スコアアタック: 店のデータは始めもせず、何度営業しても変わらない
    Visit_Enter(&v, &shop, SUSHI_MODE_SCORE_ATTACK);
    for (n = 0; n < 6; n++)
    {
        Visit_Day(&v, &shop, &record, &g, 100 + n, 0, n == 5 ? 1500 : 0);
        CHECK(v.ticket == 0);
    }
    CHECK(memcmp(&shop, &(struct SushiShop){0}, sizeof(shop)) == 0);
    CHECK(SushiRecord_Best(&record, SUSHI_DIFFICULTY_NORMAL) > 0);
    // 始めた店でも、スコアアタックの営業は入らない
    SushiShop_Prepare(&shop);
    copy = shop;
    for (n = 0; n < 4; n++)
        Visit_Day(&v, &shop, &record, &g, 200 + n, 0, 0);
    CHECK(SameShop(&shop, &copy));
    // 経営: ハイスコアには入らない（売上が記録を超えても）
    record.bestSales[SUSHI_DIFFICULTY_NORMAL] = 1;
    recordCopy = record;
    Visit_Enter(&v, &shop, SUSHI_MODE_SHOP);
    for (n = 0; n < 5; n++)
    {
        u32 days = shop.daysCompleted;

        Visit_Day(&v, &shop, &record, &g, 300 + n, 0, 0);   // もういちど を5回
        CHECK(v.result.mode == SUSHI_MODE_SHOP && !v.result.newRecord && shop.daysCompleted == days + 1 && v.ticket == 0);
        CHECK(memcmp(&record, &recordCopy, sizeof(record)) == 0);
    }
    // 経営の結果を SushiRecord_Submit に渡しても更新しない
    CHECK(!SushiRecord_Submit(&record, &v.result) && memcmp(&record, &recordCopy, sizeof(record)) == 0);
    // 途中の店じまいを挟む。資金・日数は変わらず、次の営業は普通に入る
    copy = shop;
    Visit_Day(&v, &shop, &record, &g, 400, 0, 2500);
    CHECK(shop.funds == copy.funds && shop.daysCompleted == copy.daysCompleted && shop.openTicket == 0);
    Visit_Day(&v, &shop, &record, &g, 401, 1, 0);
    CHECK(shop.daysCompleted == copy.daysCompleted + 1 && shop.funds == copy.funds + v.result.totalSales);
    // 店を出て入り直しても、店は初期化されない
    copy = shop;
    Visit_Enter(&v, &shop, SUSHI_MODE_SHOP);
    CHECK(SameShop(&shop, &copy));
    // 成績画面を何度表示し直しても（結果を読むだけ）店は変わらない
    for (n = 0; n < 10; n++)
    {
        struct SushiReport again = v.result;
        CHECK(SushiShop_ApplyReport(&shop, &again, v.ticket) == SUSHI_SHOP_REJECT_TICKET);
    }
    CHECK(SameShop(&shop, &copy));
}

// 営業の値。Phase 6A では難易度の表の値そのものだった。
// Phase 6C で、注文に使う鮨（orderKinds）を解放済みのレシピにした（6A の試験の期待を、この仕様に合わせて変えた）。
// Phase 6D で、店の段階（来店の間隔）、客席（待ち時間）、調理台（調理時間の倍率）も合わせるようにした。
// 6C までの「5種類すべてで表の値そのもの」は、店の段階 Lv.4 の来店の間隔（85%）があるので成り立たなくなった（期待を変えた）。
// 代わりに、合成した値が次の式どおりであることと、店の分を表の値に戻せば営業が Phase 5 と1フレームも違わないことを確かめる。
static void ExpectParams(struct SushiDifficultyParams *q, u32 d, u32 mask, u32 arrivalPercent, u32 seatPercent, u32 cookPercent)
{
    *q = *Sushi_DifficultyParams(d);
    q->orderKinds = mask;
    q->arrivalMinFrames = (q->arrivalMinFrames * arrivalPercent + 50) / 100;
    q->arrivalMaxFrames = (q->arrivalMaxFrames * arrivalPercent + 50) / 100;
    q->patienceFrames = (q->patienceFrames * seatPercent + 50) / 100;
    q->cookPercent = cookPercent;
}

static void Test_Params(void)
{
    static struct SushiShop shop;
    static struct SushiGame a, b;
    struct SushiDifficultyParams p, q;
    u32 d, seed, style;

    printf("Test_Params\n");
    SushiShop_Init(&shop);
    // 新しい店: 2種類、店 Lv.1（100%）、客席 Lv.1（100%）、調理台 Lv.1（200%）
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT + 2; d++)
    {
        CHECK(SushiShop_MakeParams(&shop, d, &p));
        ExpectParams(&q, d, SUSHI_KIND_MASK_FALLBACK, 100, 100, 200);
        CHECK(memcmp(&p, &q, sizeof(p)) == 0);
    }
    // 一部だけ解放: 3種類で店 Lv.2（95%）
    SushiShop_UnlockRecipe(&shop, SUSHI_KIND_MENEGI);
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT + 2; d++)
    {
        CHECK(SushiShop_MakeParams(&shop, d, &p));
        ExpectParams(&q, d, SUSHI_KIND_MASK_FALLBACK | SUSHI_KIND_BIT(SUSHI_KIND_MENEGI), 95, 100, 200);
        CHECK(memcmp(&p, &q, sizeof(p)) == 0);
    }
    // 全部を解放し、調理台を Lv.3（100%）にする: 表の値と違うのは来店の間隔（店 Lv.4 の 85%）だけ
    SushiShop_UnlockRecipe(&shop, SUSHI_KIND_SALMON);
    SushiShop_UnlockRecipe(&shop, SUSHI_KIND_IKA);
    shop.equipLevel[SUSHI_EQUIP_COUNTER] = 2;
    shop.funds = 5000;
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT + 2; d++)
    {
        CHECK(SushiShop_MakeParams(&shop, d, &p));
        ExpectParams(&q, d, SUSHI_KIND_MASK_ALL, 85, 100, 100);
        CHECK(memcmp(&p, &q, sizeof(p)) == 0);
        CHECK(p.arrivalMinFrames < Sushi_DifficultyParams(d)->arrivalMinFrames && p.arrivalMaxFrames < Sushi_DifficultyParams(d)->arrivalMaxFrames);
        p.arrivalMinFrames = Sushi_DifficultyParams(d)->arrivalMinFrames;
        p.arrivalMaxFrames = Sushi_DifficultyParams(d)->arrivalMaxFrames;
        CHECK(memcmp(&p, Sushi_DifficultyParams(d), sizeof(p)) == 0);
        CHECK(Sushi_ValidParams(Sushi_DifficultyParams(d)));
        for (seed = 1; seed <= 30; seed++)
            for (style = 0; style < 3; style++)
            {
                SushiLogic_InitDifficulty(&a, seed, d);
                SushiLogic_InitWithParams(&b, seed, d, &p);
                CHECK(memcmp(&a, &b, sizeof(a)) == 0);
                CHECK(SushiTrace_Run(&a, seed, style) == SushiTrace_Run(&b, seed, style));
            }
    }
    CHECK(!SushiShop_MakeParams(&shop, 0, NULL));
    memset(&shop, 0, sizeof(shop));                 // 始めていない店では営業の値を作らない
    CHECK(!SushiShop_MakeParams(&shop, 0, &p));
    // 範囲の確かめ
    CHECK(!Sushi_ValidParams(NULL));
    q = gSushiDifficulties[SUSHI_DIFFICULTY_NORMAL];
#define BAD(field, value) do { p = q; p.field = value; CHECK(!Sushi_ValidParams(&p)); } while (0)
#define OK(field, value)  do { p = q; p.field = value; CHECK(Sushi_ValidParams(&p)); } while (0)
    BAD(businessFrames, 0);
    BAD(firstArrivalFrames, q.businessFrames);
    OK(firstArrivalFrames, 0);
    BAD(arrivalMinFrames, 0);
    BAD(arrivalMinFrames, q.arrivalMaxFrames + 1);
    OK(arrivalMinFrames, q.arrivalMaxFrames);
    BAD(patienceFrames, 0);
    BAD(orderMin, 0);
    BAD(orderMin, q.orderMax + 1);
    BAD(orderMax, SUSHI_MAX_ORDER + 1);
    OK(orderMax, SUSHI_MAX_ORDER);
    BAD(lastOrderFrames, q.businessFrames);
    OK(lastOrderFrames, 0);
    OK(lastOrderFrames, q.businessFrames - 1);
    BAD(orderKinds, 0);                                  // 注文できる鮨が無い
    BAD(orderKinds, 1);                                  // なしのビット
    BAD(orderKinds, SUSHI_KIND_MASK_ALL | 1);
    BAD(orderKinds, SUSHI_KIND_BIT(SUSHI_KIND_COUNT));   // 範囲外の種類
    OK(orderKinds, SUSHI_KIND_BIT(SUSHI_KIND_IKA));      // 1種類だけでもよい
    OK(orderKinds, SUSHI_KIND_MASK_ALL);
    // Phase 6D: 調理時間の倍率、待ち時間の上限、来店の間隔の上限
    BAD(cookPercent, 0);
    BAD(cookPercent, SUSHI_COOK_PERCENT_MIN - 1);
    OK(cookPercent, SUSHI_COOK_PERCENT_MIN);
    OK(cookPercent, SUSHI_COOK_PERCENT_MAX);
    BAD(cookPercent, SUSHI_COOK_PERCENT_MAX + 1);
    BAD(cookPercent, 255);
    OK(patienceFrames, SUSHI_PATIENCE_FRAMES_MAX);
    BAD(patienceFrames, SUSHI_PATIENCE_FRAMES_MAX + 1);
    BAD(patienceFrames, 0xFFFF);
    p = q; p.arrivalMinFrames = p.arrivalMaxFrames = p.businessFrames; CHECK(Sushi_ValidParams(&p));
    p = q; p.arrivalMaxFrames = p.businessFrames + 1; CHECK(!Sushi_ValidParams(&p));
    p = q; p.arrivalMinFrames = p.arrivalMaxFrames = 0xFFFF; CHECK(!Sushi_ValidParams(&p));
#undef BAD
#undef OK
}

int main(void)
{
    Test_Init();
    Test_Recipes();
    Test_Funds();
    Test_Apply();
    Test_Limits();
    Test_Independence();
    Test_Params();
    printf("%u checks, %u failures\n", sChecks, sFailures);
    return sFailures != 0;
}
