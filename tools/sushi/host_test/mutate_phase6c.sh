#!/bin/sh
# Phase 6C（材料の購入・レシピの解放・解放した鮨だけの注文）の試験が、わざと入れた誤りを見つけるかを確かめる（試験自体の検査）。
# ロジックの写しを1か所ずつ書き換えて run.sh を流し、失敗しなかった書き換えを「見逃し」として出す。
# 書き換え前後の文字列の中の \n は改行として扱う。
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
M=${TMPDIR:-/tmp}/sushi_mutant
missed=0; total=0
mutate() {
    rm -rf "$M"; cp -r "$ROOT/src/sushi" "$M"
    python3 - "$M/$1" "$2" "$3" <<'P' || { echo "書き換え先が見つからない: $1: $2"; exit 2; }
import sys
f, a, b = sys.argv[1:]
a, b = a.replace('\\n', '\n'), b.replace('\\n', '\n')
t = open(f).read()
assert t.count(a) == 1
open(f, 'w').write(t.replace(a, b))
P
    total=$((total + 1))
    # 誤りで試験が終わらなくなる（食材のカーソルや調理のボットが進めない）ときは、10分で打ち切って「検出」とする
    if SUSHI_SRC="$M" timeout 600 sh "$ROOT/tools/sushi/host_test/run.sh" >/dev/null 2>&1; then
        missed=$((missed + 1)); echo "見逃し  $1: $2 -> $3"
    else
        echo "検出    $1: $2 -> $3"
    fi
}
# 購入（sushi_shop.c）
S=sushi_shop.c
# Phase 6E で値段の表を2つにした（6D の行が 6C の値段）
mutate $S "[SUSHI_UNLOCK_PRICES_6D] = { [SUSHI_KIND_SALMON] = 2000," "[SUSHI_UNLOCK_PRICES_6D] = { [SUSHI_KIND_SALMON] = 200,"
mutate $S "[SUSHI_KIND_IKA] = 3000, [SUSHI_KIND_MENEGI] = 4500 }" "[SUSHI_KIND_IKA] = 3000, [SUSHI_KIND_TAMAGO] = 100, [SUSHI_KIND_MENEGI] = 4500 }"
mutate $S "        return 0;\n    SushiShop_GetBalance(shop, &balance);\n    return gSushiRecipePriceTables" "        return 100;\n    SushiShop_GetBalance(shop, &balance);\n    return gSushiRecipePriceTables"
mutate $S "    if (!SushiShop_IsReady(shop) || kind <= SUSHI_KIND_NONE || kind >= SUSHI_KIND_COUNT)\n        return SUSHI_SHOP_BUY_INVALID;" "    if (kind >= SUSHI_KIND_COUNT)\n        return SUSHI_SHOP_BUY_INVALID;"
mutate $S "    if (SushiShop_IsRecipeUnlocked(shop, kind))\n        return SUSHI_SHOP_BUY_OWNED;" ""
# CheckBuy の「売っていない（値段0）」の行は、初期のレシピ（先に OWNED）と範囲外（先に INVALID）でしか値段が0にならないので、
# 消しても結果が変わらない（同値な書き換え）。値段の表を変えたときの守りとして残し、ここでは書き換えない。
mutate $S "    if (!SushiShop_CanPay(shop, SushiShop_RecipePrice(shop, kind)))\n        return SUSHI_SHOP_BUY_NO_FUNDS;" ""
mutate $S "    if (!SushiShop_CanPay(shop, SushiShop_RecipePrice(shop, kind)))" "    if (!SushiShop_CanPay(shop, SushiShop_RecipePrice(shop, kind) + 1))"
# Phase 6D で強化にも同じ2行ができたので、購入の側（CheckBuy の結果）に限って書き換える
mutate $S "    enum SushiShopBuy result = SushiShop_CheckBuy(shop, kind);\n\n    if (result != SUSHI_SHOP_BUY_OK)\n        return result;" "    enum SushiShopBuy result = SushiShop_CheckBuy(shop, kind);\n\n"
mutate $S "    if (!SushiShop_Pay(shop, SushiShop_RecipePrice(shop, kind)))\n        return SUSHI_SHOP_BUY_NO_FUNDS;   // CheckBuy が通れば起きない。起きても何も変えていない" ""
mutate $S "    shop->recipeUnlocked[kind] = TRUE;\n    return SUSHI_SHOP_BUY_OK;" "    return SUSHI_SHOP_BUY_OK;"
mutate $S "    shop->recipeUnlocked[kind] = TRUE;\n    return SUSHI_SHOP_BUY_OK;" "    shop->recipeUnlocked[kind] = TRUE;\n    shop->totalSales += 0 * shop->funds + SushiShop_RecipePrice(shop, kind);\n    return SUSHI_SHOP_BUY_OK;"
mutate $S "    return SushiShop_IsInitialRecipe(kind) || shop->recipeUnlocked[kind] == TRUE;" "    return SushiShop_IsInitialRecipe(kind) || shop->recipeUnlocked[kind];"
mutate $S "    return SushiShop_IsInitialRecipe(kind) || shop->recipeUnlocked[kind] == TRUE;" "    return shop->recipeUnlocked[kind] == TRUE;"
mutate $S "    if (!SushiShop_IsReady(shop) || kind <= SUSHI_KIND_NONE || kind >= SUSHI_KIND_COUNT)\n        return FALSE;\n    return SushiShop_IsInitialRecipe" "    if (kind >= SUSHI_KIND_COUNT)\n        return FALSE;\n    return SushiShop_IsInitialRecipe"
mutate $S "    for (kind = SUSHI_KIND_NONE + 1; kind < SUSHI_KIND_COUNT; kind++)\n    {\n        if (SushiShop_IsRecipeUnlocked(shop, kind))" "    for (kind = SUSHI_KIND_NONE + 2; kind < SUSHI_KIND_COUNT; kind++)\n    {\n        if (SushiShop_IsRecipeUnlocked(shop, kind))"
mutate $S "    params->orderKinds = SushiShop_RecipeMask(shop);" ""
mutate $S "    params->orderKinds = SushiShop_RecipeMask(shop);" "    params->orderKinds = SushiShop_RecipeMask(shop) | SUSHI_KIND_BIT(SUSHI_KIND_IKA);"
# MakeParams の「店を始めていない」の行は、消しても解放の集合が0になり Sushi_ValidParams が断るので、結果が変わらない（同値）。
mutate $S "static const u8 sInitialRecipes[] = { SUSHI_KIND_MAGURO, SUSHI_KIND_TAMAGO };" "static const u8 sInitialRecipes[] = { SUSHI_KIND_MAGURO, SUSHI_KIND_SALMON };"
# 材料を買う画面の操作（sushi_market.c）
K=sushi_market.c
mutate $K "    SUSHI_KIND_MAGURO, SUSHI_KIND_SALMON, SUSHI_KIND_IKA, SUSHI_KIND_TAMAGO, SUSHI_KIND_MENEGI," "    SUSHI_KIND_MAGURO, SUSHI_KIND_SALMON, SUSHI_KIND_MENEGI, SUSHI_KIND_TAMAGO, SUSHI_KIND_IKA,"
mutate $K "    menu->lock = SUSHI_DIFFICULTY_LOCK_FRAMES;" "    menu->lock = 0;"
mutate $K "    menu->prevHeld = 0xFFFF; // 前の画面から押しっぱなしのキーは無視" "    menu->prevHeld = 0;"
# Phase 6D で材料の画面と設備の画面が操作を共用し、行の数（menu->rows）で回り込むようになったので、その形に書き換える
mutate $K "    menu->cursor = cursor < menu->rows ? cursor : 0;" "    menu->cursor = cursor;"
mutate $K "    menu->confirm = FALSE;\n    menu->lock = SUSHI_RESULT_QUIET_FRAMES;" "    menu->confirm = FALSE;"
mutate $K "        menu->lock = SUSHI_RESULT_QUIET_FRAMES;   // 一覧の A の連打を、そのまま「はい」にしない" ""
mutate $K "        if ((newKeys & (SUSHI_KEY_A | SUSHI_KEY_B)) && menu->lock < SUSHI_RESULT_QUIET_FRAMES)" "        if ((newKeys & SUSHI_KEY_B) && menu->lock < SUSHI_RESULT_QUIET_FRAMES)"
mutate $K "            return yes ? SUSHI_MARKET_ACTION_BUY : SUSHI_MARKET_ACTION_CANCEL;" "            return SUSHI_MARKET_ACTION_BUY;"
mutate $K "            CloseConfirm(menu);\n            return yes" "            return yes"
mutate $K "        if (newKeys & SUSHI_KEY_B)\n        {\n            CloseConfirm(menu);\n            return SUSHI_MARKET_ACTION_CANCEL;" "        if (newKeys & SUSHI_KEY_B)\n        {\n            CloseConfirm(menu);\n            return SUSHI_MARKET_ACTION_BUY;"
mutate $K "        if (SushiMarketMenu_Check(menu, shop) != SUSHI_SHOP_BUY_OK)\n            return SUSHI_MARKET_ACTION_DENIED;" ""
mutate $K "        menu->confirmCursor = SUSHI_MARKET_YES;\n        menu->lock" "        menu->confirmCursor = SUSHI_MARKET_NO;\n        menu->lock"
mutate $K "        menu->decided = TRUE;\n        return SUSHI_MARKET_ACTION_LEAVE;" "        return SUSHI_MARKET_ACTION_LEAVE;"
mutate $K "    if (menu->decided)\n        return SUSHI_MARKET_ACTION_NONE;" ""
mutate $K "        if (newKeys & SUSHI_KEY_DPAD)" "        if (newKeys & (SUSHI_KEY_LEFT | SUSHI_KEY_RIGHT))"
mutate $K "((newKeys & SUSHI_KEY_DOWN) ? 1 : menu->rows - 1)" "((newKeys & SUSHI_KEY_DOWN) ? 1 : menu->rows - 2)"
mutate $K "    return menu->cursor < SUSHI_MARKET_ROWS ? gSushiMarketKinds[menu->cursor] : SUSHI_KIND_NONE;" "    return gSushiMarketKinds[menu->cursor % SUSHI_MARKET_ROWS];"
# 画面の移り変わり（sushi_flow.c）
F=sushi_flow.c
mutate $F "        if (event == SUSHI_FLOW_SHOP_MARKET)\n            return SUSHI_SCREEN_MARKET;" ""
mutate $F "        if (event == SUSHI_FLOW_MARKET_BACK)\n            return SUSHI_SCREEN_SHOP;" "        if (event == SUSHI_FLOW_MARKET_BACK)\n            return SUSHI_SCREEN_MODE;"
mutate $F "    if (cursor == SUSHI_SHOP_ITEM_MARKET)\n        return SUSHI_FLOW_SHOP_MARKET;" ""
# 注文と調理（sushi_logic.c）
L=sushi_logic.c
mutate $L "        c->order[i] = Sushi_NthKind(mask, RandomRange(game, 0, kinds - 1));" "        c->order[i] = Sushi_NthKind(SUSHI_KIND_MASK_ALL, RandomRange(game, 0, 4));"
mutate $L "        c->order[i] = Sushi_NthKind(mask, RandomRange(game, 0, kinds - 1));" "        c->order[i] = Sushi_NthKind(mask, RandomRange(game, 0, kinds - 1) % 2);"
mutate $L "        c->order[i] = Sushi_NthKind(mask, RandomRange(game, 0, kinds - 1));" "        c->order[i] = Sushi_NthKind(mask, kinds - 1 - RandomRange(game, 0, kinds - 1));"
mutate $L "    mask &= SUSHI_KIND_MASK_ALL;\n    return mask != 0 ? mask : SUSHI_KIND_MASK_FALLBACK;" "    return mask != 0 ? mask : SUSHI_KIND_MASK_FALLBACK;"
mutate $L "    return mask != 0 ? mask : SUSHI_KIND_MASK_FALLBACK;" "    return mask != 0 ? mask : SUSHI_KIND_MASK_ALL;"
mutate $L "        if ((mask & SUSHI_KIND_BIT(kind)) && index-- == 0)" "        if ((mask & SUSHI_KIND_BIT(kind)) && --index == 0)"
mutate $L "        if (mask & SUSHI_KIND_BIT(kind))\n            count++;" "        if (mask & SUSHI_KIND_BIT(kind))\n            count += kind != SUSHI_KIND_MENEGI;"
mutate $L "    if (!SushiLogic_KindAvailable(game, kind))\n        return Reject(game, SUSHI_NG_LOCKED);" ""
mutate $L "    if (ingredient == SUSHI_ING_SHARI)\n        return TRUE;" ""
# KindAvailable の「kind > NONE」は、Sushi_OrderKinds が NONE のビットを必ず消すので、消しても結果が変わらない（同値）。
# 代わりに、壊れた集合の扱い（Sushi_OrderKinds）を通らずに集合を直接読む誤りを入れる
mutate $L "&& (Sushi_OrderKinds(game->params.orderKinds) & SUSHI_KIND_BIT(kind))" "&& (game->params.orderKinds & SUSHI_KIND_BIT(kind))"
mutate $L "        if (SushiLogic_IngredientAvailable(game, next))\n            break;" "        break;"
mutate $L "        if (SushiLogic_IngredientAvailable(game, next))\n            break;" "        if (SushiLogic_IngredientAvailable(game, next) || next == SUSHI_ING_MENEGI)\n            break;"
# 難易度の表と営業の値の検査（sushi_difficulty.c）
D=sushi_difficulty.c
mutate $D "orderKinds != 0" "orderKinds != 1"
mutate $D "(params->orderKinds & ~SUSHI_KIND_MASK_ALL) == 0" "(params->orderKinds & ~0xFF) == 0"
echo "$total 件中 見逃し $missed 件"
rm -rf "$M"
[ $missed -eq 0 ]
