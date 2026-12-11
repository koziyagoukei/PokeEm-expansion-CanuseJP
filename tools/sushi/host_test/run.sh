#!/bin/sh
# 鮨屋ミニゲームのロジック試験をPC上で実行する。gcc（または cc）があれば動く。
set -e
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
OUT=${TMPDIR:-/tmp}/sushi_host_test
CC=${CC:-cc}
$CC -std=c11 -Wall -Wextra -Werror -O1 -DSUSHI_HOST_TEST \
    -I"$ROOT/include" \
    "$ROOT/tools/sushi/host_test/test_sushi_logic.c" \
    "$ROOT/src/sushi/sushi_logic.c" \
    "$ROOT/src/sushi/sushi_recipes.c" \
    -o "$OUT"
"$OUT"
