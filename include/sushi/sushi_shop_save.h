#ifndef GUARD_SUSHI_SHOP_SAVE_H
#define GUARD_SUSHI_SHOP_SAVE_H

#include "sushi/sushi_shop.h"

// 店舗経営のデータの永続保存（Phase 6F）。
// 本編のセーブの SaveBlock3（gSaveBlock3Ptr->sushiShopSave、先頭から 28〜107 バイト目）に、80バイトの保存ブロックを置く。
// RAM の struct SushiShop はそのまま書かず、下の形式（固定幅の整数、リトルエンディアン、1バイトずつ）に詰める。
// フラッシュには書かない。ブロックは RAM の SaveBlock3 にだけ書き、ゲームの通常のレポートでほかのデータと一緒に残る。
//
// 形式（版1、80バイト）。詳しくは docs/sushi_minigame/phase6f_report.md
//   0  識別子 'S' 'U' 'S' 'H'       4  版（1）        5  長さ（80）     6  CRC16（CCITT。この2バイトを0として 0〜79 で計算）
//   8  資金 u32                      12 累計売上 u32    16 完了した営業の日数 u16   18 解放したレシピ u16（bit1〜5）
//   20 設備の段階 u8×4（0 調理台、1 客席、2〜3 予約）    24 経営の設定 u8×4（売値の表、値段の表、解放の順、来店の倍率）
//   28 前回の成績: bit7 有無、bit0〜3 評価   29 難易度   30 注文達成率   31 予約
//   32 日 u16   34 来店・会計・注文・提供・ミス・時間切れ・捨てた数・未完了・最大コンボ・残り u16×10
//   54 基本売上 u32   58 コンボボーナス u32   62 スピードボーナス u32   66 資金に入った額 u32   70 そのあとの資金 u32
//   74 閉店のときのコンボ u16   76〜79 予約（0）
#define SUSHI_SHOP_SAVE_SIZE     80
#define SUSHI_SHOP_SAVE_VERSION  1
#define SUSHI_SHOP_SAVE_MAGIC_0  'S'
#define SUSHI_SHOP_SAVE_MAGIC_1  'U'
#define SUSHI_SHOP_SAVE_MAGIC_2  'S'
#define SUSHI_SHOP_SAVE_MAGIC_3  'H'

enum SushiShopSaveStatus
{
    SUSHI_SHOP_SAVE_OK,            // 正しい版1のデータ
    SUSHI_SHOP_SAVE_EMPTY,         // 80バイトすべて0。店のデータを持たない旧版のセーブか、新しい冒険
    SUSHI_SHOP_SAVE_UNSUPPORTED,   // 識別子は合うが、知らない新しい版
    SUSHI_SHOP_SAVE_CORRUPT,       // 識別子と版1は合うが、長さ・CRC・項目の値が合わない
    SUSHI_SHOP_SAVE_FOREIGN,       // 識別子が合わず、0でもない（壊れたか、ほかの機能のデータ）
};

// ブロックを調べるだけ。何も変えない
enum SushiShopSaveStatus SushiShopSave_Check(const u8 *block);
// 店を詰める。店の値が範囲外で、詰めたブロックが Check で正しくならないときは FALSE（out は変えない）
bool32 SushiShopSave_Pack(const struct SushiShop *shop, u8 *out);
// 正しい版1のブロックから店を作る。正しくなければ shop を変えずに状態を返す。営業の番号は0にする（保存しない）
enum SushiShopSaveStatus SushiShopSave_Unpack(const u8 *block, struct SushiShop *shop);
u32 SushiShopSave_Crc16(const u8 *data, u32 size);

// RAM の店と SaveBlock3 のブロックのつなぎ。synced は、最後に読んだ（書いた）ブロックの写し（RAM のみ）。
// 経営モードに入るときに呼ぶ。ブロックが0なら新しい店を始めてブロックに書く。正しいデータなら、synced と違うとき
// （レポートを読み込んだ、新しい冒険を始めた）だけ店を読み直す。それ以外の状態では店を始めていない状態にして、ブロックは変えない。
enum SushiShopSaveStatus SushiShopSave_Open(struct SushiShop *shop, u8 *block, u8 *synced);
// 経営モードを使えるか（正しい版1のデータか、0のブロック）。何も変えない
bool32 SushiShopSave_IsUsable(const u8 *block);
// 店を変えたあと（営業の反映、材料・設備の購入）に呼ぶ。ブロックが自分のデータ（正しい版1か0）のときだけ書く。書いたら TRUE
bool32 SushiShopSave_Commit(const struct SushiShop *shop, u8 *block, u8 *synced);

#endif // GUARD_SUSHI_SHOP_SAVE_H
