#include "sushi/sushi_shop.h"

// 初めから解放しているレシピ（Phase 6 指示書の暫定案）。スコアアタックには関係なく、いつも5種類すべてを使う。
static const u8 sInitialRecipes[] = { SUSHI_KIND_MAGURO, SUSHI_KIND_TAMAGO };

// 材料の解放の値段（Phase 6C の暫定値。6E で見直す）。鮨の売値（gSushiRecipes）とは別。
const u16 gSushiRecipePrices[SUSHI_KIND_COUNT] =
{
    [SUSHI_KIND_SALMON] = 2000,
    [SUSHI_KIND_IKA]    = 3000,
    [SUSHI_KIND_MENEGI] = 4500,
};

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

bool32 SushiShop_IsInitialRecipe(u32 kind)
{
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sInitialRecipes); i++)
    {
        if (sInitialRecipes[i] == kind)
            return TRUE;
    }
    return FALSE;
}

bool32 SushiShop_IsRecipeUnlocked(const struct SushiShop *shop, u32 kind)
{
    if (!SushiShop_IsReady(shop) || kind <= SUSHI_KIND_NONE || kind >= SUSHI_KIND_COUNT)
        return FALSE;
    return SushiShop_IsInitialRecipe(kind) || shop->recipeUnlocked[kind] == TRUE;
}

bool32 SushiShop_UnlockRecipe(struct SushiShop *shop, u32 kind)
{
    if (!SushiShop_IsReady(shop) || kind <= SUSHI_KIND_NONE || kind >= SUSHI_KIND_COUNT || SushiShop_IsRecipeUnlocked(shop, kind))
        return FALSE;
    shop->recipeUnlocked[kind] = TRUE;
    return TRUE;
}

u32 SushiShop_RecipeMask(const struct SushiShop *shop)
{
    u32 kind, mask = 0;

    for (kind = SUSHI_KIND_NONE + 1; kind < SUSHI_KIND_COUNT; kind++)
    {
        if (SushiShop_IsRecipeUnlocked(shop, kind))
            mask |= SUSHI_KIND_BIT(kind);
    }
    return mask;
}

u32 SushiShop_RecipePrice(u32 kind)
{
    return kind < SUSHI_KIND_COUNT ? gSushiRecipePrices[kind] : 0;
}

enum SushiShopBuy SushiShop_CheckBuy(const struct SushiShop *shop, u32 kind)
{
    if (!SushiShop_IsReady(shop) || kind <= SUSHI_KIND_NONE || kind >= SUSHI_KIND_COUNT)
        return SUSHI_SHOP_BUY_INVALID;
    if (SushiShop_IsRecipeUnlocked(shop, kind))
        return SUSHI_SHOP_BUY_OWNED;
    if (SushiShop_RecipePrice(kind) == 0)
        return SUSHI_SHOP_BUY_INVALID;
    if (!SushiShop_CanPay(shop, SushiShop_RecipePrice(kind)))
        return SUSHI_SHOP_BUY_NO_FUNDS;
    return SUSHI_SHOP_BUY_OK;
}

// 先にすべてを確かめるので、支払いと解放は途中で失敗しない。どちらか片方だけが変わることは無い。
enum SushiShopBuy SushiShop_BuyRecipe(struct SushiShop *shop, u32 kind)
{
    enum SushiShopBuy result = SushiShop_CheckBuy(shop, kind);

    if (result != SUSHI_SHOP_BUY_OK)
        return result;
    if (!SushiShop_Pay(shop, SushiShop_RecipePrice(kind)))
        return SUSHI_SHOP_BUY_NO_FUNDS;   // CheckBuy が通れば起きない。起きても何も変えていない
    shop->recipeUnlocked[kind] = TRUE;
    return SUSHI_SHOP_BUY_OK;
}

// 設備の表（Phase 6D、暫定値）。調理台はレシピの基本調理時間（30フレーム）に対して 200%・150%・100%（60・45・30フレーム）。
// 客席は難易度の待ち時間に対して 100%・110%・120%。
const struct SushiEquipLevelInfo gSushiEquipTable[SUSHI_EQUIP_COUNT][SUSHI_EQUIP_LEVELS] =
{
    [SUSHI_EQUIP_COUNTER] = { { .price = 0, .percent = 200 }, { .price = 5000, .percent = 150 }, { .price = 10000, .percent = 100 } },
    [SUSHI_EQUIP_SEATING] = { { .price = 0, .percent = 100 }, { .price = 4000, .percent = 110 }, { .price = 8000, .percent = 120 } },
};

// 店の段階ごとの来店の間隔の倍率（Phase 6D、暫定値）
const u8 gSushiShopStageArrival[SUSHI_SHOP_STAGE_MAX + 1] = { [1] = 100, [2] = 95, [3] = 90, [4] = 85 };

u32 SushiShop_EquipmentLevel(const struct SushiShop *shop, u32 equipment)
{
    if (!SushiShop_IsReady(shop) || equipment >= SUSHI_EQUIP_COUNT)
        return 0;
    // 壊れた値を「最大まで強化済み」にはしない（6C の解放の扱いと同じ考え方）
    return shop->equipLevel[equipment] <= SUSHI_EQUIP_LEVEL_MAX ? shop->equipLevel[equipment] : 0;
}

u32 SushiShop_EquipPercent(u32 equipment, u32 level)
{
    if (equipment >= SUSHI_EQUIP_COUNT || level > SUSHI_EQUIP_LEVEL_MAX)
        return 0;
    return gSushiEquipTable[equipment][level].percent;
}

u32 SushiShop_UpgradePrice(const struct SushiShop *shop, u32 equipment)
{
    enum SushiShopBuy result = SushiShop_CheckUpgrade(shop, equipment);

    // 次の段階があるとき（買える・資金不足）だけ値段を読む。最大や壊れた値では表の外を読まない
    if (result != SUSHI_SHOP_BUY_OK && result != SUSHI_SHOP_BUY_NO_FUNDS)
        return 0;
    return gSushiEquipTable[equipment][shop->equipLevel[equipment] + 1].price;
}

enum SushiShopBuy SushiShop_CheckUpgrade(const struct SushiShop *shop, u32 equipment)
{
    u32 level, price;

    if (!SushiShop_IsReady(shop) || equipment >= SUSHI_EQUIP_COUNT)
        return SUSHI_SHOP_BUY_INVALID;
    level = shop->equipLevel[equipment];
    if (level > SUSHI_EQUIP_LEVEL_MAX)
        return SUSHI_SHOP_BUY_INVALID;   // 壊れた値からは上げない（飛び越しや、範囲外への書き込みを作らない）
    if (level == SUSHI_EQUIP_LEVEL_MAX)
        return SUSHI_SHOP_BUY_OWNED;
    price = gSushiEquipTable[equipment][level + 1].price;
    if (price == 0)
        return SUSHI_SHOP_BUY_INVALID;
    if (!SushiShop_CanPay(shop, price))
        return SUSHI_SHOP_BUY_NO_FUNDS;
    return SUSHI_SHOP_BUY_OK;
}

// 先にすべてを確かめるので、支払いと強化は途中で失敗しない。段階は1つずつしか上がらない。
enum SushiShopBuy SushiShop_Upgrade(struct SushiShop *shop, u32 equipment)
{
    enum SushiShopBuy result = SushiShop_CheckUpgrade(shop, equipment);
    u32 level;

    if (result != SUSHI_SHOP_BUY_OK)
        return result;
    level = shop->equipLevel[equipment];
    if (!SushiShop_Pay(shop, gSushiEquipTable[equipment][level + 1].price))
        return SUSHI_SHOP_BUY_NO_FUNDS;   // CheckUpgrade が通れば起きない。起きても何も変えていない
    shop->equipLevel[equipment] = level + 1;
    return SUSHI_SHOP_BUY_OK;
}

u32 SushiShop_RecipeCount(const struct SushiShop *shop)
{
    return Sushi_KindCount(SushiShop_RecipeMask(shop));
}

u32 SushiShop_Stage(const struct SushiShop *shop)
{
    u32 count = SushiShop_RecipeCount(shop);

    if (count == 0)
        return 0;
    // 初期の2種類はいつも入るので、数は2〜5。念のため範囲に収める
    if (count < 2)
        count = 2;
    if (count - 1 > SUSHI_SHOP_STAGE_MAX)
        return SUSHI_SHOP_STAGE_MAX;
    return count - 1;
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
    if (!SushiShop_IsReady(shop))
        return FALSE;
    // 営業を始めるときの解放状態をそのまま写す（その日の間は変わらない）。初期のレシピはいつも入るので、空にはならない
    params->orderKinds = SushiShop_RecipeMask(shop);
    // 店の段階（6D）: 来店の間隔の下限と上限の両方に同じ倍率をかける（下限 <= 上限は崩れない）
    params->arrivalMinFrames = Sushi_ScalePercent(params->arrivalMinFrames, gSushiShopStageArrival[SushiShop_Stage(shop)]);
    params->arrivalMaxFrames = Sushi_ScalePercent(params->arrivalMaxFrames, gSushiShopStageArrival[SushiShop_Stage(shop)]);
    // 設備（6D）: 段階の値が壊れていれば初期の段階として読む（SushiShop_EquipmentLevel）
    params->patienceFrames = Sushi_ScalePercent(params->patienceFrames, SushiShop_EquipPercent(SUSHI_EQUIP_SEATING, SushiShop_EquipmentLevel(shop, SUSHI_EQUIP_SEATING)));
    params->cookPercent = SushiShop_EquipPercent(SUSHI_EQUIP_COUNTER, SushiShop_EquipmentLevel(shop, SUSHI_EQUIP_COUNTER));
    return Sushi_ValidParams(params);
}
