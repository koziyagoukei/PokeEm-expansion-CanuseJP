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
