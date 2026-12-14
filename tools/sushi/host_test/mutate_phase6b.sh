#!/bin/sh
# Phase 6B（モード選択・経営画面・画面の移り変わり）の試験が、わざと入れた誤りを見つけるかを確かめる（試験自体の検査）。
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
    if SUSHI_SRC="$M" sh "$ROOT/tools/sushi/host_test/run.sh" >/dev/null 2>&1; then
        missed=$((missed + 1)); echo "見逃し  $1: $2 -> $3"
    else
        echo "検出    $1: $2 -> $3"
    fi
}
F=sushi_flow.c
# 入店と操作案内
mutate $F "    flow->screen = showHelp ? SUSHI_SCREEN_HELP : SUSHI_SCREEN_MODE;" "    flow->screen = showHelp ? SUSHI_SCREEN_HELP : SUSHI_SCREEN_DIFFICULTY;"
mutate $F "    flow->screen = showHelp ? SUSHI_SCREEN_HELP : SUSHI_SCREEN_MODE;" "    flow->screen = SUSHI_SCREEN_HELP;"
mutate $F "    flow->helpReturn = SUSHI_SCREEN_MODE;" "    flow->helpReturn = SUSHI_SCREEN_DIFFICULTY;"
mutate $F "            flow->helpReturn = SUSHI_SCREEN_DIFFICULTY;\n" ""
# モード選択
mutate $F "            session->mode = SUSHI_MODE_SHOP;\n            return SUSHI_SCREEN_SHOP;" "            return SUSHI_SCREEN_SHOP;"
mutate $F "            session->mode = SUSHI_MODE_SCORE_ATTACK;\n" ""
mutate $F "        if (event == SUSHI_FLOW_MODE_LEAVE)\n            return SUSHI_SCREEN_EXIT;" "        if (event == SUSHI_FLOW_MODE_LEAVE)\n            return SUSHI_SCREEN_SHOP;"
# 経営画面
mutate $F "        if (event == SUSHI_FLOW_SHOP_OPEN)\n            return SUSHI_SCREEN_DIFFICULTY;" "        if (event == SUSHI_FLOW_SHOP_OPEN)\n            return SUSHI_SCREEN_GAME;"
mutate $F "            flow->viewOnly = TRUE;\n" ""
mutate $F "        if (event == SUSHI_FLOW_SHOP_BACK)\n            return SUSHI_SCREEN_MODE;" "        if (event == SUSHI_FLOW_SHOP_BACK)\n            return SUSHI_SCREEN_EXIT;"
# 難易度
mutate $F "            return shop ? SUSHI_SCREEN_SHOP : SUSHI_SCREEN_MODE;" "            return SUSHI_SCREEN_MODE;"
mutate $F "            return shop ? SUSHI_SCREEN_SHOP : SUSHI_SCREEN_MODE;" "            return shop ? SUSHI_SCREEN_SHOP : SUSHI_SCREEN_EXIT;"
# 営業の終わり
mutate $F "            flow->viewOnly = FALSE;\n            return SUSHI_SCREEN_RESULT;" "            return SUSHI_SCREEN_RESULT;"
mutate $F "            return shop ? SUSHI_SCREEN_SHOP : SUSHI_SCREEN_EXIT;" "            return SUSHI_SCREEN_SHOP;"
mutate $F "            return shop ? SUSHI_SCREEN_SHOP : SUSHI_SCREEN_EXIT;" "            return SUSHI_SCREEN_EXIT;"
# 成績画面
mutate $F "                flow->viewOnly = FALSE;\n                return SUSHI_SCREEN_SHOP;" "                return SUSHI_SCREEN_SHOP;"
mutate $F "            break;\n        }\n        if (event == SUSHI_FLOW_RESULT_LEAVE)" "        }\n        if (event == SUSHI_FLOW_RESULT_LEAVE)"
mutate $F "        if (shop && event == SUSHI_FLOW_RESULT_SHOP)" "        if (event == SUSHI_FLOW_RESULT_SHOP)"
mutate $F "        if (!shop && event == SUSHI_FLOW_RESULT_RETRY)" "        if (event == SUSHI_FLOW_RESULT_RETRY)"
mutate $F "        if (!shop && event == SUSHI_FLOW_RESULT_DIFFICULTY)" "        if (event == SUSHI_FLOW_RESULT_DIFFICULTY)"
mutate $F "    if (event == SUSHI_FLOW_LOAD_FAILED)\n        return SUSHI_SCREEN_EXIT;" ""
mutate $F "    flow->screen = Next(flow, session, event);" "    if (event != SUSHI_FLOW_NONE)\n        flow->screen = Next(flow, session, event);\n    else\n        flow->screen = SUSHI_SCREEN_EXIT;"
# 選択肢の操作
mutate $F "    menu->lock = SUSHI_DIFFICULTY_LOCK_FRAMES;" "    menu->lock = 0;"
mutate $F "    menu->prevHeld = 0xFFFF; // 前の画面から押しっぱなしのキーは無視" "    menu->prevHeld = 0;"
mutate $F "        if ((newKeys & (SUSHI_KEY_A | SUSHI_KEY_B)) && menu->lock < SUSHI_RESULT_QUIET_FRAMES)" "        if ((newKeys & SUSHI_KEY_A) && menu->lock < SUSHI_RESULT_QUIET_FRAMES)"
mutate $F "        if (!SushiListMenu_IsEnabled(menu, menu->cursor))\n            return SUSHI_LIST_ACTION_DENIED;" ""
mutate $F "    return item < menu->count && !(menu->disabled & (1 << item));" "    return item < menu->count;"
mutate $F "    menu->cursor = cursor < menu->count ? cursor : 0;" "    menu->cursor = cursor;"
mutate $F "        menu->cursor = (menu->cursor + ((newKeys & SUSHI_KEY_DOWN) ? 1 : menu->count - 1)) % menu->count;" "        menu->cursor = (menu->cursor + ((newKeys & SUSHI_KEY_DOWN) ? 1 : menu->count - 1)) % SUSHI_LIST_MAX_ITEMS;"
mutate $F "    if (cursor == SUSHI_MODE_ITEM_SHOP)\n        return SUSHI_FLOW_MODE_SHOP;" "    if (cursor == SUSHI_MODE_ITEM_SHOP)\n        return SUSHI_FLOW_MODE_SCORE;"
mutate $F "    if (cursor == SUSHI_SHOP_ITEM_VIEW)\n        return SUSHI_FLOW_SHOP_VIEW;" "    if (cursor == SUSHI_SHOP_ITEM_VIEW)\n        return SUSHI_FLOW_SHOP_OPEN;"
mutate $F "    if (action == SUSHI_LIST_ACTION_CANCEL)\n        return SUSHI_FLOW_SHOP_BACK;" "    if (action == SUSHI_LIST_ACTION_CANCEL)\n        return SUSHI_FLOW_SHOP_LEAVE;"
mutate $F "    if (action == SUSHI_DIFFICULTY_ACTION_LEAVE)\n        return SUSHI_FLOW_DIFFICULTY_BACK;" "    if (action == SUSHI_DIFFICULTY_ACTION_LEAVE)\n        return SUSHI_FLOW_MODE_LEAVE;"
mutate $F "    if (action == SUSHI_MENU_ACTION_SHOP)\n        return SUSHI_FLOW_RESULT_SHOP;" "    if (action == SUSHI_MENU_ACTION_SHOP)\n        return SUSHI_FLOW_RESULT_LEAVE;"
# 成績画面の選択肢（sushi_result.c）
R=sushi_result.c
mutate $R "    [SUSHI_RESULT_KIND_SHOP]  = SUSHI_SHOP_MENU_COUNT," "    [SUSHI_RESULT_KIND_SHOP]  = SUSHI_MENU_COUNT,"
mutate $R "    [SUSHI_RESULT_KIND_SHOP]  = { [SUSHI_SHOP_MENU_BACK] = SUSHI_MENU_ACTION_SHOP, [SUSHI_SHOP_MENU_LEAVE] = SUSHI_MENU_ACTION_LEAVE }," "    [SUSHI_RESULT_KIND_SHOP]  = { [SUSHI_SHOP_MENU_BACK] = SUSHI_MENU_ACTION_RETRY, [SUSHI_SHOP_MENU_LEAVE] = SUSHI_MENU_ACTION_LEAVE },"
mutate $R "    u16 decideKeys = menu->kind == SUSHI_RESULT_KIND_VIEW ? (SUSHI_KEY_A | SUSHI_KEY_B) : SUSHI_KEY_A;" "    u16 decideKeys = SUSHI_KEY_A | SUSHI_KEY_B;"
mutate $R "    u16 decideKeys = menu->kind == SUSHI_RESULT_KIND_VIEW ? (SUSHI_KEY_A | SUSHI_KEY_B) : SUSHI_KEY_A;" "    u16 decideKeys = SUSHI_KEY_A;"
mutate $R "    if ((newKeys & (SUSHI_KEY_UP | SUSHI_KEY_DOWN)) && count > 1)" "    if (newKeys & (SUSHI_KEY_UP | SUSHI_KEY_DOWN))"
mutate $R "    menu->kind = kind < SUSHI_RESULT_KIND_COUNT ? kind : SUSHI_RESULT_KIND_SCORE;" "    menu->kind = kind < SUSHI_RESULT_KIND_COUNT ? kind : SUSHI_RESULT_KIND_VIEW;"
# 前回の成績（sushi_shop.c）
S=sushi_shop.c
mutate $S "    out->newRecord = FALSE;   // 経営の営業はハイスコアに入れない" "    out->newRecord = TRUE;"
mutate $S "    out->mode = SUSHI_MODE_SHOP;\n    return TRUE;" "    out->mode = SUSHI_MODE_SCORE_ATTACK;\n    return TRUE;"
mutate $S "    if (!SushiShop_IsReady(shop) || out == NULL || !shop->lastDay.valid)" "    if (!SushiShop_IsReady(shop) || out == NULL)"
mutate $S "    out->achievement = day->achievement;" "    out->achievement = 0;"
mutate $S "    day->fundsAfter = shop->funds;" "    day->fundsAfter = shop->funds - day->fundsAdded;"
mutate $S "    day->stats = *stats;" "    day->stats = *stats;\n    day->stats.mistakes++;"
mutate $S "    day->achievement = report->achievement;" ""
echo "$total 件中 見逃し $missed 件"
rm -rf "$M"
[ $missed -eq 0 ]
