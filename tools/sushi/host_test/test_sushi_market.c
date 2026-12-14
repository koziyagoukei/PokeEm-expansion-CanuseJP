// Phase 6C の試験: 材料の購入とレシピの解放、材料を買う画面の操作、解放した鮨だけの注文と調理。
// 経営のデータは RAM だけに置く試作で、セーブデータには触れない。
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_shop.h"
#include "sushi/sushi_market.h"
#include "sushi_trace.h"

static u32 sChecks, sFailures;
#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

#define BIT(kind) SUSHI_KIND_BIT(SUSHI_KIND_##kind)
#define INITIAL_MASK (BIT(MAGURO) | BIT(TAMAGO))

// 買える3種類（値段の順）
static const u8 sBuyable[3] = { SUSHI_KIND_SALMON, SUSHI_KIND_IKA, SUSHI_KIND_MENEGI };

// 8通りの解放状態の i 番目（ビット0: サーモン、1: いか、2: めねぎ）の集合
static u32 StateMask(u32 state)
{
    u32 i, mask = INITIAL_MASK;

    for (i = 0; i < 3; i++)
        if (state & (1 << i))
            mask |= SUSHI_KIND_BIT(sBuyable[i]);
    return mask;
}

static bool32 SameShop(const struct SushiShop *a, const struct SushiShop *b)
{
    return memcmp(a, b, sizeof(*a)) == 0;
}

static void NewShop(struct SushiShop *shop, u32 funds)
{
    memset(shop, 0, sizeof(*shop));
    SushiShop_Prepare(shop);
    shop->funds = funds;
}

// ---- 値段の表 ----
static void Test_Prices(void)
{
    static struct SushiShop shop;
    u32 kind, sold = 0;

    printf("Test_Prices\n");
    NewShop(&shop, 0);   // 標準（6D）の設定の店
    CHECK(SushiShop_RecipePrice(&shop, SUSHI_KIND_SALMON) == 2000);
    CHECK(SushiShop_RecipePrice(&shop, SUSHI_KIND_IKA) == 3000);
    CHECK(SushiShop_RecipePrice(&shop, SUSHI_KIND_MENEGI) == 4500);
    // 初期のレシピと範囲外は売っていない
    CHECK(SushiShop_RecipePrice(&shop, SUSHI_KIND_NONE) == 0 && SushiShop_RecipePrice(&shop, SUSHI_KIND_MAGURO) == 0 && SushiShop_RecipePrice(&shop, SUSHI_KIND_TAMAGO) == 0);
    CHECK(SushiShop_RecipePrice(&shop, SUSHI_KIND_COUNT) == 0 && SushiShop_RecipePrice(&shop, 255) == 0 && SushiShop_RecipePrice(&shop, 0xFFFFFFFF) == 0);
    for (kind = 0; kind < SUSHI_KIND_COUNT; kind++)
    {
        // 値段の表と初期のレシピは重ならず、合わせると5種類すべて
        CHECK(!(SushiShop_RecipePrice(&shop, kind) != 0 && SushiShop_IsInitialRecipe(kind)));
        if (SushiShop_RecipePrice(&shop, kind) != 0 || SushiShop_IsInitialRecipe(kind))
            sold |= SUSHI_KIND_BIT(kind);
        // 値段は資金の上限で買える
        CHECK(SushiShop_RecipePrice(&shop, kind) <= SUSHI_SHOP_FUNDS_MAX);
    }
    CHECK(sold == SUSHI_KIND_MASK_ALL);
    // 鮨の売値は Phase 5 のまま（値段の表とは別）
    CHECK(gSushiRecipes[SUSHI_KIND_MAGURO].price == 150 && gSushiRecipes[SUSHI_KIND_SALMON].price == 150);
    CHECK(gSushiRecipes[SUSHI_KIND_IKA].price == 120 && gSushiRecipes[SUSHI_KIND_TAMAGO].price == 100 && gSushiRecipes[SUSHI_KIND_MENEGI].price == 180);
    // 初期のレシピは、壊れた集合の代わりに使う集合と同じ
    CHECK(SUSHI_KIND_MASK_FALLBACK == INITIAL_MASK);
}

// ---- 購入 ----
static void Test_Buy(void)
{
    static struct SushiShop shop, copy;
    u32 i, kind;

    printf("Test_Buy\n");
    // 新しい店: まぐろとたまごだけ。資金0円ではどれも買えない
    NewShop(&shop, 0);
    CHECK(SushiShop_RecipeMask(&shop) == INITIAL_MASK);
    for (kind = 0; kind < SUSHI_KIND_COUNT; kind++)
        CHECK(SushiShop_IsRecipeUnlocked(&shop, kind) == ((INITIAL_MASK >> kind) & 1));
    CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_NO_FUNDS);
    CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_MAGURO) == SUSHI_SHOP_BUY_OWNED);
    CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_TAMAGO) == SUSHI_SHOP_BUY_OWNED);

    // ふつうに買う: 資金が値段だけ減り、解放され、累計売上・日数・前回の成績は変わらない
    NewShop(&shop, 5000);
    shop.totalSales = 12345;
    shop.daysCompleted = 3;
    copy = shop;
    CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_OK);
    CHECK(SameShop(&shop, &copy));   // 確かめるだけでは何も変わらない
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_OK);
    CHECK(shop.funds == 3000 && SushiShop_IsRecipeUnlocked(&shop, SUSHI_KIND_SALMON));
    CHECK(SushiShop_RecipeMask(&shop) == (INITIAL_MASK | BIT(SALMON)));
    CHECK(shop.totalSales == 12345 && shop.daysCompleted == 3 && shop.openTicket == 0);
    copy.funds = 3000;
    copy.recipeUnlocked[SUSHI_KIND_SALMON] = TRUE;
    CHECK(SameShop(&shop, &copy));   // ほかは1バイトも変わらない

    // 買い直しはできない（資金も解放も変わらない）
    copy = shop;
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_OWNED && SameShop(&shop, &copy));
    // 二重に実行しても、2回目は断られて1回分しか払わない
    NewShop(&shop, 10000);
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_MENEGI) == SUSHI_SHOP_BUY_OK);
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_MENEGI) == SUSHI_SHOP_BUY_OWNED);
    CHECK(shop.funds == 5500);
    // 初期のレシピは買えない
    copy = shop;
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_MAGURO) == SUSHI_SHOP_BUY_OWNED && SameShop(&shop, &copy));
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_TAMAGO) == SUSHI_SHOP_BUY_OWNED && SameShop(&shop, &copy));

    // 資金が足りない: 1円足りなくても何も変わらない
    NewShop(&shop, 2999);
    copy = shop;
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_NO_FUNDS && SameShop(&shop, &copy));
    CHECK(!SushiShop_IsRecipeUnlocked(&shop, SUSHI_KIND_IKA));
    // ちょうどの資金なら買えて、0円になる
    NewShop(&shop, 3000);
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_OK && shop.funds == 0);
    CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_NO_FUNDS);

    // 範囲外の番号: どれも何も変えない
    {
        static const u32 bad[] = { SUSHI_KIND_NONE, SUSHI_KIND_COUNT, SUSHI_KIND_COUNT + 1, 255, 256, 0x7FFFFFFF, 0xFFFFFFFF };

        NewShop(&shop, SUSHI_SHOP_FUNDS_MAX);
        copy = shop;
        for (i = 0; i < ARRAY_COUNT(bad); i++)
        {
            CHECK(SushiShop_CheckBuy(&shop, bad[i]) == SUSHI_SHOP_BUY_INVALID);
            CHECK(SushiShop_BuyRecipe(&shop, bad[i]) == SUSHI_SHOP_BUY_INVALID);
            CHECK(!SushiShop_UnlockRecipe(&shop, bad[i]));
            CHECK(!SushiShop_IsRecipeUnlocked(&shop, bad[i]));
            CHECK(SameShop(&shop, &copy));
        }
    }
    // 始めていない店では買えない（初期化もしない）
    memset(&shop, 0, sizeof(shop));
    shop.funds = 9999;
    copy = shop;
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_INVALID && SameShop(&shop, &copy));
    CHECK(SushiShop_RecipeMask(&shop) == 0);
    // 版の違う店も同じ
    NewShop(&shop, 9999);
    shop.version++;
    copy = shop;
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_INVALID && SameShop(&shop, &copy));

    // 資金の上限から買う
    NewShop(&shop, SUSHI_SHOP_FUNDS_MAX);
    for (i = 0; i < 3; i++)
        CHECK(SushiShop_BuyRecipe(&shop, sBuyable[i]) == SUSHI_SHOP_BUY_OK);
    CHECK(shop.funds == SUSHI_SHOP_FUNDS_MAX - 9500 && SushiShop_RecipeMask(&shop) == SUSHI_KIND_MASK_ALL);
    // 全部買ったあとは、どれも買えない
    for (kind = 0; kind < SUSHI_KIND_COUNT + 2; kind++)
        CHECK(SushiShop_CheckBuy(&shop, kind) != SUSHI_SHOP_BUY_OK);
    // 上限で止まっている資金に売上を足しても、買ったあとに回り込まない
    CHECK(SushiShop_AddFunds(&shop, SUSHI_SHOP_FUNDS_MAX) == 9500 && shop.funds == SUSHI_SHOP_FUNDS_MAX);
}

// 壊れた解放の値。初期のレシピは失わず、買ったレシピは TRUE（1）だけを解放とみなす
static void Test_CorruptUnlocks(void)
{
    static struct SushiShop shop;
    u32 kind;

    printf("Test_CorruptUnlocks\n");
    NewShop(&shop, 0);
    // 初期のレシピの値が0（壊れた）でも、使える
    shop.recipeUnlocked[SUSHI_KIND_MAGURO] = 0;
    shop.recipeUnlocked[SUSHI_KIND_TAMAGO] = 0;
    CHECK(SushiShop_RecipeMask(&shop) == INITIAL_MASK);
    // 1 でも 0 でもない値は、壊れたものとして未解放（全部が解放にはならない）
    for (kind = 0; kind < SUSHI_KIND_COUNT; kind++)
        shop.recipeUnlocked[kind] = 0xA5;
    CHECK(SushiShop_RecipeMask(&shop) == INITIAL_MASK);
    CHECK(SushiShop_CheckBuy(&shop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_NO_FUNDS);
    // 買えば TRUE に直る
    shop.funds = 3000;
    CHECK(SushiShop_BuyRecipe(&shop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_OK && shop.recipeUnlocked[SUSHI_KIND_IKA] == TRUE && shop.funds == 0);
    CHECK(SushiShop_RecipeMask(&shop) == (INITIAL_MASK | BIT(IKA)));
    // 営業の値も同じ集合になる
    {
        struct SushiDifficultyParams p;

        CHECK(SushiShop_MakeParams(&shop, SUSHI_DIFFICULTY_NORMAL, &p) && p.orderKinds == (INITIAL_MASK | BIT(IKA)));
    }
}

// 買う順はどれでもよい。6通りの順で、資金と解放がいつも合っている
static void Test_BuyOrder(void)
{
    static const u8 perms[6][3] = { {0,1,2}, {0,2,1}, {1,0,2}, {1,2,0}, {2,0,1}, {2,1,0} };
    static struct SushiShop shop;
    u32 p, i, spent;

    printf("Test_BuyOrder\n");
    for (p = 0; p < 6; p++)
    {
        NewShop(&shop, 9500);
        spent = 0;
        for (i = 0; i < 3; i++)
        {
            u32 kind = sBuyable[perms[p][i]];
            u32 before = SushiShop_RecipeMask(&shop);

            CHECK(SushiShop_BuyRecipe(&shop, kind) == SUSHI_SHOP_BUY_OK);
            spent += SushiShop_RecipePrice(&shop, kind);
            CHECK(shop.funds == 9500 - spent);
            CHECK(SushiShop_RecipeMask(&shop) == (before | SUSHI_KIND_BIT(kind)));
        }
        CHECK(shop.funds == 0 && SushiShop_RecipeMask(&shop) == SUSHI_KIND_MASK_ALL && shop.totalSales == 0);
    }
    // 資金と解放の対応: どの資金・どの状態から買っても、払った額と解放した数が合う
    for (p = 0; p < 8; p++)
    {
        u32 funds;

        for (funds = 0; funds <= 10000; funds += 250)
        {
            NewShop(&shop, funds);
            for (i = 0; i < 3; i++)
                if (p & (1 << i))
                    shop.recipeUnlocked[sBuyable[i]] = TRUE;
            for (i = 0; i < 3; i++)
            {
                u32 kind = sBuyable[i], before = shop.funds, mask = SushiShop_RecipeMask(&shop);
                enum SushiShopBuy r = SushiShop_BuyRecipe(&shop, kind);

                if (r == SUSHI_SHOP_BUY_OK)
                    CHECK(before - shop.funds == SushiShop_RecipePrice(&shop, kind) && SushiShop_RecipeMask(&shop) == (mask | SUSHI_KIND_BIT(kind)) && !(mask & SUSHI_KIND_BIT(kind)));
                else
                    CHECK(before == shop.funds && SushiShop_RecipeMask(&shop) == mask);
                CHECK(r == ((mask & SUSHI_KIND_BIT(kind)) ? SUSHI_SHOP_BUY_OWNED : before >= SushiShop_RecipePrice(&shop, kind) ? SUSHI_SHOP_BUY_OK : SUSHI_SHOP_BUY_NO_FUNDS));
            }
        }
    }
}

// ---- 材料を買う画面の操作 ----
static void Settle(struct SushiMarketMenu *menu, const struct SushiShop *shop)
{
    u32 i;

    for (i = 0; i < SUSHI_DIFFICULTY_LOCK_FRAMES + 2; i++)
        CHECK(SushiMarketMenu_Step(menu, 0, shop) == SUSHI_MARKET_ACTION_NONE);
}

static enum SushiMarketAction Tap(struct SushiMarketMenu *menu, u16 key, const struct SushiShop *shop)
{
    enum SushiMarketAction action = SushiMarketMenu_Step(menu, key, shop);

    SushiMarketMenu_Step(menu, 0, shop);
    return action;
}

static void Test_MarketMenu(void)
{
    static struct SushiShop shop;
    struct SushiMarketMenu menu;
    u32 i, confirms, buys;

    printf("Test_MarketMenu\n");
    NewShop(&shop, 2000);
    // 行の並びは営業画面の食材の列と同じ
    for (i = 0; i < SUSHI_MARKET_ROWS; i++)
        CHECK(gSushiMarketKinds[i] == Sushi_KindFromNeta(i + 1));
    // 前の画面から押しっぱなしの A は効かない。受け付けるまでは A・B を受け付けない
    SushiMarketMenu_Init(&menu, 1);
    CHECK(menu.cursor == 1 && SushiMarketMenu_Kind(&menu) == SUSHI_KIND_SALMON && !menu.confirm);
    // 前の画面から押しっぱなしの下は、カーソルを動かさない
    CHECK(SushiMarketMenu_Step(&menu, SUSHI_KEY_DOWN, &shop) == SUSHI_MARKET_ACTION_NONE && menu.cursor == 1);
    SushiMarketMenu_Step(&menu, 0, &shop);
    // 画面を出してすぐに新しく押した A も効かない（待ちの間）
    CHECK(SushiMarketMenu_Step(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_NONE && !menu.confirm);
    SushiMarketMenu_Init(&menu, 1);
    for (i = 0; i < 50; i++)
        CHECK(SushiMarketMenu_Step(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_NONE);
    Settle(&menu, &shop);
    // 上下で回り込む
    CHECK(Tap(&menu, SUSHI_KEY_UP, &shop) == SUSHI_MARKET_ACTION_CURSOR && menu.cursor == 0);
    CHECK(Tap(&menu, SUSHI_KEY_UP, &shop) == SUSHI_MARKET_ACTION_CURSOR && menu.cursor == 4);
    CHECK(Tap(&menu, SUSHI_KEY_DOWN, &shop) == SUSHI_MARKET_ACTION_CURSOR && menu.cursor == 0);
    // 一覧では左右は何もしない
    CHECK(Tap(&menu, SUSHI_KEY_LEFT, &shop) == SUSHI_MARKET_ACTION_NONE && menu.cursor == 0);
    // もう使える材料（まぐろ）と、資金の足りない材料（めねぎ）では、確認を開かない
    CHECK(Tap(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_DENIED && !menu.confirm);
    Tap(&menu, SUSHI_KEY_UP, &shop);
    CHECK(SushiMarketMenu_Kind(&menu) == SUSHI_KIND_MENEGI);
    CHECK(Tap(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_DENIED && !menu.confirm);
    // 買える材料（サーモン）で確認を開く。最初は「はい」
    Tap(&menu, SUSHI_KEY_DOWN, &shop);
    Tap(&menu, SUSHI_KEY_DOWN, &shop);
    CHECK(SushiMarketMenu_Kind(&menu) == SUSHI_KIND_SALMON);
    CHECK(Tap(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_CONFIRM && menu.confirm && menu.confirmCursor == SUSHI_MARKET_YES);
    // 確認を開いてすぐの A は効かない（一覧の A の連打で買ってしまわない）
    CHECK(Tap(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_NONE && menu.confirm);
    Settle(&menu, &shop);
    // 確認の間、上下で行は動かず、「はい」「いいえ」が動く
    CHECK(Tap(&menu, SUSHI_KEY_RIGHT, &shop) == SUSHI_MARKET_ACTION_CONFIRM_CURSOR && menu.confirmCursor == SUSHI_MARKET_NO && menu.cursor == 1);
    CHECK(Tap(&menu, SUSHI_KEY_DOWN, &shop) == SUSHI_MARKET_ACTION_CONFIRM_CURSOR && menu.confirmCursor == SUSHI_MARKET_YES && menu.cursor == 1);
    CHECK(Tap(&menu, SUSHI_KEY_UP, &shop) == SUSHI_MARKET_ACTION_CONFIRM_CURSOR && menu.confirmCursor == SUSHI_MARKET_NO);
    // 「いいえ」で決めると何も買わずに閉じる
    CHECK(Tap(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_CANCEL && !menu.confirm);
    CHECK(shop.funds == 2000);
    Settle(&menu, &shop);
    // B でも閉じる
    CHECK(Tap(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_CONFIRM);
    Settle(&menu, &shop);
    CHECK(Tap(&menu, SUSHI_KEY_B, &shop) == SUSHI_MARKET_ACTION_CANCEL && !menu.confirm && !menu.decided);
    Settle(&menu, &shop);
    // 「はい」で決める: BUY を1回だけ返し、閉じる
    CHECK(Tap(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_CONFIRM);
    Settle(&menu, &shop);
    CHECK(Tap(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_BUY && !menu.confirm);
    CHECK(SushiShop_BuyRecipe(&shop, SushiMarketMenu_Kind(&menu)) == SUSHI_SHOP_BUY_OK && shop.funds == 0);
    // 閉じてすぐの A・B は効かない
    CHECK(Tap(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_NONE);
    CHECK(Tap(&menu, SUSHI_KEY_B, &shop) == SUSHI_MARKET_ACTION_NONE && !menu.decided);
    Settle(&menu, &shop);
    // 買った材料はもう買えない
    CHECK(Tap(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_DENIED);
    // B で経営画面へ。そのあとは何も返さない
    CHECK(Tap(&menu, SUSHI_KEY_B, &shop) == SUSHI_MARKET_ACTION_LEAVE && menu.decided);
    for (i = 0; i < 30; i++)
        CHECK(Tap(&menu, i & 1 ? SUSHI_KEY_A : SUSHI_KEY_B, &shop) == SUSHI_MARKET_ACTION_NONE);
    // 範囲外のカーソルは0に
    SushiMarketMenu_Init(&menu, 99);
    CHECK(menu.cursor == 0);
    menu.cursor = 77;
    CHECK(SushiMarketMenu_Kind(&menu) == SUSHI_KIND_NONE);

    // A の連打（1フレームおき）: 確認は1回だけ開き、連打が続く間は買わない
    NewShop(&shop, 9500);
    SushiMarketMenu_Init(&menu, 1);
    Settle(&menu, &shop);
    confirms = buys = 0;
    for (i = 0; i < 600; i++)
    {
        enum SushiMarketAction a = SushiMarketMenu_Step(&menu, (i & 1) ? 0 : SUSHI_KEY_A, &shop);

        confirms += a == SUSHI_MARKET_ACTION_CONFIRM;
        buys += a == SUSHI_MARKET_ACTION_BUY;
    }
    CHECK(confirms == 1 && buys == 0 && menu.confirm);
    // 連打をやめて待ってから A を押すと、1回だけ買う。続けて連打しても2回目は無い（もう使えるので確認も開かない）
    Settle(&menu, &shop);
    CHECK(Tap(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_BUY);
    CHECK(SushiShop_BuyRecipe(&shop, SushiMarketMenu_Kind(&menu)) == SUSHI_SHOP_BUY_OK);
    for (i = 0; i < 600; i++)
    {
        enum SushiMarketAction a = SushiMarketMenu_Step(&menu, (i & 1) ? 0 : SUSHI_KEY_A, &shop);

        CHECK(a == SUSHI_MARKET_ACTION_NONE || a == SUSHI_MARKET_ACTION_DENIED);
    }
    CHECK(shop.funds == 7500 && SushiShop_RecipeMask(&shop) == (INITIAL_MASK | BIT(SALMON)));
    // 押しっぱなしの A は1回にしか数えない
    NewShop(&shop, 9500);
    SushiMarketMenu_Init(&menu, 2);
    Settle(&menu, &shop);
    confirms = buys = 0;
    for (i = 0; i < 300; i++)
    {
        enum SushiMarketAction a = SushiMarketMenu_Step(&menu, SUSHI_KEY_A, &shop);

        confirms += a == SUSHI_MARKET_ACTION_CONFIRM;
        buys += a == SUSHI_MARKET_ACTION_BUY;
    }
    CHECK(confirms == 1 && buys == 0);
}

// ---- 注文と調理 ----
static void Test_KindHelpers(void)
{
    u32 mask, i;

    printf("Test_KindHelpers\n");
    CHECK(SUSHI_KIND_MASK_ALL == 0x3E);
    CHECK(Sushi_KindCount(SUSHI_KIND_MASK_ALL) == 5 && Sushi_KindCount(0) == 0 && Sushi_KindCount(1) == 0 && Sushi_KindCount(0xFFFFFFFF) == 5);
    for (i = 0; i < 5; i++)
        CHECK(Sushi_NthKind(SUSHI_KIND_MASK_ALL, i) == i + 1);   // 全部なら Phase 5 の RandomRange(1, 5) と同じ
    CHECK(Sushi_NthKind(SUSHI_KIND_MASK_ALL, 5) == SUSHI_KIND_NONE && Sushi_NthKind(0, 0) == SUSHI_KIND_NONE);
    CHECK(Sushi_NthKind(INITIAL_MASK, 0) == SUSHI_KIND_MAGURO && Sushi_NthKind(INITIAL_MASK, 1) == SUSHI_KIND_TAMAGO);
    // 壊れた集合: 範囲外のビットは捨て、空なら初期のレシピ。全部にはしない
    CHECK(Sushi_OrderKinds(0) == INITIAL_MASK && Sushi_OrderKinds(1) == INITIAL_MASK && Sushi_OrderKinds(0xFFFFFFC1) == INITIAL_MASK);
    CHECK(Sushi_OrderKinds(0xFFFFFFFF) == SUSHI_KIND_MASK_ALL && Sushi_OrderKinds(BIT(IKA) | 0x80) == BIT(IKA));
    for (mask = 0; mask < 256; mask++)
    {
        u32 m = Sushi_OrderKinds(mask);

        CHECK(m != 0 && (m & ~SUSHI_KIND_MASK_ALL) == 0);
        CHECK((mask & SUSHI_KIND_MASK_ALL) ? m == (mask & SUSHI_KIND_MASK_ALL) : m == INITIAL_MASK);
    }
}

// 1日の営業を自動で進め、注文・調理枠・皿・持っている鮨に、使えない鮨が1つも出ないことを毎フレーム確かめる
struct DayCount
{
    u32 ordered[SUSHI_KIND_COUNT];
    u32 sales;
    u32 frames;
};

static void RunMaskedDay(struct SushiGame *g, u32 seed, u32 difficulty, u32 mask, u32 style, struct DayCount *count)
{
    struct SushiDifficultyParams params = *Sushi_DifficultyParams(difficulty);
    struct SushiBot bot;
    u32 i, j, lastVisit = 0, usable = Sushi_OrderKinds(mask);
    bool32 ok = TRUE;

    params.orderKinds = mask;
    SushiLogic_InitWithParams(g, seed, difficulty, &params);
    SushiBot_Init(&bot, style == 0 ? 4 : 12, style == 0 ? 0 : 15, style == 2 ? 20 : 0, seed);
    memset(count, 0, sizeof(*count));
    while (g->phase == SUSHI_PHASE_PLAYING && count->frames < 100000)
    {
        SushiLogic_Step(g, SushiBot_NextKeys(&bot, g));
        count->frames++;
        for (i = 0; i < SUSHI_SEATS; i++)
        {
            const struct SushiCustomer *c = &g->seat[i];

            if (c->state == SUSHI_SEAT_EMPTY)
                continue;
            for (j = 0; j < c->orderCount; j++)
                ok &= (usable >> c->order[j]) & 1;
            // 新しく注文した客の数を数える
            if (c->state == SUSHI_SEAT_WAITING && c->visitId > lastVisit)
            {
                lastVisit = c->visitId;
                for (j = 0; j < c->orderCount; j++)
                    count->ordered[c->order[j]]++;
            }
        }
        for (i = 0; i < SUSHI_COOK_SLOTS; i++)
            if (g->cook[i].state == SUSHI_COOK_COOKING || g->cook[i].state == SUSHI_COOK_DONE)
                ok &= (usable >> g->cook[i].kind) & 1;
        for (i = 0; i < SUSHI_PLATES; i++)
            if (g->plate[i] != SUSHI_KIND_NONE)
                ok &= (usable >> g->plate[i]) & 1;
        // 食材のカーソルは使えない食材に止まらない
        ok &= SushiLogic_IngredientAvailable(g, g->ingredientCursor);
    }
    CHECK(ok);
    CHECK(g->phase == SUSHI_PHASE_CLOSED);
    count->sales = SushiLogic_TotalSales(&g->stats);
}

static void Test_Orders(void)
{
    static struct SushiGame g;
    struct DayCount count;
    u32 state, difficulty, seed, kind, total[SUSHI_KIND_COUNT];

    printf("Test_Orders\n");
    for (state = 0; state < 8; state++)
    {
        u32 mask = StateMask(state);

        for (difficulty = 0; difficulty < SUSHI_DIFFICULTY_COUNT; difficulty++)
        {
            memset(total, 0, sizeof(total));
            for (seed = 1; seed <= 12; seed++)
            {
                RunMaskedDay(&g, seed * 7919, difficulty, mask, seed % 3, &count);
                CHECK(count.sales > 0 || seed % 3 == 2);
                for (kind = 0; kind < SUSHI_KIND_COUNT; kind++)
                    total[kind] += count.ordered[kind];
            }
            // 使える鮨はどれも注文され、使えない鮨は1つも注文されない
            for (kind = 0; kind < SUSHI_KIND_COUNT; kind++)
                CHECK(((mask >> kind) & 1) ? total[kind] > 0 : total[kind] == 0);
        }
    }
    // 壊れた集合でも、注文はいつも使える鮨から（全部にはならない）
    {
        static const u32 bad[] = { 0, 1, 0x40, 0xC1, 0xFFFFFF01 };

        for (seed = 0; seed < ARRAY_COUNT(bad); seed++)
        {
            RunMaskedDay(&g, 1234 + seed, SUSHI_DIFFICULTY_NORMAL, bad[seed], 0, &count);
            CHECK(count.ordered[SUSHI_KIND_SALMON] == 0 && count.ordered[SUSHI_KIND_IKA] == 0 && count.ordered[SUSHI_KIND_MENEGI] == 0);
            CHECK(count.ordered[SUSHI_KIND_MAGURO] > 0 && count.ordered[SUSHI_KIND_TAMAGO] > 0);
            // 調理でも同じ集合を使う（注文されたまぐろ・たまごを作れて、売上が出る）
            CHECK(count.sales > 0);
            CHECK(SushiLogic_KindAvailable(&g, SUSHI_KIND_MAGURO) && SushiLogic_KindAvailable(&g, SUSHI_KIND_TAMAGO));
            CHECK(!SushiLogic_KindAvailable(&g, SUSHI_KIND_SALMON) && !SushiLogic_KindAvailable(&g, SUSHI_KIND_IKA) && !SushiLogic_KindAvailable(&g, SUSHI_KIND_MENEGI));
            CHECK(SushiLogic_IngredientAvailable(&g, SUSHI_ING_MAGURO) && !SushiLogic_IngredientAvailable(&g, SUSHI_ING_SALMON));
        }
        // 1種類だけの集合
        for (kind = 1; kind < SUSHI_KIND_COUNT; kind++)
        {
            u32 k;

            RunMaskedDay(&g, 99 + kind, SUSHI_DIFFICULTY_EASY, SUSHI_KIND_BIT(kind), 0, &count);
            for (k = 0; k < SUSHI_KIND_COUNT; k++)
                CHECK(k == kind ? count.ordered[k] > 0 : count.ordered[k] == 0);
        }
    }
}

// 全部使える集合では、スコアアタック（難易度の表の値）と1フレームも違わない。Phase 5 公開版の記録値とも一致する
static void Test_FullUnlockSame(void)
{
    static struct SushiGame a, b;
    static struct SushiShop shop;
    static const u32 phase5Normal[3] = { 0x24762A8E, 0x6CD8263C, 0x1F399F2B };
    static const u32 phase5Easy[3] = { 0xB9DD0D9C, 0x99508300, 0x552412F4 };
    struct SushiDifficultyParams p;
    u32 seed, style, d;

    printf("Test_FullUnlockSame\n");
    // Phase 6D: 経営では、全部を解放すると店 Lv.4 で来店の間隔が 85% になり、調理台 Lv.1 では調理時間が2倍になる。
    // そこで、調理台を Lv.3（100%）まで上げ、来店の間隔だけを表の値に戻して、ほかの合成がスコアアタックと同じことを確かめる
    // （6C の「全部を解放した経営はスコアアタックと同じ」の期待を、6D の仕様に合わせて変えた）。
    NewShop(&shop, 9500 + 22500);   // 調理台 Lv.2・Lv.3 は 7,500円・15,000円（Phase 6E の正式採用）
    for (d = 0; d < 3; d++)
        SushiShop_BuyRecipe(&shop, sBuyable[d]);
    CHECK(SushiShop_Upgrade(&shop, SUSHI_EQUIP_COUNTER) == SUSHI_SHOP_BUY_OK && SushiShop_Upgrade(&shop, SUSHI_EQUIP_COUNTER) == SUSHI_SHOP_BUY_OK);
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    {
        CHECK(SushiShop_MakeParams(&shop, d, &p));
        CHECK(p.arrivalMinFrames == (Sushi_DifficultyParams(d)->arrivalMinFrames * 85 + 50) / 100);
        CHECK(p.arrivalMaxFrames == (Sushi_DifficultyParams(d)->arrivalMaxFrames * 85 + 50) / 100);
        p.arrivalMinFrames = Sushi_DifficultyParams(d)->arrivalMinFrames;
        p.arrivalMaxFrames = Sushi_DifficultyParams(d)->arrivalMaxFrames;
        CHECK(memcmp(&p, Sushi_DifficultyParams(d), sizeof(p)) == 0);
        for (seed = 1; seed < 40; seed += 3)
            for (style = 0; style < 3; style++)
            {
                SushiLogic_InitWithParams(&a, seed * 31337, d, &p);
                SushiLogic_InitDifficulty(&b, seed * 31337, d);
                CHECK(SushiTrace_Run(&a, seed, style) == SushiTrace_Run(&b, seed, style));
            }
    }
    // Phase 5 公開版と同じ記録値（test_sushi_difficulty.c と同じく、seed 1〜300 の営業をまとめたもの）
    for (style = 0; style < 3; style++)
    {
        for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
        {
            u32 h = 2166136261u;

            CHECK(SushiShop_MakeParams(&shop, d, &p));
            p.arrivalMinFrames = Sushi_DifficultyParams(d)->arrivalMinFrames;
            p.arrivalMaxFrames = Sushi_DifficultyParams(d)->arrivalMaxFrames;
            for (seed = 1; seed <= 300; seed++)
            {
                SushiLogic_InitWithParams(&a, seed, d, &p);
                h = SushiTrace_Mix(h, SushiTrace_Run(&a, seed, style));
            }
            CHECK(h == (d == SUSHI_DIFFICULTY_NORMAL ? phase5Normal[style] : phase5Easy[style]));
        }
    }
}

// 使えないネタは、画面で選べないだけでなく、ロジックでも断る（状態は変えない）
static void Test_LockedCooking(void)
{
    static struct SushiGame g, copy;
    struct SushiDifficultyParams p = *Sushi_DifficultyParams(SUSHI_DIFFICULTY_NORMAL);
    u32 ing, state;

    printf("Test_LockedCooking\n");
    for (state = 0; state < 8; state++)
    {
        p.orderKinds = StateMask(state);
        SushiLogic_InitWithParams(&g, 4242, SUSHI_DIFFICULTY_NORMAL, &p);
        CHECK(SushiLogic_IngredientAvailable(&g, SUSHI_ING_SHARI));   // シャリはいつも
        for (ing = SUSHI_ING_SHARI + 1; ing < SUSHI_ING_COUNT; ing++)
        {
            bool32 usable = (p.orderKinds >> Sushi_KindFromNeta(ing)) & 1;
            enum SushiResult r;

            CHECK(SushiLogic_IngredientAvailable(&g, ing) == usable);
            CHECK(SushiLogic_KindAvailable(&g, Sushi_KindFromNeta(ing)) == usable);
            g.events = 0;
            CHECK(SushiLogic_PlaceShari(&g) == SUSHI_OK);
            copy = g;
            copy.events = 0;
            g.events = 0;
            r = SushiLogic_AddNeta(&g, ing);
            if (usable)
            {
                CHECK(r == SUSHI_OK);
            }
            else
            {
                CHECK(r == SUSHI_NG_LOCKED);
                // 断ったときは失敗のイベントだけで、調理枠・統計は変わらない
                CHECK(memcmp(g.cook, copy.cook, sizeof(g.cook)) == 0 && g.kitchen.cookStarted == copy.kitchen.cookStarted);
                CHECK(memcmp(&g.stats, &copy.stats, sizeof(g.stats)) == 0);
                SushiLogic_ClearCookSlot(&g, 0);
            }
            SushiLogic_InitWithParams(&g, 4242, SUSHI_DIFFICULTY_NORMAL, &p);
        }
        CHECK(!SushiLogic_IngredientAvailable(&g, SUSHI_ING_COUNT) && !SushiLogic_KindAvailable(&g, SUSHI_KIND_NONE) && !SushiLogic_KindAvailable(&g, 200));
    }
}

// 食材のカーソル: 使えない食材を左右で飛ばし、回り込む。位置（番号）は変えない
static void Test_Cursor(void)
{
    static struct SushiGame g;
    struct SushiDifficultyParams p = *Sushi_DifficultyParams(SUSHI_DIFFICULTY_NORMAL);
    u32 state, i;

    printf("Test_Cursor\n");
    for (state = 0; state < 8; state++)
    {
        u8 order[SUSHI_ING_COUNT * 2], expect[SUSHI_ING_COUNT * 2];
        u32 n = 0, usable = 0;

        p.orderKinds = StateMask(state);
        // 右へ: 使える食材を番号の順に
        for (i = 0; i < SUSHI_ING_COUNT; i++)
            if (i == SUSHI_ING_SHARI || ((p.orderKinds >> Sushi_KindFromNeta(i)) & 1))
                expect[usable++] = i;
        SushiLogic_InitWithParams(&g, 777, SUSHI_DIFFICULTY_NORMAL, &p);
        CHECK(g.ingredientCursor == SUSHI_ING_SHARI);
        SushiLogic_Step(&g, 0);   // 始めたときに押されているキーは効かないので、いちど離す
        for (n = 0; n < usable * 2; n++)
        {
            SushiLogic_Step(&g, SUSHI_KEY_RIGHT);
            SushiLogic_Step(&g, 0);
            order[n] = g.ingredientCursor;
        }
        for (n = 0; n < usable * 2; n++)
            CHECK(order[n] == expect[(n + 1) % usable]);
        // 左へ: 逆の順
        for (n = 0; n < usable * 2; n++)
        {
            SushiLogic_Step(&g, SUSHI_KEY_LEFT);
            SushiLogic_Step(&g, 0);
            CHECK(g.ingredientCursor == expect[(usable * 4 - 1 - n) % usable]);
        }
    }
    // 初期の状態（まぐろとたまご）: シャリ → まぐろ → たまご → シャリ
    p.orderKinds = INITIAL_MASK;
    SushiLogic_InitWithParams(&g, 1, SUSHI_DIFFICULTY_NORMAL, &p);
    SushiLogic_Step(&g, 0);
    SushiLogic_Step(&g, SUSHI_KEY_RIGHT); SushiLogic_Step(&g, 0);
    CHECK(g.ingredientCursor == SUSHI_ING_MAGURO);
    SushiLogic_Step(&g, SUSHI_KEY_RIGHT); SushiLogic_Step(&g, 0);
    CHECK(g.ingredientCursor == SUSHI_ING_TAMAGO);
    SushiLogic_Step(&g, SUSHI_KEY_RIGHT); SushiLogic_Step(&g, 0);
    CHECK(g.ingredientCursor == SUSHI_ING_SHARI);
}

int main(void)
{
    Test_Prices();
    Test_Buy();
    Test_CorruptUnlocks();
    Test_BuyOrder();
    Test_MarketMenu();
    Test_KindHelpers();
    Test_Orders();
    Test_FullUnlockSame();
    Test_LockedCooking();
    Test_Cursor();
    printf("%u checks, %u failures\n", sChecks, sFailures);
    return sFailures != 0;
}
