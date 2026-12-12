#!/bin/sh
# Phase 5C（操作案内）の試験が、わざと入れた誤りを見つけるかを確かめる（試験自体の検査）。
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
# 操作案内のページ操作（sushi_result.c）
mutate sushi_result.c "&& !(newKeys & SUSHI_KEY_LEFT) && menu->page + 1 < SUSHI_HELP_PAGE_COUNT)" "&& !(newKeys & SUSHI_KEY_LEFT))"
mutate sushi_result.c "&& !(newKeys & SUSHI_KEY_LEFT) && menu->page + 1" "&& menu->page + 1"
mutate sushi_result.c "&& menu->page > 0)" ")"
mutate sushi_result.c "if (menu->page + 1 >= SUSHI_HELP_PAGE_COUNT)" "if (menu->page >= SUSHI_HELP_PAGE_COUNT)"
mutate sushi_result.c "if (menu->page + 1 >= SUSHI_HELP_PAGE_COUNT)" "if (menu->page + 2 >= SUSHI_HELP_PAGE_COUNT)"
mutate sushi_result.c "    if (newKeys & (SUSHI_KEY_B | SUSHI_KEY_START))\n    {\n        menu->closed" "    if (newKeys & SUSHI_KEY_B)\n    {\n        menu->closed"
mutate sushi_result.c "    if (newKeys & (SUSHI_KEY_B | SUSHI_KEY_START))\n    {\n        menu->closed" "    if ((newKeys & (SUSHI_KEY_B | SUSHI_KEY_START)) && !(newKeys & SUSHI_KEY_A))\n    {\n        menu->closed"
mutate sushi_result.c "u16 newKeys = held & ~menu->prevHeld;\n\n    menu->prevHeld = held;\n    if (menu->closed)" "u16 newKeys = held;\n\n    menu->prevHeld = held;\n    if (menu->closed)"
mutate sushi_result.c "    if (menu->closed)\n        return SUSHI_HELP_ACTION_NONE;\n" ""
mutate sushi_result.c "    menu->lock = SUSHI_HELP_LOCK_FRAMES;" "    menu->lock = 0;"
mutate sushi_result.c "            menu->lock = SUSHI_RESULT_QUIET_FRAMES;\n        return SUSHI_HELP_ACTION_NONE;" "            {}\n        return SUSHI_HELP_ACTION_NONE;"
# 難易度の画面の入口
mutate sushi_result.c "return SUSHI_DIFFICULTY_ACTION_HELP;" "return SUSHI_DIFFICULTY_ACTION_NONE;"
# 見たことの記録（sushi_session.c）
mutate sushi_session.c "record->helpSeen = TRUE;" "(void)record;"
mutate sushi_session.c "return !record->helpSeen;" "return record != NULL;"
mutate sushi_session.c "return !record->helpSeen;" "return record == NULL;"
mutate sushi_session.c "record->helpSeen = FALSE;" "record->helpSeen = TRUE;"
echo "$total 件中 見逃し $missed 件"
rm -rf "$M"
[ $missed -eq 0 ]
