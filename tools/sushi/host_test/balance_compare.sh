#!/bin/sh
# Phase 6E の経営の釣り合いの比較の表を出す（合否は判定しない）。
# 引数は 1日の比較の条件ごとの営業回数（省略時 300）と、経営の比較の試行回数（省略時 100）。
set -e
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
OUT=${TMPDIR:-/tmp}/sushi_balance_compare
${CC:-cc} -std=c11 -Wall -Wextra -Werror -O2 -DSUSHI_HOST_TEST -I"$ROOT/include" \
    "$ROOT/tools/sushi/host_test/balance_compare.c" "$ROOT/src/sushi/sushi_logic.c" "$ROOT/src/sushi/sushi_recipes.c" "$ROOT/src/sushi/sushi_difficulty.c" "$ROOT/src/sushi/sushi_result.c" "$ROOT/src/sushi/sushi_shop.c" -o "$OUT"
"$OUT" "$@"
