# 鮨屋ミニゲーム試作 受け渡し手順書

基盤からの変更点と、手元でビルド・動作確認するための詳しい手順です。概要は [README.md](README.md) をご覧ください。

2・5節のアーカイブは、開発中の受け渡しに使った形式です。公開ブランチから取得する場合は、README の `git clone` の手順に置き換えてください。

## 1. この試作の素性

| 項目 | 内容 |
| --- | --- |
| プロジェクト名 | `pokeemerald-sushi-minigame`（仮） |
| 基盤 | `koziyagoukei/PokeEm-expansion-CanuseJP` の `master` |
| 基盤コミット | `c92b875abb815d7f6ca04e156b1cf57b1422eb84` |
| 基盤に含まれる本家 | rh-hideout/pokeemerald-expansion `73ffe21a3448c67e6665cec4a168549e6e31e9c0` まで |
| フロンティアハック | 同リポジトリ `frontier-hack` ブランチ。**本試作では一切使っておらず、変更もしていない** |
| Git | 公開用のブランチ `sushi-minigame`（v0.1.0 相当 `0a86c290`）。Phase 6 はローカルの `sushi-minigame-phase6`（v0.2.0 相当、公開の承認待ち）。`master` と `frontier-hack` へのマージは行わない |
| 履歴 | 基盤は浅いクローン（shallow, 384コミット分）。`git log` は基盤コミットまで辿れる |

## 2. アーカイブの中身

`pokeemerald-sushi-minigame-<日付>.tar.gz` を展開すると `pokeemerald-sushi-minigame/` ができます。

- ソースコード一式（Gitで管理しているファイルすべて）
- `.git/`（コミット履歴。リモート設定なし、認証情報なし）
- `docs/sushi_minigame/` 設計書・本書・Phase 1 報告・素材の出典

入れていないもの: `baserom.gba` などのROM、完成ROM（`*.gba`）、ROMから抽出した素材（`build/` 以下）、
ビルド生成物（`*.4bpp` `*.gbapal` `sound/**/*.bin` `tools/*` の実行ファイル等）、一時ファイル。
これらはビルド時に自動で作り直されます。

なお、基盤リポジトリが元から管理している `frontier-hack.bps`（差分パッチ）は、Phase 2 の開始時に通常のコミットで作業ツリーから除外しました（履歴には残っています）。`data/mb_*.gba` の3本はROMに取り込まれるため必要です。

## 3. 既存基盤からの変更

既存ファイルの変更は、入口の4ファイル（計11行）と、Phase 6F で店のきろくの場所を足した `include/global.h`（3行）だけです。`git diff c92b875a --stat` で確認できます。

| ファイル | 変更 |
| --- | --- |
| `include/config/debug.h` | `DEBUG_OVERWORLD_MENU` を `TRUE`（試作用プロジェクトに限る承認済み変更） |
| `data/specials.inc` | `def_special StartSushiMinigame, waitstate=1` を末尾に1行追加 |
| `data/scripts/debug.inc` | `Debug_EventScript_SushiMinigame` を追加 |
| `src/debug.c` | 「べんりきのう」に「すしやミニゲーム」を1項目追加 |
| `include/global.h` | `struct SaveBlock3` の末尾に `sushiShopSave[80]`（v0.2.0 相当。セーブの処理 `src/save.c` は変えていない） |

新規ファイル:

```
include/sushi/        ヘッダー（src/sushi/ と同名。ほかに sushi_types.h sushi_config.h）
src/sushi/            ロジック: sushi_logic.c sushi_recipes.c sushi_difficulty.c sushi_result.c sushi_session.c sushi_voice.c
                      店舗経営: sushi_shop.c sushi_shop_save.c sushi_market.c sushi_flow.c
                      画面と音: sushi_minigame.c sushi_render.c sushi_sound.c sushi_*_screen.c（成績、難易度、案内、経営、材料・設備）
graphics/sushi/       暫定ドット絵 PNG（7枚）
sound/direct_sound_samples/sushi/  マスター様の肉声（変換済み WAV 8本）
tools/sushi/          gen_placeholder_gfx.py  layout_preview.py  compile_check.sh  host_test/
docs/sushi_minigame/  設計書・報告・手順書
```

## 4. 必要な依存関係（WSL / Ubuntu）

基盤の `INSTALL.md` と同じです。

```bash
sudo apt update
sudo apt install build-essential git libpng-dev python3 binutils-arm-none-eabi gcc-arm-none-eabi
```

作業コンテナでの確認環境: Ubuntu の `gcc-arm-none-eabi` 13.2.1、Python 3、GNU make。
Pillow は暫定画像を作り直すときだけ必要です（`pip install pillow`）。通常のビルドには不要です。

## 5. 展開

Windows側の作業フォルダ（例: デスクトップの `decomps`）に置いて、WSLで展開します。
フロンティアハックの作業フォルダとは**別の場所**に展開してください。

```bash
cd /mnt/c/Users/<Windowsユーザー名>/Desktop/decomps
tar xzf pokeemerald-sushi-minigame-<日付>.tar.gz
cd pokeemerald-sushi-minigame
git status        # 変更なし（clean）であること
git log --oneline -5
```

WSL1/2 で Windows 側のフォルダが遅い場合は、WSL のホーム（`~/decomps`）に展開しても構いません。

## 6. baserom.gba の配置

プロジェクト直下に、ご自身で正規に所有する**日本版エメラルド（BPEJ）の未改変ROM**を `baserom.gba` という名前で置きます。
（コピーで構いません。ビルドはこのファイルを書き換えません。）

```
pokeemerald-sushi-minigame/
  baserom.gba      ← ここ
  Makefile
  src/
```

ビルド時に `tools/check_baserom_jp.py` が次を検査します。

| 項目 | 値 |
| --- | --- |
| ゲームコード | `BPEJ` |
| サイズ | 16,777,216 バイト |
| SHA1 | `d7cf8f156ba9c455d164e1ea780a6bf1945465c2` |

`baserom.gba` は `.gitignore` 済みです。コミット・配布しないでください。

## 7. ビルド

```bash
make -j4 --output-sync=target
```

成功すると `pokeemerald.gba` ができます。失敗したら、最後の30行ほどを報告してください。

ROM無しでも確認できる補助試験:

```bash
sh tools/sushi/host_test/run.sh                 # ロジックの自動試験（PCのgcc）
sh tools/sushi/host_test/autoplay.sh            # 自動プレイの集計表（合否は判定しない）
tools/sushi/compile_check.sh src/sushi/*.c src/debug.c   # ARM向けコンパイルとイベントスクリプトの組み立て確認
```

## 8. mGBA での起動確認

1. mGBA で `pokeemerald.gba` を開く（Windows版 mGBA からは `\\wsl$\Ubuntu\...` や `C:\Users\...` のパスで開けます）。
2. 新しく始めるか既存セーブで、フィールドを歩ける状態にする。
3. **R を押しながら START** でデバッグメニューを開く。
4. 「べんりきのう」→「すしやミニゲーム」を選ぶ。
5. 初めての入店では操作案内が出る。閉じてモードと難易度を選ぶと営業が始まり、「へいらっしゃい」が鳴れば成功。
6. 経営とスコアアタックの確認の手順は [TECHNICAL.md](TECHNICAL.md) の9節を参照。店のきろくは、フィールドで「レポート」を書くと残る。
7. START → SELECT（店じまい。経営では経営画面へ戻る）、または90秒待って A で成績画面へ進み「おみせをでる」を選んで、フィールドへ戻れることを確認。

## 9. 外部公開について

公開するのは `sushi-minigame` ブランチのソースコードだけです。v0.2.0 相当は、公開版 `0a86c290` の続きの履歴なので、通常の fast-forward の push で足ります（強制の push は要りません）。公開先・内容・コミットについて管理者の承認を受けてから、通常の push を行います。
ベースROM、完成ROM、パッチ（BPS・IPS・PPF）は配布しません。GitHub Release も作成しません。
