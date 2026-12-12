#!/bin/sh
# Phase 5B（肉声の設定）の試験が、わざと入れた誤りを見つけるかを確かめる（試験自体の検査）。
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
mutate sushi_voice.c "[SUSHI_VOICE_MODE_LIVELY] = { .openClose = TRUE,  .serve = TRUE,  .interval = SUSHI_VOICE_LIVELY_INTERVAL_FRAMES }" "[SUSHI_VOICE_MODE_LIVELY] = { .openClose = TRUE,  .serve = TRUE,  .interval = SUSHI_VOICE_LIVELY_INTERVAL_FRAMES - 1 }"
mutate sushi_voice.c "[SUSHI_VOICE_MODE_LIVELY] = { .openClose = TRUE,  .serve = TRUE,  .interval = SUSHI_VOICE_LIVELY_INTERVAL_FRAMES }" "[SUSHI_VOICE_MODE_LIVELY] = { .openClose = TRUE,  .serve = TRUE,  .interval = SUSHI_VOICE_INTERVAL_FRAMES }"
mutate sushi_voice.c "[SUSHI_VOICE_MODE_LIVELY] = { .openClose = TRUE,  .serve = TRUE," "[SUSHI_VOICE_MODE_LIVELY] = { .openClose = TRUE,  .serve = FALSE,"
mutate sushi_voice.c "[SUSHI_VOICE_MODE_LIVELY] = { .openClose = TRUE," "[SUSHI_VOICE_MODE_LIVELY] = { .openClose = FALSE,"
mutate sushi_voice.c "[SUSHI_VOICE_MODE_NORMAL] = { .openClose = TRUE,  .serve = TRUE,  .interval = SUSHI_VOICE_INTERVAL_FRAMES }" "[SUSHI_VOICE_MODE_NORMAL] = { .openClose = TRUE,  .serve = TRUE,  .interval = SUSHI_VOICE_LIVELY_INTERVAL_FRAMES }"
mutate sushi_voice.c "[SUSHI_VOICE_MODE_QUIET]  = { .openClose = TRUE,  .serve = FALSE," "[SUSHI_VOICE_MODE_QUIET]  = { .openClose = TRUE,  .serve = TRUE,"
mutate sushi_voice.c "[SUSHI_VOICE_MODE_OFF]    = { .openClose = FALSE," "[SUSHI_VOICE_MODE_OFF]    = { .openClose = TRUE,"
mutate sushi_voice.c "mode < SUSHI_VOICE_MODE_COUNT ? mode : SUSHI_VOICE_MODE_OFF" "mode < SUSHI_VOICE_MODE_COUNT ? mode : SUSHI_VOICE_MODE_NORMAL"
mutate sushi_voice.c "    director->cooldown = SushiVoice_ModeRule(mode)->interval;" "    director->cooldown = SUSHI_VOICE_INTERVAL_FRAMES;"
mutate sushi_voice.c "    if (director->cooldown > 0 || playing)" "    if (director->cooldown > 0)"
mutate sushi_voice.c "game->exitReason != SUSHI_EXIT_FINISHED" "game->exitReason == SUSHI_EXIT_QUIT && FALSE"
mutate sushi_voice.c "(director->rng >> 8) % 100 < SUSHI_VOICE_RARE_PERCENT" "(director->rng >> 8) % 100 < SUSHI_VOICE_RARE_PERCENT + (mode == SUSHI_VOICE_MODE_LIVELY)"
mutate sushi_session.c "(session->voiceMode + SUSHI_VOICE_MODE_COUNT + delta) % SUSHI_VOICE_MODE_COUNT" "(session->voiceMode + 3 + delta) % 3"
echo "$total 件中 見逃し $missed 件"
rm -rf "$M"
[ $missed -eq 0 ]
