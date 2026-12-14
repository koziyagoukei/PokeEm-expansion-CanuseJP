#!/bin/sh
# Phase 5E・5F（ラストオーダー）の試験が、わざと入れた誤りを見つけるかを確かめる（試験自体の検査）。
# Phase 5F で標準を 300 にしたので、ラストオーダーのあとの調理・時間切れ・会計を壊す誤りと、標準の値の誤りを足した。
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
# 境界（sushi_logic.c）
mutate sushi_logic.c "game->framesLeft <= game->params.lastOrderFrames;" "game->framesLeft < game->params.lastOrderFrames;"
mutate sushi_logic.c "game->framesLeft <= game->params.lastOrderFrames;" "game->framesLeft <= game->params.lastOrderFrames + 1u;"
mutate sushi_logic.c "return game->params.lastOrderFrames != 0 && game->framesLeft" "return game->framesLeft"
# 来店を止める
mutate sushi_logic.c "freeSeat >= 0 && !SushiLogic_LastOrderPassed(game))" "freeSeat >= 0)"
# 止めるときに、来店の間隔の乱数を引いてしまう（ラストオーダーまでの並びは変わらないが、時刻の扱いが変わる）
mutate sushi_logic.c "freeSeat >= 0 && !SushiLogic_LastOrderPassed(game))" "freeSeat >= 0 && !(SushiLogic_LastOrderPassed(game) && RandomRange(game, 0, 1) < 2))"
# 止めたあとに、来ていた客を帰してしまう・待ち時間を縮める
mutate sushi_logic.c "    if (game->arrivalTimer == 0 && freeSeat >= 0 && !SushiLogic_LastOrderPassed(game))" "    if (SushiLogic_LastOrderPassed(game)) { u32 q; for (q = 0; q < SUSHI_SEATS; q++) if (game->seat[q].state == SUSHI_SEAT_WAITING && game->seat[q].patience > 2) game->seat[q].patience--; }\n    if (game->arrivalTimer == 0 && freeSeat >= 0 && !SushiLogic_LastOrderPassed(game))"
# 標準の値（sushi_difficulty.c）
mutate sushi_difficulty.c ".orderMax = 2,\n        .lastOrderFrames = SUSHI_LAST_ORDER_FRAMES," ".orderMax = 2,\n        .lastOrderFrames = 298,"
mutate sushi_difficulty.c ".orderMax = SUSHI_ORDER_MAX,\n        .lastOrderFrames = SUSHI_LAST_ORDER_FRAMES," ".orderMax = SUSHI_ORDER_MAX,\n        .lastOrderFrames = 597,"
# Phase 5F: 標準の値（片方の難易度だけ外す、ずらす）
mutate sushi_difficulty.c ".orderMax = 2,\n        .lastOrderFrames = SUSHI_LAST_ORDER_FRAMES," ".orderMax = 2,\n        .lastOrderFrames = 0,"
mutate sushi_difficulty.c ".orderMax = SUSHI_ORDER_MAX,\n        .lastOrderFrames = SUSHI_LAST_ORDER_FRAMES," ".orderMax = SUSHI_ORDER_MAX,\n        .lastOrderFrames = 299,"
# Phase 5F: ラストオーダーのあとに、調理が止まる・待ち時間が止まる・会計が入らない・ボーナスが入らない
mutate sushi_logic.c "        if (slot->timer > 0)\n            slot->timer--;" "        if (slot->timer > 0 && !SushiLogic_LastOrderPassed(game))\n            slot->timer--;"
mutate sushi_logic.c "        if (c->patience > 0)\n            c->patience--;" "        if (c->patience > 0 && !SushiLogic_LastOrderPassed(game))\n            c->patience--;"
mutate sushi_logic.c "        game->stats.sales += SushiLogic_OrderPrice(game, c);" "        if (!SushiLogic_LastOrderPassed(game)) game->stats.sales += SushiLogic_OrderPrice(game, c);"
mutate sushi_logic.c "        game->stats.comboBonus += c->pendingBonus;" "        if (!SushiLogic_LastOrderPassed(game)) game->stats.comboBonus += c->pendingBonus;"
echo "$total 件中 見逃し $missed 件"
rm -rf "$M"
[ $missed -eq 0 ]
