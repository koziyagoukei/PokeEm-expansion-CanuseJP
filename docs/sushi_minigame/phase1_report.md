# 鮨屋ミニゲーム Phase 1 報告

作成日: 2026-12-11

> **重要な前提**: この作業コンテナには `baserom.gba` が無いため、ROM のビルド・リンク・mGBA での実行は一度も行っていません。
> 以下で「確認済み」と書くのは、PC 上のロジック試験と、ARM 向けの個別コンパイル（リンク前）までです。
> 画面表示・音・操作感・画面復帰はすべて**未検証**です。Phase 0 の「ベースROMのビルド確認」も未完了のままです。

## 1. 実装した機能

- フィールド → ミニゲーム画面への遷移（暗転 → 専用 CB2）と、終了後のスクリプト復帰（`CB2_ReturnToFieldContinueScript`）
- 入口: `special StartSushiMinigame`（waitstate 付き）と、デバッグメニュー「べんりきのう → すしやミニゲーム」
- 240×160 の画面構成（BG3 に店内・カウンター・調理台2・提供皿3・食材棚、BG0 に HUD と案内文）
- 客席3枠: 既存 NPC 3人、注文の吹き出し、注文アイコン（最大3個・中央揃え）、待ち時間ゲージ
- 調理枠2つ（シャリだけ／調理中＋進捗ゲージの見本表示）、提供皿3枚（見本の鮨2貫）
- 食材6種（シャリ・まぐろ・サーモン・イカ・たまご・芽ネギ）の 32×32 アイコン
- カーソル: 食材列・提供皿・客席の3フォーカス、提供先選択中は持っている皿に矢印
- 入力: 十字（リピート付き）、A、B、L/R（生入力）、START（一時停止）、SELECT（一時停止中の店じまい）
- 営業時間 90 秒のカウントダウン（5377 フレーム）、残り10秒で数字を黄色に、終了表示 → A で退出
- 一時停止: 全タイマー停止、画面を暗くして案内表示、カーソルを隠す
- 肉声: シャリ・各ネタで A を押すとその名前を読み上げ、開店時に「へいらっしゃい」
- ロジックは描画・音から完全に分離（`sushi_logic.c` は GBA の API を一切呼ばない）

Phase 1 の見本表示（客・皿・調理枠のサンプル）は `SUSHI_PHASE1_SAMPLE_STATE` で切り替えられます。
調理・提供の判定・来店・採点は Phase 2 以降です（A を押しても調理は進みません）。

## 2. 変更ファイル一覧

既存ファイル（4ファイル・+11/-1行）

| ファイル | 内容 |
| --- | --- |
| `include/config/debug.h` | `DEBUG_OVERWORLD_MENU` を `TRUE`（試作用に限る・承認済み） |
| `data/specials.inc` | `StartSushiMinigame` を1行追加 |
| `data/scripts/debug.inc` | 起動用スクリプト `Debug_EventScript_SushiMinigame` |
| `src/debug.c` | メニュー項目1つと extern 宣言 |

新規ファイル

| ファイル | 役割 |
| --- | --- |
| `include/sushi/sushi_types.h` | 型。`SUSHI_HOST_TEST` で PC 用の型に切り替え |
| `include/sushi/sushi_config.h` | 時間・枠数・入力リピート・固定シード等の調整値 |
| `include/sushi/sushi_logic.h` | ロジックの状態・イベント・API |
| `include/sushi/sushi_render.h` / `sushi_sound.h` / `sushi_minigame.h` | 描画・音・入口 |
| `src/sushi/sushi_logic.c` | ロジック（時間・フォーカス・カーソル・入力リピート・一時停止・乱数） |
| `src/sushi/sushi_recipes.c` | レシピ表（価格・調理時間・解放条件） |
| `src/sushi/sushi_render.c` | BG・Window・スプライトの確保と同期、解放 |
| `src/sushi/sushi_sound.c` | 肉声（鳴き声の再生経路を流用）と効果音 |
| `src/sushi/sushi_minigame.c` | 入口、CB2、入力の読み替え、資源解放 |
| `graphics/sushi/*.png` | 暫定ドット絵 6 枚 |
| `sound/direct_sound_samples/sushi/*.wav` | 肉声 8 本（変換済み） |
| `tools/sushi/gen_placeholder_gfx.py` | 暫定ドット絵の生成 |
| `tools/sushi/layout_preview.py` | 画面配置の再現図（ROM 実行画面ではない） |
| `tools/sushi/compile_check.sh` | ROM 無しでの ARM コンパイル確認 |
| `tools/sushi/host_test/` | ロジックの PC 試験 |
| `docs/sushi_minigame/*.md` | 設計書・本報告・受け渡し手順・素材出典 |

## 3. ディレクトリ構成

```
include/sushi/   src/sushi/   graphics/sushi/   sound/direct_sound_samples/sushi/
tools/sushi/{gen_placeholder_gfx.py, layout_preview.py, compile_check.sh, host_test/}
docs/sushi_minigame/
```

ミニゲーム本体はこの範囲で完結し、エンジンへの依存は `sushi_render.c` / `sushi_sound.c` / `sushi_minigame.c` に限っています。
別の pokeemerald-expansion 派生へ移すときは、上記ディレクトリと入口の4か所を移せば動く構成です（`sushi_logic.c` はエンジン非依存）。

## 4. 画面レイアウト

再現図: `phase1_layout_ingredient.png` / `phase1_layout_plate.png` / `phase1_layout_seat.png`（PC で同じ座標・素材から合成。文字と NPC は箱で代用）

| 範囲 (y) | 内容 | 層 |
| --- | --- | --- |
| 0–15 | のこり秒・うりあげ・コンボ | BG0 Window（数字は `{ENG}`） |
| 16–71 | のれん・壁、客3人（x=40/120/200）、吹き出しと注文、待ち時間ゲージ | BG3 + OBJ |
| 72–87 | カウンター | BG3 |
| 88–111 | 調理枠2（中心 x=32/88）、提供皿3（中心 x=144/176/208） | BG3 + OBJ |
| 112–159 | 食材6種（中心 x=20+40n, y=136） | BG3 + OBJ |

## 5. 操作仕様（Phase 1 時点）

| 場所 | 十字 | A | B | L / R | START |
| --- | --- | --- | --- | --- | --- |
| 食材列 | 左右: 選択（端で折り返し）／上: 提供皿へ | 名前を読み上げ（調理は Phase 2） | （Phase 2 で調理の取り消し） | 提供皿へ | 一時停止 |
| 提供皿 | 左右: 選択／下: 食材列へ | 鮨があれば客席選択へ（無ければブー） | 食材列へ | 食材列へ | 一時停止 |
| 客席選択 | 左右: 選択／下: 取り消し | 提供（Phase 1 は判定なし、皿へ戻る） | 取り消し | ─ | 一時停止 |
| 一時停止中 | ─ | ─ | ─ | ─ | 再開（SELECT で店じまい） |
| 営業終了後 | ─ | フィールドへ戻る | ─ | ─ | ─ |

十字は 14 フレーム後から 5 フレームごとにリピート。その他のボタンは押した瞬間のみ。画面に入る前から押されていたキーは一度離すまで無視。

## 6. 自動試験結果

### 6.1 ロジックの PC 試験（`sh tools/sushi/host_test/run.sh`）

12 試験・56 項目、すべて成功（2026-12-11、gcc / x86_64）。

| 試験 | 確認内容 |
| --- | --- |
| TimeConstants | 90秒 = 5377 フレーム、表示秒の切り上げ |
| BusinessEndsAfter90Seconds | ちょうど 5377 フレームで終了、秒の更新イベントが 90 回、終了後は A でのみ退出 |
| PauseStopsTime | 一時停止中 500 フレーム経っても時間が減らず、操作も無効 |
| QuitFromPause | 営業中の SELECT は無視、一時停止中の SELECT で中断 |
| IngredientCursorWrapsAndRepeats | 折り返しと十字リピートの回数 |
| HeldKeyAtStartIsIgnored | 入場時に押されていたキーの無視 |
| AIsNotRepeated | A 長押し 120 フレームで反応は 1 回 |
| PickEvents | シャリ／ネタ選択のイベントと引数 |
| FocusSwitchWithLR | L/R・上下でのフォーカス切替 |
| ServeFlowSelectsMatchingSeat | 皿 → 注文している客へ自動でカーソル、取り消し、空の皿 |
| FixedSeedIsReproducible | 固定シードで乱数列が一致、別シードで変化 |
| RecipeTable | 5種の価格と食材の対応 |

### 6.2 ARM 向けコンパイル（`tools/sushi/compile_check.sh src/sushi/*.c src/debug.c`）

本番と同じ `cpp → preproc → cc1 → as` の手順・フラグ（`-O2 -Werror`）で、新規5ファイルと `src/debug.c` が警告なしでコンパイルでき、
`data/event_scripts.s` が `SPECIAL_StartSushiMinigame` を含めて組み立てられることを確認。**リンクは未実施**（ROM 抽出物が無いため）。

## 7. ROM・RAM・VRAM 使用量

すべて**推定値**です（リンク前のオブジェクトの大きさ、または設計上の計算）。

| 項目 | 推定 | 根拠 |
| --- | --- | --- |
| ROM（コード） | 約 5.3 KB | 新規5オブジェクトの `.text` 合計 5,300 B |
| ROM（データ） | 約 90.7 KB | 肉声 80,240 B、画像・表 約 10.4 KB |
| ROM（入口） | 数十 B | special 表 4 B、スクリプト、メニュー項目 |
| EWRAM 固定 | 12 B | ポインタ3つ |
| EWRAM ヒープ（最大） | 約 8.7 KB | ゲーム状態 112 B、描画管理 約 56 B、BG3 マップ 2 KB、Window バッファ 約 4.4 KB、BG0 マップ 2 KB |
| IWRAM | 増加なし | |
| VRAM BG | 約 9.5 KB | BG3 タイル 1 KB＋マップ 2 KB、BG0 文字タイル 約 4.5 KB＋マップ 2 KB |
| VRAM OBJ | 約 7 KB＋NPC | 自前 220 タイル（7,040 B）、NPC 3人分は素材次第（推定 各 0.3〜2.3 KB） |
| パレット | BG 2本、OBJ 2本＋NPC 最大3本 | 16本中 |
| スプライト数 | 約 37 | 上限 128 |

## 8. 未検証項目

- ROM のビルド・リンクそのもの（Phase 0 からの持ち越し）
- 画面の実表示（タイル・パレット・スプライト位置、日本語フォントの文字幅と HUD の収まり）
- 客 NPC スプライトの表示（向き・パレット・優先度）
- 肉声の再生（音程・音量・1.5秒の声が途中で切れないか）と効果音
- フェードイン／アウト、一時停止の暗転、営業終了表示
- 終了後のフィールド復帰と、その後の通常操作
- 繰り返し開始・終了でのメモリリーク・表示崩れ
- 処理落ちの有無、実機（または mGBA）での 1 フレーム処理時間

## 9. 既知の不具合・懸念

- 実行していないため、不具合の有無自体が未確認です。特に疑わしい点:
  - 肉声: 鳴き声用の再生経路を流用しているため、`SetPokemonCryLength(255)` で長い声が切れる可能性。
  - HUD: `{ENG}` の数字と日本語の字幅次第で「えん」「コンボ」が重なる可能性（座標は調整可能）。
- ミニゲーム中もフィールドの BGM が流れ続けます（仕様として未決定）。
- 提供済み注文の表示は「少し下げる」だけの暫定表現です（Phase 3 で灰色化などに変更予定）。
- 暫定ドット絵はシャリとイカ（鮨）が近い色です。少し差を付けましたが、識別性は実機で要確認。

## 10. Phase 2 への課題

1. まずマスター様の環境でのビルドと起動確認（受け渡し手順書の 7・8 節）。ここで出た問題の修正を優先します。
2. 調理: シャリ配置・ネタ配置・調理時間・完成品の自動移動・皿が満杯のときの待機（設計書 11.1〜11.2）。
3. B の短押し／長押しの区別（皿での廃棄）と、食材列での取り消し（11.4〜11.5）。離した瞬間の判定が必要。
4. 失敗時の視覚表現（点滅）用の小さな演出タイマーを、ロジックではなく描画側に持たせる設計。
5. PC 試験の追加（同時調理、満杯時、取り消し、廃棄、一時停止中の調理時間停止）。
