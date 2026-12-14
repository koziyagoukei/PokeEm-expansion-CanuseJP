#!/bin/sh
# Phase 5A（5A-2 を含む）の試験が、わざと入れた誤りを見つけるかを確かめる（試験自体の検査）。
# ロジックの写しを1か所ずつ書き換えて run.sh を流し、失敗しなかった書き換えを「見逃し」として出す。
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
M=${TMPDIR:-/tmp}/sushi_mutant
missed=0; total=0
mutate() {
    rm -rf "$M"; cp -r "$ROOT/src/sushi" "$M"
    python3 - "$M/$1" "$2" "$3" <<'P' || { echo "書き換え先が見つからない: $1: $2"; exit 2; }
import sys
f, a, b = sys.argv[1:]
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
mutate sushi_difficulty.c ".arrivalMaxFrames = 420" ".arrivalMaxFrames = 419"
mutate sushi_difficulty.c ".arrivalMinFrames = 300" ".arrivalMinFrames = 301"
mutate sushi_difficulty.c ".patienceFrames = 1800" ".patienceFrames = 1799"
mutate sushi_difficulty.c ".orderMax = 2," ".orderMax = 3,"
mutate sushi_difficulty.c "difficulty < SUSHI_DIFFICULTY_COUNT ?" "difficulty <= SUSHI_DIFFICULTY_COUNT ?"
mutate sushi_logic.c "RandomRange(game, game->params.orderMin, game->params.orderMax)" "RandomRange(game, SUSHI_ORDER_MIN, game->params.orderMax)"
mutate sushi_logic.c "RandomRange(game, game->params.arrivalMinFrames, game->params.arrivalMaxFrames)" "RandomRange(game, SUSHI_ARRIVAL_MIN_FRAMES, game->params.arrivalMaxFrames)"
mutate sushi_logic.c "c->patience = c->patienceMax = game->params.patienceFrames;" "c->patience = c->patienceMax = SUSHI_PATIENCE_FRAMES;"
mutate sushi_logic.c "game->framesLeft = game->params.businessFrames;" "game->framesLeft = game->params.businessFrames - 1;"
mutate sushi_logic.c "game->arrivalTimer = game->params.firstArrivalFrames;" "game->arrivalTimer = SUSHI_FIRST_ARRIVAL_FRAMES + 1;"
mutate sushi_logic.c "SushiLogic_InitWithParams(game, seed, difficulty, Sushi_DifficultyParams(difficulty));" "SushiLogic_InitWithParams(game, seed, difficulty, Sushi_DifficultyParams(SUSHI_DIFFICULTY_NORMAL));"
mutate sushi_logic.c "    game->params = *params;" "    game->params = *Sushi_DifficultyParams(difficulty);"
mutate sushi_difficulty.c "difficulty < SUSHI_DIFFICULTY_COUNT ? difficulty : SUSHI_DIFFICULTY_DEFAULT" "difficulty < SUSHI_DIFFICULTY_COUNT ? difficulty : SUSHI_DIFFICULTY_EASY"
mutate sushi_logic.c "game->difficulty = Sushi_ValidDifficulty(difficulty);" "game->difficulty = difficulty % SUSHI_DIFFICULTY_COUNT;"
mutate sushi_session.c "result->totalSales <= record->bestSales[difficulty]" "result->totalSales <= record->bestSales[0]"
mutate sushi_session.c "if (!result->finished ||" "if ("
mutate sushi_session.c "    record->lastDifficulty = session->difficulty;" "    (void)record;"
mutate sushi_session.c "    if (!record->initialized)" "    if (FALSE)"
mutate sushi_session.c "    session->difficulty = SUSHI_DIFFICULTY_DEFAULT;" "    session->difficulty = SUSHI_DIFFICULTY_EASY;"
mutate sushi_session.c "    record->lastDifficulty = SUSHI_DIFFICULTY_DEFAULT;" "    record->lastDifficulty = SUSHI_DIFFICULTY_EASY;"
mutate sushi_result.c "    result->difficulty = game->difficulty;" "    result->difficulty = SUSHI_DIFFICULTY_NORMAL;"
# Phase 6B で成績画面の決定を表にしたので、同じ誤り（「なんいどを かえる」が「もういちど」になる）を表に入れる
mutate sushi_result.c "SUSHI_MENU_ACTION_RETRY, SUSHI_MENU_ACTION_DIFFICULTY, SUSHI_MENU_ACTION_LEAVE }" "SUSHI_MENU_ACTION_RETRY, SUSHI_MENU_ACTION_RETRY, SUSHI_MENU_ACTION_LEAVE }"
mutate sushi_result.c "((newKeys & SUSHI_KEY_DOWN) ? 1 : count - 1)" "1"   # Phase 6B で項目の数は成績画面の種類ごとに
mutate sushi_result.c "(newKeys & (SUSHI_KEY_A | SUSHI_KEY_B)) && menu->lock" "(newKeys & SUSHI_KEY_A) && menu->lock"
mutate sushi_result.c "    menu->lock = SUSHI_DIFFICULTY_LOCK_FRAMES;" "    menu->lock = 0;"
mutate sushi_result.c "    menu->cursor = Sushi_ValidDifficulty(difficulty);" "    menu->cursor = SUSHI_DIFFICULTY_NORMAL;"
mutate sushi_result.c "    else if (newKeys & SUSHI_KEY_B)
    {
        menu->decided = TRUE;" "    else if (newKeys & SUSHI_KEY_B)
    {"
# Phase 5A-2: 難易度の画面の上下の向きを入れ替える書き換えは除いた。難易度が2つになり、上も下も「もう一方へ移る」で
# 同じ動きになるため、どの試験でも見分けられない（等価な書き換え）。成績画面の上下の向きは下の行で確かめている。
# mutate sushi_result.c "((newKeys & SUSHI_KEY_DOWN) ? 1 : SUSHI_DIFFICULTY_COUNT - 1)" "((newKeys & SUSHI_KEY_UP) ? 1 : SUSHI_DIFFICULTY_COUNT - 1)"
rm -rf "$M"
echo "$total 件中 見逃し $missed 件"
[ $missed -eq 0 ]
