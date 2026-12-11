# 鮨屋ミニゲーム Phase 0 報告・技術設計書

作成日: 2026-12-11 / 対象: `pokeemerald-sushi-minigame`（ローカル試作環境）

## 1. 結論の要約

- 開発基盤は、日本語表示機構を備えた `koziyagoukei/PokeEm-expansion-CanuseJP` の **master** `c92b875abb815d7f6ca04e156b1cf57b1422eb84` とした。フロンティアハック本体は同リポジトリの `frontier-hack` ブランチ（`22351cc8`）であり、master はそれと分離された日本語基盤である。
- 作業用コンテナ内に独立ディレクトリ `pokeemerald-sushi-minigame` を作成した。リモートは削除済み、ローカルブランチ `sushi-minigame` のみ。push・リモート作成・公開は一切していない。
- 元リポジトリは読み取りのみで、`git status` はクリーンのまま。
- **ベースROMのビルドはこのコンテナでは完了できない。** この基盤はビルド時に日本版エメラルド（BPEJ）の未改変ROM `baserom.gba` から音源・画像を抽出する設計のため。ツール群のビルドまでは成功し、`baserom.gba` が無い段階で停止することを確認した。ROMはコンテナに置かない方針のため、ROMビルド確認はマスター様のWindows（WSL）環境で行う必要がある。

## 2. 基盤と依存関係

| 項目 | 値 |
| --- | --- |
| 取得元 | https://github.com/koziyagoukei/PokeEm-expansion-CanuseJP （branch `master`） |
| 基盤コミット | `c92b875abb815d7f6ca04e156b1cf57b1422eb84`（2026-12-04 "Merge origin/master into master and preserve Frontier changes"） |
| 含まれる本家 | rh-hideout/pokeemerald-expansion `73ffe21a3448c67e6665cec4a168549e6e31e9c0`（2026-11-17, #11075）まで |
| 参考: フロンティアハック | 同リポジトリ `frontier-hack` ブランチ `22351cc815c52abb11e710dd0d62bb2b823bdec0`（今回は不使用・未変更） |
| 必要ROM | 日本版エメラルド BPEJ, 16 MiB, SHA1 `d7cf8f156ba9c455d164e1ea780a6bf1945465c2`, CRC32 `4881f3f8` を `baserom.gba` として配置 |
| ツールチェイン | arm-none-eabi-gcc（コンテナでは Ubuntu `gcc-arm-none-eabi` 13.2.1 で確認）, binutils-arm-none-eabi, make, gcc/g++, Python 3, libpng-dev |
| Windows | WSL / Ubuntu（基盤の `INSTALL.md` 準拠）。特殊なエミュレータ拡張には依存しない |
| 確認エミュレータ | mGBA（基盤付属の `tools/mgba-rom-test-hydra` はテスト用） |

### ビルド確認結果

```
make -j4 --output-sync=target
→ tools/ 以下（gbagfx, preproc, mapjson, scaninc, wav2agb 等）は全て正常にビルド
→ make: *** No rule to make target 'baserom.gba', needed by 'build/generated/bpej_verified.ok'.  Stop.
```

ソース側の不具合ではなく、ROM未配置による想定どおりの停止である。

## 3. 調査結果

### 3.1 日本語表示機構

- 文字列は UTF-8 で記述し、`charmap.txt` によってゲーム内の1バイト文字コードへ変換される。内部はUTF-8ではない。
- `include/config/text.h` の `TEXT_JAPANESE_BY_DEFAULT = TRUE` により、無指定の文字列は日本語フォントで表示される。`{ENG}` / `{JPN}` / `{AUTO}` で切り替え。
- 数値欄は `{ENG}` を付けて英字側の字幅で揃えるのが基盤の流儀（`docs/text_language.md`）。売上・残り時間・コンボの表示はこれに従う。
- 漢字は表示文字列に書くとビルド時に自動検出され、`charmap_kanji.txt`（Git管理の永続ID台帳）にIDが追記され、使用字のみのフォントが生成される（最大2,214字、12×12px）。成績画面の「合計売上」「来店客数」などは漢字で書ける。ただし台帳が変わるため、本試作で追加した字は台帳差分として管理する。
- 保存・通信データへの漢字は禁止。今回は保存データを変更しないので影響なし。

### 3.2 画面遷移

- 独立画面は `SetMainCallback2()` で専用の CB2 に切り替える方式（`src/wallclock.c`, `src/pokeblock_feed.c`, `src/roulette.c` が良い手本）。
- 初期化手順の定型: VBlank停止 → `ScanlineEffect_Stop` → `ResetTasks` / `ResetSpriteData` / `ResetPaletteFade` / `FreeAllSpritePalettes` → `InitBgsFromTemplates` → 素材読込 → `BeginNormalPaletteFade` → CB2切替。
- 終了時はフェードアウト後に `FreeAllWindowBuffers` 等で解放し、`SetMainCallback2(gMain.savedCallback)`。フィールドからは `special ... waitstate=1` で呼び、`gMain.savedCallback = CB2_ReturnToFieldContinueScript` とすればスクリプトが続行する。

### 3.3 入力

- `gMain.newKeys` / `heldKeys` / `newAndRepeatedKeys`。ただしオプション「L=A」設定時は L が A に読み替えられる。L/R を独立操作に使う本作では `newKeysRaw` / `heldKeysRaw` を使う必要がある。

### 3.4 描画・タスク・乱数・音

- BG: `InitBgsFromTemplates` + `SetBgTilemapBuffer`、Window: `InitWindows` + `AddTextPrinterParameterized*`。
- OBJ: `LoadCompressedSpriteSheet` / `LoadSpritePalette` / `CreateSprite`。客はフィールドNPC素材を `CreateObjectGraphicsSprite(OBJ_EVENT_GFX_xxx, ...)` で流用可能（`include/event_object_movement.h`）。候補: `MAN_1`, `WOMAN_2`, `BOY_1`, `LITTLE_GIRL`, `OLD_MAN`, `FAT_MAN`, `EXPERT_M`。店員側の演出に `CHEF` / `COOK` もある。
- タスク: `CreateTask` / `DestroyTask`。メインループ処理はタスクではなく CB2 内で直接呼ぶ設計とする（後述）。
- 乱数: expansion の `rng_value_t` と `LocalRandomSeed()` / `LocalRandom()` がある。ただし Phase 1 では、PC試験と他の派生プロジェクトへの移植を優先し、ロジック内に独自の xorshift32 を持つ方式に改めた（シードの初期値だけ `Random32()` から取る）。
- 既存の `src/minigame_countdown.c`（3-2-1演出）を開始演出に流用できる。
- 効果音候補（既存）: 来店 `SE_DING_DONG`、調理完了 `SE_PIN`、正しい提供 `SE_SUCCESS`、ミス `SE_FAILURE`（または `SE_BOO`）、注文完了 `SE_SHOP`、営業終了 `MUS_SLOTS_WIN` 系のファンファーレ。この基盤では音源もROM抽出なので、実機確認はROMビルド後。
- ソースは `src/*/*.c` もビルド対象（Makefile 473行目）なので、専用サブディレクトリに置ける。
- 自動試験: expansion の `make check`（`test/` + mgba-rom-test-hydra）がある。加えて、ゲームロジックをGBA非依存の純C部分に分ければ、PCのgccで固定シード試験を回せる。

## 4. ディレクトリ構成（案）

既存ファイルの変更は「入口」の数行に限定し、本体はすべて新規ファイルとする。

```
pokeemerald-sushi-minigame/
  include/sushi/
    sushi_config.h        難易度・時間・枠数などの定数（固定シード設定も）
    sushi_types.h         状態構造体
    sushi_logic.h         ロジックAPI（GBA非依存）
    sushi_minigame.h      入口 StartSushiMinigame()
  src/sushi/
    sushi_recipes.c       レシピ・食材データ表
    sushi_logic.c         時間・客・調理・採点（描画を一切呼ばない純C）
    sushi_minigame.c      CB2・初期化・解放・入力の変換
    sushi_render.c        BG/OBJ/Window の描画同期
    sushi_sound.c         ロジックイベント → SE 再生
    sushi_results.c       成績画面
  graphics/sushi/         背景・カウンター・食材・鮨・皿・カーソル・ゲージの PNG/PAL
  test/sushi/             make check 用の試験
  tools/sushi_host_test/  PC上でロジックを固定シードで回す試験ハーネス
  docs/sushi_minigame/    設計書・操作説明・試験結果・素材出典
```

既存側に触れる予定の箇所（Phase 1）: `data/specials.inc` に1行、`src/debug.c` に起動項目1つ（このコピーで `DEBUG_OVERWORLD_MENU` を有効化）、必要なら試験用マップのスクリプト1つ。

## 5. 画面レイアウト案（240×160、8×8タイル=30×20）

```
y   0-15  | 残り時間 ⏱ 90 |   売上 ¥0000   | コンボ ×0 |        ← HUD（BG0 Window, {ENG}数字）
y  16-71  | [客1]          | [客2]          | [客3]          |   ← 各80px幅
          |  吹き出し: 鮨アイコン16×16 ×最大3                       (提供済みは灰色+✓)
          |  NPC 16×32    待ち時間ゲージ 48×4（緑→黄→赤）
y  72-79  ===================== 木製カウンター =====================  ← BG2
y  80-111 | 調理枠1 [進捗バー] | 調理枠2 [進捗バー] | 提供皿 ①②③ |     ← 調理台 BG2 + OBJ
y 112-159 | シャリ | まぐろ | サーモン | イカ | たまご | 芽ネギ |     ← 32×32アイコン×6、40px間隔
```

- BG0: HUD数字とポーズ表示（テキスト）。BG1: 予備/成績画面。BG2: カウンター・調理台。BG3: 店内背景（壁・のれん）。
- OBJ: 客3、注文アイコン最大9、ゲージ3、調理中の鮨2、進捗バー2、皿上の鮨3、カーソル1 → 30前後（上限128に十分余裕）。
- 食材・鮨アイコンは色と形で識別（まぐろ=濃赤、サーモン=橙に白筋、イカ=白に格子、たまご=黄に海苔帯、芽ネギ=緑の細線束）。

## 6. 操作仕様（案）

操作フォーカスは「食材列」「提供皿」「客席」の3つ。基本は食材列で、Aを押すだけで調理が進む。

| ボタン | 食材列 | 提供皿 | 客席（提供先選択中） |
| --- | --- | --- | --- |
| 十字左右 | 食材選択 | 皿選択 | 客選択 |
| A | シャリ: 空き調理枠に置く / ネタ: シャリだけの枠に載せて調理開始 | その鮨を持って客席選択へ | 提供 |
| B | 直前のシャリ置きを取り消し | （皿上の鮨を廃棄＝長押し） | 取り消して皿へ戻る |
| L / R | 食材列 ⇄ 提供皿 の切替（`newKeysRaw` で判定） | 同左 | ─ |
| 十字上下 | 上で提供皿へ、下で食材列へ（L/Rの代替） | 同左 | ─ |
| START | 一時停止（全タイマー停止・画面暗転） | 同左 | 同左 |

工夫:
- 調理枠の指定を省く。シャリは空いている枠に自動で置き、ネタはシャリだけの枠に自動で載る。入力2回で1貫。
- 完成品は自動で空いている提供皿へ移る。皿が満杯なら調理枠に留まる（作り置きの上限＝戦略性）。
- 客席選択に入ったとき、その鮨を待っている客にカーソルが自動で合う。たいていはAを2回で提供できる。
- 指示書の仮案から変えた点: 「調理枠の選択」をなくし自動割当にした（入力数を減らすため）。L/R は「対象の切替」という役割のまま、食材列と提供皿の往復に使う。

## 7. データ構造（案）

```c
enum SushiIngredient { ING_SHARI, ING_MAGURO, ING_SALMON, ING_IKA, ING_TAMAGO, ING_MENEGI, ING_COUNT };
enum SushiKind { SUSHI_NONE, SUSHI_MAGURO, SUSHI_SALMON, SUSHI_IKA, SUSHI_TAMAGO, SUSHI_MENEGI, SUSHI_KIND_COUNT };

struct SushiRecipe {
    u8  neta;            // enum SushiIngredient（シャリは全レシピ共通の前提）
    u8  unlockLevel;     // 解放条件（初期は全て0）
    u16 price;           // 円
    u16 cookFrames;      // 調理時間
    u16 iconTileOffset;  // 描画用
};
extern const struct SushiRecipe gSushiRecipes[SUSHI_KIND_COUNT];
// 例: [SUSHI_MAGURO] = { ING_MAGURO, 0, 150, 30, ... }, 芽ネギ 180, イカ 120, たまご 100

enum CookSlotState { COOK_EMPTY, COOK_SHARI, COOK_COOKING, COOK_DONE };
struct CookSlot   { u8 state; u8 kind; u16 timer; };
struct Plate      { u8 kind; };                       // SUSHI_NONE なら空

#define SUSHI_MAX_ORDER 3
struct Customer {
    u8  active;
    u8  gfxId;                    // NPC見た目の索引
    u8  orderCount;
    u8  order[SUSHI_MAX_ORDER];   // enum SushiKind
    u8  servedMask;               // ビットごとに提供済み
    u16 patience, patienceMax;    // フレーム
    u16 waitedFrames;             // ボーナス計算用
    u32 bill;                     // 注文合計額
};

struct SushiStats {
    u32 sales;
    u16 visitors, completed, sushiServed, mistakes, timeouts;
    u16 combo, maxCombo;
};

struct SushiGame {               // AllocZeroed で確保、終了時 Free
    u8  phase;                   // COUNTDOWN / PLAYING / PAUSED / CLOSING / RESULTS
    u16 framesLeft;              // 営業残り
    u16 spawnTimer;
    u32 rngState;                // 独自 xorshift32（PC試験・他プロジェクトへの移植のため、エンジンの乱数型に依存しない）
    struct CookSlot cook[SUSHI_COOK_SLOTS];        // 2
    struct Plate    plate[SUSHI_PLATES];           // 3
    struct Customer seat[SUSHI_SEATS];             // 3
    struct SushiStats stats;
    u16 events;                  // ロジック→描画/音 のイベントフラグ（1フレーム分）
};
```

`sushi_config.h` の調整値（例）: `SUSHI_BUSINESS_FRAMES`（90秒）、`SUSHI_SPAWN_MIN/MAX_FRAMES`、`SUSHI_PATIENCE_BASE/PER_ITEM`、`SUSHI_ORDER_MIN/MAX`、`SUSHI_QUICK_BONUS_RATE`、`SUSHI_COMBO_BONUS`、`SUSHI_FIXED_SEED`（0以外なら固定シード）。

## 8. 処理構造

- CB2 の1回 = 1フレーム。順に「入力をコマンドに変換 → `SushiLogic_Step(game, cmd)` を1回 → 描画同期 → `RunTasks` / `AnimateSprites` / `BuildOamBuffer` / `UpdatePaletteFade`」。
- ロジックは描画関数を一切呼ばない。結果は `events` で返し、描画と音はそれを読むだけ。これで描画負荷によるロジックの変化を防ぎ、PC上の固定シード試験もできる。
- 時間はフレーム単位で管理する。GBAは約59.73fps（280,896サイクル/フレーム）なので、90秒は `5375` フレームと定義する。60で割って秒表示すると、表示上の1秒と実時間のずれはごくわずか。
- 処理落ち対策: 通常はフレーム毎に1ステップで十分な負荷。念のため `gMain.vblankCounter1` の差分を見て、取りこぼしがあれば最大2ステップまで追いつく方式を Phase 5 で測定してから判断する。
- 一時停止中は `SushiLogic_Step` を呼ばない。すべてのタイマーがロジック内にあるので、営業・待ち・調理が同時に止まる。
- 営業終了は `phase = CLOSING` で確定させ、以降の提供・加算を受け付けない（二重計上の防止）。残った注文や完成品は集計に入れない。

## 9. 想定される技術的課題

1. **ROM依存のビルド**: 音源・一部画像がBPEJからの抽出前提。コンテナではROMビルド・mGBA確認・画面キャプチャができない。マスター様の環境でのビルドが必須（下記「確認事項」）。
2. **L=A 設定**: L/R を使うため `*Raw` 入力で判定する。
3. **OBJパレット枠**: 客のNPC素材は個別パレットで、OBJパレットは16本。客3人分＋UI 3〜4本で収まるが、同じ見た目の客は同じパレットタグを共有させる。退店時のパレット解放漏れに注意。
4. **解放漏れ・表示崩れ**: 繰り返し開始/終了の試験項目に対応するため、確保（ヒープ・タイルマップバッファ・Window・スプライト・パレット・タスク）を1か所の初期化/解放関数に集約する。
5. **日本語表示**: HUDはアイコンと `{ENG}` の数字が中心。成績画面の漢字は台帳 `charmap_kanji.txt` に追記されるので、差分管理が必要。
6. **素材**: 鮨・食材アイコンは新規ドット絵が必要（自作の仮素材で開始し、出典・条件を記録）。BG用の和風背景も新規。
7. **自動試験**: `make check` もROM抽出の後でないと動かない可能性が高い。ロジックをPCで試験するハーネスを併設して補う。
8. **本家との合流**: 既存ファイルの変更を入口の数行に限れば、上流マージ時の衝突を最小化できる。

## 10. 確認事項（承認のお願い）

1. 基盤を `PokeEm-expansion-CanuseJP` master `c92b875a` とすることでよいか。
2. ROMビルド確認の方法。この試作ディレクトリをマスター様のPC（WSL）の新しいフォルダへ渡し、そこへ `baserom.gba` を置いてビルドする案を推奨。Phase 1 以降の画面確認・キャプチャもその環境で行う。
3. 操作仕様（調理枠の自動割当、L/R＝食材列⇄提供皿の切替）でよいか。
4. Phase 1 の入口をデバッグメニュー＋special とし、このコピーでのみ `DEBUG_OVERWORLD_MENU` を有効化してよいか。

## 11. 追加設計事項（2026-12-11 管理者指示により追記）

> 成績画面・コンボ・ボーナス・評価・肉声は Phase 4 で確定した。`phase4_report.md` の2〜5節を正とする。

> 11.1〜11.5・11.7 は Phase 2 で実装済み。11.4 の取り消し方法は変更した（調理枠を選んで B 長押し）。確定した仕様は `phase2_report.md` の2節を正とする。
> 11.3・11.6 は Phase 3 で実装済み。最初に指す客と、客が帰ったときのカーソルの動きを変更した。`phase3_report.md` の2節を正とする。

Phase 2 以降の調理・提供で守る挙動。Phase 1 で実装済みのものは【済】と記す。

### 11.1 調理枠が満杯のとき
- シャリで A: 空いた調理枠が無ければ何も置かず、`SE_BOO` を鳴らして調理枠を一瞬点滅させる。状態は変えない。
- ネタで A: シャリだけの枠（`SUSHI_COOK_SHARI`）があれば、左の枠から順に載せて調理開始。無ければ `SE_BOO` を鳴らし、シャリのアイコンを点滅させて「先にシャリ」と知らせる。シャリを自動で置くことはしない（シャリ操作の意味を残すため）。
- 調理枠2つが「完成済みだが提供皿が満杯」（`SUSHI_COOK_DONE`）のまま埋まった場合も同じ扱い。皿が空けば、完成品は左の枠から自動で皿へ移る。

### 11.2 完成した鮨の選択
- 完成品は自動で空いている提供皿へ移る（左詰め）。プレイヤーが選ぶのは提供皿だけ。
- 提供皿フォーカスで左右に皿を選ぶ。空の皿で A を押すと `SE_BOO`、何も起きない。【済】
- 調理枠の上の完成品（皿が満杯のとき）は選べない。皿を空けると移ってくる。

### 11.3 提供先の客の選択
- 皿で A を押すと客席フォーカスへ。カーソルは、その鮨を未提供で注文している客のうち一番左に自動で合う。誰も注文していなければ直前の客席のまま。【済】
- 左右で客席を選ぶ（Phase 3 からは空席を飛ばす）。持っている皿の上に矢印を出す。【済】
- A で提供（Phase 3 で正誤判定）。B か十字下で取り消して皿へ戻る。【済（判定なし）】

### 11.4 調理途中のキャンセル
- 食材列で B: 一番最後に操作した調理枠を取り消す。シャリだけの枠ならシャリを、調理中ならシャリとネタを捨てて空にする。仕入れ費用が無いので金額の増減は無く、コンボも切らない。
- 完成済みの品は取り消せない（11.5 の廃棄を使う）。

### 11.5 完成品の破棄
- 提供皿フォーカスで B を `SUSHI_DISCARD_HOLD_FRAMES`（30フレーム≒0.5秒）長押しすると、その皿の鮨を捨てる。押している間は皿の上に小さなゲージを出す。
- B を短く押して離した場合は、従来どおり食材列へ戻る（離した時点で判定）。
- 破棄は「注文ミス」に数えず、コンボも切らない。成績に「廃棄数」を足すかは Phase 4 で決める。

### 11.6 調理中に客が退店した場合
- 調理枠と提供皿は客と結びつけない（作り置きできる設計）ので、何も変わらない。作った鮨は他の客に出せる。
- 客席フォーカス中に選んでいる客が退店したら、カーソルを右隣の在席客へ動かす。在席客がいなくなれば皿フォーカスへ戻す。
- 退店のアニメ中の客は提供先に選べない。

### 11.7 ボタン長押しと連続入力
- 十字キー: 押した瞬間に1回、14フレーム後から5フレームごとにリピート（`SUSHI_REPEAT_DELAY` / `SUSHI_REPEAT_INTERVAL`）。【済】
- A・B・L・R・START・SELECT: 押した瞬間だけ有効。押しっぱなしでは繰り返さない。【済】
- 画面に入る時点で押されていたキーは、一度離すまで無視する（フィールドでの決定キーが持ち越されないように）。【済】
- L=A 設定の影響を受けないよう、生の入力（`heldKeysRaw`）を使う。【済】
- リピートはエンジンの `gKeyRepeat*` を使わずロジック内で数えるので、PC試験で再現できる。【済】

### 11.8 一時停止時のタイマー
- 営業時間、客の待ち時間、来店間隔、調理時間、素早さボーナスの計測は、すべてロジック内のカウンタで持ち、`SUSHI_PHASE_PAUSED` 中は1つも進めない。【済（営業時間）】
- 一時停止中は START で再開、SELECT で店じまい（中断）。それ以外の入力は捨てる。【済】
- 画面は文字以外を暗くし、カーソルを隠す。【済】BGM は Phase 1 では止めない（Phase 4 で検討）。
- 営業終了（`SUSHI_PHASE_CLOSED`）以降は、提供・加算を一切受け付けない。【済】

### 11.9 終了時のリソース解放
- 終了は「フェードアウト完了 → `SushiMinigame_Free` → `gMain.savedCallback`」の1経路に集約。初期化失敗時も同じ関数を通る。【済】
- 解放するもの: 声の再生停止（`m4aMPlayStop`）、スプライト・OBJタイル・OBJパレット（`ResetSpriteData` / `FreeAllSpritePalettes`）、Window バッファ（`FreeAllWindowBuffers`）、BG3 タイルマップ（`UnsetBgTilemapBuffer` + `Free`）、描画用構造体、ゲーム本体（`Free`）、タスク（`ResetTasks`）、VBlank コールバック。【済】
- 客の NPC 素材は共有シートで読み込まれるため、個別の `DestroySprite` ではなく一括初期化で確実に解放する。
- 繰り返し開始・終了の確認（ヒープ残量の比較）は Phase 5 で `EWRAM` カウンタを使って測る。
