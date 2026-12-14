// Phase 6E の試験: 経営の釣り合いの設定（売値の表、材料の解放の値段、解放の順、来店の間隔の倍率）。
// スコアアタックの売値が Phase 5 のままであること、経営の売値が基本売上・コンボボーナス・スピードボーナスのすべてに
// 同じ表で効くこと、決まった順の解放が途中で失敗しないことを確かめる。6E の値は 2026-12-15 に正式採用され、新しい店の標準。
// run.sh はこの試験を2回作る。標準のビルド（新しい店が 6E）と、比較用の 6D のビルド（-DSUSHI_SHOP_BALANCE_DEFAULT=0）。
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_shop.h"
#include "sushi/sushi_market.h"
#include "sushi_bot.h"
#include "sushi_trace.h"

// 正式採用した新しい店の組み合わせ（Phase 6E、2026-12-15）。比較用のビルドは run.sh が 0 を渡す
#ifndef SUSHI_EXPECT_BALANCE_DEFAULT
#define SUSHI_EXPECT_BALANCE_DEFAULT SUSHI_SHOP_BALANCE_6E
#endif

static u32 sChecks, sFailures;
#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const u8 sBuyable[3] = { SUSHI_KIND_SALMON, SUSHI_KIND_IKA, SUSHI_KIND_MENEGI };

static void NewShop(struct SushiShop *shop, u32 funds)
{
    memset(shop, 0, sizeof(*shop));
    SushiShop_Prepare(shop);
    shop->funds = funds;
}

static void SetBalance(struct SushiShop *shop, u32 sale, u32 unlock, u32 order, u32 arrival)
{
    struct SushiShopBalance b = { .salePrices = sale, .unlockPrices = unlock, .unlockOrder = order, .arrival = arrival };

    CHECK(SushiShop_SetBalance(shop, &b));
}

static bool32 SameBalance(const struct SushiShopBalance *a, const struct SushiShopBalance *b)
{
    return a->salePrices == b->salePrices && a->unlockPrices == b->unlockPrices && a->unlockOrder == b->unlockOrder && a->arrival == b->arrival;
}

// ---- 売値の表 ----
static void Test_SaleTables(void)
{
    static const u16 standard[SUSHI_KIND_COUNT] = { 0, 150, 150, 120, 100, 180 };
    static const u16 candidate[SUSHI_KIND_COUNT] = { 0, 150, 200, 160, 100, 250 };
    u32 kind, table, sum, n, i;

    printf("Test_SaleTables\n");
    for (kind = 0; kind < SUSHI_KIND_COUNT; kind++)
    {
        // STANDARD は Phase 5 公開版の売値（gSushiRecipes）そのもの
        CHECK(Sushi_SalePrice(SUSHI_PRICES_STANDARD, kind) == standard[kind] && gSushiRecipes[kind].price == standard[kind]);
        CHECK(Sushi_SalePrice(SUSHI_PRICES_6E, kind) == candidate[kind]);
        // 範囲外の表は STANDARD として読む（0 や表の外を読まない）
        for (table = SUSHI_PRICE_TABLE_COUNT; table < 300; table += 37)
            CHECK(Sushi_SalePrice(table, kind) == standard[kind]);
        CHECK(Sushi_SalePrice(0xFFFFFFFF, kind) == standard[kind]);
    }
    for (table = 0; table < SUSHI_PRICE_TABLE_COUNT + 2; table++)
    {
        CHECK(Sushi_SalePrice(table, SUSHI_KIND_COUNT) == 0 && Sushi_SalePrice(table, 255) == 0 && Sushi_SalePrice(table, 0xFFFFFFFF) == 0);
        // 初期のレシピ（まぐろ・たまご）の売値はどの表でも変えない
        CHECK(Sushi_SalePrice(table, SUSHI_KIND_MAGURO) == 150 && Sushi_SalePrice(table, SUSHI_KIND_TAMAGO) == 100);
    }
    // 6E の案: 決まった順（いか → サーモン → めねぎ）に足すと、1貫の平均の売値（種類ごとの単純平均）が毎回上がる
    sum = 250;
    n = 2;
    for (i = 0; i < SUSHI_UNLOCK_ORDER_LENGTH; i++)
    {
        u32 price = Sushi_SalePrice(SUSHI_PRICES_6E, gSushiUnlockOrder[i]);

        CHECK(price * n > sum);   // 足す鮨が、今の平均より高い
        sum += price;
        n++;
    }
    // 標準の表では、いか（120）が初期の平均（125）より安い（6C で見つけた、いかを買うと売上が下がる理由）
    CHECK(Sushi_SalePrice(SUSHI_PRICES_STANDARD, SUSHI_KIND_IKA) * 2 < 250);
}

// ---- お金の計算: 営業を流し、提供と会計ごとに、表から期待値を数え直す ----
struct Money { u32 sales, combo, speed; };

// 1回の営業（table の売値）を流す。同時に、各表の売値で数えた基本売上・コンボ・スピードボーナスを expect に積む
static void PlayAndCount(struct SushiGame *g, const struct SushiDifficultyParams *params, u32 seed, u32 bot0, u32 bot1, u32 slip, struct Money expect[SUSHI_PRICE_TABLE_COUNT])
{
    struct SushiBot bot;
    u32 pending[SUSHI_PRICE_TABLE_COUNT][SUSHI_SEATS];
    u8 prevState[SUSHI_SEATS];
    u32 t, s;

    memset(expect, 0, sizeof(struct Money) * SUSHI_PRICE_TABLE_COUNT);
    memset(pending, 0, sizeof(pending));
    SushiLogic_InitWithParams(g, seed, SUSHI_DIFFICULTY_NORMAL, params);
    SushiBot_Init(&bot, bot0, bot1, slip, seed);
    for (s = 0; s < SUSHI_SEATS; s++)
        prevState[s] = g->seat[s].state;
    while (g->phase == SUSHI_PHASE_PLAYING)
    {
        u32 combo0 = g->stats.combo;   // 提供の時点の連続数は、この1つ先（同じフレームの時間切れで0に戻る前）

        SushiLogic_Step(g, SushiBot_NextKeys(&bot, g));
        if (g->events & SUSHI_EV_SERVED)
        {
            u32 seat = g->eventArg2;

            CHECK(seat < SUSHI_SEATS);
            for (t = 0; t < SUSHI_PRICE_TABLE_COUNT && seat < SUSHI_SEATS; t++)
                pending[t][seat] += Sushi_SalePrice(t, g->eventKind) * Sushi_ComboBonusPercent(combo0 + 1) / 100;
        }
        for (s = 0; s < SUSHI_SEATS; s++)
        {
            const struct SushiCustomer *c = &g->seat[s];

            if (c->state == SUSHI_SEAT_COMPLETED && prevState[s] != SUSHI_SEAT_COMPLETED)
            {
                for (t = 0; t < SUSHI_PRICE_TABLE_COUNT; t++)
                {
                    u32 i, price = 0;

                    for (i = 0; i < c->orderCount; i++)
                        price += Sushi_SalePrice(t, c->order[i]);
                    expect[t].sales += price;
                    expect[t].combo += pending[t][s];
                    if (c->speedBonus > 0)
                        expect[t].speed += price * SUSHI_SPEED_BONUS_PERCENT / 100;
                    pending[t][s] = 0;
                }
            }
            // 会計せずに帰った客、次の客: 未確定のコンボボーナスは消える
            if (c->state != SUSHI_SEAT_WAITING && c->state != SUSHI_SEAT_COMPLETED)
                for (t = 0; t < SUSHI_PRICE_TABLE_COUNT; t++)
                    pending[t][s] = 0;
            prevState[s] = c->state;
        }
    }
}

static void Test_Money(void)
{
    static struct SushiGame a, b;
    struct SushiDifficultyParams pa, pb;
    struct Money ea[SUSHI_PRICE_TABLE_COUNT], eb[SUSHI_PRICE_TABLE_COUNT];
    static const u16 bots[4][3] = { { 6, 5, 0 }, { 12, 15, 0 }, { 24, 45, 0 }, { 12, 15, 8 } };
    u32 seed, k, d, withSpeed = 0, withCombo = 0;

    printf("Test_Money\n");
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
        for (k = 0; k < 4; k++)
            for (seed = 1; seed <= 25; seed++)
            {
                pa = *Sushi_DifficultyParams(d);
                pb = pa;
                pb.priceTable = SUSHI_PRICES_6E;
                CHECK(pa.priceTable == SUSHI_PRICES_STANDARD && Sushi_ValidParams(&pb));
                PlayAndCount(&a, &pa, seed, bots[k][0], bots[k][1], bots[k][2], ea);
                PlayAndCount(&b, &pb, seed, bots[k][0], bots[k][1], bots[k][2], eb);
                // 売値は営業の流れを変えない（来店・注文・提供・時間切れ・乱数は同じ）
                CHECK(a.rngState == b.rngState && a.stats.visitors == b.stats.visitors && a.stats.completed == b.stats.completed);
                CHECK(a.stats.timeouts == b.stats.timeouts && a.stats.maxCombo == b.stats.maxCombo && a.stats.sushiServed == b.stats.sushiServed);
                // 基本売上・コンボ・スピードボーナスが、どれもその営業の表の売値で数えた値
                CHECK(a.stats.sales == ea[SUSHI_PRICES_STANDARD].sales && a.stats.comboBonus == ea[SUSHI_PRICES_STANDARD].combo && a.stats.speedBonus == ea[SUSHI_PRICES_STANDARD].speed);
                CHECK(b.stats.sales == eb[SUSHI_PRICES_6E].sales && b.stats.comboBonus == eb[SUSHI_PRICES_6E].combo && b.stats.speedBonus == eb[SUSHI_PRICES_6E].speed);
                // 同じ流れなので、もう一方の表で数えた値は、もう一方の営業の値と同じ
                CHECK(ea[SUSHI_PRICES_6E].sales == b.stats.sales && eb[SUSHI_PRICES_STANDARD].sales == a.stats.sales);
                CHECK(b.stats.sales >= a.stats.sales);   // 6E の案はどの鮨も標準以上
                withSpeed += a.stats.speedBonus > 0;
                withCombo += a.stats.comboBonus > 0;
            }
    // ボーナスが付く営業を含んでいる（試験が空回りしていない）
    CHECK(withSpeed > 20 && withCombo > 20);
}

// スコアアタックの営業は Phase 5 と同じ（売値の表を足しても、同じシードで同じ流れと同じ売上）
static void Test_ScoreAttack(void)
{
    static struct SushiGame g;
    static const u32 phase5Normal[3] = { 0x24762A8E, 0x6CD8263C, 0x1F399F2B };
    static const u32 phase5Easy[3] = { 0xB9DD0D9C, 0x99508300, 0x552412F4 };
    u32 d, style, seed;

    printf("Test_ScoreAttack\n");
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    {
        CHECK(Sushi_DifficultyParams(d)->priceTable == SUSHI_PRICES_STANDARD);
        CHECK(gSushiDifficulties[d].priceTable == SUSHI_PRICES_STANDARD);
    }
    // test_sushi_market.c の Test_FullUnlockSame と同じ記録（Phase 5 公開版の seed 1〜300 の営業をまとめたもの）
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
        for (style = 0; style < 3; style++)
        {
            u32 hash = 2166136261u;

            for (seed = 1; seed <= 300; seed++)
            {
                SushiLogic_InitDifficulty(&g, seed, d);
                hash = SushiTrace_Mix(hash, SushiTrace_Run(&g, seed, style));
            }
            CHECK(hash == (d == SUSHI_DIFFICULTY_NORMAL ? phase5Normal[style] : phase5Easy[style]));
        }
}

// ---- 店の設定 ----
static void Test_Balance(void)
{
    static struct SushiShop shop, copy;
    struct SushiShopBalance b, got;
    u32 field, value;

    printf("Test_Balance（新しい店の設定: %s）\n", SUSHI_SHOP_BALANCE_DEFAULT == SUSHI_SHOP_BALANCE_6D ? "6D（比較用）" : "6E（正式採用）");
    // 6D の組み合わせはどの項目も0。新しい店は SUSHI_SHOP_BALANCE_DEFAULT（標準のビルドは 6E、比較用のビルドは 6D）
    b = gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_6D];
    CHECK(b.salePrices == SUSHI_PRICES_STANDARD && b.unlockPrices == SUSHI_UNLOCK_PRICES_6D && b.unlockOrder == SUSHI_UNLOCK_ORDER_FREE && b.arrival == SUSHI_ARRIVAL_A);
    CHECK(SUSHI_SHOP_BALANCE_DEFAULT < SUSHI_SHOP_BALANCE_COUNT && SUSHI_SHOP_BALANCE_DEFAULT == SUSHI_EXPECT_BALANCE_DEFAULT);
    NewShop(&shop, 0);
    CHECK(SameBalance(&shop.balance, &gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_DEFAULT]));
    SushiShop_GetBalance(&shop, &got);
    CHECK(SameBalance(&got, &gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_DEFAULT]));
    // 店を始めると、前の設定が何であっても新しい店の設定になる
    memset(&copy, 0xFF, sizeof(copy));
    SushiShop_Init(&copy);
    CHECK(SameBalance(&copy.balance, &gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_DEFAULT]));
    // 推奨案
    b = gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_6E];
    CHECK(SushiShop_ValidBalance(&b) && b.salePrices == SUSHI_PRICES_6E && b.unlockPrices == SUSHI_UNLOCK_PRICES_6E && b.unlockOrder == SUSHI_UNLOCK_ORDER_FIXED);
    CHECK(SushiShop_SetBalance(&shop, &b));
    SushiShop_GetBalance(&shop, &got);
    CHECK(SameBalance(&got, &b));
    // 範囲外の項目があれば何も変えない
    for (field = 0; field < 4; field++)
        for (value = 0; value < 256; value++)
        {
            struct SushiShopBalance bad = gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_6E];
            u8 *p = field == 0 ? &bad.salePrices : field == 1 ? &bad.unlockPrices : field == 2 ? &bad.unlockOrder : &bad.arrival;
            u32 count = field == 0 ? SUSHI_PRICE_TABLE_COUNT : field == 1 ? SUSHI_UNLOCK_PRICES_COUNT : field == 2 ? SUSHI_UNLOCK_ORDER_COUNT : SUSHI_ARRIVAL_COUNT;

            *p = value;
            copy = shop;
            CHECK(SushiShop_SetBalance(&shop, &bad) == (value < count));
            if (value >= count)
                CHECK(memcmp(&shop, &copy, sizeof(shop)) == 0);
            shop = copy;
            // 壊れた項目は、その項目だけ新しい店の設定で読む
            shop.balance = bad;
            SushiShop_GetBalance(&shop, &got);
            CHECK(*(field == 0 ? &got.salePrices : field == 1 ? &got.unlockPrices : field == 2 ? &got.unlockOrder : &got.arrival)
                  == (value < count ? value : *(field == 0 ? &gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_DEFAULT].salePrices
                                               : field == 1 ? &gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_DEFAULT].unlockPrices
                                               : field == 2 ? &gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_DEFAULT].unlockOrder
                                               : &gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_DEFAULT].arrival)));
            CHECK(SushiShop_ValidBalance(&got));
            shop = copy;
        }
    CHECK(!SushiShop_ValidBalance(NULL) && !SushiShop_SetBalance(&shop, NULL) && !SushiShop_SetBalance(NULL, &b));
    // 始めていない店は新しい店の設定
    memset(&copy, 0, sizeof(copy));
    CHECK(!SushiShop_SetBalance(&copy, &b));
    SushiShop_GetBalance(&copy, &got);
    CHECK(SameBalance(&got, &gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_DEFAULT]));
    // 店を作り直すと、設定も新しい店のものに戻る
    SushiShop_SetBalance(&shop, &gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_DEFAULT == SUSHI_SHOP_BALANCE_6D ? SUSHI_SHOP_BALANCE_6E : SUSHI_SHOP_BALANCE_6D]);
    SushiShop_Init(&shop);
    CHECK(SameBalance(&shop.balance, &gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_DEFAULT]));
}

// ---- 材料の値段と解放の順 ----
static void Test_UnlockPrices(void)
{
    static struct SushiShop shop;
    u32 kind, t;

    printf("Test_UnlockPrices\n");
    CHECK(gSushiRecipePriceTables[SUSHI_UNLOCK_PRICES_6D][SUSHI_KIND_SALMON] == 2000 && gSushiRecipePriceTables[SUSHI_UNLOCK_PRICES_6D][SUSHI_KIND_IKA] == 3000
       && gSushiRecipePriceTables[SUSHI_UNLOCK_PRICES_6D][SUSHI_KIND_MENEGI] == 4500);
    CHECK(gSushiRecipePriceTables[SUSHI_UNLOCK_PRICES_6E][SUSHI_KIND_IKA] == 6000 && gSushiRecipePriceTables[SUSHI_UNLOCK_PRICES_6E][SUSHI_KIND_SALMON] == 12000
       && gSushiRecipePriceTables[SUSHI_UNLOCK_PRICES_6E][SUSHI_KIND_MENEGI] == 18000);   // 正式採用（比較案 4,000・8,000・12,000 の 1.5 倍）
    for (t = 0; t < SUSHI_UNLOCK_PRICES_COUNT; t++)
    {
        NewShop(&shop, 0);
        SetBalance(&shop, SUSHI_PRICES_STANDARD, t, SUSHI_UNLOCK_ORDER_FREE, SUSHI_ARRIVAL_A);
        for (kind = 0; kind < SUSHI_KIND_COUNT; kind++)
        {
            CHECK(SushiShop_RecipePrice(&shop, kind) == gSushiRecipePriceTables[t][kind]);
            // 初期のレシピは売らない。買える材料は資金の上限で買える
            CHECK((SushiShop_RecipePrice(&shop, kind) == 0) == (kind == SUSHI_KIND_NONE || SushiShop_IsInitialRecipe(kind)));
            CHECK(SushiShop_RecipePrice(&shop, kind) <= SUSHI_SHOP_FUNDS_MAX);
        }
        CHECK(SushiShop_RecipePrice(&shop, SUSHI_KIND_COUNT) == 0 && SushiShop_RecipePrice(&shop, 0xFFFFFFFF) == 0);
    }
    // 売値も設定で決まる
    NewShop(&shop, 0);
    SetBalance(&shop, SUSHI_PRICES_STANDARD, SUSHI_UNLOCK_PRICES_6D, SUSHI_UNLOCK_ORDER_FREE, SUSHI_ARRIVAL_A);
    for (kind = 0; kind < SUSHI_KIND_COUNT; kind++)
        CHECK(SushiShop_SalePrice(&shop, kind) == gSushiRecipes[kind].price);
    SetBalance(&shop, SUSHI_PRICES_6E, SUSHI_UNLOCK_PRICES_6D, SUSHI_UNLOCK_ORDER_FREE, SUSHI_ARRIVAL_A);
    for (kind = 0; kind < SUSHI_KIND_COUNT; kind++)
        CHECK(SushiShop_SalePrice(&shop, kind) == Sushi_SalePrice(SUSHI_PRICES_6E, kind));
}

static void Test_FixedOrder(void)
{
    static const u8 perms[6][3] = { {0,1,2}, {0,2,1}, {1,0,2}, {1,2,0}, {2,0,1}, {2,1,0} };
    static struct SushiShop shop, copy;
    u32 p, i, t, state, funds;

    printf("Test_FixedOrder\n");
    CHECK(gSushiUnlockOrder[0] == SUSHI_KIND_IKA && gSushiUnlockOrder[1] == SUSHI_KIND_SALMON && gSushiUnlockOrder[2] == SUSHI_KIND_MENEGI);
    NewShop(&shop, 0);
    SetBalance(&shop, SUSHI_PRICES_6E, SUSHI_UNLOCK_PRICES_6E, SUSHI_UNLOCK_ORDER_FIXED, SUSHI_ARRIVAL_B);
    CHECK(SushiShop_RequiredRecipe(&shop, SUSHI_KIND_IKA) == SUSHI_KIND_NONE);
    CHECK(SushiShop_RequiredRecipe(&shop, SUSHI_KIND_SALMON) == SUSHI_KIND_IKA);
    CHECK(SushiShop_RequiredRecipe(&shop, SUSHI_KIND_MENEGI) == SUSHI_KIND_SALMON);
    CHECK(SushiShop_RequiredRecipe(&shop, SUSHI_KIND_MAGURO) == SUSHI_KIND_NONE && SushiShop_RequiredRecipe(&shop, SUSHI_KIND_TAMAGO) == SUSHI_KIND_NONE);
    CHECK(SushiShop_RequiredRecipe(&shop, SUSHI_KIND_NONE) == SUSHI_KIND_NONE && SushiShop_RequiredRecipe(&shop, 200) == SUSHI_KIND_NONE);
    // 資金がいくらあっても、前の材料を買うまでは買えない。何も変わらない
    shop.funds = SUSHI_SHOP_FUNDS_MAX;
    copy = shop;
    CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_LOCKED && SushiShop_BuyRecipe(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_LOCKED);
    CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_MENEGI) == SUSHI_SHOP_BUY_LOCKED && SushiShop_BuyRecipe(&shop, SUSHI_KIND_MENEGI) == SUSHI_SHOP_BUY_LOCKED);
    CHECK(memcmp(&shop, &copy, sizeof(shop)) == 0);
    // 資金が足りないときも、まだの材料は「まだ」（資金不足より先）
    shop.funds = 0;
    CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_LOCKED && SushiShop_CheckBuy(&shop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_NO_FUNDS);
    // 順に買える
    shop.funds = 36000;
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_OK && shop.funds == 30000);
    CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_MENEGI) == SUSHI_SHOP_BUY_LOCKED);
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_OK && shop.funds == 18000);
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_MENEGI) == SUSHI_SHOP_BUY_OK && shop.funds == 0);
    CHECK(SushiShop_RecipeMask(&shop) == SUSHI_KIND_MASK_ALL && shop.totalSales == 0);
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_OWNED);
    // どの順で試しても、買えるのは決まった順だけ。資金と解放が食い違わない
    for (p = 0; p < 6; p++)
    {
        NewShop(&shop, 36000);
        SetBalance(&shop, SUSHI_PRICES_6E, SUSHI_UNLOCK_PRICES_6E, SUSHI_UNLOCK_ORDER_FIXED, SUSHI_ARRIVAL_A);
        for (t = 0; t < 3; t++)
            for (i = 0; i < 3; i++)
            {
                u32 kind = sBuyable[perms[p][i]], before = shop.funds, mask = SushiShop_RecipeMask(&shop);
                enum SushiShopBuy r = SushiShop_BuyRecipe(&shop, kind);
                u32 need = SushiShop_RequiredRecipe(&shop, kind);

                if (r == SUSHI_SHOP_BUY_OK)
                    CHECK(before - shop.funds == SushiShop_RecipePrice(&shop, kind) && (need == SUSHI_KIND_NONE || (mask & SUSHI_KIND_BIT(need))));
                else
                    CHECK(before == shop.funds && mask == SushiShop_RecipeMask(&shop));
                if (r == SUSHI_SHOP_BUY_LOCKED)
                    CHECK(need != SUSHI_KIND_NONE && !(mask & SUSHI_KIND_BIT(need)));
            }
        CHECK(SushiShop_RecipeMask(&shop) == SUSHI_KIND_MASK_ALL && shop.funds == 0);
    }
    // 壊れた解放（前が無いのに後ろがある）: 後ろの材料は「もう使える」、前の材料は買える
    NewShop(&shop, 6000);
    SetBalance(&shop, SUSHI_PRICES_6E, SUSHI_UNLOCK_PRICES_6E, SUSHI_UNLOCK_ORDER_FIXED, SUSHI_ARRIVAL_A);
    shop.recipeUnlocked[SUSHI_KIND_MENEGI] = TRUE;
    CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_MENEGI) == SUSHI_SHOP_BUY_OWNED && SushiShop_CheckBuy(&shop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_OK);
    shop.recipeUnlocked[SUSHI_KIND_IKA] = 7;   // 壊れた値は未解放
    CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_LOCKED);
    // 自由な順: 同じ値段でも、どれからでも買える（LOCKED は出ない）
    for (state = 0; state < 8; state++)
        for (funds = 0; funds <= 19000; funds += 500)
        {
            NewShop(&shop, funds);
            SetBalance(&shop, SUSHI_PRICES_6E, SUSHI_UNLOCK_PRICES_6E, SUSHI_UNLOCK_ORDER_FREE, SUSHI_ARRIVAL_A);
            for (i = 0; i < 3; i++)
                if (state & (1 << i))
                    shop.recipeUnlocked[sBuyable[i]] = TRUE;
            for (i = 0; i < 3; i++)
            {
                enum SushiShopBuy r = SushiShop_CheckBuy(&shop, sBuyable[i]);

                CHECK(r != SUSHI_SHOP_BUY_LOCKED);
                CHECK(r == ((state & (1 << i)) ? SUSHI_SHOP_BUY_OWNED : funds >= SushiShop_RecipePrice(&shop, sBuyable[i]) ? SUSHI_SHOP_BUY_OK : SUSHI_SHOP_BUY_NO_FUNDS));
                CHECK(SushiShop_RequiredRecipe(&shop, sBuyable[i]) == SUSHI_KIND_NONE);
            }
        }
}

// 材料を買う画面: 「まだ」の材料で A を押しても確認を開かない
static void Test_MarketLocked(void)
{
    static struct SushiShop shop, copy;
    struct SushiMarketMenu menu;
    u32 i, row;

    printf("Test_MarketLocked\n");
    NewShop(&shop, 50000);
    SetBalance(&shop, SUSHI_PRICES_6E, SUSHI_UNLOCK_PRICES_6E, SUSHI_UNLOCK_ORDER_FIXED, SUSHI_ARRIVAL_B);
    for (row = 0; row < SUSHI_MARKET_ROWS; row++)
    {
        SushiMarketMenu_Init(&menu, row);
        for (i = 0; i < SUSHI_DIFFICULTY_LOCK_FRAMES + 2; i++)
            SushiMarketMenu_Step(&menu, 0, &shop);
        copy = shop;
        if (SushiShop_CheckBuy(&shop, gSushiMarketKinds[row]) == SUSHI_SHOP_BUY_LOCKED)
        {
            CHECK(SushiMarketMenu_Check(&menu, &shop) == SUSHI_SHOP_BUY_LOCKED);
            CHECK(SushiMarketMenu_Step(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_DENIED && !menu.confirm);
        }
        else if (SushiShop_CheckBuy(&shop, gSushiMarketKinds[row]) == SUSHI_SHOP_BUY_OK)
        {
            CHECK(SushiMarketMenu_Step(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_CONFIRM && menu.confirm);
        }
        CHECK(memcmp(&shop, &copy, sizeof(shop)) == 0);   // 操作は店を変えない
    }
    // 新しい店では、サーモンとめねぎが「まだ」、いかだけ買える
    CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_LOCKED && SushiShop_CheckBuy(&shop, SUSHI_KIND_MENEGI) == SUSHI_SHOP_BUY_LOCKED);
    CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_OK);
}

// ---- 来店の間隔の倍率と、営業の値の合成 ----
static void Test_ArrivalAndParams(void)
{
    static const u8 expect[SUSHI_ARRIVAL_COUNT][5] = { { 0, 100, 95, 90, 85 }, { 0, 100, 97, 94, 90 }, { 0, 100, 100, 100, 100 } };
    static struct SushiShop shop;
    struct SushiDifficultyParams p;
    u32 a, s, state, d, i, sale;

    printf("Test_ArrivalAndParams\n");
    for (a = 0; a < SUSHI_ARRIVAL_COUNT; a++)
        for (s = 1; s <= SUSHI_SHOP_STAGE_MAX; s++)
            CHECK(gSushiShopArrivalTables[a][s] == expect[a][s]);
    for (sale = 0; sale < SUSHI_PRICE_TABLE_COUNT; sale++)
        for (a = 0; a < SUSHI_ARRIVAL_COUNT; a++)
            for (state = 0; state < 8; state++)
                for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
                {
                    const struct SushiDifficultyParams *t = Sushi_DifficultyParams(d);
                    u32 stage, pct;

                    NewShop(&shop, 0);
                    SetBalance(&shop, sale, SUSHI_UNLOCK_PRICES_6E, SUSHI_UNLOCK_ORDER_FREE, a);
                    for (i = 0; i < 3; i++)
                        if (state & (1 << i))
                            SushiShop_UnlockRecipe(&shop, sBuyable[i]);
                    stage = SushiShop_Stage(&shop);
                    pct = expect[a][stage];
                    CHECK(SushiShop_StageArrivalPercent(&shop) == pct);
                    CHECK(SushiShop_MakeParams(&shop, d, &p));
                    CHECK(p.arrivalMinFrames == (t->arrivalMinFrames * pct + 50) / 100 && p.arrivalMaxFrames == (t->arrivalMaxFrames * pct + 50) / 100);
                    CHECK(p.priceTable == sale && p.cookPercent == 200 && p.patienceFrames == t->patienceFrames);
                    CHECK(p.businessFrames == t->businessFrames && p.firstArrivalFrames == t->firstArrivalFrames && p.lastOrderFrames == t->lastOrderFrames);
                    CHECK(p.orderMin == t->orderMin && p.orderMax == t->orderMax && p.orderKinds == SushiShop_RecipeMask(&shop));
                    CHECK(Sushi_ValidParams(&p));
                }
    CHECK(SushiShop_StageArrivalPercent(NULL) == 0);
    // 壊れた来店の設定は新しい店の設定（標準のビルドは B、比較用のビルドは A）で読む
    NewShop(&shop, 0);
    SushiShop_UnlockRecipe(&shop, SUSHI_KIND_IKA);
    shop.balance.arrival = 200;
    CHECK(SushiShop_StageArrivalPercent(&shop) == (SUSHI_SHOP_BALANCE_DEFAULT == SUSHI_SHOP_BALANCE_6D ? 95 : 97));
    // 壊れた売値の設定は新しい店の設定（標準のビルドは 6E、比較用のビルドは STANDARD）
    shop.balance.salePrices = 99;
    CHECK(SushiShop_MakeParams(&shop, SUSHI_DIFFICULTY_NORMAL, &p) && p.priceTable == gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_DEFAULT].salePrices);
    // 営業の値の確かめ: 範囲外の売値の表は断る
    p = *Sushi_DifficultyParams(SUSHI_DIFFICULTY_NORMAL);
    for (i = 0; i < 256; i++)
    {
        p.priceTable = i;
        CHECK(Sushi_ValidParams(&p) == (i < SUSHI_PRICE_TABLE_COUNT));
    }
}

// 新しい店の設定で、6D の組み合わせなら 6D と同じ値（来店は A、売値は STANDARD、自由な順）、6E（正式採用）なら採用の値
static void Test_Standard6D(void)
{
    static struct SushiShop shop;
    struct SushiDifficultyParams p;
    u32 state, d, i;

    printf("Test_Standard6D\n");
    if (SUSHI_SHOP_BALANCE_DEFAULT != SUSHI_SHOP_BALANCE_6D)
    {
        // 標準のビルド: 新しい店は、売値 6E・値段 6,000/12,000/18,000・決まった順・来店 B
        NewShop(&shop, 50000);
        CHECK(SushiShop_SalePrice(&shop, SUSHI_KIND_IKA) == 160 && SushiShop_SalePrice(&shop, SUSHI_KIND_SALMON) == 200 && SushiShop_SalePrice(&shop, SUSHI_KIND_MENEGI) == 250);
        CHECK(SushiShop_SalePrice(&shop, SUSHI_KIND_TAMAGO) == 100 && SushiShop_SalePrice(&shop, SUSHI_KIND_MAGURO) == 150);
        CHECK(SushiShop_RecipePrice(&shop, SUSHI_KIND_IKA) == 6000 && SushiShop_RecipePrice(&shop, SUSHI_KIND_SALMON) == 12000 && SushiShop_RecipePrice(&shop, SUSHI_KIND_MENEGI) == 18000);
        CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_LOCKED && SushiShop_CheckBuy(&shop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_OK);
        CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_OK && SushiShop_StageArrivalPercent(&shop) == 97);
        CHECK(SushiShop_MakeParams(&shop, SUSHI_DIFFICULTY_NORMAL, &p) && p.priceTable == SUSHI_PRICES_6E);
        // スコアアタックの営業の値は難易度の表のまま（売値は Phase 5）
        for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
            CHECK(Sushi_DifficultyParams(d)->priceTable == SUSHI_PRICES_STANDARD);
        return;
    }
    for (state = 0; state < 8; state++)
        for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
        {
            NewShop(&shop, 0);
            for (i = 0; i < 3; i++)
                if (state & (1 << i))
                    SushiShop_UnlockRecipe(&shop, sBuyable[i]);
            CHECK(SushiShop_MakeParams(&shop, d, &p));
            CHECK(p.priceTable == SUSHI_PRICES_STANDARD);
            CHECK(p.arrivalMinFrames == Sushi_ScalePercent(Sushi_DifficultyParams(d)->arrivalMinFrames, gSushiShopArrivalTables[SUSHI_ARRIVAL_A][SushiShop_Stage(&shop)]));
            CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_MENEGI) != SUSHI_SHOP_BUY_LOCKED);
        }
    NewShop(&shop, 9500);
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_MENEGI) == SUSHI_SHOP_BUY_OK && SushiShop_BuyRecipe(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_OK);
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_OK && shop.funds == 0);
}

int main(void)
{
    Test_SaleTables();
    Test_Money();
    Test_ScoreAttack();
    Test_Balance();
    Test_UnlockPrices();
    Test_FixedOrder();
    Test_MarketLocked();
    Test_ArrivalAndParams();
    Test_Standard6D();
    printf("%u checks, %u failures\n", sChecks, sFailures);
    return sFailures != 0;
}
