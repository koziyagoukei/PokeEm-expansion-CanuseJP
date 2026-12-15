\# THIRD\_PARTY\_NOTICES



\## 概要



本プロジェクトは複数の既存プロジェクト・ツール・素材等を利用して構成されています。



それぞれの権利は各権利者・作者に帰属します。



本ファイルは、利用している第三者プロジェクトおよび素材の出典を整理することを目的としています。



本プロジェクトは公式作品ではなく、株式会社ポケモン、任天堂株式会社、ゲームフリーク株式会社、クリーチャーズ株式会社とは一切関係ありません。



\---



\# 利用している第三者プロジェクト



\## pret / pokeemerald



本プロジェクトは、pret による `pokeemerald` デコンパイルプロジェクトを基盤として構築された環境を利用しています。



Project:

https://github.com/pret/pokeemerald



権利およびライセンスについては、当該プロジェクトの内容に従います。



\---



\## rh-hideout / pokeemerald-expansion



本プロジェクトは、`pokeemerald-expansion` をベースとして利用しています。



Project:

https://github.com/rh-hideout/pokeemerald-expansion



Expansion に含まれるコード・データ・追加機能等については、当該プロジェクトおよび各権利者に帰属します。



\---



\# 本プロジェクト独自の内容



本プロジェクトでは、主に以下の内容を独自に追加・変更しています。



\* 日本語環境の整備

\* 日本語フォント対応

\* charmap 拡張

\* 日本語テキストの整備

\* 日本語向けビルド環境

\* BPEJ ROM 検証機能

\* BPEJ ROM からの音源抽出機構

\* 日本語向けツール・スクリプト

\* その他、本リポジトリで追加された独自コード



\---



\# ROM・アセットについて



本プロジェクトにはゲームROM本体は含まれていません。



利用には、ユーザー自身が正規に所有する日本語版『ポケットモンスター エメラルド』ROMが必要です。



可能な範囲で、公式由来のアセットはビルド時にROMから抽出する方式への移行を進めています。



抽出された生成物はリポジトリへ含めず、配布対象にもしていません。



\---



\# 第三者素材について



一部の画像・音声・コード・その他素材については、本プロジェクトが依存する上流プロジェクトに由来するもの、または第三者が提供したものが含まれる場合があります。



それらの権利は各権利者・作者に帰属します。



出典が判明しているものについては、可能な限り元プロジェクトのクレジットおよびライセンス表記を尊重します。



\---



\# 今後について



本プロジェクトでは、公式アセットへの依存を可能な範囲で減らし、ROMからの抽出方式や独自実装への置き換えを段階的に進めています。



権利者または素材提供者から要請があった場合は、必要に応じて内容の修正・削除・公開停止等の対応を行います。




## フロンティア戦闘BGM：シンオウ・ヒスイ

曲の原作と参照した採譜の権利は各権利者・作者に帰属します。以下は参照した採譜です。
本リポジトリの楽曲データはGBA向けに再編曲したもので、原作の録音・ROMから抽出した
シーケンスや波形は収録していません。M4Aの波形はこの編曲向けに合成したものです。

| 収録曲 | 参照採譜・クレジット |
| --- | --- |
| ギンガ団員戦 | [TomTheTyranitar](https://www.vgmusic.com/file/8f4a9503468a88fd8724dd86129189c7.html) |
| ジムリーダー戦 | [Darchangel](https://www.vgmusic.com/file/25d45cf07a5f94737fb2126edf361baa.html) |
| 四天王戦 | [Some Body](https://www.vgmusic.com/file/da7deb994386e838b04afb5f799c9da3.html) |
| チャンピオン・シロナ戦 | [s.a.（MIDI内のクレジット）](https://www.vgmusic.com/file/5fd91ef463d33a97a96d45113d15bf89.html) |
| ディアルガ・パルキア戦 | [PsytroniX](https://www.vgmusic.com/file/80375a0bc5b5df56b55f4d87b10ef5df.html) |
| エムリット・ユクシー・アグノム戦 | [Phillip Haynes (Dark Kefka)](https://www.vgmusic.com/file/efff12611d7f327a47a95945d274c02c.html) |
| ギラティナ戦（プラチナ） | [Some Body](https://www.vgmusic.com/file/865a975887d445b7e5f8d014f035ce1a.html) |
| オリジンフォルム戦（LEGENDS アルセウス） | [Online Sequencer #2699168](https://onlinesequencer.net/2699168)・[Arcade Playerの試聴](https://music.apple.com/jp/song/1669405191) |
| ウォロ戦（LEGENDS アルセウス） | [MogulManiacのピアノ編曲](https://www.youtube.com/watch?v=iZT-0QET95k)・[SceptileTheKingの採譜](https://onlinesequencer.net/2558567) |

## 鮨屋ミニゲーム（フッコウルーム）

同じリポジトリの [sushi-minigame 版 Phase 6G](https://github.com/koziyagoukei/PokeEm-expansion-CanuseJP/tree/054585ac7ba071d376c0f049c1d5d599a742e137)
から店舗経営用のコード・テスト・画像・使用音声を移植しました。単体版のデバッグ入口と未使用音声は含みません。

| 素材 | 出典と利用条件 |
| --- | --- |
| `sound/direct_sound_samples/sushi/voice_*.wav`（肉声8種） | 開発者本人が収録し、公開を許可した音源。ソースコードと併せた公開、再配布、加工（音量調整・ノイズ除去・圧縮・形式変換）、ミニゲーム内での再生と演出、他のROMハックへのミニゲーム移植に伴う利用を許可する |
| `graphics/sushi/*.png` | 単体版の `tools/sushi/gen_placeholder_gfx.py` で生成した画像 |
| 客の見た目、文字、効果音、BGM | 開発基盤・本ブランチの既存素材。権利は各権利者に帰属する |
