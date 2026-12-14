#include "sushi/sushi_logic.h"

// レシピ表。価格・調理時間・解放条件はここだけを変えれば調整できる。
// 調理時間は操作性を確かめるための暫定値で、全種 30 フレーム（約0.5秒）。種類ごとに変えられる。
const struct SushiRecipe gSushiRecipes[SUSHI_KIND_COUNT] =
{
    [SUSHI_KIND_NONE]   = { .neta = SUSHI_ING_SHARI,  .unlockLevel = 0, .price = 0,   .cookFrames = 0 },
    [SUSHI_KIND_MAGURO] = { .neta = SUSHI_ING_MAGURO, .unlockLevel = 0, .price = 150, .cookFrames = 30 },
    [SUSHI_KIND_SALMON] = { .neta = SUSHI_ING_SALMON, .unlockLevel = 0, .price = 150, .cookFrames = 30 },
    [SUSHI_KIND_IKA]    = { .neta = SUSHI_ING_IKA,    .unlockLevel = 0, .price = 120, .cookFrames = 30 },
    [SUSHI_KIND_TAMAGO] = { .neta = SUSHI_ING_TAMAGO, .unlockLevel = 0, .price = 100, .cookFrames = 30 },
    [SUSHI_KIND_MENEGI] = { .neta = SUSHI_ING_MENEGI, .unlockLevel = 0, .price = 180, .cookFrames = 30 },
};

// 経営の売値の比較用の表（Phase 6E、暫定案。採用は管理者の承認待ち）。行は enum SushiPriceTable の STANDARD の次から。
// まぐろとたまご（初期のレシピ）は変えない。解放する材料ほど高く売れ、材料を足しても1貫の平均の売値が下がらないようにする案。
const u16 gSushiShopSalePrices[SUSHI_PRICE_TABLE_COUNT - 1][SUSHI_KIND_COUNT] =
{
    [SUSHI_PRICES_6E - 1] =
    {
        [SUSHI_KIND_MAGURO] = 150,
        [SUSHI_KIND_SALMON] = 200,
        [SUSHI_KIND_IKA]    = 160,
        [SUSHI_KIND_TAMAGO] = 100,
        [SUSHI_KIND_MENEGI] = 250,
    },
};

u32 Sushi_SalePrice(u32 table, u32 kind)
{
    if (kind >= SUSHI_KIND_COUNT)
        return 0;
    if (table == SUSHI_PRICES_STANDARD || table >= SUSHI_PRICE_TABLE_COUNT)
        return gSushiRecipes[kind].price;
    return gSushiShopSalePrices[table - 1][kind];
}

// コンボの倍率表。minCombo の小さい順に並べる。
const struct SushiComboTier gSushiComboTiers[SUSHI_COMBO_TIER_COUNT] =
{
    { .minCombo = 1,  .bonusPercent = 0 },
    { .minCombo = 5,  .bonusPercent = 5 },
    { .minCombo = 10, .bonusPercent = 10 },
    { .minCombo = 20, .bonusPercent = 15 },
    { .minCombo = 30, .bonusPercent = 20 },
};

u32 Sushi_ComboBonusPercent(u32 combo)
{
    u32 i, percent = 0;

    for (i = 0; i < SUSHI_COMBO_TIER_COUNT; i++)
    {
        if (combo >= gSushiComboTiers[i].minCombo)
            percent = gSushiComboTiers[i].bonusPercent;
    }
    return percent;
}

enum SushiKind Sushi_KindFromNeta(enum SushiIngredient neta)
{
    u32 i;

    if (neta == SUSHI_ING_SHARI)
        return SUSHI_KIND_NONE;
    for (i = SUSHI_KIND_NONE + 1; i < SUSHI_KIND_COUNT; i++)
    {
        if (gSushiRecipes[i].neta == neta)
            return i;
    }
    return SUSHI_KIND_NONE;
}
