// Phase 6E: 経営の釣り合い（売値・材料の解放の値段と順・来店の間隔の倍率）の比較（合否は判定しない。値は変えない）。
//   sh tools/sushi/host_test/balance_compare.sh [1日の比較の営業回数（省略時 300）] [経営の試行回数（省略時 100）]
//
// 1. 1日の営業の比較: 解放の8通り × 設備（調理台・客席 1/1、3/1、1/3、3/3）× 来店の倍率 A/B/C × 2難易度 × 操作4種を、
//    同じシード 1〜N で流す。売値は営業の流れ（来店・注文・提供・時間切れ・乱数）を変えないので、1回の営業から、
//    標準（Phase 5）の売値と 6E の案の売値の両方の売上を、提供と会計ごとに数える（PlayDay）。
// 2. 経営の比較: 資金0円の新しい店から、決めた方針で買い物をしながら営業を続け、全材料・全設備をそろえるまでを数える。
//    設定（6D 標準、6E の案の自由な順・決まった順 × 来店 A/B/C）× 方針 × 2難易度 × 操作4種。試行 t の d 日目のシードは
//    1 + t*1000 + d で、条件の違いだけが比べられるよう、どの条件も同じシードの並びを使う。
//
// 自動操作は人と違い、読み違い・迷い・疲れがない。結果は人の腕前と同じではない（報告書ではボットの結果として分けて扱う）。
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sushi/sushi_result.h"
#include "sushi/sushi_shop.h"
#include "sushi_bot.h"

struct Style { const char *name; u16 interval, reaction, slip; };
static const struct Style sStyles[] =
{
    { "高速（6f、反応5f）", 6, 5, 0 },
    { "通常（12f、反応15f）", 12, 15, 0 },
    { "低速（24f、反応45f）", 24, 45, 0 },
    { "ミスあり（12f、反応15f、押し間違い10%）", 12, 15, 10 },
};
#define STYLES ARRAY_COUNT(sStyles)
static const char *const sDiffs[] = { "やさしい", "ふつう" };
static const char *const sKindShort[SUSHI_KIND_COUNT] = { "", "ま", "サ", "い", "た", "め" };
static const char *const sArrivalNames[SUSHI_ARRIVAL_COUNT] = { "A", "B", "C" };
static const u8 sBuyable[3] = { SUSHI_KIND_IKA, SUSHI_KIND_SALMON, SUSHI_KIND_MENEGI };   // 決まった順と同じ並び
#define PRICES SUSHI_PRICE_TABLE_COUNT

#define MAX_RUNS 1000

// ---- 1日の営業 ----
struct Day
{
    u32 total[PRICES];     // 最終売上（基本＋コンボ＋スピード）を、表ごとに数えたもの
    u32 sales[PRICES];     // 基本売上
    u16 visitors, completed, timeouts, mistakes, served;
    u8 rank, achievement;
    u32 blocked;           // 来店の時刻なのに満席で待たせたフレーム
    u32 waiting;           // 注文して待つ客の人数をフレームごとに足したもの
    u32 frames;
};

static void PlayDay(struct Day *r, u32 seed, u32 d, const struct Style *st, const struct SushiShop *shop)
{
    static struct SushiGame g;
    struct SushiDifficultyParams p;
    struct SushiBot bot;
    struct SushiReport rep;
    u32 pending[PRICES][SUSHI_SEATS], combo[PRICES], speed[PRICES];
    u8 prev[SUSHI_SEATS];
    u32 t, s;

    if (!SushiShop_MakeParams(shop, d, &p))
    {
        printf("営業の値を作れない\n");
        exit(1);
    }
    SushiLogic_InitWithParams(&g, seed, d, &p);
    SushiBot_Init(&bot, st->interval, st->reaction, st->slip, seed);
    memset(r, 0, sizeof(*r));
    memset(pending, 0, sizeof(pending));
    memset(combo, 0, sizeof(combo));
    memset(speed, 0, sizeof(speed));
    for (s = 0; s < SUSHI_SEATS; s++)
        prev[s] = g.seat[s].state;
    while (g.phase == SUSHI_PHASE_PLAYING)
    {
        u32 empty = 0, combo0 = g.stats.combo;

        SushiLogic_Step(&g, SushiBot_NextKeys(&bot, &g));
        r->frames++;
        if ((g.events & SUSHI_EV_SERVED) && g.eventArg2 < SUSHI_SEATS)
            for (t = 0; t < PRICES; t++)
                pending[t][g.eventArg2] += Sushi_SalePrice(t, g.eventKind) * Sushi_ComboBonusPercent(combo0 + 1) / 100;   // 提供の時点の連続数（同じフレームの時間切れで0に戻る前）
        for (s = 0; s < SUSHI_SEATS; s++)
        {
            const struct SushiCustomer *c = &g.seat[s];

            empty += c->state == SUSHI_SEAT_EMPTY;
            r->waiting += c->state == SUSHI_SEAT_WAITING;
            if (c->state == SUSHI_SEAT_COMPLETED && prev[s] != SUSHI_SEAT_COMPLETED)
            {
                for (t = 0; t < PRICES; t++)
                {
                    u32 i, price = 0;

                    for (i = 0; i < c->orderCount; i++)
                        price += Sushi_SalePrice(t, c->order[i]);
                    r->sales[t] += price;
                    combo[t] += pending[t][s];
                    if (c->speedBonus > 0)
                        speed[t] += price * SUSHI_SPEED_BONUS_PERCENT / 100;
                    pending[t][s] = 0;
                }
            }
            if (c->state != SUSHI_SEAT_WAITING && c->state != SUSHI_SEAT_COMPLETED)
                for (t = 0; t < PRICES; t++)
                    pending[t][s] = 0;
            prev[s] = c->state;
        }
        if (g.arrivalTimer == 0 && empty == 0 && !SushiLogic_LastOrderPassed(&g))
            r->blocked++;
    }
    SushiReport_Make(&rep, &g);
    for (t = 0; t < PRICES; t++)
        r->total[t] = r->sales[t] + combo[t] + speed[t];
    // 数え直した額は、営業そのものの売上と一致しなければならない（数え方の誤りを見逃さない）
    if (r->total[p.priceTable] != rep.totalSales || r->sales[p.priceTable] != g.stats.sales)
    {
        printf("売上の数え直しが合わない（%u と %u）\n", r->total[p.priceTable], rep.totalSales);
        exit(1);
    }
    r->visitors = g.stats.visitors;
    r->completed = g.stats.completed;
    r->timeouts = g.stats.timeouts;
    r->mistakes = g.stats.mistakes;
    r->served = g.stats.sushiServed;
    r->rank = rep.rank;
    r->achievement = rep.achievement;
}

static int CompareU32(const void *a, const void *b)
{
    u32 x = *(const u32 *)a, y = *(const u32 *)b;
    return x < y ? -1 : x > y;
}

static u32 Percentile(const u32 *sorted, u32 n, u32 pct)
{
    u32 i = (n - 1) * pct / 100;
    return sorted[i];
}

struct Summary
{
    double mean[PRICES], unit[PRICES], visitors, achievement, timeouts, mistakes, blocked, waiting;
    u32 median[PRICES], p10[PRICES], p90[PRICES], ranks[SUSHI_RANK_COUNT];
};

static void Measure(struct Summary *s, u32 n, u32 d, const struct Style *st, const struct SushiShop *shop)
{
    static struct Day r;
    static u32 totals[PRICES][MAX_RUNS];
    double served = 0, sales[PRICES] = { 0 };
    u32 i, t;

    memset(s, 0, sizeof(*s));
    for (i = 0; i < n; i++)
    {
        PlayDay(&r, i + 1, d, st, shop);
        for (t = 0; t < PRICES; t++)
        {
            totals[t][i] = r.total[t];
            s->mean[t] += r.total[t];
            sales[t] += r.sales[t];
        }
        served += r.served;
        s->visitors += r.visitors;
        s->achievement += r.achievement;
        s->timeouts += r.timeouts;
        s->mistakes += r.mistakes;
        s->blocked += r.blocked;
        s->waiting += (double)r.waiting / r.frames;
        s->ranks[r.rank]++;
    }
    for (t = 0; t < PRICES; t++)
    {
        qsort(totals[t], n, sizeof(u32), CompareU32);
        s->median[t] = n % 2 ? totals[t][n / 2] : (totals[t][n / 2 - 1] + totals[t][n / 2]) / 2;
        s->p10[t] = Percentile(totals[t], n, 10);
        s->p90[t] = Percentile(totals[t], n, 90);
        s->mean[t] /= n;
        s->unit[t] = served > 0 ? sales[t] / served : 0;   // 提供した1貫の平均の売値（基本売上 ÷ 提供した貫数）
    }
    s->visitors /= n; s->achievement /= n; s->timeouts /= n; s->mistakes /= n; s->blocked /= n; s->waiting /= n;
}

static void NewShop(struct SushiShop *shop, const struct SushiShopBalance *b)
{
    memset(shop, 0, sizeof(*shop));
    SushiShop_Prepare(shop);
    if (!SushiShop_SetBalance(shop, b))
    {
        printf("設定が範囲外\n");
        exit(1);
    }
}

static void StateName(char *buf, u32 state)
{
    u32 i;

    strcpy(buf, "ま・た");
    for (i = 0; i < 3; i++)
        if (state & (1 << i))
        {
            strcat(buf, "・");
            strcat(buf, sKindShort[sBuyable[i]]);
        }
}

// ---- 経営 ----
enum { ITEM_IKA, ITEM_SALMON, ITEM_MENEGI, ITEM_COUNTER, ITEM_SEATING, ITEM_KINDS };
static const char *const sItemNames[ITEM_KINDS] = { "い", "サ", "め", "調", "席" };

enum Policy
{
    POLICY_MATERIALS,   // 材料を先に（安い材料から）。次に調理台、客席
    POLICY_COUNTER,     // 調理台を最大まで。次に材料（安い順）、客席
    POLICY_SEATING,     // 客席を最大まで。次に材料（安い順）、調理台
    POLICY_CHEAP,       // 買えるもののうち、いちばん安いもの
    POLICY_ALTERNATE,   // 材料と設備を交互に（設備は次の段階の安い方）
    POLICY_EXPENSIVE,   // 売値の高い材料から（めねぎ → サーモン → いか）。自由な順でだけ意味がある
    POLICY_COUNT,
};
static const char *const sPolicyNames[POLICY_COUNT] = { "材料優先", "調理台優先", "客席優先", "安い順", "交互", "売値の高い材料から" };

static u32 ItemPrice(const struct SushiShop *shop, u32 item)
{
    if (item <= ITEM_MENEGI)
        return SushiShop_RecipePrice(shop, sBuyable[item]);
    return SushiShop_UpgradePrice(shop, item == ITEM_COUNTER ? SUSHI_EQUIP_COUNTER : SUSHI_EQUIP_SEATING);
}

// 買えば済む（もう持っていない、最大ではない）。決まった順で「まだ」のものは、今は選べない
static bool32 ItemOpen(const struct SushiShop *shop, u32 item)
{
    enum SushiShopBuy r = item <= ITEM_MENEGI ? SushiShop_CheckBuy(shop, sBuyable[item])
                        : SushiShop_CheckUpgrade(shop, item == ITEM_COUNTER ? SUSHI_EQUIP_COUNTER : SUSHI_EQUIP_SEATING);
    return r == SUSHI_SHOP_BUY_OK || r == SUSHI_SHOP_BUY_NO_FUNDS;
}

static u32 CheapestMaterial(const struct SushiShop *shop, bool32 expensiveFirst)
{
    u32 i, best = ITEM_KINDS;

    for (i = ITEM_IKA; i <= ITEM_MENEGI; i++)
    {
        if (!ItemOpen(shop, i))
            continue;
        if (best == ITEM_KINDS)
            best = i;
        else if (expensiveFirst ? SushiShop_SalePrice(shop, sBuyable[i]) > SushiShop_SalePrice(shop, sBuyable[best])
                                : ItemPrice(shop, i) < ItemPrice(shop, best))
            best = i;
    }
    return best;
}

static u32 CheapestEquipment(const struct SushiShop *shop)
{
    bool32 c = ItemOpen(shop, ITEM_COUNTER), s = ItemOpen(shop, ITEM_SEATING);

    if (c && s)
        return ItemPrice(shop, ITEM_SEATING) < ItemPrice(shop, ITEM_COUNTER) ? ITEM_SEATING : ITEM_COUNTER;
    return c ? ITEM_COUNTER : s ? ITEM_SEATING : ITEM_KINDS;
}

// 次に買うもの（まだ買えなくても、資金を貯めて待つ目標）。残りが無ければ ITEM_KINDS
static u32 NextTarget(const struct SushiShop *shop, u32 policy, u32 bought)
{
    u32 m = CheapestMaterial(shop, policy == POLICY_EXPENSIVE), e = CheapestEquipment(shop), i, best = ITEM_KINDS;

    switch (policy)
    {
    case POLICY_MATERIALS:
    case POLICY_EXPENSIVE:
        if (m != ITEM_KINDS)
            return m;
        return ItemOpen(shop, ITEM_COUNTER) ? ITEM_COUNTER : e;
    case POLICY_COUNTER:
        if (ItemOpen(shop, ITEM_COUNTER))
            return ITEM_COUNTER;
        return m != ITEM_KINDS ? m : e;
    case POLICY_SEATING:
        if (ItemOpen(shop, ITEM_SEATING))
            return ITEM_SEATING;
        return m != ITEM_KINDS ? m : e;
    case POLICY_CHEAP:
        for (i = 0; i < ITEM_KINDS; i++)
            if (ItemOpen(shop, i) && (best == ITEM_KINDS || ItemPrice(shop, i) < ItemPrice(shop, best)))
                best = i;
        return best;
    default:   // 交互: 材料から始め、買った数が偶数なら材料、奇数なら設備（片方が尽きたらもう片方）
        if (bought % 2 == 0)
            return m != ITEM_KINDS ? m : e;
        return e != ITEM_KINDS ? e : m;
    }
}

// 感度の確かめ（第3引数、省略時 100）: 経営の比較で、材料と設備の値段をすべてこの百分率にした場合を数える。
// 値段の表そのものは変えず、買うときに差額を資金から引く（シミュレーションの中だけ）。
static u32 sCostScale = 100;

#define DAY_CAP 60
#define SALES_DAYS 30
struct Trial
{
    u16 itemDay[ITEM_KINDS + 2];   // 材料3つ、調理台（2回目）、客席（2回目）。添字は下の定義
    u16 firstEquip, allMaterials, complete, maxGap;
    u32 salesAt[SALES_DAYS];       // d 日目の売上
    u32 daysPlayed;
    double achievement, timeouts;
    u32 ranks[SUSHI_RANK_COUNT];
};

static void RunTrial(struct Trial *tr, const struct SushiShopBalance *b, u32 policy, u32 d, const struct Style *st, u32 t)
{
    static struct SushiShop shop;
    struct Day r;
    u32 day = 0, bought = 0, lastBuy = 0, i;

    NewShop(&shop, b);
    memset(tr, 0, sizeof(*tr));
    while (day < DAY_CAP && (bought < 7 || day < SALES_DAYS))
    {
        u32 target;

        PlayDay(&r, 1 + t * 1000 + day, d, st, &shop);
        day++;
        if (day <= SALES_DAYS)
            tr->salesAt[day - 1] = r.total[b->salePrices];
        if (bought < 7)
        {
            // そろうまでの営業の様子
            tr->daysPlayed++;
            tr->achievement += r.achievement;
            tr->timeouts += r.timeouts;
            tr->ranks[r.rank]++;
        }
        SushiShop_AddFunds(&shop, r.total[b->salePrices]);
        // 方針の目標を、買えるかぎり買う（買えなければ資金を貯めて次の日へ）
        while ((target = NextTarget(&shop, policy, bought)) != ITEM_KINDS)
        {
            u32 extra = ItemPrice(&shop, target) * sCostScale / 100 - ItemPrice(&shop, target);
            enum SushiShopBuy res;

            if (sCostScale > 100 && !SushiShop_CanPay(&shop, ItemPrice(&shop, target) + extra))
                break;
            res = target <= ITEM_MENEGI ? SushiShop_BuyRecipe(&shop, sBuyable[target])
                                  : SushiShop_Upgrade(&shop, target == ITEM_COUNTER ? SUSHI_EQUIP_COUNTER : SUSHI_EQUIP_SEATING);
            if (res != SUSHI_SHOP_BUY_OK)
                break;
            if (sCostScale > 100)
                SushiShop_Pay(&shop, extra);
            bought++;
            if (day - lastBuy > tr->maxGap)
                tr->maxGap = day - lastBuy;
            lastBuy = day;
            if (target <= ITEM_MENEGI)
                tr->itemDay[target] = day;
            else
            {
                u32 level = SushiShop_EquipmentLevel(&shop, target == ITEM_COUNTER ? SUSHI_EQUIP_COUNTER : SUSHI_EQUIP_SEATING);

                if (tr->firstEquip == 0)
                    tr->firstEquip = day;
                if (level == SUSHI_EQUIP_LEVEL_MAX)
                    tr->itemDay[target] = day;
            }
            if (tr->itemDay[ITEM_IKA] && tr->itemDay[ITEM_SALMON] && tr->itemDay[ITEM_MENEGI] && tr->allMaterials == 0)
                tr->allMaterials = day;
            if (bought == 7)
                tr->complete = day;
        }
    }
    if (bought < 7 && day - lastBuy > tr->maxGap)
        tr->maxGap = day - lastBuy;
    for (i = 0; i < ITEM_KINDS; i++)
        if (tr->itemDay[i] == 0)
            tr->itemDay[i] = DAY_CAP + 1;   // そろわなかった（停滞）
    if (tr->allMaterials == 0)
        tr->allMaterials = DAY_CAP + 1;
    if (tr->complete == 0)
        tr->complete = DAY_CAP + 1;
    if (tr->firstEquip == 0)
        tr->firstEquip = DAY_CAP + 1;
}

struct Config { const char *name; struct SushiShopBalance b; };
static const struct Config sConfigs[] =
{
    { "6D 標準（売値・値段 6D、自由な順、来店 A）", { SUSHI_PRICES_STANDARD, SUSHI_UNLOCK_PRICES_6D, SUSHI_UNLOCK_ORDER_FREE, SUSHI_ARRIVAL_A } },
    { "6E 売値だけ（値段 6D、自由な順、来店 A）",   { SUSHI_PRICES_6E, SUSHI_UNLOCK_PRICES_6D, SUSHI_UNLOCK_ORDER_FREE, SUSHI_ARRIVAL_A } },
    { "6E 自由な順・来店 A", { SUSHI_PRICES_6E, SUSHI_UNLOCK_PRICES_6E, SUSHI_UNLOCK_ORDER_FREE, SUSHI_ARRIVAL_A } },
    { "6E 自由な順・来店 B", { SUSHI_PRICES_6E, SUSHI_UNLOCK_PRICES_6E, SUSHI_UNLOCK_ORDER_FREE, SUSHI_ARRIVAL_B } },
    { "6E 決まった順・来店 A", { SUSHI_PRICES_6E, SUSHI_UNLOCK_PRICES_6E, SUSHI_UNLOCK_ORDER_FIXED, SUSHI_ARRIVAL_A } },
    { "6E 決まった順・来店 B", { SUSHI_PRICES_6E, SUSHI_UNLOCK_PRICES_6E, SUSHI_UNLOCK_ORDER_FIXED, SUSHI_ARRIVAL_B } },
    { "6E 決まった順・来店 C", { SUSHI_PRICES_6E, SUSHI_UNLOCK_PRICES_6E, SUSHI_UNLOCK_ORDER_FIXED, SUSHI_ARRIVAL_C } },
};
#define CONFIGS ARRAY_COUNT(sConfigs)

static double MeanU16(const u16 *v, u32 n) { double s = 0; u32 i; for (i = 0; i < n; i++) s += v[i]; return s / n; }
static u32 MedianU16(const u16 *v, u32 n)
{
    static u32 tmp[MAX_RUNS];
    u32 i;

    for (i = 0; i < n; i++)
        tmp[i] = v[i];
    qsort(tmp, n, sizeof(u32), CompareU32);
    return tmp[n / 2];
}
static u32 MaxU16(const u16 *v, u32 n) { u32 m = 0, i; for (i = 0; i < n; i++) if (v[i] > m) m = v[i]; return m; }

// 平均（中央値、最大）。そろわなかった試行があれば「N件停滞」
static void PrintDays(const u16 *v, u32 n)
{
    u32 i, stalled = 0;

    for (i = 0; i < n; i++)
        stalled += v[i] > DAY_CAP;
    if (stalled == n)
        printf(" 停滞 |");
    else if (stalled > 0)
        printf(" %.1f（%u、%u）%u件停滞 |", MeanU16(v, n), MedianU16(v, n), MaxU16(v, n), stalled);
    else
        printf(" %.1f（%u、%u） |", MeanU16(v, n), MedianU16(v, n), MaxU16(v, n));
}

int main(int argc, char **argv)
{
    static struct Summary sum[8][4][SUSHI_ARRIVAL_COUNT];
    static struct Trial trials[MAX_RUNS];
    static const u8 equips[4][2] = { { 0, 0 }, { 2, 0 }, { 0, 2 }, { 2, 2 } };
    static const char *const equipNames[4] = { "1/1", "3/1", "1/3", "3/3" };
    u32 n = argc > 1 ? (u32)atoi(argv[1]) : 300;
    u32 nt = argc > 2 ? (u32)atoi(argv[2]) : 100;
    u32 d, st, state, e, a, i, k, c, pol;
    char name[64];

    if (n == 0 || n > MAX_RUNS)
        n = 300;
    if (nt == 0 || nt > MAX_RUNS)
        nt = 100;
    if (argc > 3)
        sCostScale = (u32)atoi(argv[3]);
    if (sCostScale < 100 || sCostScale > 400)
        sCostScale = 100;
    printf("# Phase 6E 経営の釣り合いの比較（1日の比較はシード 1〜%u、経営は %u 試行）\n\n", n, nt);
    printf("売値（円）: 標準 ま%u た%u い%u サ%u め%u ／ 6E の案 ま%u た%u い%u サ%u め%u。",
           Sushi_SalePrice(0, SUSHI_KIND_MAGURO), Sushi_SalePrice(0, SUSHI_KIND_TAMAGO), Sushi_SalePrice(0, SUSHI_KIND_IKA),
           Sushi_SalePrice(0, SUSHI_KIND_SALMON), Sushi_SalePrice(0, SUSHI_KIND_MENEGI),
           Sushi_SalePrice(1, SUSHI_KIND_MAGURO), Sushi_SalePrice(1, SUSHI_KIND_TAMAGO), Sushi_SalePrice(1, SUSHI_KIND_IKA),
           Sushi_SalePrice(1, SUSHI_KIND_SALMON), Sushi_SalePrice(1, SUSHI_KIND_MENEGI));
    printf("解放の値段（円）: 6D い%u サ%u め%u ／ 6E の案 い%u サ%u め%u。",
           gSushiRecipePriceTables[0][SUSHI_KIND_IKA], gSushiRecipePriceTables[0][SUSHI_KIND_SALMON], gSushiRecipePriceTables[0][SUSHI_KIND_MENEGI],
           gSushiRecipePriceTables[1][SUSHI_KIND_IKA], gSushiRecipePriceTables[1][SUSHI_KIND_SALMON], gSushiRecipePriceTables[1][SUSHI_KIND_MENEGI]);
    printf("来店の間隔の倍率（2〜5種類）: A %u/%u/%u/%u%%、B %u/%u/%u/%u%%、C %u/%u/%u/%u%%。設備は 6D のまま。\n\n",
           gSushiShopArrivalTables[0][1], gSushiShopArrivalTables[0][2], gSushiShopArrivalTables[0][3], gSushiShopArrivalTables[0][4],
           gSushiShopArrivalTables[1][1], gSushiShopArrivalTables[1][2], gSushiShopArrivalTables[1][3], gSushiShopArrivalTables[1][4],
           gSushiShopArrivalTables[2][1], gSushiShopArrivalTables[2][2], gSushiShopArrivalTables[2][3], gSushiShopArrivalTables[2][4]);
    printf("列の意味: 単価＝提供した1貫の平均の売値（基本売上 ÷ 提供した貫数）。売上は最終売上（基本＋コンボ＋スピード）の1日の平均。"
           "満席＝来店の時刻なのに満席で待たせたフレーム（1日）。設備は 調理台/客席 の段階。\n\n");

    // ---- 1. 1日の営業（値段の感度の確かめでは省く） ----
    for (d = 0; sCostScale == 100 && d < SUSHI_DIFFICULTY_COUNT; d++)
        for (st = 0; st < STYLES; st++)
        {
            for (state = 0; state < 8; state++)
                for (e = 0; e < 4; e++)
                    for (a = 0; a < SUSHI_ARRIVAL_COUNT; a++)
                    {
                        static struct SushiShop shop;
                        struct SushiShopBalance b = { SUSHI_PRICES_STANDARD, SUSHI_UNLOCK_PRICES_6E, SUSHI_UNLOCK_ORDER_FREE, a };

                        NewShop(&shop, &b);
                        for (i = 0; i < 3; i++)
                            if (state & (1 << i))
                                SushiShop_UnlockRecipe(&shop, sBuyable[i]);
                        shop.equipLevel[SUSHI_EQUIP_COUNTER] = equips[e][0];
                        shop.equipLevel[SUSHI_EQUIP_SEATING] = equips[e][1];
                        Measure(&sum[state][e][a], n, d, &sStyles[st], &shop);
                    }
            printf("## 1日の営業: %s / %s\n\n", sDiffs[d], sStyles[st].name);
            printf("| 解放 | 設備 | 単価 標準/6E | 売上 標準・A | 売上 6E・A | 6E・B | 6E・C | 6E・B 中央値（10%%〜90%%） | 来店 A/B/C | 達成率 A/B/C | 時間切れ A/B/C | 満席 A/B/C | 評価 S/A/B/C/D（B） |\n");
            printf("|---|---|---|---:|---:|---:|---:|---|---|---|---|---|---|\n");
            for (state = 0; state < 8; state++)
                for (e = 0; e < 4; e++)
                {
                    const struct Summary *x = sum[state][e];

                    if (e == 1 || e == 2)
                        if (state != 0 && state != 7)
                            continue;   // 設備の片方だけの行は、初期と全部の解放だけ出す
                    StateName(name, state);
                    printf("| %s | %s | %.1f/%.1f | %.0f | %.0f | %.0f | %.0f | %u（%u〜%u） | %.1f/%.1f/%.1f | %.1f/%.1f/%.1f%% | %.2f/%.2f/%.2f | %.0f/%.0f/%.0f | %u/%u/%u/%u/%u |\n",
                           name, equipNames[e], x[0].unit[0], x[0].unit[1], x[0].mean[0], x[0].mean[1], x[1].mean[1], x[2].mean[1],
                           x[1].median[1], x[1].p10[1], x[1].p90[1],
                           x[0].visitors, x[1].visitors, x[2].visitors, x[0].achievement, x[1].achievement, x[2].achievement,
                           x[0].timeouts, x[1].timeouts, x[2].timeouts, x[0].blocked, x[1].blocked, x[2].blocked,
                           x[1].ranks[SUSHI_RANK_S], x[1].ranks[SUSHI_RANK_A], x[1].ranks[SUSHI_RANK_B], x[1].ranks[SUSHI_RANK_C], x[1].ranks[SUSHI_RANK_D]);
                }
            printf("\n材料を1つ足したときの売上の変化（円/日。設備 1/1 と 3/3。「標準」は標準の売値・来店 A、「6E」は 6E の売値と来店 A/B/C）:\n\n");
            printf("| 買う前 | 足す材料 | 標準 1/1 | 6E・A 1/1 | 6E・B 1/1 | 6E・C 1/1 | 標準 3/3 | 6E・A 3/3 | 6E・B 3/3 | 6E・C 3/3 |\n|---|---|---:|---:|---:|---:|---:|---:|---:|---:|\n");
            for (state = 0; state < 8; state++)
                for (k = 0; k < 3; k++)
                {
                    u32 to = state | (1 << k);

                    if (state & (1 << k))
                        continue;
                    StateName(name, state);
                    printf("| %s | +%s |", name, sKindShort[sBuyable[k]]);
                    for (e = 0; e < 4; e += 3)
                    {
                        printf(" %+.0f |", sum[to][e][0].mean[0] - sum[state][e][0].mean[0]);
                        for (a = 0; a < SUSHI_ARRIVAL_COUNT; a++)
                            printf(" %+.0f |", sum[to][e][a].mean[1] - sum[state][e][a].mean[1]);
                    }
                    printf("\n");
                }
            printf("\n設備を強化したときの売上の変化（円/日。6E の売値・来店 B）:\n\n");
            printf("| 解放 | 調理台 1→3（客席1） | 客席 1→3（調理台1） | 両方 1→3 |\n|---|---:|---:|---:|\n");
            for (state = 0; state < 8; state++)
            {
                StateName(name, state);
                printf("| %s | %+.0f | %+.0f | %+.0f |\n", name, sum[state][1][1].mean[1] - sum[state][0][1].mean[1],
                       sum[state][2][1].mean[1] - sum[state][0][1].mean[1], sum[state][3][1].mean[1] - sum[state][0][1].mean[1]);
            }
            printf("\n");
            fflush(stdout);
        }

    // ---- 2. 経営 ----
    printf("## 経営: 資金0円から全材料・全設備（7回の買い物）をそろえるまで%s\n\n", sCostScale == 100 ? "" : "（感度の確かめ: 材料と設備の値段をすべて下の倍率にした場合）");
    if (sCostScale != 100)
        printf("値段の倍率: %u%%（シミュレーションの中だけ。ROM の値段は変えていない）\n\n", sCostScale);
    printf("数字は営業した日数の 平均（中央値、最大）。%u 日でそろわなかった試行は「停滞」と数える。"
           "最長の間隔＝買い物と買い物のあいだに営業した日数の最大（試行の平均）。30日の売上＝1〜30日目の最終売上の合計の平均。"
           "達成率・時間切れ・評価は、全部そろうまでの営業の平均。\n\n", DAY_CAP);
    for (d = 0; d < SUSHI_DIFFICULTY_COUNT; d++)
        for (st = 0; st < STYLES; st++)
        {
            printf("### %s / %s\n\n", sDiffs[d], sStyles[st].name);
            printf("| 設定 | 方針 | いか | サーモン | めねぎ | 最初の設備 | 全材料 | 調理台 Lv.3 | 客席 Lv.3 | 完全強化 | 最長の間隔 | 30日の売上 | 1日の売上（中央値） | 達成率 | 時間切れ | 評価 S/A/B/C/D |\n");
            printf("|---|---|---|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|\n");
            for (c = 0; c < CONFIGS; c++)
                for (pol = 0; pol < POLICY_COUNT; pol++)
                {
                    static u16 col[8][MAX_RUNS];
                    static u32 daily[MAX_RUNS * SALES_DAYS];
                    double s30 = 0, gap = 0, ach = 0, to = 0, played = 0;
                    u32 ranks[SUSHI_RANK_COUNT] = { 0 }, nd = 0;

                    if (pol == POLICY_EXPENSIVE && sConfigs[c].b.unlockOrder == SUSHI_UNLOCK_ORDER_FIXED)
                        continue;   // 決まった順では、材料優先と同じになる
                    for (i = 0; i < nt; i++)
                    {
                        struct Trial *tr = &trials[i];

                        RunTrial(tr, &sConfigs[c].b, pol, d, &sStyles[st], i);
                        col[0][i] = tr->itemDay[ITEM_IKA];
                        col[1][i] = tr->itemDay[ITEM_SALMON];
                        col[2][i] = tr->itemDay[ITEM_MENEGI];
                        col[3][i] = tr->firstEquip;
                        col[4][i] = tr->allMaterials;
                        col[5][i] = tr->itemDay[ITEM_COUNTER];
                        col[6][i] = tr->itemDay[ITEM_SEATING];
                        col[7][i] = tr->complete;
                        gap += tr->maxGap;
                        for (k = 0; k < SALES_DAYS; k++)
                        {
                            s30 += tr->salesAt[k];
                            daily[nd++] = tr->salesAt[k];
                        }
                        ach += tr->achievement;
                        to += tr->timeouts;
                        played += tr->daysPlayed;
                        for (k = 0; k < SUSHI_RANK_COUNT; k++)
                            ranks[k] += tr->ranks[k];
                    }
                    qsort(daily, nd, sizeof(u32), CompareU32);
                    printf("| %s | %s |", sConfigs[c].name, sPolicyNames[pol]);
                    for (k = 0; k < 8; k++)
                        PrintDays(col[k], nt);
                    printf(" %.1f | %.0f | %u | %.1f%% | %.2f | %u/%u/%u/%u/%u |\n", gap / nt, s30 / nt, daily[nd / 2], ach / played, to / played,
                           ranks[SUSHI_RANK_S], ranks[SUSHI_RANK_A], ranks[SUSHI_RANK_B], ranks[SUSHI_RANK_C], ranks[SUSHI_RANK_D]);
                }
            printf("\n");
            fflush(stdout);
        }
    (void)sItemNames;
    (void)sArrivalNames;
    return 0;
}
