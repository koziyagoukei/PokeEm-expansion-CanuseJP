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

#define SUSHI_CLOSE_LOCK_FRAMES      60   // 閉店してから A（退出）を受け付けるまで。その後に押し直した A だけが有効

// ---- 来店と注文（すべて暫定値） ----
#define SUSHI_FIRST_ARRIVAL_FRAMES   60   // 営業開始から最初の来店まで
#define SUSHI_ARRIVAL_MIN_FRAMES     180  // 来店から次の来店まで（下限・上限を含む）
#define SUSHI_ARRIVAL_MAX_FRAMES     300
#define SUSHI_PATIENCE_FRAMES        1200 // 注文してから怒って帰るまで
#define SUSHI_ORDER_MIN              1
#define SUSHI_ORDER_MAX              SUSHI_MAX_ORDER
#define SUSHI_ARRIVE_FRAMES          24   // 席に着くまで（待ち時間は減らない）
#define SUSHI_COMPLETE_FRAMES        60   // 会計の演出
#define SUSHI_TIMEOUT_FRAMES         45   // 待ち時間切れの演出
#define SUSHI_LEAVE_FRAMES           24   // 席を立って出ていくまで
#define SUSHI_LOOK_COUNT             6    // 客の見た目の種類

// ---- 乱数 ----
// 0 以外にすると、その値を固定シードとして使う（試験・再現用）。
#define SUSHI_FIXED_SEED             0

// ---- 音 ----
// ミニゲーム中の BGM の音量（256 = 通常）。効果音・肉声と重なったときに GBA の出力の上限を超えないように下げる。
#define SUSHI_BGM_VOLUME             176

// ---- 試作中だけの設定 ----
// TRUE なら提供皿を選んで SELECT を押すと、その皿の鮨を消費する（調理だけの試験用）。
// 注文・売上には一切触れない。ROM では無効にし、調理の自動試験だけが有効にする。
#ifndef SUSHI_DEBUG_CONSUME
#define SUSHI_DEBUG_CONSUME          FALSE
#endif

#endif // GUARD_SUSHI_CONFIG_H
