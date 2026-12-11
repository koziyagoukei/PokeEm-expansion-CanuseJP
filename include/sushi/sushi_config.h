#ifndef GUARD_SUSHI_CONFIG_H
#define GUARD_SUSHI_CONFIG_H

// 鮨屋ミニゲームの調整値。難易度や画面構成の数値はここに集める。

// ---- 時間 ----
// GBAの実フレーム周期は約59.7275fps（280,896サイクル/フレーム）。
// 59.75 = 239/4 で近似し、秒→フレームは切り捨て、表示は切り上げにする。
#define SUSHI_SECONDS_TO_FRAMES(s)   (((s) * 239) / 4)
#define SUSHI_FRAMES_TO_SECONDS_CEIL(f) ((((u32)(f)) * 4 + 238) / 239)

#define SUSHI_BUSINESS_SECONDS       90
#define SUSHI_BUSINESS_FRAMES        SUSHI_SECONDS_TO_FRAMES(SUSHI_BUSINESS_SECONDS)   // 5377

// ---- 枠数 ----
#define SUSHI_SEATS                  3
#define SUSHI_COOK_SLOTS             2
#define SUSHI_PLATES                 3
#define SUSHI_MAX_ORDER              3

// ---- 入力 ----
// 十字キーは押しっぱなしでリピートする。A/B/L/R/START/SELECTは押した瞬間のみ有効。
#define SUSHI_REPEAT_DELAY           14   // 最初のリピートまでのフレーム数
#define SUSHI_REPEAT_INTERVAL        5    // 2回目以降のリピート間隔
#define SUSHI_DISCARD_HOLD_FRAMES    30   // 調理枠・提供皿でBを長押しして捨てるまで

// ---- 乱数 ----
// 0 以外にすると、その値を固定シードとして使う（試験・再現用）。
#define SUSHI_FIXED_SEED             0

// ---- 試作中だけの設定 ----
// TRUE なら客席3つに固定の見本客を置き、客席選択までの操作を試せるようにする（動かない・判定しない）。
// Phase 3 で来店処理が入ったら FALSE にする。
#define SUSHI_SAMPLE_CUSTOMERS       TRUE
// TRUE なら提供皿を選んで SELECT を押すと、その皿の鮨を消費する（連続調理の試験用）。
// 注文・売上・コンボには一切触れない。正式な提供処理が入ったら FALSE にする。
#define SUSHI_DEBUG_CONSUME          TRUE

#endif // GUARD_SUSHI_CONFIG_H
