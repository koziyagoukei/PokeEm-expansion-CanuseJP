#!/bin/sh
# 鮨屋ミニゲームのロジック試験をPC上で実行する。gcc（または cc）があれば動く。
#   test_sushi_logic.c    Phase 1 からの基本試験（時間・入力・フォーカス）
#   test_sushi_kitchen.c  Phase 2 の調理試験とランダム入力試験（試験用の消費操作を有効にして動かす）
#   test_sushi_service.c  Phase 3 の接客試験とランダム入力試験
#   test_sushi_result.c   Phase 4 の肉声・コンボ・ボーナス・成績・再挑戦の試験とランダム入力試験
#   test_sushi_difficulty.c Phase 5A の難易度・難易度別ハイスコア・難易度の画面の操作の試験
#   test_sushi_voice.c      Phase 5B の声の設定（にぎやか）・Phase 4 と同じ判断・間隔の境界の試験
#   test_sushi_help.c       Phase 5C の操作案内（表示する条件・ページの操作・入力の保護・営業に影響しないこと）の試験
#   test_sushi_closing.c    Phase 5E・5F のラストオーダー（営業パラメータ、標準は300）の境界・来店の停止・提供の継続・休憩・再挑戦の試験
#   test_sushi_shop.c       Phase 6A の店舗経営のデータ（初期化・資金・営業結果の反映・二重の反映の防止・スコアアタックとの独立・営業の値）の試験
#   test_sushi_flow.c       Phase 6B のモード選択・経営画面・画面の移り変わり・経営の営業サイクル・入力の保護・画面の用意の失敗の試験
#   test_sushi_market.c     Phase 6C の材料の購入、材料を買う画面の操作、解放した鮨だけの注文と調理、未解放の食材の拒否
#   test_sushi_equip.c      Phase 6D の設備の強化、店の段階、営業の値の合成（144通り）、調理ゲージ・待ち時間・スピードボーナスとの整合
#   test_sushi_balance.c    Phase 6E の経営の釣り合いの設定（売値の表、解放の値段と順、来店の間隔の倍率）、スコアアタックの売値が Phase 5 のままであること
#                           （test_sushi_balance_6e として、新しい店が推奨案になる候補ビルドでも作って流す）
#   test_sushi_save.c       Phase 6F の店舗経営の保存（80バイトの形式、CRC、境界、異常なデータ、SaveBlock3 のブロックとのつなぎ、復元したあとの営業）
# SUSHI_SRC を指定すると、別の場所に置いたロジックを試験できる（試験自体の検査用）。
set -e
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
SRC=${SUSHI_SRC:-$ROOT/src/sushi}
OUT=${TMPDIR:-/tmp}/sushi_host_test
CC=${CC:-cc}
status=0
for name in test_sushi_logic test_sushi_kitchen test_sushi_service test_sushi_result test_sushi_difficulty test_sushi_voice test_sushi_help test_sushi_closing test_sushi_shop test_sushi_flow test_sushi_market test_sushi_equip test_sushi_balance test_sushi_balance_6d test_sushi_save; do
    flags=
    file=$name
    [ $name = test_sushi_kitchen ] && flags=-DSUSHI_DEBUG_CONSUME=1
    # Phase 6E の正式採用で新しい店は 6E の組み合わせになった。6C・6D の試験（店・流れ・材料・設備）は、
    # 自由な順と来店 A の仕組みを確かめるもので、比較用に残した 6D の組み合わせで作る（設備の値段は共通の表で採用値）。
    # 採用した組み合わせは test_sushi_balance（標準のビルド）と test_sushi_flow の Test_AdoptedShop で確かめる。
    case $name in test_sushi_shop|test_sushi_flow|test_sushi_market|test_sushi_equip) flags=-DSUSHI_SHOP_BALANCE_DEFAULT=0 ;; esac
    # 経営の釣り合いの試験は、比較用の 6D のビルドでも作る
    [ $name = test_sushi_balance_6d ] && { file=test_sushi_balance; flags='-DSUSHI_SHOP_BALANCE_DEFAULT=0 -DSUSHI_EXPECT_BALANCE_DEFAULT=0'; }
    $CC -std=c11 -Wall -Wextra -Werror -O1 -DSUSHI_HOST_TEST $flags \
        -I"$ROOT/include" \
        "$ROOT/tools/sushi/host_test/$file.c" \
        "$SRC/sushi_logic.c" \
        "$SRC/sushi_recipes.c" \
        "$SRC/sushi_difficulty.c" \
        "$SRC/sushi_result.c" \
        "$SRC/sushi_session.c" \
        "$SRC/sushi_voice.c" \
        "$SRC/sushi_shop.c" \
        "$SRC/sushi_shop_save.c" \
        "$SRC/sushi_market.c" \
        "$SRC/sushi_flow.c" \
        -o "${OUT}_$name"
    "${OUT}_$name" || status=1
done
exit $status
