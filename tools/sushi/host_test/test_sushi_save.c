// Phase 6F の試験: 店舗経営のデータの保存形式（80バイトのブロック）、異常なデータの扱い、保存ブロックと RAM の店のつなぎ。
// フラッシュには触れない。保存ブロックは SaveBlock3 の一部（RAM）で、ゲームの通常のレポートが書く。
// 試験では、レポートを「保存ブロックをフラッシュの写しに写す」、リセットを「RAM を0にして写しを読み戻す」で表す。
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_shop.h"
#include "sushi/sushi_shop_save.h"
#include "sushi/sushi_session.h"
#include "sushi_bot.h"

static u32 sChecks, sFailures;
#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

#define SIZE SUSHI_SHOP_SAVE_SIZE
#define INITIAL_MASK (SUSHI_KIND_BIT(SUSHI_KIND_MAGURO) | SUSHI_KIND_BIT(SUSHI_KIND_TAMAGO))

// ---- 道具 ----
static u32 Get16(const u8 *b, u32 o) { return b[o] | (b[o + 1] << 8); }
static u32 Get32(const u8 *b, u32 o) { return b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | ((u32)b[o + 3] << 24); }
static void Put16(u8 *b, u32 o, u32 v) { b[o] = v; b[o + 1] = v >> 8; }
static void Put32(u8 *b, u32 o, u32 v) { b[o] = v; b[o + 1] = v >> 8; b[o + 2] = v >> 16; b[o + 3] = v >> 24; }

// 中身を書き換えたあと、CRC を正しく付け直す（CRC では見つからない、値の範囲の確かめを試すため）
static void Reseal(u8 *b)
{
    u8 copy[SIZE];

    memcpy(copy, b, SIZE);
    copy[6] = copy[7] = 0;
    Put16(b, 6, SushiShopSave_Crc16(copy, SIZE));
}

// 店を比べる。保存しない営業の番号（lastTicket、openTicket）は除く
static bool32 SameSaved(const struct SushiShop *a, const struct SushiShop *b)
{
    struct SushiShop x = *a, y = *b;

    x.lastTicket = y.lastTicket = 0;
    x.openTicket = y.openTicket = 0;
    return memcmp(&x, &y, sizeof(x)) == 0;
}

static u32 sRandom = 12345;
static u32 Rand(void)
{
    sRandom = sRandom * 1103515245 + 12345;
    return sRandom >> 8;
}

// 営業1回を最後まで行い、経営の形の結果を作る
static void PlayDay(struct SushiGame *g, struct SushiReport *report, u32 seed, u32 difficulty, u32 style)
{
    struct SushiBot bot;
    u32 i;

    SushiLogic_InitDifficulty(g, seed, difficulty);
    SushiBot_Init(&bot, style == 0 ? 4 : 12, style == 0 ? 0 : 15, 0, seed);
    while (g->phase == SUSHI_PHASE_PLAYING)
        SushiLogic_Step(g, style == 2 ? 0 : SushiBot_NextKeys(&bot, g));
    for (i = 0; i < SUSHI_CLOSE_LOCK_FRAMES + 10; i++)
        SushiLogic_Step(g, 0);
    SushiReport_Make(report, g);
    report->mode = SUSHI_MODE_SHOP;
}

// 営業を始めて、結果を反映する。反映したら TRUE
static bool32 RunDay(struct SushiShop *shop, u32 seed, u32 difficulty, u32 style)
{
    static struct SushiGame g;
    struct SushiReport report;
    u32 ticket = SushiShop_BeginDay(shop);

    PlayDay(&g, &report, seed, difficulty, style);
    return SushiShop_ApplyReport(shop, &report, ticket) == SUSHI_SHOP_APPLIED;
}

// 何日か営業して、材料と設備を買えるだけ買った店
static void GrownShop(struct SushiShop *shop, u32 days)
{
    u32 i, k;

    SushiShop_Init(shop);
    for (i = 0; i < days; i++)
    {
        RunDay(shop, 1000 + i, SUSHI_DIFFICULTY_NORMAL, 0);
        for (k = 0; k < SUSHI_UNLOCK_ORDER_LENGTH; k++)
            SushiShop_BuyRecipe(shop, gSushiUnlockOrder[k]);
        SushiShop_Upgrade(shop, SUSHI_EQUIP_COUNTER);
        SushiShop_Upgrade(shop, SUSHI_EQUIP_SEATING);
    }
}

static bool32 RoundTrip(const struct SushiShop *shop)
{
    u8 block[SIZE];
    struct SushiShop back;

    memset(&back, 0xA5, sizeof(back));
    return SushiShopSave_Pack(shop, block) && SushiShopSave_Check(block) == SUSHI_SHOP_SAVE_OK
        && SushiShopSave_Unpack(block, &back) == SUSHI_SHOP_SAVE_OK && SameSaved(shop, &back);
}

static u8 sGood[SIZE];   // 何日か営業した店の、正しいブロック

// ---- 保存形式 ----
static void Test_Format(void)
{
    struct SushiShop shop, back;
    u8 block[SIZE + 8];
    u32 i;

    printf("Test_Format\n");
    CHECK(SIZE == 80);
    // 新しい店
    SushiShop_Init(&shop);
    memset(block, 0xEE, sizeof(block));
    CHECK(SushiShopSave_Pack(&shop, block));
    for (i = SIZE; i < sizeof(block); i++)
        CHECK(block[i] == 0xEE);   // 80バイトより後ろには書かない
    CHECK(memcmp(block, "SUSH", 4) == 0 && block[4] == 1 && block[5] == 80);
    CHECK(Get32(block, 8) == 0 && Get32(block, 12) == 0 && Get16(block, 16) == 0 && Get16(block, 18) == INITIAL_MASK);
    CHECK(block[20] == 0 && block[21] == 0 && block[22] == 0 && block[23] == 0);
    CHECK(block[24] == shop.balance.salePrices && block[25] == shop.balance.unlockPrices
       && block[26] == shop.balance.unlockOrder && block[27] == shop.balance.arrival);
    for (i = 28; i < SIZE; i++)
        CHECK(block[i] == 0);   // 前回の成績なし、予約は0
    CHECK(SushiShopSave_Check(block) == SUSHI_SHOP_SAVE_OK);
    CHECK(SushiShopSave_Unpack(block, &back) == SUSHI_SHOP_SAVE_OK && SameSaved(&shop, &back));
    CHECK(SushiShop_IsReady(&back) && !back.lastDay.valid && back.openTicket == 0 && back.lastTicket == 0);
    // 同じ店はいつも同じバイト列（詰め物や RAM の並びに頼らない）
    {
        u8 again[SIZE];
        struct SushiShop dirty;

        memset(&dirty, 0x5A, sizeof(dirty));
        SushiShop_Init(&dirty);
        dirty.lastTicket = 77;
        CHECK(SushiShopSave_Pack(&dirty, again) && memcmp(again, block, SIZE) == 0);
    }
    // 始めていない店は詰めない
    memset(&shop, 0, sizeof(shop));
    memcpy(block, sGood, SIZE);
    CHECK(!SushiShopSave_Pack(&shop, block) && memcmp(block, sGood, SIZE) == 0);
    CHECK(!SushiShopSave_Pack(NULL, block));
}

static void Test_Bounds(void)
{
    struct SushiShop shop;
    u8 block[SIZE];
    u32 i, level0, level1;

    printf("Test_Bounds\n");
    // 資金
    static const u32 funds[] = { 0, 1, 999998, 999999 };
    for (i = 0; i < 4; i++)
    {
        SushiShop_Init(&shop);
        shop.funds = funds[i];
        CHECK(RoundTrip(&shop));
    }
    SushiShop_Init(&shop);
    shop.funds = 1000000;
    memcpy(block, sGood, SIZE);
    CHECK(!SushiShopSave_Pack(&shop, block) && memcmp(block, sGood, SIZE) == 0);   // 範囲外の RAM は書かない
    // 累計売上
    static const u32 totals[] = { 0, 1, 999999, 999999999 };
    for (i = 0; i < 4; i++)
    {
        SushiShop_Init(&shop);
        shop.totalSales = totals[i];
        CHECK(RoundTrip(&shop));
    }
    shop.totalSales = 1000000000;
    CHECK(!SushiShopSave_Pack(&shop, block));
    // 営業の日数（1日以上なら、前回の成績はその日）
    static const u32 days[] = { 1, 2, 9998, 9999 };
    for (i = 0; i < 4; i++)
    {
        SushiShop_Init(&shop);
        shop.daysCompleted = days[i] - 1;
        CHECK(RunDay(&shop, 77 + i, SUSHI_DIFFICULTY_NORMAL, 1));
        CHECK(shop.daysCompleted == days[i] && shop.lastDay.day == days[i]);
        CHECK(RoundTrip(&shop));
    }
    // 上限で止まった店は、さらに営業しても日は 9999 のまま
    CHECK(RunDay(&shop, 99, SUSHI_DIFFICULTY_EASY, 1) && shop.daysCompleted == 9999 && shop.lastDay.day == 9999 && RoundTrip(&shop));
    SushiShop_Init(&shop);
    shop.daysCompleted = 10000;
    CHECK(!SushiShopSave_Pack(&shop, block));
    // レシピの解放: 決まった順のすべての段階
    SushiShop_Init(&shop);
    CHECK(shop.balance.unlockOrder == SUSHI_UNLOCK_ORDER_FIXED);
    CHECK(RoundTrip(&shop));
    for (i = 0; i < SUSHI_UNLOCK_ORDER_LENGTH; i++)
    {
        shop.funds = 999999;
        CHECK(SushiShop_BuyRecipe(&shop, gSushiUnlockOrder[i]) == SUSHI_SHOP_BUY_OK);
        CHECK(SushiShopSave_Pack(&shop, block) && Get16(block, 18) == SushiShop_RecipeMask(&shop));
        CHECK(RoundTrip(&shop));
    }
    CHECK(SushiShop_RecipeMask(&shop) == SUSHI_KIND_MASK_ALL);
    // 自由な順の店（比較用の 6D の設定）は、どの組み合わせも残せる
    for (i = 0; i < 8; i++)
    {
        struct SushiShopBalance balance = gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_6D];
        u32 k;

        SushiShop_Init(&shop);
        CHECK(SushiShop_SetBalance(&shop, &balance));
        for (k = 0; k < 3; k++)
        {
            if (i & (1 << k))
                SushiShop_UnlockRecipe(&shop, gSushiUnlockOrder[k]);
        }
        CHECK(RoundTrip(&shop));
    }
    // 設備のすべての段階
    for (level0 = 0; level0 <= SUSHI_EQUIP_LEVEL_MAX; level0++)
    {
        for (level1 = 0; level1 <= SUSHI_EQUIP_LEVEL_MAX; level1++)
        {
            SushiShop_Init(&shop);
            shop.equipLevel[SUSHI_EQUIP_COUNTER] = level0;
            shop.equipLevel[SUSHI_EQUIP_SEATING] = level1;
            CHECK(SushiShopSave_Pack(&shop, block) && block[20] == level0 && block[21] == level1);
            CHECK(RoundTrip(&shop));
        }
    }
}

static void Test_LastDay(void)
{
    struct SushiShop shop, back;
    struct SushiReport before, after;
    u8 block[SIZE];
    u32 d, style;

    printf("Test_LastDay\n");
    // いろいろな難易度と操作で営業し、前回の成績をそのまま戻せる
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
    {
        for (style = 0; style < 3; style++)
        {
            SushiShop_Init(&shop);
            shop.funds = style == 2 ? 999999 : 5000;   // 資金の上限で入りきらない日も
            CHECK(RunDay(&shop, 31 * d + style, d, style));
            CHECK(SushiShopSave_Pack(&shop, block) && SushiShopSave_Unpack(block, &back) == SUSHI_SHOP_SAVE_OK);
            CHECK(SameSaved(&shop, &back));
            memset(&before, 0, sizeof(before));   // 詰め物もそろえて比べる
            memset(&after, 0, sizeof(after));
            CHECK(SushiShop_LastReport(&shop, &before) && SushiShop_LastReport(&back, &after));
            CHECK(memcmp(&before, &after, sizeof(before)) == 0);
            CHECK(back.lastDay.fundsAdded == shop.lastDay.fundsAdded && back.lastDay.fundsAfter == shop.lastDay.fundsAfter);
        }
    }
    // 資金の上限: 入りきらなかった日
    SushiShop_Init(&shop);
    shop.funds = 999000;
    CHECK(RunDay(&shop, 5, SUSHI_DIFFICULTY_NORMAL, 0));
    CHECK(shop.funds == 999999 && shop.lastDay.fundsAdded == 999 && shop.lastDay.totalSales > 999);
    CHECK(RoundTrip(&shop));
}

// ---- 異常なデータ ----
static void Test_Abnormal(void)
{
    u8 block[SIZE];
    struct SushiShop shop, copy;
    u32 i, bit;

    printf("Test_Abnormal\n");
    CHECK(SushiShopSave_Check(sGood) == SUSHI_SHOP_SAVE_OK);
    SushiShop_Init(&shop);
    shop.funds = 4321;
    copy = shop;
#define EXPECT(status) do { CHECK(SushiShopSave_Check(block) == (status)); CHECK(SushiShopSave_Unpack(block, &shop) == (status)); CHECK(memcmp(&shop, &copy, sizeof(shop)) == 0); } while (0)

    // 未初期化（すべて0）: 店のデータを持たない旧版のセーブ
    memset(block, 0, SIZE);
    EXPECT(SUSHI_SHOP_SAVE_EMPTY);
    CHECK(SushiShopSave_IsUsable(block));
    // 0 でない1バイトだけでも、旧版の0とは区別する
    for (i = 0; i < SIZE; i++)
    {
        memset(block, 0, SIZE);
        block[i] = 1;
        CHECK(SushiShopSave_Check(block) != SUSHI_SHOP_SAVE_EMPTY && SushiShopSave_Check(block) != SUSHI_SHOP_SAVE_OK);
    }
    // 不正な識別子
    memcpy(block, sGood, SIZE);
    block[0] = 's';
    EXPECT(SUSHI_SHOP_SAVE_FOREIGN);
    CHECK(!SushiShopSave_IsUsable(block));
    for (i = 0; i < 4; i++)   // 識別子は4バイトとも見る（CRC を付け直しても、ほかの形式）
    {
        memcpy(block, sGood, SIZE);
        block[i] ^= 0x20;
        Reseal(block);
        EXPECT(SUSHI_SHOP_SAVE_FOREIGN);
    }
    memset(block, 0xFF, SIZE);   // 消去したフラッシュと同じ値
    EXPECT(SUSHI_SHOP_SAVE_FOREIGN);
    // 未対応の版（新しい版）: 中身は見ない
    memcpy(block, sGood, SIZE);
    block[4] = 2;
    EXPECT(SUSHI_SHOP_SAVE_UNSUPPORTED);
    block[5] = 120;
    Reseal(block);
    EXPECT(SUSHI_SHOP_SAVE_UNSUPPORTED);
    block[4] = 255;
    EXPECT(SUSHI_SHOP_SAVE_UNSUPPORTED);
    CHECK(!SushiShopSave_IsUsable(block));
    // 版0、長さの違い
    memcpy(block, sGood, SIZE);
    block[4] = 0;
    Reseal(block);
    EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
    memcpy(block, sGood, SIZE);
    block[5] = 76;
    Reseal(block);
    EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
    // CRC の誤り
    memcpy(block, sGood, SIZE);
    block[6] ^= 1;
    EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
    // 1ビットだけ化けたブロックは、どこでも正しいとは読まない
    for (i = 0; i < SIZE; i++)
    {
        for (bit = 0; bit < 8; bit++)
        {
            memcpy(block, sGood, SIZE);
            block[i] ^= 1 << bit;
            CHECK(SushiShopSave_Check(block) != SUSHI_SHOP_SAVE_OK);
        }
    }
    // 不正な資金（CRC は正しい）
    memcpy(block, sGood, SIZE);
    Put32(block, 8, 1000000);
    Reseal(block);
    EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
    Put32(block, 8, 0xFFFFFFFF);
    Reseal(block);
    EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
    Put32(block, 8, 999999);
    Reseal(block);
    CHECK(SushiShopSave_Check(block) == SUSHI_SHOP_SAVE_OK);
    // 不正な累計売上と日数
    memcpy(block, sGood, SIZE);
    Put32(block, 12, 1000000000);
    Reseal(block);
    EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
    memcpy(block, sGood, SIZE);
    Put16(block, 16, 10000);
    Reseal(block);
    EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
    // 不正なレシピのビット
    static const u16 masks[] = { 0, 1, INITIAL_MASK | 1, SUSHI_KIND_BIT(SUSHI_KIND_MAGURO), SUSHI_KIND_BIT(SUSHI_KIND_TAMAGO),
                                 INITIAL_MASK | (1 << 6), INITIAL_MASK | 0x8000, 0xFFFF };
    for (i = 0; i < ARRAY_COUNT(masks); i++)
    {
        memcpy(block, sGood, SIZE);
        Put16(block, 18, masks[i]);
        Reseal(block);
        EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
    }
    // 解放の順と食い違う（決まった順で、いかが無いのにサーモンがある、など）
    {
        static const u16 bad[] = { INITIAL_MASK | SUSHI_KIND_BIT(SUSHI_KIND_SALMON),
                                   INITIAL_MASK | SUSHI_KIND_BIT(SUSHI_KIND_MENEGI),
                                   INITIAL_MASK | SUSHI_KIND_BIT(SUSHI_KIND_IKA) | SUSHI_KIND_BIT(SUSHI_KIND_MENEGI),
                                   INITIAL_MASK | SUSHI_KIND_BIT(SUSHI_KIND_SALMON) | SUSHI_KIND_BIT(SUSHI_KIND_MENEGI) };
        for (i = 0; i < ARRAY_COUNT(bad); i++)
        {
            memcpy(block, sGood, SIZE);
            CHECK(block[26] == SUSHI_UNLOCK_ORDER_FIXED);
            Put16(block, 18, bad[i]);
            Reseal(block);
            EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
            block[26] = SUSHI_UNLOCK_ORDER_FREE;   // 自由な順の店なら正しい
            Reseal(block);
            CHECK(SushiShopSave_Check(block) == SUSHI_SHOP_SAVE_OK);
        }
    }
    // 不正な設備の段階と予約の設備
    for (i = 0; i < 4; i++)
    {
        memcpy(block, sGood, SIZE);
        block[20 + i] = i < 2 ? 3 : 1;
        Reseal(block);
        EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
    }
    // 不正な経営の設定
    for (i = 0; i < 4; i++)
    {
        static const u8 limit[4] = { SUSHI_PRICE_TABLE_COUNT, SUSHI_UNLOCK_PRICES_COUNT, SUSHI_UNLOCK_ORDER_COUNT, SUSHI_ARRIVAL_COUNT };

        memcpy(block, sGood, SIZE);
        block[24 + i] = limit[i];
        Reseal(block);
        EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
    }
    // 予約の部分が0でない
    for (i = 76; i < SIZE; i++)
    {
        memcpy(block, sGood, SIZE);
        block[i] = 1;
        Reseal(block);
        EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
    }
    memcpy(block, sGood, SIZE);
    block[31] = 1;
    Reseal(block);
    EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
}

// 前回の成績が壊れている（CRC は正しい）
static void Test_BadLastDay(void)
{
    u8 block[SIZE];
    struct SushiShop shop, copy;

    printf("Test_BadLastDay\n");
    SushiShop_Init(&shop);
    copy = shop;
    CHECK(Get16(sGood, 16) > 0 && (sGood[28] & 0x80) && Get16(sGood, 34) > 0);
#define BAD(stmt) do { memcpy(block, sGood, SIZE); stmt; Reseal(block); EXPECT(SUSHI_SHOP_SAVE_CORRUPT); } while (0)
    BAD(block[28] = 0);                                          // 営業した店なのに記録なし（残りの項目は0でない）
    BAD(memset(&block[28], 0, 48));                              // 営業した店なのに記録が空
    BAD(block[28] = 0x80 | SUSHI_RANK_COUNT);                    // 評価が範囲外
    BAD(block[28] |= 0x40);                                      // 使っていないビット
    BAD(block[29] = SUSHI_DIFFICULTY_COUNT);                     // 難易度が範囲外
    BAD(block[30] ^= 1);                                         // 達成率が数と合わない
    BAD(Put16(block, 32, Get16(block, 16) + 1));                 // 前回の日が、完了した日数と合わない
    BAD(Put16(block, 32, 0));
    BAD(Put16(block, 36, Get16(block, 34) + 1));                 // 会計が来店より多い
    BAD(Put16(block, 44, Get16(block, 34) + 1));                 // 時間切れが来店より多い
    BAD(Put16(block, 48, Get16(block, 34) + 1));                 // 未完了が来店より多い
    BAD(Put16(block, 40, Get16(block, 38) + 1));                 // 提供が注文より多い
    BAD(Put16(block, 50, Get16(block, 40) + 1));                 // 最大コンボが提供より多い
    BAD(Put16(block, 74, Get16(block, 50) + 1));                 // 閉店のコンボが最大コンボより多い
    BAD(Put32(block, 54, 1000000));                              // 基本売上が範囲外
    BAD(Put32(block, 58, 0xFFFFFFFF));                           // ボーナスが範囲外（足して回り込む値）
    BAD((Put32(block, 54, 600000), Put32(block, 58, 400000)));   // 合計が1日の上限を超える
    BAD(Put32(block, 66, Get32(block, 54) + Get32(block, 58) + Get32(block, 62) + 1));   // 入った額が売上より多い
    BAD(Put32(block, 70, 1000000));                              // そのあとの資金が範囲外
    BAD(Put32(block, 70, Get32(block, 66) - 1));                 // そのあとの資金が、入った額より少ない
    // ほかの確かめに頼らず、1つの条件だけが外れるデータ（達成率や和は合わせる）
    {
        u32 visitors = Get16(sGood, 34), completed = Get16(sGood, 36);
        u32 expected = completed * 100 / visitors;

        CHECK(visitors > 0);
        BAD((Put16(block, 36, visitors + 1), block[30] = (visitors + 1) * 100 / visitors));   // 会計が来店より多い
        BAD(block[30] = expected > 0 ? expected - 1 : 1);                                       // 達成率が数と合わない（100以下）
        BAD((Put32(block, 54, Get32(block, 54) + Get32(block, 58) + 1), Put32(block, 58, 0xFFFFFFFF)));   // コンボボーナスが範囲外（和は元のまま）
        BAD((Put32(block, 54, Get32(block, 54) + Get32(block, 62) + 1), Put32(block, 62, 0xFFFFFFFF)));   // スピードボーナスが範囲外（和は元のまま）
        BAD((Put16(block, 16, SUSHI_SHOP_DAYS_MAX + 1), Put16(block, 32, SUSHI_SHOP_DAYS_MAX + 1)));         // 日数が上限を1つ超える（前回の日も合わせる）
    }
    // 0日の店に記録がある
    {
        u8 fresh[SIZE];

        SushiShop_Init(&shop);
        CHECK(SushiShopSave_Pack(&shop, fresh));
        memcpy(block, fresh, SIZE);
        memcpy(&block[28], &sGood[28], 48);
        Reseal(block);
        EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
        memcpy(block, fresh, SIZE);
        memcpy(&block[28], &sGood[28], 48);
        Put16(block, 32, 0);   // 前回の日も0（日数と合う）でも、0日の店に記録はない
        Reseal(block);
        EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
        memcpy(block, fresh, SIZE);
        block[34] = 1;   // 記録なしのはずが、中身がある
        Reseal(block);
        EXPECT(SUSHI_SHOP_SAVE_CORRUPT);
    }
}

// 切り詰められたデータ（途中から後ろが0、または消去された値）
static void Test_Truncated(void)
{
    u8 block[SIZE];
    struct SushiShop shop, copy;
    u32 cut, tail = 0;

    printf("Test_Truncated\n");
    SushiShop_Init(&shop);
    copy = shop;
    for (cut = 1; cut < SIZE; cut++)
    {
        memcpy(block, sGood, SIZE);
        memset(&block[cut], 0, SIZE - cut);
        if (memcmp(block, sGood, SIZE) == 0)
        {
            tail++;   // 後ろがもともと0（予約など）で、切っても同じ中身
            continue;
        }
        CHECK(SushiShopSave_Check(block) != SUSHI_SHOP_SAVE_OK && SushiShopSave_Check(block) != SUSHI_SHOP_SAVE_EMPTY);
        CHECK(SushiShopSave_Unpack(block, &shop) != SUSHI_SHOP_SAVE_OK && memcmp(&shop, &copy, sizeof(shop)) == 0);
        memcpy(block, sGood, SIZE);
        memset(&block[cut], 0xFF, SIZE - cut);
        CHECK(SushiShopSave_Check(block) != SUSHI_SHOP_SAVE_OK && SushiShopSave_Check(block) != SUSHI_SHOP_SAVE_EMPTY);
    }
    CHECK(tail == 5);   // 75（閉店のときのコンボの上位）と 76〜79（予約）
}

// ランダムなデータ: 正しいと読むことはなく、店も変えない
static void Test_Random(void)
{
    u8 block[SIZE];
    struct SushiShop shop, copy;
    u32 n, i, ok = 0, empty = 0, counts[5] = {0};

    printf("Test_Random\n");
    SushiShop_Init(&shop);
    copy = shop;
    for (n = 0; n < 200000; n++)
    {
        enum SushiShopSaveStatus status;

        for (i = 0; i < SIZE; i++)
            block[i] = Rand();
        if (n % 2)
        {
            memcpy(block, "SUSH", 4);   // 識別子と版と長さだけ合っている
            block[4] = 1;
            block[5] = 80;
        }
        if (n % 4 == 3)
            Reseal(block);              // CRC も合っている（中身はでたらめ）
        status = SushiShopSave_Check(block);
        counts[status]++;
        ok += status == SUSHI_SHOP_SAVE_OK;
        empty += status == SUSHI_SHOP_SAVE_EMPTY;
        CHECK(SushiShopSave_Unpack(block, &shop) == status);
        if (status != SUSHI_SHOP_SAVE_OK)
            CHECK(memcmp(&shop, &copy, sizeof(shop)) == 0);
        else
            shop = copy;
    }
    CHECK(ok == 0 && empty == 0);
    printf("  random: corrupt %u, foreign %u, unsupported %u\n", counts[SUSHI_SHOP_SAVE_CORRUPT], counts[SUSHI_SHOP_SAVE_FOREIGN], counts[SUSHI_SHOP_SAVE_UNSUPPORTED]);
    // 正しいブロックの1か所をでたらめにしても、正しいと読むのは同じ値に戻ったときだけ
    for (n = 0; n < 100000; n++)
    {
        u32 at = Rand() % SIZE;
        u8 value = Rand();

        memcpy(block, sGood, SIZE);
        block[at] = value;
        CHECK((SushiShopSave_Check(block) == SUSHI_SHOP_SAVE_OK) == (value == sGood[at]));
    }
}

// ---- 保存ブロックと RAM の店のつなぎ ----
static void Test_OpenCommit(void)
{
    u8 block[SIZE], synced[SIZE], before[SIZE];
    struct SushiShop shop, other;
    u32 status;

    printf("Test_OpenCommit\n");
    // 店のデータが無いセーブ: 新しい店を始め、ブロック（RAM）に書く
    memset(block, 0, SIZE);
    memset(synced, 0, SIZE);
    memset(&shop, 0, sizeof(shop));
    CHECK(SushiShopSave_Open(&shop, block, synced) == SUSHI_SHOP_SAVE_EMPTY);
    CHECK(SushiShop_IsReady(&shop) && shop.funds == 0 && shop.daysCompleted == 0);
    CHECK(SushiShopSave_Check(block) == SUSHI_SHOP_SAVE_OK && memcmp(block, synced, SIZE) == 0);
    // 以後は同じブロックなので、RAM の店をそのまま使う
    shop.lastTicket = 9;
    CHECK(SushiShopSave_Open(&shop, block, synced) == SUSHI_SHOP_SAVE_OK && shop.lastTicket == 9);
    // 変えたら書く
    shop.funds = 1234;
    CHECK(SushiShopSave_Commit(&shop, block, synced) && Get32(block, 8) == 1234 && memcmp(block, synced, SIZE) == 0);
    // ほかのセーブを読み込んだ（ブロックが変わった）: 読み直す
    SushiShop_Init(&other);
    other.funds = 777;
    CHECK(SushiShopSave_Pack(&other, block));
    CHECK(SushiShopSave_Open(&shop, block, synced) == SUSHI_SHOP_SAVE_OK && shop.funds == 777 && shop.lastTicket == 0);
    // 新しい冒険（ブロックが0）: RAM に前の店が残っていても、新しい店にする
    memset(block, 0, SIZE);
    CHECK(SushiShopSave_Open(&shop, block, synced) == SUSHI_SHOP_SAVE_EMPTY && shop.funds == 0);
    // 読めないデータ: 1バイトも変えない。店は使えない。Commit も書かない
    static const u32 kinds[] = { SUSHI_SHOP_SAVE_UNSUPPORTED, SUSHI_SHOP_SAVE_CORRUPT, SUSHI_SHOP_SAVE_FOREIGN };
    for (status = 0; status < 3; status++)
    {
        memcpy(block, sGood, SIZE);
        if (kinds[status] == SUSHI_SHOP_SAVE_UNSUPPORTED)
            block[4] = 2;
        else if (kinds[status] == SUSHI_SHOP_SAVE_CORRUPT)
            block[9] ^= 0x10;
        else
            block[0] = 0;
        memcpy(before, block, SIZE);
        SushiShop_Init(&shop);
        shop.funds = 5000;
        CHECK(SushiShopSave_Open(&shop, block, synced) == kinds[status]);
        CHECK(memcmp(block, before, SIZE) == 0 && !SushiShop_IsReady(&shop));
        CHECK(!SushiShopSave_IsUsable(block));
        SushiShop_Init(&shop);
        shop.funds = 5000;
        CHECK(!SushiShopSave_Commit(&shop, block, synced) && memcmp(block, before, SIZE) == 0);
        // 店を始めていない状態では、買えず、営業も始められない
        CHECK(SushiShop_BeginDay(&other) != 0);   // 正しい店はふつうに始められる（比べるため）
        memset(&shop, 0, sizeof(shop));
        CHECK(SushiShop_BeginDay(&shop) == 0 && SushiShop_BuyRecipe(&shop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_INVALID);
    }
    // 壊れた RAM の店（範囲外の資金）は書かない
    memcpy(block, sGood, SIZE);
    memcpy(synced, sGood, SIZE);
    SushiShop_Init(&shop);
    shop.funds = 2000000;
    CHECK(!SushiShopSave_Commit(&shop, block, synced) && memcmp(block, sGood, SIZE) == 0);
    CHECK(!SushiShopSave_Commit(&shop, NULL, synced) && !SushiShopSave_Commit(&shop, block, NULL));
    CHECK(SushiShopSave_Open(NULL, block, synced) == SUSHI_SHOP_SAVE_CORRUPT);
}

// ---- 経営のロジック ----
// フラッシュの写しとレポート・リセットを表す
static u8 sFlash[SIZE], sBlock[SIZE], sSynced[SIZE];
static struct SushiShop sShop;
static void Report(void) { memcpy(sFlash, sBlock, SIZE); }
static void PowerCycle(void)
{
    memset(&sShop, 0, sizeof(sShop));
    memset(sSynced, 0, SIZE);
    memcpy(sBlock, sFlash, SIZE);   // つづきから: レポートのときの SaveBlock3 に戻る
}
static void Enter(void) { CHECK(SushiShopSave_Open(&sShop, sBlock, sSynced) <= SUSHI_SHOP_SAVE_EMPTY); }

static void Test_Logic(void)
{
    static struct SushiGame g;
    struct SushiShop copy;
    struct SushiReport report;
    u32 ticket, funds, total;

    printf("Test_Logic\n");
    memset(sFlash, 0, SIZE);
    PowerCycle();
    Enter();
    // 営業して反映（ゲームと同じく、反映したら書く）、レポート、電源を入れ直す
    CHECK(RunDay(&sShop, 11, SUSHI_DIFFICULTY_NORMAL, 0) && SushiShopSave_Commit(&sShop, sBlock, sSynced));
    copy = sShop;
    Report();
    PowerCycle();
    CHECK(!SushiShop_IsReady(&sShop));
    Enter();
    CHECK(SameSaved(&sShop, &copy) && sShop.daysCompleted == 1 && sShop.funds == copy.funds && sShop.funds > 0);
    // 戻した店で、ふつうに営業できる（番号は1から出し直す）
    funds = sShop.funds;
    total = sShop.totalSales;
    ticket = SushiShop_BeginDay(&sShop);
    CHECK(ticket != 0);
    PlayDay(&g, &report, 12, SUSHI_DIFFICULTY_NORMAL, 0);
    CHECK(SushiShop_ApplyReport(&sShop, &report, ticket) == SUSHI_SHOP_APPLIED);
    CHECK(sShop.funds == funds + report.totalSales && sShop.totalSales == total + report.totalSales && sShop.daysCompleted == 2);
    SushiShopSave_Commit(&sShop, sBlock, sSynced);
    // 売上の二重の反映: 同じ結果をもう一度反映しても、保存して戻したあとでも、受け付けない
    CHECK(SushiShop_ApplyReport(&sShop, &report, ticket) == SUSHI_SHOP_REJECT_TICKET);
    Report();
    PowerCycle();
    Enter();
    CHECK(SushiShop_ApplyReport(&sShop, &report, ticket) == SUSHI_SHOP_REJECT_TICKET);
    CHECK(SushiShop_ApplyReport(&sShop, &report, 0) == SUSHI_SHOP_REJECT_TICKET);
    CHECK(sShop.daysCompleted == 2 && sShop.funds == funds + report.totalSales);
    // 営業の途中の状態は保存しない: 営業を始めて（番号あり）書いても、戻すと番号は無い
    ticket = SushiShop_BeginDay(&sShop);
    CHECK(SushiShopSave_Commit(&sShop, sBlock, sSynced));
    copy = sShop;
    memset(&sShop, 0, sizeof(sShop));
    memset(sSynced, 0, SIZE);
    Enter();
    CHECK(sShop.openTicket == 0 && SushiShop_ApplyReport(&sShop, &report, ticket) == SUSHI_SHOP_REJECT_TICKET);
    CHECK(SameSaved(&sShop, &copy));

    // 材料と設備: 買って保存、戻すと買い済み、もう一度は買えない
    sShop.funds = 999999;
    CHECK(SushiShop_BuyRecipe(&sShop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_OK && SushiShopSave_Commit(&sShop, sBlock, sSynced));
    CHECK(SushiShop_Upgrade(&sShop, SUSHI_EQUIP_COUNTER) == SUSHI_SHOP_BUY_OK && SushiShopSave_Commit(&sShop, sBlock, sSynced));
    CHECK(SushiShop_Upgrade(&sShop, SUSHI_EQUIP_COUNTER) == SUSHI_SHOP_BUY_OK && SushiShopSave_Commit(&sShop, sBlock, sSynced));
    copy = sShop;
    Report();
    PowerCycle();
    Enter();
    CHECK(SameSaved(&sShop, &copy));
    CHECK(SushiShop_BuyRecipe(&sShop, SUSHI_KIND_IKA) == SUSHI_SHOP_BUY_OWNED && sShop.funds == copy.funds);
    CHECK(SushiShop_EquipmentLevel(&sShop, SUSHI_EQUIP_COUNTER) == 2 && SushiShop_Upgrade(&sShop, SUSHI_EQUIP_COUNTER) == SUSHI_SHOP_BUY_OWNED);
    CHECK(SushiShop_EquipmentLevel(&sShop, SUSHI_EQUIP_SEATING) == 0);
    // 戻した店の営業の値は、元の店と同じ（設備・解放・設定）
    {
        struct SushiDifficultyParams a, b;

        CHECK(SushiShop_MakeParams(&sShop, SUSHI_DIFFICULTY_NORMAL, &a) && SushiShop_MakeParams(&copy, SUSHI_DIFFICULTY_NORMAL, &b));
        CHECK(memcmp(&a, &b, sizeof(a)) == 0);
    }
    // 保存のあとに買って、また保存
    CHECK(SushiShop_BuyRecipe(&sShop, SUSHI_KIND_SALMON) == SUSHI_SHOP_BUY_OK && SushiShopSave_Commit(&sShop, sBlock, sSynced));
    CHECK(SushiShop_Upgrade(&sShop, SUSHI_EQUIP_SEATING) == SUSHI_SHOP_BUY_OK && SushiShopSave_Commit(&sShop, sBlock, sSynced));
    copy = sShop;
    Report();
    PowerCycle();
    Enter();
    CHECK(SameSaved(&sShop, &copy) && SushiShop_IsRecipeUnlocked(&sShop, SUSHI_KIND_SALMON) && SushiShop_EquipmentLevel(&sShop, SUSHI_EQUIP_SEATING) == 1);

    // 保存せずに営業・購入して電源を切ると、最後のレポートの店に戻る
    CHECK(RunDay(&sShop, 13, SUSHI_DIFFICULTY_EASY, 0) && SushiShopSave_Commit(&sShop, sBlock, sSynced));
    CHECK(SushiShop_BuyRecipe(&sShop, SUSHI_KIND_MENEGI) == SUSHI_SHOP_BUY_OK && SushiShopSave_Commit(&sShop, sBlock, sSynced));
    CHECK(!SameSaved(&sShop, &copy));
    PowerCycle();
    Enter();
    CHECK(SameSaved(&sShop, &copy) && !SushiShop_IsRecipeUnlocked(&sShop, SUSHI_KIND_MENEGI));

    // スコアアタックとの独立: スコアアタックの営業とハイスコアは、保存ブロックを変えない
    {
        struct SushiRecord record;
        u8 before[SIZE];

        memcpy(before, sBlock, SIZE);
        SushiRecord_Init(&record);
        PlayDay(&g, &report, 21, SUSHI_DIFFICULTY_NORMAL, 0);
        report.mode = SUSHI_MODE_SCORE_ATTACK;
        CHECK(SushiRecord_Submit(&record, &report));
        CHECK(SushiShop_ApplyReport(&sShop, &report, sShop.openTicket) != SUSHI_SHOP_APPLIED);
        CHECK(memcmp(before, sBlock, SIZE) == 0 && SameSaved(&sShop, &copy));
        // 店の保存と復元は、ハイスコアを変えない
        Report();
        PowerCycle();
        Enter();
        CHECK(SushiRecord_Best(&record, SUSHI_DIFFICULTY_NORMAL) == report.totalSales);
    }
}

// 決まった店の、決まったバイト列（形式を固定する。将来の版でもこの版1の読み方は変えない）
static void GoldenShop(struct SushiShop *shop)
{
    struct SushiShopDayResult *d = &shop->lastDay;

    SushiShop_Init(shop);
    shop->funds = 123456;
    shop->totalSales = 7654321;
    shop->daysCompleted = 42;
    shop->recipeUnlocked[SUSHI_KIND_IKA] = TRUE;
    shop->equipLevel[SUSHI_EQUIP_COUNTER] = 2;
    shop->equipLevel[SUSHI_EQUIP_SEATING] = 1;
    d->valid = TRUE;
    d->day = 42;
    d->rank = SUSHI_RANK_A;
    d->difficulty = SUSHI_DIFFICULTY_NORMAL;
    d->stats.visitors = 30;
    d->stats.completed = 27;
    d->achievement = 90;
    d->stats.sushiOrdered = 70;
    d->stats.sushiServed = 66;
    d->stats.mistakes = 2;
    d->stats.timeouts = 3;
    d->stats.discarded = 1;
    d->stats.unfinished = 0;
    d->stats.maxCombo = 25;
    d->stats.leftover = 4;
    d->stats.combo = 9;
    d->stats.sales = 4350;
    d->stats.comboBonus = 600;
    d->stats.speedBonus = 230;
    d->totalSales = 5180;
    d->fundsAdded = 5180;
    d->fundsAfter = 130000;
}

static const u8 sGolden[SIZE] =
{
    0x53, 0x55, 0x53, 0x48, 0x01, 0x50, 0x16, 0x21, 0x40, 0xE2, 0x01, 0x00, 0xB1, 0xCB, 0x74, 0x00,
    0x2A, 0x00, 0x1A, 0x00, 0x02, 0x01, 0x00, 0x00, 0x01, 0x01, 0x01, 0x01, 0x84, 0x01, 0x5A, 0x00,
    0x2A, 0x00, 0x1E, 0x00, 0x1B, 0x00, 0x46, 0x00, 0x42, 0x00, 0x02, 0x00, 0x03, 0x00, 0x01, 0x00,
    0x00, 0x00, 0x19, 0x00, 0x04, 0x00, 0xFE, 0x10, 0x00, 0x00, 0x58, 0x02, 0x00, 0x00, 0xE6, 0x00,
    0x00, 0x00, 0x3C, 0x14, 0x00, 0x00, 0xD0, 0xFB, 0x01, 0x00, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00
};

static void Test_Golden(void)
{
    struct SushiShop shop, back;
    u8 block[SIZE];
    static const u8 text[] = "123456789";

    printf("Test_Golden\n");
    CHECK(SushiShopSave_Crc16(text, 9) == 0x29B1);   // CRC-16/CCITT-FALSE の確認値
    GoldenShop(&shop);
    CHECK(SushiShopSave_Pack(&shop, block));
    CHECK(memcmp(block, sGolden, SIZE) == 0);
    CHECK(SushiShopSave_Unpack(sGolden, &back) == SUSHI_SHOP_SAVE_OK && SameSaved(&shop, &back));
}

int main(void)
{
    struct SushiShop shop;

    GrownShop(&shop, 6);
    if (!SushiShopSave_Pack(&shop, sGood) || !shop.lastDay.valid || shop.daysCompleted != 6)
    {
        printf("setup failed\n");
        return 1;
    }
    Test_Golden();
    Test_Format();
    Test_Bounds();
    Test_LastDay();
    Test_Abnormal();
    Test_BadLastDay();
    Test_Truncated();
    Test_Random();
    Test_OpenCommit();
    Test_Logic();
    printf("%u checks, %u failures\n", sChecks, sFailures);
    return sFailures != 0;
}
