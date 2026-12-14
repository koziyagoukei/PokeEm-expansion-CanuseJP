#include "global.h"
#include "bg.h"
#include "gpu_regs.h"
#include "malloc.h"
#include "menu.h"
#include "palette.h"
#include "sprite.h"
#include "string_util.h"
#include "text.h"
#include "window.h"
#include "constants/rgb.h"
#include "sushi/sushi_market_screen.h"
#include "sushi/sushi_render.h"

// 材料を買う画面 240x160（Phase 6C）。色と文字は経営画面と同じ。絵は営業画面の鮨の絵（16x16）を使う。
//  y   0- 15 見出しと、右に店の資金
//  y  16- 95 材料5行（矢印、鮨の絵、名前、値段、買えるか）
//  y  96-143 説明（3行）。確認のときは、値段、買う前と買ったあとの資金、「はい」「いいえ」
//  y 144-159 操作の案内
// 店のデータは読むだけ。資金や解放が変わったら（買ったら）、変わった所を1フレームに1行ずつ描き直す。
//
// Phase 6D: 同じ画面で設備を強化する（list が SUSHI_MARKET_LIST_EQUIPMENT）。絵は出さない。
//  y  16- 47 設備2行（矢印、名前、いまの段階 → 次の段階、値段、強化できるか）
//  y  64- 95 店の段階と、解放したメニューの数
//  y  96-143 説明（3行）。カーソルの設備の効果（いま → 次）、強化できるか、効くのは次の営業から

#define BG_MAIN   0
#define TEXT_PAL  15
#define MSG_LINES 3
#define ROW_H     16
#define ICON_X    30          // 鮨の絵の中心（画面の座標）
#define ICON_Y(row) (16 + (row) * ROW_H + 8)

enum { WIN_TITLE, WIN_LIST, WIN_MSG, WIN_HINT, WIN_COUNT };

// 0 背景, 1 紺, 2 白, 3 灰, 4 黄, 5 赤
static const u16 sText_Pal[16] =
{
    RGB(3, 4, 8), RGB(3, 4, 8), RGB(31, 31, 31), RGB(14, 14, 16), RGB(31, 27, 4), RGB(31, 10, 8),
};
static const u8 sTextColor_Normal[] = { 1, 2, 3 };
static const u8 sTextColor_Accent[] = { 1, 4, 3 };
static const u8 sTextColor_Dim[]    = { 1, 3, 1 };
static const u8 sTextColor_Red[]    = { 1, 5, 3 };

static const struct BgTemplate sBgTemplates[] =
{
    { .bg = BG_MAIN, .charBaseIndex = 2, .mapBaseIndex = 31, .screenSize = 0, .paletteMode = 0, .priority = 1, .baseTile = 0 },
};

static const struct WindowTemplate sWindowTemplates[] =
{
    [WIN_TITLE] = { .bg = BG_MAIN, .tilemapLeft = 0, .tilemapTop = 0,  .width = 30, .height = 2,  .paletteNum = TEXT_PAL, .baseBlock = 1 },
    [WIN_LIST]  = { .bg = BG_MAIN, .tilemapLeft = 1, .tilemapTop = 2,  .width = 28, .height = 2 * SUSHI_MARKET_ROWS, .paletteNum = TEXT_PAL, .baseBlock = 61 },
    [WIN_MSG]   = { .bg = BG_MAIN, .tilemapLeft = 1, .tilemapTop = 12, .width = 28, .height = 2 * MSG_LINES, .paletteNum = TEXT_PAL, .baseBlock = 61 + 28 * 2 * SUSHI_MARKET_ROWS },
    [WIN_HINT]  = { .bg = BG_MAIN, .tilemapLeft = 0, .tilemapTop = 18, .width = 30, .height = 2,  .paletteNum = TEXT_PAL, .baseBlock = 61 + 28 * 2 * (SUSHI_MARKET_ROWS + MSG_LINES) },
    DUMMY_WIN_TEMPLATE,
};

static const u8 sText_Arrow[]    = _("▶");
static const u8 sText_Title[]    = _("ざいりょうを かう");
static const u8 sText_Funds[]    = _("しきん");
static const u8 sText_Yen[]      = _("えん");
static const u8 sText_Hint[]     = _("{A_BUTTON}かう  {B_BUTTON}もどる");
static const u8 sText_HintYesNo[] = _("{A_BUTTON}けってい  {B_BUTTON}やめる");
static const u8 sText_Initial[]  = _("はじめから");
static const u8 sText_Usable[]   = _("つかえる");
static const u8 sText_CanBuy[]   = _("かえる");
static const u8 sText_Short[]    = _("たりない");
static const u8 sText_PriceWa[]  = _("は 1かん ");                       // Phase 6E: 経営での売値
static const u8 sText_PriceTail[] = _("えんで うれます");
static const u8 sText_Explain2[] = _("かうと つぎの えいぎょうから ちゅうもん");
static const u8 sText_Locked[]   = _("まだ");                               // Phase 6E: 決まった順で、前の材料をまだ買っていない
static const u8 sText_LockedMsg1[] = _("さきに ");
static const u8 sText_LockedMsg2[] = _("を かうと かえます");
static const u8 sText_OwnedMsg[] = _("この おすしは もう つかえます");
static const u8 sText_ShortMsg1[] = _("しきんが あと ");
static const u8 sText_ShortMsg2[] = _("えん たりません");
static const u8 sText_BuyMsg[]   = _("えんで かえます");
static const u8 sText_AskWo[]    = _("を ");
static const u8 sText_AskTail[]  = _("えんで かいますか");
static const u8 sText_After[]    = _("えん {RIGHT_ARROW} ");
static const u8 sText_Yes[]      = _("はい");
// 設備（Phase 6D）
static const u8 sText_EquipTitle[] = _("せつびを きょうか");
static const u8 sText_EquipHint[]  = _("{A_BUTTON}きょうか  {B_BUTTON}もどる");
static const u8 sText_Max[]        = _("さいだい");
static const u8 sText_NoPrice[]    = _("ーーーー");
static const u8 sText_Stage[]      = _("おみせ");
static const u8 sText_Menu[]       = _("メニュー");
static const u8 sText_Kinds[]      = _("しゅるい");
static const u8 sText_StageNote[]  = _("メニューを ふやすと おきゃくが ふえます");
static const u8 sText_CookTime[]   = _("ちょうりじかん ");
static const u8 sText_Seconds[]    = _("びょう");
static const u8 sText_Patience[]   = _("おきゃくの まちじかん ");
static const u8 sText_UpgradeNi[]  = _("に ");
static const u8 sText_UpgradeOk[]  = _("えんで きょうか できます");
static const u8 sText_MaxMsg[]     = _("これいじょう きょうか できません");
static const u8 sText_NextDay[]    = _("きょうかは つぎの えいぎょうから");
static const u8 sText_AskUpgrade[] = _("えんで きょうか しますか");
static const u8 sText_No[]       = _("いいえ");

static const u8 *const sEquipNames[SUSHI_EQUIP_COUNT] =
{
    [SUSHI_EQUIP_COUNTER] = COMPOUND_STRING("ちょうりだい"),
    [SUSHI_EQUIP_SEATING] = COMPOUND_STRING("きゃくせき"),
};

// 行の並びは gSushiMarketKinds と同じ
static const u8 *const sKindNames[SUSHI_KIND_COUNT] =
{
    [SUSHI_KIND_MAGURO] = COMPOUND_STRING("まぐろ"),
    [SUSHI_KIND_SALMON] = COMPOUND_STRING("サーモン"),
    [SUSHI_KIND_IKA]    = COMPOUND_STRING("いか"),
    [SUSHI_KIND_TAMAGO] = COMPOUND_STRING("たまご"),
    [SUSHI_KIND_MENEGI] = COMPOUND_STRING("めねぎ"),
};

// 描き直す所（ビット）。1フレームに1つずつ描く
enum
{
    PART_TITLE,
    PART_ROW,                           // 行ごと
    PART_MSG = PART_ROW + SUSHI_MARKET_ROWS,
    PART_HINT = PART_MSG + MSG_LINES,
    PART_COUNT,
};
#define PARTS_ROWS  (((1 << SUSHI_MARKET_ROWS) - 1) << PART_ROW)
#define PARTS_MSG   (((1 << MSG_LINES) - 1) << PART_MSG)
#define PARTS_ALL   ((1 << PART_COUNT) - 1)

struct SushiMarketScreen
{
    const struct SushiShop *shop;
    u8 list;                // enum SushiMarketList
    u8 rows;                // 選べる行の数
    u8 shownLevels[SUSHI_EQUIP_COUNT];
    u16 pending;            // まだ描いていない所
    u8 shownCursor;         // 矢印を描いた行。SUSHI_MARKET_ROWS ならまだ
    bool8 shownConfirm;
    u8 shownConfirmCursor;
    bool8 windowsInitialized;
    bool8 shown;            // 初めて描き終えて、画面へ送った
    u32 shownFunds;
    u32 shownMask;
    u8 icons[SUSHI_MARKET_ROWS];
};

static EWRAM_DATA struct SushiMarketScreen *sMarketScreen = NULL;

// 16ドットの行（タイル2段）をまとめて背景色で消す。FillWindowPixelRect は1ドットずつ書くので、
// 窓の幅いっぱいを消すと1回で16万サイクルほどかかり、1フレームに収まらない（Phase 6C の測定で判明）。
// 窓のタイルは行の順に並んでいるので、2段分の続いた領域を32ビットずつ埋める。
static void ClearRow(u32 windowId, u32 row)
{
    u32 width = gWindows[windowId].window.width;

    CpuFastFill(PIXEL_FILL(1) * 0x01010101u, gWindows[windowId].tileData + row * 2 * width * TILE_SIZE_4BPP, 2 * width * TILE_SIZE_4BPP);
}

static void Print(u32 windowId, u32 x, u32 y, const u8 *color, const u8 *text)
{
    AddTextPrinterParameterized3(windowId, FONT_NORMAL, x, y, color, TEXT_SKIP_DRAW, text);
}

// 数字は英字の字形で描き、あとの文字のために日本語の字形へ戻す
static u8 *AppendNumber(u8 *p, u32 value, u32 digits, enum StringConvertMode mode)
{
    p = StringCopy(p, COMPOUND_STRING("{ENG}"));
    p = ConvertIntToDecimalStringN(p, value, mode, digits);
    return StringCopy(p, COMPOUND_STRING("{JPN}"));
}

// 「Lv.N」（N は 1 から）
static u8 *AppendLevel(u8 *p, u32 level)
{
    p = StringCopy(p, COMPOUND_STRING("{ENG}Lv."));
    p = ConvertIntToDecimalStringN(p, level + 1, STR_CONV_MODE_LEFT_ALIGN, 1);
    return StringCopy(p, COMPOUND_STRING("{JPN}"));
}

// 段階の効果を「調理時間（秒、小数2桁）」か「待ち時間（%）」で書く
static u8 *AppendEffect(u8 *p, u32 equipment, u32 level)
{
    u32 percent = SushiShop_EquipPercent(equipment, level);

    if (equipment == SUSHI_EQUIP_COUNTER)
    {
        // レシピの基本調理時間（どの鮨も同じ30フレーム）に倍率をかけた時間。60フレームが1秒
        u32 frames = Sushi_ScalePercent(gSushiRecipes[SUSHI_KIND_MAGURO].cookFrames, percent);
        u32 centi = (frames * 100 + 30) / 60;

        p = StringCopy(p, COMPOUND_STRING("{ENG}"));
        p = ConvertIntToDecimalStringN(p, centi / 100, STR_CONV_MODE_LEFT_ALIGN, 2);
        *p++ = CHAR_PERIOD;
        p = ConvertIntToDecimalStringN(p, centi % 100, STR_CONV_MODE_LEADING_ZEROS, 2);
        p = StringCopy(p, COMPOUND_STRING("{JPN}"));
        return StringCopy(p, sText_Seconds);
    }
    p = StringCopy(p, COMPOUND_STRING("{ENG}"));
    p = ConvertIntToDecimalStringN(p, percent, STR_CONV_MODE_LEFT_ALIGN, 3);
    return StringCopy(p, COMPOUND_STRING("%{JPN}"));
}

static void PrintNumber(u32 windowId, u32 x, u32 y, const u8 *color, u32 value, u32 digits)
{
    u8 buf[16];

    AppendNumber(buf, value, digits, STR_CONV_MODE_RIGHT_ALIGN);
    Print(windowId, x, y, color, buf);
}

static void DrawTitle(void)
{
    FillWindowPixelBuffer(WIN_TITLE, PIXEL_FILL(1));
    Print(WIN_TITLE, 4, 1, sTextColor_Normal, sMarketScreen->list == SUSHI_MARKET_LIST_EQUIPMENT ? sText_EquipTitle : sText_Title);
    Print(WIN_TITLE, 120, 1, sTextColor_Normal, sText_Funds);
    PrintNumber(WIN_TITLE, 160, 1, sTextColor_Accent, SushiShop_Funds(sMarketScreen->shop), 6);
    Print(WIN_TITLE, 204, 1, sTextColor_Accent, sText_Yen);
}

// 設備の一覧の行（Phase 6D）。0〜1 は設備、3 は店の段階、4 はその説明、ほかは空き
static void DrawEquipRow(u32 row)
{
    const struct SushiShop *shop = sMarketScreen->shop;
    u32 y = row * ROW_H + 1;
    u8 buf[48], *p;

    ClearRow(WIN_LIST, row);
    if (row < SUSHI_EQUIP_COUNT)
    {
        enum SushiShopBuy buy = SushiShop_CheckUpgrade(shop, row);
        u32 level = SushiShop_EquipmentLevel(shop, row);
        const u8 *color = buy == SUSHI_SHOP_BUY_OK || buy == SUSHI_SHOP_BUY_NO_FUNDS ? sTextColor_Normal : sTextColor_Dim;

        if (row == sMarketScreen->shownCursor)
            Print(WIN_LIST, 2, y, sTextColor_Accent, sText_Arrow);
        // 「Lv.1→Lv.2」は56ドットほどあるので、名前を少し左へ寄せ、値段の前に収める（Phase 6D の画面の確認で直した）
        Print(WIN_LIST, 14, y, color, sEquipNames[row]);
        p = AppendLevel(buf, level);
        if (buy == SUSHI_SHOP_BUY_OK || buy == SUSHI_SHOP_BUY_NO_FUNDS)
        {
            p = StringCopy(p, COMPOUND_STRING("{RIGHT_ARROW}"));
            AppendLevel(p, level + 1);
        }
        Print(WIN_LIST, 62, y, color, buf);
        if (buy == SUSHI_SHOP_BUY_OK || buy == SUSHI_SHOP_BUY_NO_FUNDS)
        {
            PrintNumber(WIN_LIST, 124, y, color, SushiShop_UpgradePrice(shop, row), 5);
            Print(WIN_LIST, 156, y, color, sText_Yen);
        }
        else
        {
            Print(WIN_LIST, 124, y, sTextColor_Dim, sText_NoPrice);
        }
        if (buy == SUSHI_SHOP_BUY_OK)
            Print(WIN_LIST, 184, y, sTextColor_Accent, sText_CanBuy);
        else if (buy == SUSHI_SHOP_BUY_NO_FUNDS)
            Print(WIN_LIST, 184, y, sTextColor_Red, sText_Short);
        else
            Print(WIN_LIST, 184, y, sTextColor_Dim, sText_Max);
    }
    else if (row == 3)
    {
        p = StringCopy(buf, sText_Stage);
        p = StringCopy(p, COMPOUND_STRING(" "));
        AppendLevel(p, SushiShop_Stage(shop) - 1);
        Print(WIN_LIST, 16, y, sTextColor_Normal, buf);
        p = StringCopy(buf, sText_Menu);
        p = StringCopy(p, COMPOUND_STRING(" "));
        p = AppendNumber(p, SushiShop_RecipeCount(shop), 1, STR_CONV_MODE_LEFT_ALIGN);
        StringCopy(p, sText_Kinds);
        Print(WIN_LIST, 96, y, sTextColor_Normal, buf);
    }
    else if (row == 4)
    {
        Print(WIN_LIST, 16, y, sTextColor_Dim, sText_StageNote);
    }
}

// 行の文字（矢印の欄は除く）
static void DrawRow(u32 row)
{
    u32 kind = gSushiMarketKinds[row];
    u32 y = row * ROW_H + 1;
    enum SushiShopBuy buy = SushiShop_CheckBuy(sMarketScreen->shop, kind);
    bool32 dim;

    if (sMarketScreen->list == SUSHI_MARKET_LIST_EQUIPMENT)
    {
        DrawEquipRow(row);
        return;
    }
    ClearRow(WIN_LIST, row);
    if (row == sMarketScreen->shownCursor)
        Print(WIN_LIST, 2, y, sTextColor_Accent, sText_Arrow);   // 行ごと消したので矢印も描き直す
    // まだ買えない（決まった順の後ろの材料）は、もう使える材料と同じく暗く出す
    dim = buy == SUSHI_SHOP_BUY_OWNED || buy == SUSHI_SHOP_BUY_LOCKED;
    Print(WIN_LIST, 36, y, dim ? sTextColor_Dim : sTextColor_Normal, sKindNames[kind]);
    if (SushiShop_IsInitialRecipe(kind))
    {
        Print(WIN_LIST, 104, y, sTextColor_Dim, sText_Initial);
    }
    else
    {
        // 値段は5桁（6E の比較案のめねぎ 12,000円）まで
        PrintNumber(WIN_LIST, 96, y, dim ? sTextColor_Dim : sTextColor_Normal, SushiShop_RecipePrice(sMarketScreen->shop, kind), 5);
        Print(WIN_LIST, 136, y, dim ? sTextColor_Dim : sTextColor_Normal, sText_Yen);
    }
    if (buy == SUSHI_SHOP_BUY_OK)
        Print(WIN_LIST, 176, y, sTextColor_Accent, sText_CanBuy);
    else if (buy == SUSHI_SHOP_BUY_NO_FUNDS)
        Print(WIN_LIST, 176, y, sTextColor_Red, sText_Short);
    else if (buy == SUSHI_SHOP_BUY_LOCKED)
        Print(WIN_LIST, 176, y, sTextColor_Dim, sText_Locked);
    else
        Print(WIN_LIST, 176, y, sTextColor_Dim, sText_Usable);
}

static void DrawArrow(u32 row)
{
    if (sMarketScreen->shownCursor < sMarketScreen->rows)
        FillWindowPixelRect(WIN_LIST, PIXEL_FILL(1), 2, sMarketScreen->shownCursor * ROW_H, 10, ROW_H);
    Print(WIN_LIST, 2, row * ROW_H + 1, sTextColor_Accent, sText_Arrow);
    sMarketScreen->shownCursor = row;
}

// 設備の説明の1行（Phase 6D）。一覧では、効果（いま → 次）、強化できるか、効くのは次の営業から。
// 確認では、問い、資金、「はい」「いいえ」
static void DrawEquipMessageLine(u32 line)
{
    const struct SushiShop *shop = sMarketScreen->shop;
    u32 equipment = sMarketScreen->shownCursor < SUSHI_EQUIP_COUNT ? sMarketScreen->shownCursor : 0;
    u32 level = SushiShop_EquipmentLevel(shop, equipment);
    u32 price = SushiShop_UpgradePrice(shop, equipment);
    enum SushiShopBuy buy = SushiShop_CheckUpgrade(shop, equipment);
    u32 y = line * ROW_H + 1;
    u8 buf[64], *p;

    ClearRow(WIN_MSG, line);
    if (sMarketScreen->shownConfirm)
    {
        if (line == 0)
        {
            p = StringCopy(buf, sEquipNames[equipment]);
            p = StringCopy(p, sText_AskWo);
            p = AppendNumber(p, price, 5, STR_CONV_MODE_LEFT_ALIGN);
            StringCopy(p, sText_AskUpgrade);
            Print(WIN_MSG, 8, y, sTextColor_Normal, buf);
        }
        else if (line == 1)
        {
            p = StringCopy(buf, sText_Funds);
            p = StringCopy(p, COMPOUND_STRING(" "));
            p = AppendNumber(p, SushiShop_Funds(shop), 6, STR_CONV_MODE_LEFT_ALIGN);
            p = StringCopy(p, sText_After);
            p = AppendNumber(p, SushiShop_Funds(shop) >= price ? SushiShop_Funds(shop) - price : 0, 6, STR_CONV_MODE_LEFT_ALIGN);
            StringCopy(p, sText_Yen);
            Print(WIN_MSG, 8, y, sTextColor_Normal, buf);
        }
        else
        {
            Print(WIN_MSG, 24, y, sTextColor_Normal, sText_Yes);
            Print(WIN_MSG, 88, y, sTextColor_Normal, sText_No);
            Print(WIN_MSG, sMarketScreen->shownConfirmCursor == SUSHI_MARKET_YES ? 12 : 76, y, sTextColor_Accent, sText_Arrow);
        }
        return;
    }
    if (line == 0)
    {
        p = StringCopy(buf, equipment == SUSHI_EQUIP_COUNTER ? sText_CookTime : sText_Patience);
        p = AppendEffect(p, equipment, level);
        if (buy == SUSHI_SHOP_BUY_OK || buy == SUSHI_SHOP_BUY_NO_FUNDS)
        {
            p = StringCopy(p, COMPOUND_STRING(" {RIGHT_ARROW} "));
            AppendEffect(p, equipment, level + 1);
        }
        Print(WIN_MSG, 8, y, sTextColor_Normal, buf);
    }
    else if (line == 1)
    {
        switch (buy)
        {
        case SUSHI_SHOP_BUY_OK:
            p = AppendLevel(buf, level + 1);
            p = StringCopy(p, sText_UpgradeNi);
            p = AppendNumber(p, price, 5, STR_CONV_MODE_LEFT_ALIGN);
            StringCopy(p, sText_UpgradeOk);
            Print(WIN_MSG, 8, y, sTextColor_Accent, buf);
            break;
        case SUSHI_SHOP_BUY_NO_FUNDS:
            p = StringCopy(buf, sText_ShortMsg1);
            p = AppendNumber(p, price - SushiShop_Funds(shop), 5, STR_CONV_MODE_LEFT_ALIGN);
            StringCopy(p, sText_ShortMsg2);
            Print(WIN_MSG, 8, y, sTextColor_Red, buf);
            break;
        default:
            Print(WIN_MSG, 8, y, sTextColor_Dim, sText_MaxMsg);
            break;
        }
    }
    else
    {
        Print(WIN_MSG, 8, y, sTextColor_Dim, sText_NextDay);
    }
}

// 説明の1行。一覧では、上2行が説明、3行目がカーソルの材料のこと。確認では、問い、資金、「はい」「いいえ」
static void DrawMessageLine(u32 line)
{
    const struct SushiShop *shop = sMarketScreen->shop;
    u32 kind = gSushiMarketKinds[sMarketScreen->shownCursor < SUSHI_MARKET_ROWS ? sMarketScreen->shownCursor : 0];
    u32 price = SushiShop_RecipePrice(shop, kind);
    u32 y = line * ROW_H + 1;
    u8 buf[64], *p;

    if (sMarketScreen->list == SUSHI_MARKET_LIST_EQUIPMENT)
    {
        DrawEquipMessageLine(line);
        return;
    }
    ClearRow(WIN_MSG, line);
    if (sMarketScreen->shownConfirm)
    {
        if (line == 0)
        {
            p = StringCopy(buf, sKindNames[kind]);
            p = StringCopy(p, sText_AskWo);
            p = AppendNumber(p, price, 5, STR_CONV_MODE_LEFT_ALIGN);
            StringCopy(p, sText_AskTail);
            Print(WIN_MSG, 8, y, sTextColor_Normal, buf);
        }
        else if (line == 1)
        {
            // 買う前の資金 → 買ったあとの資金
            p = StringCopy(buf, sText_Funds);
            p = StringCopy(p, COMPOUND_STRING(" "));
            p = AppendNumber(p, SushiShop_Funds(shop), 6, STR_CONV_MODE_LEFT_ALIGN);
            p = StringCopy(p, sText_After);
            p = AppendNumber(p, SushiShop_Funds(shop) >= price ? SushiShop_Funds(shop) - price : 0, 6, STR_CONV_MODE_LEFT_ALIGN);
            StringCopy(p, sText_Yen);
            Print(WIN_MSG, 8, y, sTextColor_Normal, buf);
        }
        else
        {
            Print(WIN_MSG, 24, y, sTextColor_Normal, sText_Yes);
            Print(WIN_MSG, 88, y, sTextColor_Normal, sText_No);
            Print(WIN_MSG, sMarketScreen->shownConfirmCursor == SUSHI_MARKET_YES ? 12 : 76, y, sTextColor_Accent, sText_Arrow);
        }
        return;
    }
    if (line == 0)
    {
        // カーソルの鮨の、経営での1貫の売値（Phase 6E。設定の売値の表）
        p = StringCopy(buf, sKindNames[kind]);
        p = StringCopy(p, sText_PriceWa);
        p = AppendNumber(p, SushiShop_SalePrice(shop, kind), 3, STR_CONV_MODE_LEFT_ALIGN);
        StringCopy(p, sText_PriceTail);
        Print(WIN_MSG, 8, y, sTextColor_Normal, buf);
    }
    else if (line == 1)
    {
        Print(WIN_MSG, 8, y, sTextColor_Normal, sText_Explain2);
    }
    else
    {
        switch (SushiShop_CheckBuy(shop, kind))
        {
        case SUSHI_SHOP_BUY_OK:
            p = StringCopy(buf, sKindNames[kind]);
            p = StringCopy(p, COMPOUND_STRING(" "));
            p = AppendNumber(p, price, 5, STR_CONV_MODE_LEFT_ALIGN);
            StringCopy(p, sText_BuyMsg);
            Print(WIN_MSG, 8, y, sTextColor_Accent, buf);
            break;
        case SUSHI_SHOP_BUY_NO_FUNDS:
            p = StringCopy(buf, sText_ShortMsg1);
            p = AppendNumber(p, price - SushiShop_Funds(shop), 5, STR_CONV_MODE_LEFT_ALIGN);
            StringCopy(p, sText_ShortMsg2);
            Print(WIN_MSG, 8, y, sTextColor_Red, buf);
            break;
        case SUSHI_SHOP_BUY_LOCKED:
            p = StringCopy(buf, sText_LockedMsg1);
            p = StringCopy(p, sKindNames[SushiShop_RequiredRecipe(shop, kind)]);
            StringCopy(p, sText_LockedMsg2);
            Print(WIN_MSG, 8, y, sTextColor_Dim, buf);
            break;
        default:
            Print(WIN_MSG, 8, y, sTextColor_Dim, sText_OwnedMsg);
            break;
        }
    }
}

static void DrawPart(u32 part)
{
    if (part == PART_TITLE)
        DrawTitle();
    else if (part < PART_MSG)
        DrawRow(part - PART_ROW);
    else if (part < PART_HINT)
        DrawMessageLine(part - PART_MSG);
    else
    {
        FillWindowPixelBuffer(WIN_HINT, PIXEL_FILL(1));
        Print(WIN_HINT, 8, 1, sTextColor_Normal, sMarketScreen->shownConfirm ? sText_HintYesNo
                                                : sMarketScreen->list == SUSHI_MARKET_LIST_EQUIPMENT ? sText_EquipHint : sText_Hint);
    }
}

// 描き残しを1つだけ描く。窓の最後の描き残しを描いたら、その窓を画面へ送る（描きかけの窓は見せない）
static void DrawPending(void)
{
    u32 part;

    for (part = 0; part < PART_COUNT; part++)
    {
        if (sMarketScreen->pending & (1 << part))
            break;
    }
    if (part == PART_COUNT)
        return;
    DrawPart(part);
    sMarketScreen->pending &= ~(1 << part);
    if (!sMarketScreen->shown)
        return;
    if (part == PART_TITLE)
        CopyWindowToVram(WIN_TITLE, COPYWIN_GFX);
    else if (part < PART_MSG && !(sMarketScreen->pending & PARTS_ROWS))
        CopyWindowToVram(WIN_LIST, COPYWIN_GFX);
    else if (part >= PART_MSG && part < PART_HINT && !(sMarketScreen->pending & PARTS_MSG))
        CopyWindowToVram(WIN_MSG, COPYWIN_GFX);
    else if (part == PART_HINT)
        CopyWindowToVram(WIN_HINT, COPYWIN_GFX);
}

static void CreateIcons(void)
{
    u32 row;

    if (sMarketScreen->list != SUSHI_MARKET_LIST_RECIPES)
        return;   // 設備の画面に絵は無い
    for (row = 0; row < SUSHI_MARKET_ROWS; row++)
        sMarketScreen->icons[row] = SushiRender_CreateIcon(SUSHI_ICON_SUSHI, gSushiMarketKinds[row], ICON_X, ICON_Y(row));
}

bool32 SushiMarketScreen_Init(const struct SushiShop *shop, u32 list)
{
    u32 i;

    sMarketScreen = AllocZeroedUnchecked(sizeof(*sMarketScreen));
    if (sMarketScreen == NULL)
        return FALSE;
    sMarketScreen->shop = shop;
    sMarketScreen->list = list == SUSHI_MARKET_LIST_EQUIPMENT ? SUSHI_MARKET_LIST_EQUIPMENT : SUSHI_MARKET_LIST_RECIPES;
    sMarketScreen->rows = sMarketScreen->list == SUSHI_MARKET_LIST_EQUIPMENT ? SUSHI_EQUIP_COUNT : SUSHI_MARKET_ROWS;
    sMarketScreen->shownCursor = SUSHI_MARKET_ROWS;
    for (i = 0; i < SUSHI_MARKET_ROWS; i++)
        sMarketScreen->icons[i] = MAX_SPRITES;

    ResetBgsAndClearDma3BusyFlags(0);
    InitBgsFromTemplates(0, sBgTemplates, ARRAY_COUNT(sBgTemplates));
    sMarketScreen->windowsInitialized = TRUE; // 途中で失敗しても、作れた分は FreeAllWindowBuffers が解放する
    if (!InitWindowsUnchecked(sWindowTemplates))
        return FALSE;
    DeactivateAllTextPrinters();
    for (i = 0; i < WIN_COUNT; i++)
        FillWindowPixelBuffer(i, PIXEL_FILL(1));
    LoadPalette(sText_Pal, BG_PLTT_ID(TEXT_PAL), PLTT_SIZE_4BPP);
    LoadPalette(sText_Pal, BG_PLTT_ID(0), PLTT_SIZE_4BPP); // 背景色
    if (sMarketScreen->list == SUSHI_MARKET_LIST_RECIPES)
        SushiRender_LoadIcons();

    SetGpuReg(REG_OFFSET_BLDCNT, 0);
    SetGpuReg(REG_OFFSET_BLDALPHA, 0);
    SetGpuReg(REG_OFFSET_BLDY, 0);
    SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_OBJ_1D_MAP | (sMarketScreen->list == SUSHI_MARKET_LIST_RECIPES ? DISPCNT_OBJ_ON : 0));
    ShowBg(BG_MAIN);
    return TRUE;
}

// 見えているものを、menu と店のデータに合わせる。違う所は描き残しにする
static void Sync(const struct SushiMarketMenu *menu)
{
    const struct SushiShop *shop = sMarketScreen->shop;

    if (menu->cursor != sMarketScreen->shownCursor)
    {
        DrawArrow(menu->cursor);   // 矢印はすぐ動かす（軽い）
        if (sMarketScreen->shown)
            CopyWindowToVram(WIN_LIST, COPYWIN_GFX);
        // 材料は1行目（売値、6E）と3行目がカーソルの材料のこと。設備は3行ともカーソルの設備のこと
        sMarketScreen->pending |= sMarketScreen->list == SUSHI_MARKET_LIST_EQUIPMENT ? PARTS_MSG : (1 << PART_MSG) | (1 << (PART_MSG + 2));
    }
    if (menu->confirm != sMarketScreen->shownConfirm)
    {
        sMarketScreen->shownConfirm = menu->confirm;
        sMarketScreen->pending |= PARTS_MSG | (1 << PART_HINT);
    }
    if (menu->confirm && menu->confirmCursor != sMarketScreen->shownConfirmCursor)
        sMarketScreen->pending |= 1 << (PART_MSG + 2);
    sMarketScreen->shownConfirmCursor = menu->confirmCursor;
    if (SushiShop_Funds(shop) != sMarketScreen->shownFunds || SushiShop_RecipeMask(shop) != sMarketScreen->shownMask
     || SushiShop_EquipmentLevel(shop, SUSHI_EQUIP_COUNTER) != sMarketScreen->shownLevels[SUSHI_EQUIP_COUNTER]
     || SushiShop_EquipmentLevel(shop, SUSHI_EQUIP_SEATING) != sMarketScreen->shownLevels[SUSHI_EQUIP_SEATING])
    {
        // 買ったあと: 資金、どの行の「かえる」「たりない」も変わりうる
        sMarketScreen->shownFunds = SushiShop_Funds(shop);
        sMarketScreen->shownMask = SushiShop_RecipeMask(shop);
        sMarketScreen->shownLevels[SUSHI_EQUIP_COUNTER] = SushiShop_EquipmentLevel(shop, SUSHI_EQUIP_COUNTER);
        sMarketScreen->shownLevels[SUSHI_EQUIP_SEATING] = SushiShop_EquipmentLevel(shop, SUSHI_EQUIP_SEATING);
        sMarketScreen->pending |= (1 << PART_TITLE) | PARTS_ROWS | PARTS_MSG;
    }
}

bool32 SushiMarketScreen_DrawStep(const struct SushiMarketMenu *menu)
{
    u32 i;

    if (sMarketScreen->shown)
        return TRUE;
    if (sMarketScreen->shownCursor == SUSHI_MARKET_ROWS)
    {
        // 最初の1回: 全部を描き残しにする
        Sync(menu);
        sMarketScreen->pending = PARTS_ALL;
        return FALSE;
    }
    if (sMarketScreen->pending != 0)
    {
        DrawPending();
        return FALSE;
    }
    for (i = 0; i < WIN_COUNT; i++)
    {
        PutWindowTilemap(i);
        CopyWindowToVram(i, COPYWIN_FULL);
    }
    CreateIcons();
    sMarketScreen->shown = TRUE;
    return FALSE;
}

void SushiMarketScreen_Update(const struct SushiMarketMenu *menu)
{
    Sync(menu);
    DrawPending();
}

void SushiMarketScreen_Free(void)
{
    if (sMarketScreen == NULL)
        return;
    // スプライト・パレット・OBJタイルは個別に消さず、まとめて初期化する。
    ResetSpriteData();
    FreeAllSpritePalettes();
    if (sMarketScreen->windowsInitialized)
        FreeAllWindowBuffers();
    FREE_AND_SET_NULL(sMarketScreen);
}
