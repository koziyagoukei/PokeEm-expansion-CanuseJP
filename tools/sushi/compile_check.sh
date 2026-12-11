#!/bin/bash
# baserom.gba が無い環境でも、鮨屋ミニゲームと入口のC/asmを本番と同じ手順でコンパイルし、
# 型・宣言・素材の参照に誤りがないかを確かめる。ROMのリンクは行わない。
# 本番ビルド（make）の代わりではない。
set -eo pipefail
cd "$(dirname "$0")/../.."
OUT=build/sushi_compile_check
mkdir -p "$OUT"

# 素材の変換（本番では make が自動で行う）
for f in graphics/sushi/*.png; do
    tools/gbagfx/gbagfx "$f" "${f%.png}.4bpp"
    tools/gbagfx/gbagfx "$f" "${f%.png}.gbapal"
done
for f in sound/direct_sound_samples/sushi/*.wav; do
    tools/wav2agb/wav2agb -b "$f" "${f%.wav}.bin" >/dev/null
done

# 漢字charmap（ROM抽出に依存しない部分だけを生成）
python3 tools/kanji/kanji_gen.py update --stamp build/generated/kanji/kanji.ok >/dev/null

CPPFLAGS="-iquote include -Wno-trigraphs -DMODERN=1 -DTESTING=0 -DEMERALD -std=gnu17"
CFLAGS="-mthumb -mthumb-interwork -O2 -mabi=apcs-gnu -mtune=arm7tdmi -march=armv4t -Wno-pointer-to-int-cast -std=gnu17 -Werror -Wall -Wno-strict-aliasing -Wno-attribute-alias -Woverride-init -Wnonnull -Wenum-conversion"
ASFLAGS="-mcpu=arm7tdmi -march=armv4t -meabi=5 --defsym MODERN=1 --defsym EMERALD=1"
CC1=$(arm-none-eabi-gcc --print-prog-name=cc1)
CHARMAP=build/generated/kanji/charmap.txt

status=0
for src in "$@"; do
    obj="$OUT/$(basename "${src%.c}").o"
    if arm-none-eabi-cpp $CPPFLAGS "$src" \
        | tools/preproc/preproc -i -g build/assets "$src" "$CHARMAP" \
        | $CC1 -quiet $CFLAGS -o - - \
        | cat - <(echo -e ".text\n\t.align\t2, 0") \
        | arm-none-eabi-as $ASFLAGS -o "$obj" -; then
        echo "OK  $src  ($(arm-none-eabi-size -A "$obj" | awk '/^\.text/ {t+=$2} /^\.rodata/ {r+=$2} /^\.(data|bss|sbss|ewram_data|iwram_data)/ {d+=$2} END {printf "text=%d rodata=%d ram=%d", t, r, d}'))"
    else
        echo "NG  $src"
        status=1
    fi
done
# 入口（special とデバッグ用スクリプト）を含むイベントスクリプトの組み立て確認
if [ -z "$SKIP_EVENT_SCRIPTS" ]; then
    if tools/preproc/preproc -s data/event_scripts.s "$CHARMAP" \
        | arm-none-eabi-cpp $CPPFLAGS -I include - \
        | tools/preproc/preproc -ie data/event_scripts.s "$CHARMAP" \
        | arm-none-eabi-as $ASFLAGS -o "$OUT/event_scripts.o" 2>/dev/null \
       && arm-none-eabi-nm "$OUT/event_scripts.o" | grep "SPECIAL_StartSushiMinigame" >/dev/null; then
        echo "OK  data/event_scripts.s  (SPECIAL_StartSushiMinigame あり)"
    else
        echo "NG  data/event_scripts.s"
        status=1
    fi
fi
exit $status
