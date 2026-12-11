#!/bin/sh
# 自動プレイの集計表を出す（合否は判定しない）。引数は条件ごとの営業回数（省略時 1000）。
set -e
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
OUT=${TMPDIR:-/tmp}/sushi_autoplay
${CC:-cc} -std=c11 -Wall -Wextra -Werror -O2 -DSUSHI_HOST_TEST -I"$ROOT/include" \
    "$ROOT/tools/sushi/host_test/autoplay.c" "$ROOT/src/sushi/sushi_logic.c" "$ROOT/src/sushi/sushi_recipes.c" "$ROOT/src/sushi/sushi_difficulty.c" "$ROOT/src/sushi/sushi_result.c" -o "$OUT"
"$OUT" "$@"
