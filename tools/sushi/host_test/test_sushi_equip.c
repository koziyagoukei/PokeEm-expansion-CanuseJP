// Phase 6D の試験: 設備の強化（調理台・客席）、店の段階、営業の値の合成と、それが営業（調理ゲージ・待ち時間・スピードボーナス）と
// 食い違わないこと。経営のデータは RAM だけに置く試作で、セーブデータには触れない。
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_shop.h"
#include "sushi/sushi_market.h"
#include "sushi_bot.h"
#include "sushi_trace.h"

static u32 sChecks, sFailures;
#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

#define BIT(kind) SUSHI_KIND_BIT(SUSHI_KIND_##kind)
#define INITIAL_MASK (BIT(MAGURO) | BIT(TAMAGO))

static const u8 sBuyable[3] = { SUSHI_KIND_SALMON, SUSHI_KIND_IKA, SUSHI_KIND_MENEGI };

static u32 StateMask(u32 state)
{
    u32 i, mask = INITIAL_MASK;

    for (i = 0; i < 3; i++)
        if (state & (1 << i))
            mask |= SUSHI_KIND_BIT(sBuyable[i]);
    return mask;
}

static void NewShop(struct SushiShop *shop, u32 funds)
{
    memset(shop, 0, sizeof(*shop));
    SushiShop_Prepare(shop);
    shop->funds = funds;
}

// 解放の状態 state、調理台 counter、客席 seat の店
static void MakeShop(struct SushiShop *shop, u32 state, u32 counter, u32 seat)
{
    u32 i;

    NewShop(shop, 0);
    for (i = 0; i < 3; i++)
        if (state & (1 << i))
            SushiShop_UnlockRecipe(shop, sBuyable[i]);
    shop->equipLevel[SUSHI_EQUIP_COUNTER] = counter;
    shop->equipLevel[SUSHI_EQUIP_SEATING] = seat;
}

// ---- 設備の表 ----
static void Test_Table(void)
{
    static const u16 price[SUSHI_EQUIP_COUNT][SUSHI_EQUIP_LEVELS] = { { 0, 7500, 15000 }, { 0, 6000, 12000 } };   // Phase 6E の正式採用（6D の 1.5 倍）
    static const u8 percent[SUSHI_EQUIP_COUNT][SUSHI_EQUIP_LEVELS] = { { 200, 150, 100 }, { 100, 110, 120 } };
    u32 e, l;

    printf("Test_Table\n");
    for (e = 0; e < SUSHI_EQUIP_COUNT; e++)
        for (l = 0; l < SUSHI_EQUIP_LEVELS; l++)
        {
            CHECK(gSushiEquipTable[e][l].price == price[e][l]);
            CHECK(gSushiEquipTable[e][l].percent == percent[e][l]);
            CHECK(SushiShop_EquipPercent(e, l) == percent[e][l]);
            CHECK(gSushiEquipTable[e][l].price <= SUSHI_SHOP_FUNDS_MAX);
            // どの段階の倍率も、範囲の確かめを通る
            if (e == SUSHI_EQUIP_COUNTER)
                CHECK(percent[e][l] >= SUSHI_COOK_PERCENT_MIN && percent[e][l] <= SUSHI_COOK_PERCENT_MAX);
        }
    CHECK(SushiShop_EquipPercent(SUSHI_EQUIP_COUNT, 0) == 0 && SushiShop_EquipPercent(0, SUSHI_EQUIP_LEVELS) == 0);
    // 調理時間: レシピの基本 30 フレームに対して 60・45・30 フレーム（指示書の 6D 追加仕様）
    for (l = 0; l < SUSHI_EQUIP_LEVELS; l++)
        CHECK(Sushi_ScalePercent(gSushiRecipes[SUSHI_KIND_MAGURO].cookFrames, percent[SUSHI_EQUIP_COUNTER][l]) == 60 - 15 * l);
    // 店の段階の来店の倍率
    CHECK(gSushiShopArrivalTables[SUSHI_ARRIVAL_A][1] == 100 && gSushiShopArrivalTables[SUSHI_ARRIVAL_A][2] == 95 && gSushiShopArrivalTables[SUSHI_ARRIVAL_A][3] == 90 && gSushiShopArrivalTables[SUSHI_ARRIVAL_A][4] == 85);
}

// ---- 強化 ----
static void Test_Upgrade(void)
{
    static struct SushiShop shop, copy;
    u32 e;

    printf("Test_Upgrade\n");
    // 初期の段階
    NewShop(&shop, 0);
    for (e = 0; e < SUSHI_EQUIP_COUNT; e++)
    {
        CHECK(SushiShop_EquipmentLevel(&shop, e) == 0);
        CHECK(SushiShop_CheckUpgrade(&shop, e) == SUSHI_SHOP_BUY_NO_FUNDS);
        CHECK(SushiShop_UpgradePrice(&shop, e) == gSushiEquipTable[e][1].price);
    }
    for (e = 0; e < SUSHI_EQUIP_COUNT; e++)
    {
        u32 p1 = gSushiEquipTable[e][1].price, p2 = gSushiEquipTable[e][2].price;

        // 資金が1円足りない: 何も変わらない
        NewShop(&shop, p1 - 1);
        copy = shop;
        CHECK(SushiShop_Upgrade(&shop, e) == SUSHI_SHOP_BUY_NO_FUNDS);
        CHECK(memcmp(&shop, &copy, sizeof(shop)) == 0);
        // ちょうど: 0円になり、段階が1つ上がる。累計売上・日数・ほかの設備・解放は変わらない
        NewShop(&shop, p1);
        shop.totalSales = 12345;
        shop.daysCompleted = 3;
        copy = shop;
        CHECK(SushiShop_Upgrade(&shop, e) == SUSHI_SHOP_BUY_OK);
        CHECK(shop.funds == 0 && shop.equipLevel[e] == 1 && SushiShop_EquipmentLevel(&shop, e) == 1);
        CHECK(shop.totalSales == 12345 && shop.daysCompleted == 3 && shop.equipLevel[!e] == 0);
        copy.funds = 0;
        copy.equipLevel[e] = 1;
        CHECK(memcmp(&shop, &copy, sizeof(shop)) == 0);
        // 続けて押しても（二重の強化）、資金が無いので上がらない
        CHECK(SushiShop_Upgrade(&shop, e) == SUSHI_SHOP_BUY_NO_FUNDS && shop.equipLevel[e] == 1 && shop.funds == 0);
        // Lv.3 へ: 値段は次の段階の分だけ（飛び越さない）
        shop.funds = p2 + 7;
        CHECK(SushiShop_UpgradePrice(&shop, e) == p2);
        CHECK(SushiShop_Upgrade(&shop, e) == SUSHI_SHOP_BUY_OK && shop.equipLevel[e] == 2 && shop.funds == 7);
        // 最大: 資金があっても上がらず、何も変わらない
        shop.funds = SUSHI_SHOP_FUNDS_MAX;
        copy = shop;
        CHECK(SushiShop_CheckUpgrade(&shop, e) == SUSHI_SHOP_BUY_OWNED && SushiShop_UpgradePrice(&shop, e) == 0);
        CHECK(SushiShop_Upgrade(&shop, e) == SUSHI_SHOP_BUY_OWNED);
        CHECK(memcmp(&shop, &copy, sizeof(shop)) == 0);
        // 資金を一度に十分渡しても、1回で1段階
        NewShop(&shop, SUSHI_SHOP_FUNDS_MAX);
        CHECK(SushiShop_Upgrade(&shop, e) == SUSHI_SHOP_BUY_OK && shop.equipLevel[e] == 1 && shop.funds == SUSHI_SHOP_FUNDS_MAX - p1);
    }
    // 範囲外の設備、始めていない店
    NewShop(&shop, SUSHI_SHOP_FUNDS_MAX);
    copy = shop;
    CHECK(SushiShop_Upgrade(&shop, SUSHI_EQUIP_COUNT) == SUSHI_SHOP_BUY_INVALID);
    CHECK(SushiShop_Upgrade(&shop, 0xFFFFFFFF) == SUSHI_SHOP_BUY_INVALID);
    CHECK(SushiShop_UpgradePrice(&shop, SUSHI_EQUIP_COUNT) == 0);
    CHECK(memcmp(&shop, &copy, sizeof(shop)) == 0);
    memset(&shop, 0, sizeof(shop));
    shop.funds = 50000;
    copy = shop;
    CHECK(SushiShop_Upgrade(&shop, SUSHI_EQUIP_COUNTER) == SUSHI_SHOP_BUY_INVALID);
    CHECK(SushiShop_EquipmentLevel(&shop, SUSHI_EQUIP_COUNTER) == 0 && memcmp(&shop, &copy, sizeof(shop)) == 0);
    CHECK(SushiShop_Upgrade(NULL, SUSHI_EQUIP_COUNTER) == SUSHI_SHOP_BUY_INVALID && SushiShop_EquipmentLevel(NULL, 0) == 0);
}

// 壊れた段階の値: 強化済みとしては読まず（初期の段階として営業）、そこから強化もしない
static void Test_CorruptLevels(void)
{
    static struct SushiShop shop, copy;
    struct SushiDifficultyParams p, q;
    u32 e, v;

    printf("Test_CorruptLevels\n");
    for (e = 0; e < SUSHI_EQUIP_COUNT; e++)
        for (v = SUSHI_EQUIP_LEVELS; v < 256; v++)
        {
            NewShop(&shop, SUSHI_SHOP_FUNDS_MAX);
            shop.equipLevel[e] = v;
            copy = shop;
            CHECK(SushiShop_EquipmentLevel(&shop, e) == 0);
            CHECK(SushiShop_CheckUpgrade(&shop, e) == SUSHI_SHOP_BUY_INVALID);
            CHECK(SushiShop_Upgrade(&shop, e) == SUSHI_SHOP_BUY_INVALID && SushiShop_UpgradePrice(&shop, e) == 0);
            CHECK(memcmp(&shop, &copy, sizeof(shop)) == 0);
            CHECK(SushiShop_MakeParams(&shop, SUSHI_DIFFICULTY_NORMAL, &p));
            shop.equipLevel[e] = 0;
            CHECK(SushiShop_MakeParams(&shop, SUSHI_DIFFICULTY_NORMAL, &q));
            CHECK(memcmp(&p, &q, sizeof(p)) == 0);
        }
}

// 強化の順番はどれでもよく、最後の状態と払った額は同じ
static void Test_Order(void)
{
    static const u8 orders[6][4] =
    {
        { 0, 0, 1, 1 }, { 1, 1, 0, 0 }, { 0, 1, 0, 1 }, { 1, 0, 1, 0 }, { 0, 1, 1, 0 }, { 1, 0, 0, 1 },
    };
    static struct SushiShop shop;
    u32 o, i;

    printf("Test_Order\n");
    for (o = 0; o < 6; o++)
    {
        NewShop(&shop, 40500 + 100);
        shop.totalSales = 999;
        for (i = 0; i < 4; i++)
            CHECK(SushiShop_Upgrade(&shop, orders[o][i]) == SUSHI_SHOP_BUY_OK);
        CHECK(shop.funds == 100 && shop.totalSales == 999);
        CHECK(shop.equipLevel[0] == SUSHI_EQUIP_LEVEL_MAX && shop.equipLevel[1] == SUSHI_EQUIP_LEVEL_MAX);
        for (i = 0; i < SUSHI_EQUIP_COUNT; i++)
            CHECK(SushiShop_Upgrade(&shop, i) == SUSHI_SHOP_BUY_OWNED);
        CHECK(shop.funds == 100);
    }
    // 材料と設備を混ぜて買っても、それぞれの値段だけ減る
    NewShop(&shop, 9500 + 40500);
    for (i = 0; i < 3; i++)
    {
        CHECK(SushiShop_BuyRecipe(&shop, sBuyable[i]) == SUSHI_SHOP_BUY_OK);
        CHECK(SushiShop_Upgrade(&shop, i % 2) == SUSHI_SHOP_BUY_OK);
    }
    CHECK(SushiShop_Upgrade(&shop, 1) == SUSHI_SHOP_BUY_OK);
    CHECK(shop.funds == 0 && SushiShop_RecipeMask(&shop) == SUSHI_KIND_MASK_ALL);
}

// ---- 店の段階 ----
static void Test_Stage(void)
{
    static struct SushiShop shop;
    u32 state, n, i;

    printf("Test_Stage\n");
    memset(&shop, 0, sizeof(shop));
    CHECK(SushiShop_Stage(&shop) == 0 && SushiShop_RecipeCount(&shop) == 0 && SushiShop_Stage(NULL) == 0);
    for (state = 0; state < 8; state++)
    {
        MakeShop(&shop, state, 0, 0);
        n = 2 + !!(state & 1) + !!(state & 2) + !!(state & 4);
        CHECK(SushiShop_RecipeCount(&shop) == n);
        CHECK(SushiShop_Stage(&shop) == n - 1);
    }
    // 壊れた解放の値でも、段階と数は食い違わない（壊れた値は未解放として数える）
    for (i = 0; i < 256; i++)
    {
        MakeShop(&shop, 0, 0, 0);
        memset(shop.recipeUnlocked, i, sizeof(shop.recipeUnlocked));
        n = SushiShop_RecipeCount(&shop);
        CHECK(n == (i == 1 ? 5u : 2u));
        CHECK(SushiShop_Stage(&shop) == n - 1);
    }
}

// ---- 営業の値の合成（144通り） ----
static void Test_Compose(void)
{
    static struct SushiShop shop;
    struct SushiDifficultyParams p;
    u32 state, counter, seat, d, n = 0;

    printf("Test_Compose\n");
    for (state = 0; state < 8; state++)
        for (counter = 0; counter < SUSHI_EQUIP_LEVELS; counter++)
            for (seat = 0; seat < SUSHI_EQUIP_LEVELS; seat++)
                for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
                {
                    const struct SushiDifficultyParams *base = Sushi_DifficultyParams(d);
                    u32 stage, arrival;

                    MakeShop(&shop, state, counter, seat);
                    stage = SushiShop_Stage(&shop);
                    arrival = gSushiShopArrivalTables[SUSHI_ARRIVAL_A][stage];
                    CHECK(SushiShop_MakeParams(&shop, d, &p));
                    CHECK(Sushi_ValidParams(&p));
                    n++;
                    // 各項目の式（四捨五入）
                    CHECK(p.orderKinds == StateMask(state));
                    CHECK(p.arrivalMinFrames == (base->arrivalMinFrames * arrival + 50) / 100);
                    CHECK(p.arrivalMaxFrames == (base->arrivalMaxFrames * arrival + 50) / 100);
                    CHECK(p.arrivalMinFrames <= p.arrivalMaxFrames && p.arrivalMinFrames > 0);
                    CHECK(p.patienceFrames == (base->patienceFrames * gSushiEquipTable[SUSHI_EQUIP_SEATING][seat].percent + 50) / 100);
                    CHECK(p.cookPercent == gSushiEquipTable[SUSHI_EQUIP_COUNTER][counter].percent);
                    // 変えない項目
                    CHECK(p.businessFrames == base->businessFrames && p.firstArrivalFrames == base->firstArrivalFrames);
                    CHECK(p.lastOrderFrames == base->lastOrderFrames && p.orderMin == base->orderMin && p.orderMax == base->orderMax);
                    // 具体的な値（ふつう: 来店 180〜300、待ち 1200 / やさしい: 300〜420、1800）
                    if (d == SUSHI_DIFFICULTY_NORMAL && stage == 4)
                        CHECK(p.arrivalMinFrames == 153 && p.arrivalMaxFrames == 255);
                    if (d == SUSHI_DIFFICULTY_NORMAL && stage == 2)
                        CHECK(p.arrivalMinFrames == 171 && p.arrivalMaxFrames == 285);
                    if (d == SUSHI_DIFFICULTY_EASY && stage == 3)
                        CHECK(p.arrivalMinFrames == 270 && p.arrivalMaxFrames == 378);
                    if (d == SUSHI_DIFFICULTY_EASY)
                        CHECK(p.patienceFrames == (seat == 0 ? 1800 : seat == 1 ? 1980 : 2160));
                    else
                        CHECK(p.patienceFrames == (seat == 0 ? 1200 : seat == 1 ? 1320 : 1440));
                }
    CHECK(n == 144);
    // スコアアタックの値（難易度の表）は Phase 5 のまま: 調理 100%、来店・待ちは表の値
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    {
        CHECK(Sushi_DifficultyParams(d)->cookPercent == SUSHI_COOK_PERCENT_BASE);
        CHECK(Sushi_ValidParams(Sushi_DifficultyParams(d)));
    }
    CHECK(gSushiDifficulties[SUSHI_DIFFICULTY_NORMAL].arrivalMinFrames == SUSHI_ARRIVAL_MIN_FRAMES && gSushiDifficulties[SUSHI_DIFFICULTY_NORMAL].patienceFrames == SUSHI_PATIENCE_FRAMES);
    CHECK(gSushiDifficulties[SUSHI_DIFFICULTY_EASY].patienceFrames == 1800);
}

// ---- 整数の計算の境界 ----
static void Test_Integer(void)
{
    static struct SushiGame g;
    struct SushiDifficultyParams p = gSushiDifficulties[SUSHI_DIFFICULTY_NORMAL];
    u32 percent, kind;

    printf("Test_Integer\n");
    // 四捨五入（.5 は切り上げ）
    CHECK(Sushi_ScalePercent(0, 100) == 0 && Sushi_ScalePercent(1, 50) == 1 && Sushi_ScalePercent(1, 49) == 0);
    CHECK(Sushi_ScalePercent(3, 50) == 2 && Sushi_ScalePercent(5, 10) == 1 && Sushi_ScalePercent(4, 10) == 0);
    CHECK(Sushi_ScalePercent(180, 95) == 171 && Sushi_ScalePercent(300, 85) == 255 && Sushi_ScalePercent(1200, 110) == 1320);
    CHECK(Sushi_ScalePercent(30, 150) == 45 && Sushi_ScalePercent(31, 150) == 47 && Sushi_ScalePercent(29, 150) == 44);
    // あふれない・回り込まない（u16 の上限で止まる）
    CHECK(Sushi_ScalePercent(0xFFFF, 100) == 0xFFFF && Sushi_ScalePercent(0xFFFF, 255) == 0xFFFF && Sushi_ScalePercent(0xFFFF, 101) == 0xFFFF);
    CHECK(Sushi_ScalePercent(60000, 110) == 0xFFFF && Sushi_ScalePercent(59577, 110) == 65535 && Sushi_ScalePercent(59576, 110) == 65534);
    // 調理時間: どの倍率でも 1〜SUSHI_COOK_FRAMES_MAX。0（未設定）は 100%、範囲外は端に寄せる
    for (percent = 0; percent < 256; percent++)
    {
        p.cookPercent = percent;
        SushiLogic_InitWithParams(&g, 1, SUSHI_DIFFICULTY_NORMAL, &p);
        for (kind = 0; kind < SUSHI_KIND_COUNT + 3; kind++)
        {
            u32 f = SushiLogic_CookFrames(&g, kind);
            u32 effective = percent == 0 ? 100 : percent < SUSHI_COOK_PERCENT_MIN ? SUSHI_COOK_PERCENT_MIN
                          : percent > SUSHI_COOK_PERCENT_MAX ? SUSHI_COOK_PERCENT_MAX : percent;
            u32 base = kind < SUSHI_KIND_COUNT ? gSushiRecipes[kind].cookFrames : 0;
            u32 expect = (base * effective + 50) / 100;

            if (expect < SUSHI_COOK_FRAMES_MIN)
                expect = SUSHI_COOK_FRAMES_MIN;
            CHECK(f >= SUSHI_COOK_FRAMES_MIN && f <= SUSHI_COOK_FRAMES_MAX && f == expect);
        }
    }
    // 範囲外の種類・なしは最小の1フレーム（0 にはしない）
    p.cookPercent = 200;
    SushiLogic_InitWithParams(&g, 1, SUSHI_DIFFICULTY_NORMAL, &p);
    CHECK(SushiLogic_CookFrames(&g, SUSHI_KIND_NONE) == 1 && SushiLogic_CookFrames(&g, 200) == 1);
    CHECK(SushiLogic_CookFrames(&g, SUSHI_KIND_MAGURO) == 60);
}

// ---- 調理ゲージ: 置いてからちょうど調理時間のフレームで完成し、ゲージの最大と一致する ----
static void Test_CookGauge(void)
{
    static struct SushiGame g;
    struct SushiDifficultyParams p = gSushiDifficulties[SUSHI_DIFFICULTY_NORMAL];
    u32 level, f, kind;

    printf("Test_CookGauge\n");
    for (level = 0; level < SUSHI_EQUIP_LEVELS; level++)
        for (kind = SUSHI_KIND_MAGURO; kind < SUSHI_KIND_COUNT; kind++)
        {
            u32 frames = 60 - 15 * level;

            p.cookPercent = gSushiEquipTable[SUSHI_EQUIP_COUNTER][level].percent;
            p.firstArrivalFrames = p.businessFrames - 1;   // 客を来させない
            SushiLogic_InitWithParams(&g, 7, SUSHI_DIFFICULTY_NORMAL, &p);
            CHECK(SushiLogic_PlaceShari(&g) == SUSHI_OK);
            CHECK(SushiLogic_AddNeta(&g, gSushiRecipes[kind].neta) == SUSHI_OK);
            CHECK(g.cook[0].state == SUSHI_COOK_COOKING && g.cook[0].timerMax == frames && g.cook[0].timer == frames);
            for (f = 1; f < frames; f++)
            {
                SushiLogic_Step(&g, 0);
                CHECK(g.cook[0].state == SUSHI_COOK_COOKING && g.cook[0].timer == frames - f && g.cook[0].timerMax == frames);
            }
            SushiLogic_Step(&g, 0);
            // 完成して皿へ（空いていれば）
            CHECK(g.cook[0].state != SUSHI_COOK_COOKING);
            CHECK(g.plate[0] == kind || g.cook[0].state == SUSHI_COOK_DONE);
        }
    // スコアアタック（表の値）は Phase 5 と同じ30フレーム
    SushiLogic_InitDifficulty(&g, 7, SUSHI_DIFFICULTY_NORMAL);
    CHECK(SushiLogic_CookFrames(&g, SUSHI_KIND_MAGURO) == 30);
    SushiLogic_InitDifficulty(&g, 7, SUSHI_DIFFICULTY_EASY);
    CHECK(SushiLogic_CookFrames(&g, SUSHI_KIND_MENEGI) == 30);
}

// ---- 待ち時間ゲージとスピードボーナス: 合成した待ち時間で来店し、ボーナスは残りの割合で決まる（判定の条件は変えない） ----
static void Test_PatienceAndBonus(void)
{
    static struct SushiShop shop;
    static struct SushiGame g;
    struct SushiDifficultyParams p;
    struct SushiBot bot;
    u32 seat, d, seed, i, bonusCount[SUSHI_EQUIP_LEVELS] = { 0 }, timeouts[SUSHI_EQUIP_LEVELS] = { 0 };
    u8 prevState[SUSHI_SEATS];

    printf("Test_PatienceAndBonus\n");
    for (seat = 0; seat < SUSHI_EQUIP_LEVELS; seat++)
        for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
            for (seed = 1; seed <= 6; seed++)
            {
                MakeShop(&shop, 7, 0, seat);
                CHECK(SushiShop_MakeParams(&shop, d, &p));
                SushiLogic_InitWithParams(&g, seed * 101, d, &p);
                SushiBot_Init(&bot, 24, 45, 0, seed);
                memset(prevState, 0, sizeof(prevState));
                while (g.phase == SUSHI_PHASE_PLAYING)
                {
                    SushiLogic_Step(&g, SushiBot_NextKeys(&bot, &g));
                    for (i = 0; i < SUSHI_SEATS; i++)
                    {
                        const struct SushiCustomer *c = &g.seat[i];

                        if (c->state == SUSHI_SEAT_WAITING)
                            CHECK(c->patienceMax == p.patienceFrames && c->patience <= c->patienceMax);
                        if (c->state == SUSHI_SEAT_COMPLETED && prevState[i] != SUSHI_SEAT_COMPLETED)
                        {
                            bool32 fast = (u32)c->patience * 100 >= (u32)c->patienceMax * SUSHI_SPEED_BONUS_KEEP_PERCENT;

                            CHECK((c->speedBonus > 0) == fast);
                            CHECK(c->speedBonus == (fast ? SushiLogic_OrderPrice(&g, c) * SUSHI_SPEED_BONUS_PERCENT / 100 : 0));
                            bonusCount[seat] += c->speedBonus > 0;
                        }
                        prevState[i] = c->state;
                    }
                }
                timeouts[seat] += g.stats.timeouts;
            }
    // 待ち時間が長いほど、時間切れは減り（増えず）、ボーナスは増える（減らない）
    CHECK(timeouts[0] >= timeouts[1] && timeouts[1] >= timeouts[2]);
    CHECK(bonusCount[0] <= bonusCount[1] && bonusCount[1] <= bonusCount[2]);
    printf("  時間切れ %u/%u/%u、スピードボーナス %u/%u/%u（客席 Lv.1/2/3、遅い操作）\n",
           timeouts[0], timeouts[1], timeouts[2], bonusCount[0], bonusCount[1], bonusCount[2]);
}

// ---- 不正な入力: 合成しても、範囲の確かめを通らない値で営業を始めない ----
static void Test_BadInput(void)
{
    static struct SushiShop shop;
    struct SushiDifficultyParams p;
    u32 d;

    printf("Test_BadInput\n");
    CHECK(!SushiShop_MakeParams(NULL, 0, &p));
    MakeShop(&shop, 0, 0, 0);
    CHECK(!SushiShop_MakeParams(&shop, 0, NULL));
    // 範囲外の難易度は「ふつう」
    for (d = SUSHI_DIFFICULTY_COUNT; d < SUSHI_DIFFICULTY_COUNT + 5; d++)
    {
        struct SushiDifficultyParams q;

        CHECK(SushiShop_MakeParams(&shop, d, &p));
        CHECK(SushiShop_MakeParams(&shop, SUSHI_DIFFICULTY_NORMAL, &q));
        CHECK(memcmp(&p, &q, sizeof(p)) == 0);
    }
    // 壊れた値を両方に入れても、作った値は確かめを通り、強化済みにはならない
    MakeShop(&shop, 7, 0xEE, 0xFF);
    memset(shop.recipeUnlocked, 0x77, sizeof(shop.recipeUnlocked));
    CHECK(SushiShop_MakeParams(&shop, SUSHI_DIFFICULTY_NORMAL, &p));
    CHECK(p.cookPercent == 200 && p.patienceFrames == SUSHI_PATIENCE_FRAMES && p.orderKinds == INITIAL_MASK);
    CHECK(p.arrivalMinFrames == SUSHI_ARRIVAL_MIN_FRAMES && p.arrivalMaxFrames == SUSHI_ARRIVAL_MAX_FRAMES);
}

// ---- 設備の画面の操作（材料の画面と共用） ----
static void Test_EquipMenu(void)
{
    static struct SushiShop shop, copy;
    struct SushiMarketMenu menu;
    u32 i;

    printf("Test_EquipMenu\n");
    NewShop(&shop, 6000);
    SushiMarketMenu_InitList(&menu, SUSHI_MARKET_LIST_EQUIPMENT, 0);
    CHECK(menu.list == SUSHI_MARKET_LIST_EQUIPMENT && menu.rows == SUSHI_EQUIP_COUNT && menu.cursor == 0);
    CHECK(SushiMarketMenu_Equipment(&menu) == SUSHI_EQUIP_COUNTER && SushiMarketMenu_Kind(&menu) == SUSHI_KIND_NONE);
    SushiMarketMenu_InitList(&menu, SUSHI_MARKET_LIST_EQUIPMENT, 5);   // 範囲外のカーソルは先頭
    CHECK(menu.cursor == 0);
    SushiMarketMenu_InitList(&menu, 77, 3);                            // 範囲外の一覧は材料
    CHECK(menu.list == SUSHI_MARKET_LIST_RECIPES && menu.rows == SUSHI_MARKET_ROWS && menu.cursor == 3);
    CHECK(SushiMarketMenu_Equipment(&menu) == SUSHI_EQUIP_COUNT);
    // 材料の一覧では、カーソルが設備の行の数より小さくても設備を指さない（材料の画面から設備を強化しない）
    for (i = 0; i < SUSHI_EQUIP_COUNT; i++)
    {
        SushiMarketMenu_InitList(&menu, SUSHI_MARKET_LIST_RECIPES, i);
        CHECK(menu.cursor == i && SushiMarketMenu_Equipment(&menu) == SUSHI_EQUIP_COUNT && SushiMarketMenu_Kind(&menu) != SUSHI_KIND_NONE);
    }
    SushiMarketMenu_InitList(&menu, SUSHI_MARKET_LIST_EQUIPMENT, 1);
    for (i = 0; i < SUSHI_DIFFICULTY_LOCK_FRAMES + 2; i++)
        SushiMarketMenu_Step(&menu, 0, &shop);
    // 2行で回り込む
    CHECK(SushiMarketMenu_Step(&menu, SUSHI_KEY_DOWN, &shop) == SUSHI_MARKET_ACTION_CURSOR && menu.cursor == 0);
    SushiMarketMenu_Step(&menu, 0, &shop);
    CHECK(SushiMarketMenu_Step(&menu, SUSHI_KEY_UP, &shop) == SUSHI_MARKET_ACTION_CURSOR && menu.cursor == 1);
    SushiMarketMenu_Step(&menu, 0, &shop);
    // 調理台（7500円）は資金6000円では確認を開かない。客席（6000円）は開く
    CHECK(SushiMarketMenu_Check(&menu, &shop) == SUSHI_SHOP_BUY_OK);
    SushiMarketMenu_Step(&menu, SUSHI_KEY_UP, &shop);
    SushiMarketMenu_Step(&menu, 0, &shop);
    CHECK(menu.cursor == 0 && SushiMarketMenu_Check(&menu, &shop) == SUSHI_SHOP_BUY_NO_FUNDS);
    copy = shop;
    CHECK(SushiMarketMenu_Step(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_DENIED && !menu.confirm);
    CHECK(memcmp(&shop, &copy, sizeof(shop)) == 0);
    SushiMarketMenu_Step(&menu, 0, &shop);
    SushiMarketMenu_Step(&menu, SUSHI_KEY_DOWN, &shop);
    SushiMarketMenu_Step(&menu, 0, &shop);
    CHECK(SushiMarketMenu_Step(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_CONFIRM && menu.confirm);
    // 確認を開いてすぐの A の連打は効かない
    for (i = 0; i < 10; i++)
        CHECK(SushiMarketMenu_Step(&menu, (i & 1) ? 0 : SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_NONE);
    for (i = 0; i < SUSHI_RESULT_QUIET_FRAMES + 1; i++)
        SushiMarketMenu_Step(&menu, 0, &shop);
    CHECK(SushiMarketMenu_Step(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_BUY && !menu.confirm);
    // 操作は決めるだけで、店は変えない（変えるのは呼んだ側の SushiShop_Upgrade）
    CHECK(memcmp(&shop, &copy, sizeof(shop)) == 0);
    CHECK(SushiShop_Upgrade(&shop, SushiMarketMenu_Equipment(&menu)) == SUSHI_SHOP_BUY_OK && shop.equipLevel[1] == 1 && shop.funds == 0);
    // 最大の設備では確認を開かない
    shop.equipLevel[1] = 2;
    shop.funds = 99999;
    for (i = 0; i < SUSHI_RESULT_QUIET_FRAMES + 1; i++)
        SushiMarketMenu_Step(&menu, 0, &shop);
    CHECK(SushiMarketMenu_Check(&menu, &shop) == SUSHI_SHOP_BUY_OWNED);
    CHECK(SushiMarketMenu_Step(&menu, SUSHI_KEY_A, &shop) == SUSHI_MARKET_ACTION_DENIED);
}

// ---- 店の成長による営業の変化（同じシードで比べる）。合成した値だけが営業を変え、ほかは同じ ----
static void Test_Effects(void)
{
    static struct SushiShop shop;
    static struct SushiGame a, b;
    struct SushiDifficultyParams p;
    u32 seed;

    printf("Test_Effects\n");
    // 調理台だけを変える: 客の並び（来店・注文）は同じで、乱数の使い方も変わらない（調理時間は乱数を使わない）
    for (seed = 1; seed <= 20; seed++)
    {
        u32 f;

        MakeShop(&shop, 7, 0, 0);
        CHECK(SushiShop_MakeParams(&shop, SUSHI_DIFFICULTY_NORMAL, &p));
        SushiLogic_InitWithParams(&a, seed, SUSHI_DIFFICULTY_NORMAL, &p);
        shop.equipLevel[SUSHI_EQUIP_COUNTER] = 2;
        CHECK(SushiShop_MakeParams(&shop, SUSHI_DIFFICULTY_NORMAL, &p));
        SushiLogic_InitWithParams(&b, seed, SUSHI_DIFFICULTY_NORMAL, &p);
        // 何も押さない営業では、調理をしないので1フレームも違わない
        for (f = 0; f < 6000 && a.phase == SUSHI_PHASE_PLAYING; f++)
        {
            SushiLogic_Step(&a, 0);
            SushiLogic_Step(&b, 0);
        }
        CHECK(a.rngState == b.rngState && a.stats.visitors == b.stats.visitors && a.stats.timeouts == b.stats.timeouts);
    }
}

int main(void)
{
    Test_Table();
    Test_Upgrade();
    Test_CorruptLevels();
    Test_Order();
    Test_Stage();
    Test_Compose();
    Test_Integer();
    Test_CookGauge();
    Test_PatienceAndBonus();
    Test_BadInput();
    Test_EquipMenu();
    Test_Effects();
    printf("%u checks, %u failures\n", sChecks, sFailures);
    return sFailures != 0;
}
