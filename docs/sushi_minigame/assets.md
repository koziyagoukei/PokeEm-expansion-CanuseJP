# 鮨屋ミニゲームの素材と出典

| 素材 | ファイル | 出典・利用条件 |
| --- | --- | --- |
| 背景タイル・カウンター・調理台・提供皿 | `graphics/sushi/bg_tiles.png` | 本試作で自作（`tools/sushi/gen_placeholder_gfx.py` が生成）。暫定素材 |
| 食材アイコン6種（32×32） | `graphics/sushi/ingredients.png` | 同上 |
| 鮨アイコン5種＋シャリ、提供済み5種、会計・時間切れの印（16×16） | `graphics/sushi/sushi.png` | 同上 |
| カーソル・矢印 | `graphics/sushi/cursor.png` | 同上 |
| 待ち時間・調理ゲージ、「OK」「FULL」「FAST」の札 | `graphics/sushi/gauge.png` | 同上 |
| 注文の吹き出し | `graphics/sushi/bubble.png` | 同上 |
| 評価ランクの文字（S・A・B・C・D） | `graphics/sushi/rank.png` | 同上（Phase 4） |
| 客の見た目 | 既存 NPC（`OBJ_EVENT_GFX_MAN_1` / `WOMAN_2` / `EXPERT_M` / `FAT_MAN` / `LITTLE_GIRL` / `GENTLEMAN`） | 開発基盤の既存素材を暫定利用（指示書で許可済み） |
| 効果音 | 既存 SE（`SE_SELECT` `SE_BOO` `SE_WIN_OPEN` `SE_DING_DONG` `SE_PIN` `SE_FLEE`、Phase 3 で `SE_SUCCESS` `SE_FAILURE` `SE_SHOP` `SE_DOOR` `SE_CONTEST_CONDITION_LOSE`、Phase 4 で `SE_CLICK` `SE_SWITCH` を追加） | 開発基盤の既存素材。この基盤ではビルド時に baserom から抽出される |
| 肉声8種 | `sound/direct_sound_samples/sushi/voice_*.wav` | マスター様ご本人の収録（2026-12-11 受領）。下記の変換のみ実施 |

## 肉声の変換内容

元: 44.1kHz / 16bit / ステレオ WAV（0.7〜1.7秒）

1. モノラル化
2. 前後の無音を除去（-42dB 未満）
3. 80Hz 以下と 6kHz 以上をカット（GBA の再生帯域に合わせる）
4. ピークを -1dB に揃える（元の多くがピーク 0dB で、一部クリップの可能性あり）
5. 13,379Hz に変換（GBA の標準ミキサー周波数）

ビルド時に `wav2agb -b` で 8bit の GBA 波形（`.bin`）へ変換される。合計 約78KB。

割り当ては Phase 4 で確定した。詳しい条件は `phase4_report.md` の2節。

| ファイル | 内容 | 長さ | 鳴る場面 |
| --- | --- | --- | --- |
| `voice_irasshai.wav` | へいらっしゃい | 0.88秒 | 開店（90%） |
| `voice_rice_is_beautiful.wav` | ライスイズビューティフル | 1.47秒 | 開店（10%） |
| `voice_maguro.wav` | まぐろ | 0.62秒 | まぐろを正しく提供 |
| `voice_salmon.wav` | サーモン | 0.59秒 | サーモンを正しく提供 |
| `voice_ika.wav` | いか | 0.45秒 | イカを正しく提供 |
| `voice_tamago.wav` | たまご | 0.49秒 | たまごを正しく提供 |
| `voice_menegi.wav` | めねぎ | 0.69秒 | 芽ネギを正しく提供 |
| `voice_okanjou.wav` | お勘定 | 0.78秒 | 閉店後、成績画面へ移るとき |

## ゲームで使っていない肉声

同じく開発者本人の収録で、公開の許可を得ている8種を `sound/direct_sound_samples/sushi/unused/` に置いている。
ファイル名は `unused_` で始まり、ソースコードから参照していないため、ROMには入らない。一覧は同じフォルダの `README.md` にある。
Phase 5B で、長さ・ピーク・平均の大きさ・ファイルの大きさを測り、ROMに入っていないことを確かめた（同じ `README.md` と [Phase 5B の報告書](phase5b_report.md)）。内容はファイル名によるもので、耳では確かめていない。
変換の手順は、使っている肉声と同じ。

## 文書の画面写真

`docs/sushi_minigame/` の `phase*_screens.png` などの画面写真は、ビルドしたROMを mGBA で動かして撮影した。この試作の仮のドット絵のほか、基盤の文字・客の見た目・窓の枠が写っている。
Phase 5F の最終画面（`phase5f_screens.png`）は、メモリを書き換えずに普通に遊んで撮った。Phase 5F で新しく加えた素材は無い（ラストオーダーの表示は既存の文字と色だけを使う）。
Phase 6（店舗経営、v0.2.0 相当）でも、新しいドット絵・音・肉声は加えていない。経営・材料・設備の画面は、基盤の文字と、上の表の鮨の絵だけを使う。
Phase 6G の画面写真（`phase6g_screens.png`、`phase6g_help.png`）は、新しいセーブから、ボタン操作だけで遊んで撮った。`phase6g_audit.png` の、最大の資金と、きろくが読めないときの3枚だけは、試験用に書き換えたセーブを使う。
