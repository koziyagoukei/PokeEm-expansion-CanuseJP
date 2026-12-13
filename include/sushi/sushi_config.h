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
// ここの値は「ふつう」のもの。「やさしい」の値は sushi_difficulty.c の gSushiDifficulties にある。
// 営業時間、来店の間隔、待ち時間、注文数は難易度ごとに決まり、ロジックは難易度の表だけを読む。
#define SUSHI_FIRST_ARRIVAL_FRAMES   60   // 営業開始から最初の来店まで
#define SUSHI_ARRIVAL_MIN_FRAMES     180  // 来店から次の来店まで（下限・上限を含む）
#define SUSHI_ARRIVAL_MAX_FRAMES     300
#define SUSHI_PATIENCE_FRAMES        1200 // 注文してから怒って帰るまで
#define SUSHI_ORDER_MIN              1
#define SUSHI_ORDER_MAX              SUSHI_MAX_ORDER
// ラストオーダー: 閉店の何フレーム前から新しい客を入れないか。0 は閉店まで入れる（Phase 4 公開版の動き）。
// Phase 5E の比較（tools/sushi/host_test/closing_compare.c）の結果、Phase 5F で 300（約5秒）を両方の難易度の標準にした。
// 来ている客の注文・待ち時間・調理・提供・会計はそのまま。店の成長で変えるときは、営業の値（lastOrderFrames）を別に作って渡す。
#define SUSHI_LAST_ORDER_FRAMES      300

// 経営の形を試すための構成（Phase 6A）。1 にすると、入店した営業がすべて経営の形になり、売上が店の資金に入る。
// 本番向けの経営の画面は Phase 6B で作る。公開向けのビルドでは必ず 0 にする（0 なら経営の形に入る道は無い）。
#ifndef SUSHI_SHOP_TEST_MODE
#define SUSHI_SHOP_TEST_MODE         0
#endif
#define SUSHI_ARRIVE_FRAMES          24   // 席に着くまで（待ち時間は減らない）
#define SUSHI_COMPLETE_FRAMES        60   // 会計の演出
#define SUSHI_TIMEOUT_FRAMES         45   // 待ち時間切れの演出
#define SUSHI_LEAVE_FRAMES           24   // 席を立って出ていくまで
#define SUSHI_LOOK_COUNT             6    // 客の見た目の種類

// ---- 難易度（Phase 5A） ----
#define SUSHI_DIFFICULTY_LOCK_FRAMES 20   // 難易度の画面を出してから A を受け付けるまで（連打の持ち越し防止）

// ---- 操作案内（Phase 5C） ----
#define SUSHI_HELP_LOCK_FRAMES       20   // 案内を出してから操作を受け付けるまで（入店や SELECT の押しっぱなし・連打の持ち越し防止）

// ---- ボーナス（暫定値。コンボの段は sushi_recipes.c の gSushiComboTiers） ----
#define SUSHI_SPEED_BONUS_KEEP_PERCENT  75   // 会計のとき、待ち時間をこの割合以上残していれば付く
#define SUSHI_SPEED_BONUS_PERCENT       10   // 基本注文額に対する割合

// ---- 成績画面 ----
#define SUSHI_RESULT_LOCK_FRAMES     60   // 表示してから選択を受け付けるまで
#define SUSHI_RESULT_QUIET_FRAMES    20   // 連打が続いている間は、最後の A からこのフレーム数だけ待つ

// ---- 乱数 ----
// 0 以外にすると、その値を固定シードとして使う（試験・再現用）。再挑戦の2回目以降も、この値から決まる。
#define SUSHI_FIXED_SEED             0

// ---- 音 ----
// ミニゲーム中の BGM の音量（256 = 通常）。効果音・肉声と重なったときに GBA の出力の上限を超えないように下げる。
#define SUSHI_BGM_VOLUME             176

// ---- 肉声 ----
// 音量（0〜127）。提供の声は正解音と同時に始まるので、重なっても出力の上限を超えにくい値にしてある。
#define SUSHI_VOICE_VOLUME           104
// 頻度（暫定値）
#define SUSHI_VOICE_INTERVAL_FRAMES  120  // 肉声が始まってから、次の提供の声を鳴らせるまで（ふつう・ひかえめ）
#define SUSHI_VOICE_LIVELY_INTERVAL_FRAMES 60   // 同じ間隔の「にぎやか」の値（Phase 5B、初期案）
#define SUSHI_VOICE_RARE_PERCENT     10   // 開店の声が「ライスイズビューティフル」になる確率

// ---- 試作中だけの設定 ----
// TRUE なら提供皿を選んで SELECT を押すと、その皿の鮨を消費する（調理だけの試験用）。
// 注文・売上には一切触れない。ROM では無効にし、調理の自動試験だけが有効にする。
#ifndef SUSHI_DEBUG_CONSUME
#define SUSHI_DEBUG_CONSUME          FALSE
#endif

#endif // GUARD_SUSHI_CONFIG_H
