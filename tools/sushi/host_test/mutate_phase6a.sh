#!/bin/sh
# Phase 6A（店舗経営のデータ）の試験が、わざと入れた誤りを見つけるかを確かめる（試験自体の検査）。
# ロジックの写しを1か所ずつ書き換えて run.sh を流し、失敗しなかった書き換えを「見逃し」として出す。
# 結果の変わらない書き換え（ほかの条件で同じ値が断られる、0円の加算は条件が無くても0円）は入れていない。理由は phase6a_report.md。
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
    if SUSHI_SRC="$M" sh "$ROOT/tools/sushi/host_test/run.sh" >/dev/null 2>&1; then
        missed=$((missed + 1)); echo "見逃し  $1: $2 -> $3"
    else
        echo "検出    $1: $2 -> $3"
    fi
}
S=sushi_shop.c
# 初期状態
mutate $S "static const u8 sInitialRecipes[] = { SUSHI_KIND_MAGURO, SUSHI_KIND_TAMAGO };" "static const u8 sInitialRecipes[] = { SUSHI_KIND_MAGURO, SUSHI_KIND_SALMON };"
mutate $S "static const u8 sInitialRecipes[] = { SUSHI_KIND_MAGURO, SUSHI_KIND_TAMAGO };" "static const u8 sInitialRecipes[] = { SUSHI_KIND_MAGURO, SUSHI_KIND_TAMAGO, SUSHI_KIND_IKA };"
mutate $S "    shop->initialized = TRUE;\n}" "    shop->initialized = TRUE;\n    shop->funds = 100;\n}"
mutate $S "    shop->initialized = TRUE;\n}" "    shop->initialized = TRUE;\n    shop->equipLevel[SUSHI_EQUIP_SEATING] = 1;\n}"
# 再初期化
mutate $S "    if (shop == NULL || SushiShop_IsReady(shop))\n        return FALSE;" "    if (shop == NULL)\n        return FALSE;"
mutate $S "    return shop != NULL && shop->initialized && shop->version == SUSHI_SHOP_DATA_VERSION;" "    return shop != NULL && shop->initialized;"
mutate $S "    return shop != NULL && shop->initialized && shop->version == SUSHI_SHOP_DATA_VERSION;" "    return shop != NULL;"
# 資金
mutate $S "        amount = room;   // 上限で止める" "        amount = amount;   // 上限で止める"
mutate $S "amount == 0 || amount > SUSHI_SHOP_FUNDS_MAX || shop->funds > SUSHI_SHOP_FUNDS_MAX)" "amount == 0 || amount >= SUSHI_SHOP_FUNDS_MAX || shop->funds > SUSHI_SHOP_FUNDS_MAX)"
mutate $S "amount == 0 || amount > SUSHI_SHOP_FUNDS_MAX || shop->funds > SUSHI_SHOP_FUNDS_MAX)" "amount == 0 || shop->funds > SUSHI_SHOP_FUNDS_MAX)"
mutate $S "amount == 0 || amount > SUSHI_SHOP_FUNDS_MAX || shop->funds > SUSHI_SHOP_FUNDS_MAX)" "amount == 0 || amount > SUSHI_SHOP_FUNDS_MAX)"
mutate $S "&& amount <= SUSHI_SHOP_FUNDS_MAX && shop->funds >= amount;" "&& amount <= SUSHI_SHOP_FUNDS_MAX && shop->funds > amount;"
mutate $S "&& amount <= SUSHI_SHOP_FUNDS_MAX && shop->funds >= amount;" "&& amount <= SUSHI_SHOP_FUNDS_MAX;"
mutate $S "    return SushiShop_IsReady(shop) && amount != 0 &&" "    return SushiShop_IsReady(shop) &&"
mutate $S "    if (!SushiShop_CanPay(shop, amount))\n        return FALSE;\n    shop->funds -= amount;" "    shop->funds -= amount;\n    if (!SushiShop_CanPay(shop, amount))\n        return FALSE;"
# レシピ・設備
# Phase 6C で解放の判定を「初期のレシピ、または値が1」に変えたので、同じ誤りを新しい形に入れる
mutate $S "    return SushiShop_IsInitialRecipe(kind) || shop->recipeUnlocked[kind] == TRUE;" "    return SushiShop_IsInitialRecipe(kind) || shop->recipeUnlocked[kind] == TRUE || kind == SUSHI_KIND_IKA;"
mutate $S "|| kind >= SUSHI_KIND_COUNT || SushiShop_IsRecipeUnlocked(shop, kind))\n        return FALSE;" "|| kind >= SUSHI_KIND_COUNT)\n        return FALSE;"
# 営業の番号
mutate $S "    if (shop->lastTicket == 0)\n        shop->lastTicket = 1;" ""
mutate $S "    shop->openTicket = shop->lastTicket;" "    if (shop->openTicket == 0)\n        shop->openTicket = shop->lastTicket;"
mutate $S "    if (SushiShop_IsReady(shop) && ticket != 0 && shop->openTicket == ticket)" "    if (SushiShop_IsReady(shop))"
mutate $S "    shop->openTicket = 0;   // 先に閉じる" "    // shop->openTicket = 0;   // 先に閉じる"
mutate $S "    if (ticket == 0 || ticket != shop->openTicket)" "    if (ticket == 0)"
# 反映の条件
mutate $S "    if (report->mode != SUSHI_MODE_SHOP)\n        return SUSHI_SHOP_REJECT_MODE;" ""
mutate $S "    if (!report->finished)\n        return SUSHI_SHOP_REJECT_NOT_FINISHED;" ""
mutate $S "     || stats->sales + stats->comboBonus + stats->speedBonus != report->totalSales)" "     )"
mutate $S "    if (report->totalSales > SUSHI_SHOP_FUNDS_MAX\n     ||" "    if ("
# 反映の中身
mutate $S "    day->fundsAdded = report->totalSales != 0 ? SushiShop_AddFunds(shop, report->totalSales) : 0;" "    day->fundsAdded = report->totalSales != 0 ? SushiShop_AddFunds(shop, stats->sales) : 0;"
mutate $S "    shop->totalSales = AddSaturated(shop->totalSales, report->totalSales, SUSHI_SHOP_TOTAL_SALES_MAX);" "    shop->totalSales = AddSaturated(shop->totalSales, day->fundsAdded, SUSHI_SHOP_TOTAL_SALES_MAX);"
mutate $S "    if (value >= max || add >= max - value)" "    if (value >= max)"
mutate $S "    if (shop->daysCompleted < SUSHI_SHOP_DAYS_MAX)\n        shop->daysCompleted++;" "    if (shop->daysCompleted < SUSHI_SHOP_DAYS_MAX && report->totalSales != 0)\n        shop->daysCompleted++;"
mutate $S "    if (shop->daysCompleted < SUSHI_SHOP_DAYS_MAX)\n        shop->daysCompleted++;" "    shop->daysCompleted++;"
mutate $S "    day->day = SushiShop_CurrentDay(shop);   // 日数を足す前の「今日」" "    day->day = shop->daysCompleted;"
mutate $S "    day->rank = report->rank;" "    day->rank = SUSHI_RANK_NONE;"
mutate $S "    day->valid = TRUE;" ""
mutate $S "    return shop->daysCompleted < SUSHI_SHOP_DAYS_MAX ? shop->daysCompleted + 1u : SUSHI_SHOP_DAYS_MAX;" "    return shop->daysCompleted + 1u;"
# 営業の値と範囲の確かめ（sushi_difficulty.c）
mutate $S "    *params = *Sushi_DifficultyParams(difficulty);" "    *params = *Sushi_DifficultyParams(difficulty);\n    params->patienceFrames += 1;"
mutate sushi_difficulty.c "        && params->orderMax <= SUSHI_MAX_ORDER" "        && params->orderMax <= SUSHI_MAX_ORDER + 1"
mutate sushi_difficulty.c "        && params->arrivalMinFrames <= params->arrivalMaxFrames" "        && params->arrivalMinFrames < params->arrivalMaxFrames"
mutate sushi_difficulty.c "        && params->lastOrderFrames < params->businessFrames\n" "        && params->lastOrderFrames <= params->businessFrames\n"   # 6C で後ろに注文の集合の検査が続くようになった
mutate sushi_difficulty.c "        && params->firstArrivalFrames < params->businessFrames" "        && params->firstArrivalFrames <= params->businessFrames"
# スコアアタックとの独立（sushi_result.c、sushi_session.c）
mutate sushi_result.c "    result->mode = SUSHI_MODE_SCORE_ATTACK;" "    result->mode = SUSHI_MODE_SHOP;"
mutate sushi_session.c "    if (!result->finished || result->mode != SUSHI_MODE_SCORE_ATTACK ||" "    if (!result->finished ||"
mutate sushi_session.c "    session->mode = SUSHI_MODE_SCORE_ATTACK;" "    session->mode = SUSHI_MODE_SHOP;"
echo "$total 件中 見逃し $missed 件"
rm -rf "$M"
[ $missed -eq 0 ]
