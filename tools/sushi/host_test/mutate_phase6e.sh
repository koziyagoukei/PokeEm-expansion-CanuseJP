#!/bin/sh
# Phase 6E（経営の釣り合いの設定: 売値の表、解放の値段と順、来店の間隔の倍率）の試験が、わざと入れた誤りを見つけるかを確かめる（試験自体の検査）。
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
# 売値の表（sushi_recipes.c）
R=sushi_recipes.c
mutate $R "        [SUSHI_KIND_SALMON] = 200," "        [SUSHI_KIND_SALMON] = 190,"
mutate $R "        [SUSHI_KIND_IKA]    = 160," "        [SUSHI_KIND_IKA]    = 120,"
mutate $R "        [SUSHI_KIND_TAMAGO] = 100,\n        [SUSHI_KIND_MENEGI] = 250," "        [SUSHI_KIND_TAMAGO] = 110,\n        [SUSHI_KIND_MENEGI] = 250,"
mutate $R "        [SUSHI_KIND_MENEGI] = 250," "        [SUSHI_KIND_MENEGI] = 180,"
mutate $R "    if (kind >= SUSHI_KIND_COUNT)\n        return 0;\n    if (table" "    if (kind >= SUSHI_KIND_MENEGI)\n        return 0;\n    if (table"
# 範囲の確かめを「>」にする書き換えは、kind == SUSHI_KIND_COUNT で表の1つ先を読むだけで、PC ではその先がたまたま0のため
# 結果が変わらず決められない（6D の UpgradePrice と同じ）。範囲外が0になることは試験で確かめているので、ここでは書き換えない。
mutate $R "    if (table == SUSHI_PRICES_STANDARD || table >= SUSHI_PRICE_TABLE_COUNT)" "    if (table == SUSHI_PRICES_STANDARD)"
mutate $R "    if (table == SUSHI_PRICES_STANDARD || table >= SUSHI_PRICE_TABLE_COUNT)" "    if (table >= SUSHI_PRICE_TABLE_COUNT)"
mutate $R "    return gSushiShopSalePrices[table - 1][kind];" "    return gSushiRecipes[kind].price;"
# 売値を使う3か所（基本売上、スピードボーナス、コンボボーナス）が、営業の表を使うこと（sushi_logic.c）
L=sushi_logic.c
mutate $L "    return Sushi_SalePrice(game->params.priceTable, kind);" "    return Sushi_SalePrice(0 * game->params.priceTable, kind);"
mutate $L "    return SushiLogic_OrderPrice(game, customer) * SUSHI_SPEED_BONUS_PERCENT / 100;" "    struct SushiGame copy = *game;\n    copy.params.priceTable = 0;\n    return SushiLogic_OrderPrice(&copy, customer) * SUSHI_SPEED_BONUS_PERCENT / 100;"
mutate $L "    c->pendingBonus += SushiLogic_KindPrice(game, game->eventKind)" "    c->pendingBonus += Sushi_SalePrice(0, game->eventKind)"
mutate $L "        game->stats.sales += SushiLogic_OrderPrice(game, c);" "        game->stats.sales += SushiLogic_OrderPrice(game, c) * 0 + c->orderCount * 150;"
# 営業の値の確かめ（sushi_difficulty.c）
D=sushi_difficulty.c
mutate $D "        && params->priceTable < SUSHI_PRICE_TABLE_COUNT;" "        && params->priceTable <= SUSHI_PRICE_TABLE_COUNT;"
mutate $D "        && params->priceTable < SUSHI_PRICE_TABLE_COUNT;" "        ;"
# 店の設定（sushi_shop.c）
S=sushi_shop.c
mutate $S "[SUSHI_UNLOCK_PRICES_6E] = { [SUSHI_KIND_IKA] = 6000," "[SUSHI_UNLOCK_PRICES_6E] = { [SUSHI_KIND_IKA] = 4000,"
mutate $S "[SUSHI_KIND_SALMON] = 12000," "[SUSHI_KIND_SALMON] = 8000,"
mutate $S "[SUSHI_KIND_MENEGI] = 18000 }" "[SUSHI_KIND_MENEGI] = 12000 }"
mutate $S "= { SUSHI_KIND_IKA, SUSHI_KIND_SALMON, SUSHI_KIND_MENEGI };" "= { SUSHI_KIND_SALMON, SUSHI_KIND_IKA, SUSHI_KIND_MENEGI };"
mutate $S "    [SUSHI_ARRIVAL_B] = { [1] = 100, [2] = 97," "    [SUSHI_ARRIVAL_B] = { [1] = 100, [2] = 95,"
mutate $S "[3] = 94, [4] = 90 }," "[3] = 94, [4] = 85 },"
mutate $S "    [SUSHI_ARRIVAL_C] = { [1] = 100, [2] = 100, [3] = 100, [4] = 100 }," "    [SUSHI_ARRIVAL_C] = { [1] = 100, [2] = 100, [3] = 100, [4] = 90 },"
mutate $S ".unlockOrder = SUSHI_UNLOCK_ORDER_FIXED, .arrival = SUSHI_ARRIVAL_B }," ".unlockOrder = SUSHI_UNLOCK_ORDER_FREE, .arrival = SUSHI_ARRIVAL_B },"
mutate $S "    [SUSHI_SHOP_BALANCE_6D] = { .salePrices = SUSHI_PRICES_STANDARD," "    [SUSHI_SHOP_BALANCE_6D] = { .salePrices = SUSHI_PRICES_6E,"
mutate $S "    shop->balance = *DefaultBalance();" ""
mutate $S "        && balance->salePrices < SUSHI_PRICE_TABLE_COUNT\n" "        && balance->salePrices <= SUSHI_PRICE_TABLE_COUNT\n"
mutate $S "        && balance->unlockPrices < SUSHI_UNLOCK_PRICES_COUNT\n" "\n"
mutate $S "        && balance->unlockOrder < SUSHI_UNLOCK_ORDER_COUNT\n" "\n"
mutate $S "        && balance->arrival < SUSHI_ARRIVAL_COUNT;" "        && balance->arrival <= SUSHI_ARRIVAL_COUNT;"
mutate $S "    return balance != NULL\n" "    return\n"
mutate $S "    if (!SushiShop_IsReady(shop))\n    {\n        *out = *def;\n        return;\n    }" "    if (shop == NULL)\n    {\n        *out = *def;\n        return;\n    }"
mutate $S "    out->salePrices = shop->balance.salePrices < SUSHI_PRICE_TABLE_COUNT ? shop->balance.salePrices : def->salePrices;" "    out->salePrices = shop->balance.salePrices < SUSHI_PRICE_TABLE_COUNT ? shop->balance.salePrices : 1;"
mutate $S "    out->unlockPrices = shop->balance.unlockPrices < SUSHI_UNLOCK_PRICES_COUNT ? shop->balance.unlockPrices : def->unlockPrices;" "    out->unlockPrices = shop->balance.unlockPrices < SUSHI_UNLOCK_PRICES_COUNT ? shop->balance.unlockPrices : 1;"
mutate $S "    out->unlockOrder = shop->balance.unlockOrder < SUSHI_UNLOCK_ORDER_COUNT ? shop->balance.unlockOrder : def->unlockOrder;" "    out->unlockOrder = shop->balance.unlockOrder < SUSHI_UNLOCK_ORDER_COUNT ? shop->balance.unlockOrder : 1;"
mutate $S "    out->arrival = shop->balance.arrival < SUSHI_ARRIVAL_COUNT ? shop->balance.arrival : def->arrival;" "    out->arrival = shop->balance.arrival;"
mutate $S "    if (!SushiShop_IsReady(shop) || !SushiShop_ValidBalance(balance))\n        return FALSE;" "    if (!SushiShop_IsReady(shop))\n        return FALSE;"
mutate $S "    if (!SushiShop_IsReady(shop) || !SushiShop_ValidBalance(balance))\n        return FALSE;" "    if (shop == NULL || !SushiShop_ValidBalance(balance))\n        return FALSE;"
mutate $S "    return Sushi_SalePrice(balance.salePrices, kind);" "    return Sushi_SalePrice(0, kind);"
mutate $S "    return gSushiRecipePriceTables[balance.unlockPrices][kind];" "    return gSushiRecipePriceTables[0][kind];"
mutate $S "    if (balance.unlockOrder != SUSHI_UNLOCK_ORDER_FIXED)\n        return SUSHI_KIND_NONE;" ""
mutate $S "    for (i = 1; i < SUSHI_UNLOCK_ORDER_LENGTH; i++)" "    for (i = 2; i < SUSHI_UNLOCK_ORDER_LENGTH; i++)"
mutate $S "            return gSushiUnlockOrder[i - 1];" "            return gSushiUnlockOrder[0];"
mutate $S "    if (SushiShop_RequiredRecipe(shop, kind) != SUSHI_KIND_NONE && !SushiShop_IsRecipeUnlocked(shop, SushiShop_RequiredRecipe(shop, kind)))\n        return SUSHI_SHOP_BUY_LOCKED;" ""
mutate $S "    if (SushiShop_RequiredRecipe(shop, kind) != SUSHI_KIND_NONE && !SushiShop_IsRecipeUnlocked(shop, SushiShop_RequiredRecipe(shop, kind)))\n        return SUSHI_SHOP_BUY_LOCKED;" "    if (SushiShop_RequiredRecipe(shop, kind) != SUSHI_KIND_NONE && !SushiShop_IsRecipeUnlocked(shop, SushiShop_RequiredRecipe(shop, kind)))\n        return SUSHI_SHOP_BUY_NO_FUNDS;"
mutate $S "    if (SushiShop_RequiredRecipe(shop, kind) != SUSHI_KIND_NONE && !SushiShop_IsRecipeUnlocked(shop, SushiShop_RequiredRecipe(shop, kind)))" "    if (SushiShop_RequiredRecipe(shop, kind) != SUSHI_KIND_NONE && !SushiShop_IsRecipeUnlocked(shop, kind))"
mutate $S "    return gSushiShopArrivalTables[balance.arrival][stage];" "    return gSushiShopArrivalTables[0][stage];"
mutate $S "    params->priceTable = balance.salePrices;" ""
mutate $S "    params->priceTable = balance.salePrices;" "    params->priceTable = shop->balance.salePrices;"
echo "$total 件中 見逃し $missed 件"
rm -rf "$M"
[ $missed -eq 0 ]
