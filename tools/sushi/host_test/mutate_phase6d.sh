#!/bin/sh
# Phase 6D（設備の強化・店の段階・営業の値の合成・調理時間）の試験が、わざと入れた誤りを見つけるかを確かめる（試験自体の検査）。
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
# 設備の表と店の段階の表（sushi_shop.c）
S=sushi_shop.c
mutate $S "{ .price = 7500, .percent = 150 }" "{ .price = 7500, .percent = 140 }"
mutate $S "{ .price = 15000, .percent = 100 }" "{ .price = 10000, .percent = 100 }"
mutate $S "{ .price = 0, .percent = 100 }, { .price = 6000, .percent = 110 }" "{ .price = 0, .percent = 100 }, { .price = 6000, .percent = 100 }"
mutate $S "{ .price = 12000, .percent = 120 }" "{ .price = 8000, .percent = 120 }"
mutate $S "[3] = 90, [4] = 85" "[3] = 90, [4] = 90"
mutate $S "[2] = 95," "[2] = 100,"
# 段階の読み出し
mutate $S "? shop->equipLevel[equipment] : 0;" "? shop->equipLevel[equipment] : SUSHI_EQUIP_LEVEL_MAX;"
mutate $S "    if (equipment >= SUSHI_EQUIP_COUNT || level > SUSHI_EQUIP_LEVEL_MAX)\n        return 0;" ""
# 強化の確かめ
mutate $S "    if (!SushiShop_IsReady(shop) || equipment >= SUSHI_EQUIP_COUNT)\n        return SUSHI_SHOP_BUY_INVALID;\n    level" "    if (equipment >= SUSHI_EQUIP_COUNT)\n        return SUSHI_SHOP_BUY_INVALID;\n    level"
mutate $S "    if (level > SUSHI_EQUIP_LEVEL_MAX)\n        return SUSHI_SHOP_BUY_INVALID;   // 壊れた値" "    if (level > SUSHI_EQUIP_LEVEL_MAX + 1)\n        return SUSHI_SHOP_BUY_INVALID;   // 壊れた値"
mutate $S "    if (level == SUSHI_EQUIP_LEVEL_MAX)\n        return SUSHI_SHOP_BUY_OWNED;" ""
mutate $S "    if (level == SUSHI_EQUIP_LEVEL_MAX)\n        return SUSHI_SHOP_BUY_OWNED;" "    if (level >= SUSHI_EQUIP_LEVEL_MAX - 1)\n        return SUSHI_SHOP_BUY_OWNED;"
mutate $S "    if (!SushiShop_CanPay(shop, price))\n        return SUSHI_SHOP_BUY_NO_FUNDS;" ""
mutate $S "    if (!SushiShop_CanPay(shop, price))" "    if (!SushiShop_CanPay(shop, price + 1))"
mutate $S "    price = gSushiEquipTable[equipment][level + 1].price;" "    price = gSushiEquipTable[equipment][level].price;"
# 強化
mutate $S "    enum SushiShopBuy result = SushiShop_CheckUpgrade(shop, equipment);\n    u32 level;\n\n    if (result != SUSHI_SHOP_BUY_OK)\n        return result;" "    enum SushiShopBuy result = SushiShop_CheckUpgrade(shop, equipment);\n    u32 level;\n\n    if (result == SUSHI_SHOP_BUY_INVALID)\n        return result;"
mutate $S "    if (!SushiShop_Pay(shop, gSushiEquipTable[equipment][level + 1].price))" "    if (!SushiShop_Pay(shop, gSushiEquipTable[equipment][level].price))"
mutate $S "    if (!SushiShop_Pay(shop, gSushiEquipTable[equipment][level + 1].price))\n        return SUSHI_SHOP_BUY_NO_FUNDS;   // CheckUpgrade が通れば起きない。起きても何も変えていない" ""
mutate $S "    shop->equipLevel[equipment] = level + 1;" "    shop->equipLevel[equipment] = level + 2;"
mutate $S "    shop->equipLevel[equipment] = level + 1;" ""
mutate $S "    return gSushiEquipTable[equipment][shop->equipLevel[equipment] + 1].price;" "    return gSushiEquipTable[equipment][shop->equipLevel[equipment]].price;"
# 値段は次の段階があるとき（買える・資金不足）だけ読む。最初の形（INVALID と OWNED を除く）では、OWNED を外す誤りが表の外を読み、
# PC ではたまたま 0 が読めて見逃したので、読める場合を並べる形に直した
# 「INVALID のときだけ 0」に変える誤り（最大の段階で表の外を読む）は入れない。表の外の値は未定義で、PC では調理台は
# 客席の Lv.1 の値段（0）、客席は表の後ろの0を読むので、試験が区別できない。ROM の動きを試験では決められないので、
# 値段を読む条件は「買える・資金不足のときだけ」と並べる形にして、次の行の誤り（資金不足を外す）で確かめる。
mutate $S "    if (result != SUSHI_SHOP_BUY_OK && result != SUSHI_SHOP_BUY_NO_FUNDS)\n        return 0;" "    if (result != SUSHI_SHOP_BUY_OK)\n        return 0;"
# 店の段階
mutate $S "    if (count == 0)\n        return 0;" ""
mutate $S "    if (count - 1 > SUSHI_SHOP_STAGE_MAX)\n        return SUSHI_SHOP_STAGE_MAX;\n    return count - 1;" "    return count - 2;"
mutate $S "    return Sushi_KindCount(SushiShop_RecipeMask(shop));" "    return Sushi_KindCount(SushiShop_RecipeMask(shop)) + 1;"
# 合成
mutate $S "    params->arrivalMinFrames = Sushi_ScalePercent(params->arrivalMinFrames, SushiShop_StageArrivalPercent(shop));" ""
mutate $S "    params->arrivalMaxFrames = Sushi_ScalePercent(params->arrivalMaxFrames, SushiShop_StageArrivalPercent(shop));" ""
mutate $S "    params->arrivalMaxFrames = Sushi_ScalePercent(params->arrivalMaxFrames, SushiShop_StageArrivalPercent(shop));" "    params->arrivalMaxFrames = Sushi_ScalePercent(params->arrivalMinFrames, SushiShop_StageArrivalPercent(shop));"
mutate $S "    params->patienceFrames = Sushi_ScalePercent(params->patienceFrames, SushiShop_EquipPercent(SUSHI_EQUIP_SEATING, SushiShop_EquipmentLevel(shop, SUSHI_EQUIP_SEATING)));" ""
mutate $S "SushiShop_EquipPercent(SUSHI_EQUIP_SEATING, SushiShop_EquipmentLevel(shop, SUSHI_EQUIP_SEATING))" "SushiShop_EquipPercent(SUSHI_EQUIP_SEATING, SushiShop_EquipmentLevel(shop, SUSHI_EQUIP_COUNTER))"
mutate $S "    params->cookPercent = SushiShop_EquipPercent(SUSHI_EQUIP_COUNTER, SushiShop_EquipmentLevel(shop, SUSHI_EQUIP_COUNTER));" ""
mutate $S "    params->cookPercent = SushiShop_EquipPercent(SUSHI_EQUIP_COUNTER, SushiShop_EquipmentLevel(shop, SUSHI_EQUIP_COUNTER));" "    params->cookPercent = SushiShop_EquipPercent(SUSHI_EQUIP_COUNTER, shop->equipLevel[SUSHI_EQUIP_COUNTER] & 3);"
# 範囲の確かめと倍率の計算（sushi_difficulty.c）
D=sushi_difficulty.c
mutate $D "        && params->arrivalMaxFrames <= params->businessFrames " "        && params->arrivalMaxFrames <= params->businessFrames * 2 "
mutate $D "        && params->patienceFrames <= SUSHI_PATIENCE_FRAMES_MAX\n" "\n"
mutate $D "        && params->cookPercent >= SUSHI_COOK_PERCENT_MIN " "        && params->cookPercent >= 0 "
mutate $D "        && params->cookPercent <= SUSHI_COOK_PERCENT_MAX\n" "        && params->cookPercent <= 255\n"
# 難易度の表の「やさしい」と「ふつう」の調理の倍率（スコアアタックは 100% のまま）
mutate $D "        .cookPercent = SUSHI_COOK_PERCENT_BASE,\n        .priceTable = SUSHI_PRICES_STANDARD,\n    },\n    [SUSHI_DIFFICULTY_NORMAL]" "        .cookPercent = 110,\n        .priceTable = SUSHI_PRICES_STANDARD,\n    },\n    [SUSHI_DIFFICULTY_NORMAL]"
mutate $D "        .cookPercent = SUSHI_COOK_PERCENT_BASE,\n        .priceTable = SUSHI_PRICES_STANDARD,\n    },\n};" "        .cookPercent = 90,\n        .priceTable = SUSHI_PRICES_STANDARD,\n    },\n};"
mutate $D "    u32 result = (value * percent + 50) / 100;" "    u32 result = value * percent / 100;"
mutate $D "    u32 result = (value * percent + 50) / 100;" "    u32 result = (value * percent + 99) / 100;"
mutate $D "    return result <= 0xFFFF ? result : 0xFFFF;" "    return result & 0xFFFF;"
# 調理時間（sushi_logic.c）
L=sushi_logic.c
mutate $L "    slot->timerMax = SushiLogic_CookFrames(game, kind);" "    slot->timerMax = gSushiRecipes[kind].cookFrames;"
mutate $L "    if (percent == 0)\n        percent = SUSHI_COOK_PERCENT_BASE;" "    if (percent == 0)\n        percent = SUSHI_COOK_PERCENT_MIN;"
mutate $L "    else if (percent < SUSHI_COOK_PERCENT_MIN)\n        percent = SUSHI_COOK_PERCENT_MIN;" ""
mutate $L "    else if (percent > SUSHI_COOK_PERCENT_MAX)\n        percent = SUSHI_COOK_PERCENT_MAX;" ""
mutate $L "    if (frames < SUSHI_COOK_FRAMES_MIN)\n        frames = SUSHI_COOK_FRAMES_MIN;" ""
mutate $L "    if (kind >= SUSHI_KIND_COUNT)\n        kind = SUSHI_KIND_NONE;" "    if (kind >= SUSHI_KIND_COUNT)\n        kind = SUSHI_KIND_MAGURO;"
# 設備の画面の操作（sushi_market.c）と画面の移り変わり（sushi_flow.c）
K=sushi_market.c
mutate $K "    menu->rows = menu->list == SUSHI_MARKET_LIST_EQUIPMENT ? SUSHI_EQUIP_COUNT : SUSHI_MARKET_ROWS;" "    menu->rows = SUSHI_MARKET_ROWS;"
mutate $K "    if (menu->list == SUSHI_MARKET_LIST_EQUIPMENT)\n        return SushiShop_CheckUpgrade" "    if (FALSE)\n        return SushiShop_CheckUpgrade"
mutate $K "    if (menu->list != SUSHI_MARKET_LIST_RECIPES)\n        return SUSHI_KIND_NONE;" ""
mutate $K "    if (menu->list != SUSHI_MARKET_LIST_EQUIPMENT)\n        return SUSHI_EQUIP_COUNT;" ""
mutate $K "% menu->rows;" "% SUSHI_MARKET_ROWS;"
F=sushi_flow.c
mutate $F "        if (event == SUSHI_FLOW_SHOP_EQUIP)\n            return SUSHI_SCREEN_EQUIP;" ""
mutate $F "        if (event == SUSHI_FLOW_EQUIP_BACK)\n            return SUSHI_SCREEN_SHOP;" "        if (event == SUSHI_FLOW_EQUIP_BACK)\n            return SUSHI_SCREEN_MARKET;"
mutate $F "    if (cursor == SUSHI_SHOP_ITEM_EQUIP)\n        return SUSHI_FLOW_SHOP_EQUIP;" ""
echo "$total 件中 見逃し $missed 件"
rm -rf "$M"
[ $missed -eq 0 ]
