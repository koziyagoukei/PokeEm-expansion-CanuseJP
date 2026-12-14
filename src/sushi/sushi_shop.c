#include "sushi/sushi_shop.h"

// 初めから解放しているレシピ（Phase 6 指示書の暫定案）。スコアアタックには関係なく、いつも5種類すべてを使う。
static const u8 sInitialRecipes[] = { SUSHI_KIND_MAGURO, SUSHI_KIND_TAMAGO };

void SushiShop_Init(struct SushiShop *shop)
{
    u32 i;
    u8 *bytes = (u8 *)shop;

    // 詰め物も含めて0にする（将来、形式を変えるときに古い値が残らないように）
    for (i = 0; i < sizeof(*shop); i++)
        bytes[i] = 0;
    for (i = 0; i < ARRAY_COUNT(sInitialRecipes); i++)
        shop->recipeUnlocked[sInitialRecipes[i]] = TRUE;
    shop->version = SUSHI_SHOP_DATA_VERSION;
    shop->initialized = TRUE;
}

bool32 SushiShop_IsReady(const struct SushiShop *shop)
{
    return shop != NULL && shop->initialized && shop->version == SUSHI_SHOP_DATA_VERSION;
}

bool32 SushiShop_Prepare(struct SushiShop *shop)
{
    if (shop == NULL || SushiShop_IsReady(shop))
        return FALSE;
    // 始めていないか、版の違う（壊れた）データ。RAM だけの試作なので、新しい店にする
    SushiShop_Init(shop);
    return TRUE;
}

u32 SushiShop_CurrentDay(const struct SushiShop *shop)
{
    if (!SushiShop_IsReady(shop))
        return 1;
    return shop->daysCompleted < SUSHI_SHOP_DAYS_MAX ? shop->daysCompleted + 1u : SUSHI_SHOP_DAYS_MAX;
}

u32 SushiShop_Funds(const struct SushiShop *shop)
{
    return SushiShop_IsReady(shop) ? shop->funds : 0;
}

u32 SushiShop_AddFunds(struct SushiShop *shop, u32 amount)
{
    u32 room;

    // 1回で上限を超える額は、計算の誤りか壊れた値とみなして受け付けない
    if (!SushiShop_IsReady(shop) || amount == 0 || amount > SUSHI_SHOP_FUNDS_MAX || shop->funds > SUSHI_SHOP_FUNDS_MAX)
        return 0;
    room = SUSHI_SHOP_FUNDS_MAX - shop->funds;
    if (amount > room)
        amount = room;   // 上限で止める。入りきらない分は捨てる（累計売上には別に数える）
    shop->funds += amount;
    return amount;
}

bool32 SushiShop_CanPay(const struct SushiShop *shop, u32 amount)
{
    // 0円の支払いと、上限より大きい額（負の数を u32 にしたものを含む）は不正
    return SushiShop_IsReady(shop) && amount != 0 && amount <= SUSHI_SHOP_FUNDS_MAX && shop->funds >= amount;
}

bool32 SushiShop_Pay(struct SushiShop *shop, u32 amount)
{
    if (!SushiShop_CanPay(shop, amount))
        return FALSE;
    shop->funds -= amount;
    return TRUE;
}

bool32 SushiShop_IsRecipeUnlocked(const struct SushiShop *shop, u32 kind)
{
    return SushiShop_IsReady(shop) && kind > SUSHI_KIND_NONE && kind < SUSHI_KIND_COUNT && shop->recipeUnlocked[kind];
}

bool32 SushiShop_UnlockRecipe(struct SushiShop *shop, u32 kind)
{
    if (!SushiShop_IsReady(shop) || kind <= SUSHI_KIND_NONE || kind >= SUSHI_KIND_COUNT || shop->recipeUnlocked[kind])
        return FALSE;
    shop->recipeUnlocked[kind] = TRUE;
    return TRUE;
}

u32 SushiShop_EquipmentLevel(const struct SushiShop *shop, u32 equipment)
{
    if (!SushiShop_IsReady(shop) || equipment >= SUSHI_EQUIP_COUNT)
        return 0;
    return shop->equipLevel[equipment] <= SUSHI_EQUIP_LEVEL_MAX ? shop->equipLevel[equipment] : SUSHI_EQUIP_LEVEL_MAX;
}

u32 SushiShop_BeginDay(struct SushiShop *shop)
{
    if (!SushiShop_IsReady(shop))
        return 0;
    // 番号は増やすだけで、0 は使わない。前に始めて反映していない営業の番号は、ここで無効になる
    shop->lastTicket++;
    if (shop->lastTicket == 0)
        shop->lastTicket = 1;
    shop->openTicket = shop->lastTicket;
    return shop->openTicket;
}

void SushiShop_CancelDay(struct SushiShop *shop, u32 ticket)
{
    if (SushiShop_IsReady(shop) && ticket != 0 && shop->openTicket == ticket)
        shop->openTicket = 0;
}

static u32 AddSaturated(u32 value, u32 add, u32 max)
{
    if (value >= max || add >= max - value)
        return max;
    return value + add;
}

enum SushiShopApply SushiShop_ApplyReport(struct SushiShop *shop, const struct SushiReport *report, u32 ticket)
{
    const struct SushiStats *stats;
    struct SushiShopDayResult *day;

    if (!SushiShop_IsReady(shop) || report == NULL)
        return SUSHI_SHOP_REJECT_INVALID;
    if (report->mode != SUSHI_MODE_SHOP)
        return SUSHI_SHOP_REJECT_MODE;
    if (!report->finished)
        return SUSHI_SHOP_REJECT_NOT_FINISHED;
    if (ticket == 0 || ticket != shop->openTicket)
        return SUSHI_SHOP_REJECT_TICKET;
    stats = &report->stats;
    // 最終売上は内訳の合計でなければならない。1日で資金の上限を超える額は、壊れた結果とみなす
    if (report->totalSales > SUSHI_SHOP_FUNDS_MAX
     || stats->sales > report->totalSales || stats->comboBonus > report->totalSales || stats->speedBonus > report->totalSales
     || stats->sales + stats->comboBonus + stats->speedBonus != report->totalSales)
        return SUSHI_SHOP_REJECT_INVALID;

    shop->openTicket = 0;   // 先に閉じる。以後、同じ番号では反映しない
    day = &shop->lastDay;
    day->fundsAdded = report->totalSales != 0 ? SushiShop_AddFunds(shop, report->totalSales) : 0;
    shop->totalSales = AddSaturated(shop->totalSales, report->totalSales, SUSHI_SHOP_TOTAL_SALES_MAX);
    day->day = SushiShop_CurrentDay(shop);   // 日数を足す前の「今日」
    if (shop->daysCompleted < SUSHI_SHOP_DAYS_MAX)
        shop->daysCompleted++;   // 売上が0円でも、正常に閉店した日は数える
    day->stats = *stats;
    day->totalSales = report->totalSales;
    day->fundsAfter = shop->funds;
    day->rank = report->rank;
    day->difficulty = report->difficulty;
    day->achievement = report->achievement;
    day->valid = TRUE;
    return SUSHI_SHOP_APPLIED;
}

bool32 SushiShop_LastReport(const struct SushiShop *shop, struct SushiReport *out)
{
    const struct SushiShopDayResult *day;

    if (!SushiShop_IsReady(shop) || out == NULL || !shop->lastDay.valid)
        return FALSE;
    day = &shop->lastDay;
    out->stats = day->stats;
    out->totalSales = day->totalSales;
    out->rank = day->rank;
    out->achievement = day->achievement;
    out->difficulty = day->difficulty;
    out->finished = TRUE;
    out->newRecord = FALSE;   // 経営の営業はハイスコアに入れない
    out->mode = SUSHI_MODE_SHOP;
    return TRUE;
}

bool32 SushiShop_MakeParams(const struct SushiShop *shop, u32 difficulty, struct SushiDifficultyParams *params)
{
    if (params == NULL)
        return FALSE;
    // 難易度の表の値から始める。店の状態（解放したレシピ、設備）による調整は、ここにだけ足す（6C〜6D）。
    // 営業のロジックには、合わせ終えた値だけを渡す。
    *params = *Sushi_DifficultyParams(difficulty);
    (void)shop;
    return Sushi_ValidParams(params);
}
