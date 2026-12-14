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
static const u8 sText_Explain1[] = _("かった ざいりょうの おすしが");
static const u8 sText_Explain2[] = _("つぎの えいぎょうから ちゅうもんされます");
static const u8 sText_OwnedMsg[] = _("この おすしは もう つかえます");
static const u8 sText_ShortMsg1[] = _("しきんが あと ");
static const u8 sText_ShortMsg2[] = _("えん たりません");
static const u8 sText_BuyMsg[]   = _("えんで かえます");
static const u8 sText_AskWo[]    = _("を ");
static const u8 sText_AskTail[]  = _("えんで かいますか");
static const u8 sText_After[]    = _("えん {RIGHT_ARROW} ");
static const u8 sText_Yes[]      = _("はい");
static const u8 sText_No[]       = _("いいえ");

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

static void PrintNumber(u32 windowId, u32 x, u32 y, const u8 *color, u32 value, u32 digits)
{
    u8 buf[16];

    AppendNumber(buf, value, digits, STR_CONV_MODE_RIGHT_ALIGN);
    Print(windowId, x, y, color, buf);
}

static void DrawTitle(void)
{
    FillWindowPixelBuffer(WIN_TITLE, PIXEL_FILL(1));
    Print(WIN_TITLE, 4, 1, sTextColor_Normal, sText_Title);
    Print(WIN_TITLE, 120, 1, sTextColor_Normal, sText_Funds);
    PrintNumber(WIN_TITLE, 160, 1, sTextColor_Accent, SushiShop_Funds(sMarketScreen->shop), 6);
    Print(WIN_TITLE, 204, 1, sTextColor_Accent, sText_Yen);
}

// 行の文字（矢印の欄は除く）
static void DrawRow(u32 row)
{
    u32 kind = gSushiMarketKinds[row];
    u32 y = row * ROW_H + 1;
    enum SushiShopBuy buy = SushiShop_CheckBuy(sMarketScreen->shop, kind);

    ClearRow(WIN_LIST, row);
    if (row == sMarketScreen->shownCursor)
        Print(WIN_LIST, 2, y, sTextColor_Accent, sText_Arrow);   // 行ごと消したので矢印も描き直す
    Print(WIN_LIST, 36, y, buy == SUSHI_SHOP_BUY_OWNED ? sTextColor_Dim : sTextColor_Normal, sKindNames[kind]);
    if (SushiShop_IsInitialRecipe(kind))
    {
        Print(WIN_LIST, 104, y, sTextColor_Dim, sText_Initial);
    }
    else
    {
        PrintNumber(WIN_LIST, 104, y, buy == SUSHI_SHOP_BUY_OWNED ? sTextColor_Dim : sTextColor_Normal, SushiShop_RecipePrice(kind), 4);
        Print(WIN_LIST, 136, y, buy == SUSHI_SHOP_BUY_OWNED ? sTextColor_Dim : sTextColor_Normal, sText_Yen);
    }
    if (buy == SUSHI_SHOP_BUY_OK)
        Print(WIN_LIST, 176, y, sTextColor_Accent, sText_CanBuy);
    else if (buy == SUSHI_SHOP_BUY_NO_FUNDS)
        Print(WIN_LIST, 176, y, sTextColor_Red, sText_Short);
    else
        Print(WIN_LIST, 176, y, sTextColor_Dim, sText_Usable);
}

static void DrawArrow(u32 row)
{
    if (sMarketScreen->shownCursor < SUSHI_MARKET_ROWS)
        FillWindowPixelRect(WIN_LIST, PIXEL_FILL(1), 2, sMarketScreen->shownCursor * ROW_H, 10, ROW_H);
    Print(WIN_LIST, 2, row * ROW_H + 1, sTextColor_Accent, sText_Arrow);
    sMarketScreen->shownCursor = row;
}

// 説明の1行。一覧では、上2行が説明、3行目がカーソルの材料のこと。確認では、問い、資金、「はい」「いいえ」
static void DrawMessageLine(u32 line)
{
    const struct SushiShop *shop = sMarketScreen->shop;
    u32 kind = gSushiMarketKinds[sMarketScreen->shownCursor < SUSHI_MARKET_ROWS ? sMarketScreen->shownCursor : 0];
    u32 price = SushiShop_RecipePrice(kind);
    u32 y = line * ROW_H + 1;
    u8 buf[64], *p;

    ClearRow(WIN_MSG, line);
    if (sMarketScreen->shownConfirm)
    {
        if (line == 0)
        {
            p = StringCopy(buf, sKindNames[kind]);
            p = StringCopy(p, sText_AskWo);
            p = AppendNumber(p, price, 4, STR_CONV_MODE_LEFT_ALIGN);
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
        Print(WIN_MSG, 8, y, sTextColor_Normal, sText_Explain1);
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
            p = AppendNumber(p, price, 4, STR_CONV_MODE_LEFT_ALIGN);
            StringCopy(p, sText_BuyMsg);
            Print(WIN_MSG, 8, y, sTextColor_Accent, buf);
            break;
        case SUSHI_SHOP_BUY_NO_FUNDS:
            p = StringCopy(buf, sText_ShortMsg1);
            p = AppendNumber(p, price - SushiShop_Funds(shop), 4, STR_CONV_MODE_LEFT_ALIGN);
            StringCopy(p, sText_ShortMsg2);
            Print(WIN_MSG, 8, y, sTextColor_Red, buf);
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
        Print(WIN_HINT, 8, 1, sTextColor_Normal, sMarketScreen->shownConfirm ? sText_HintYesNo : sText_Hint);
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

    for (row = 0; row < SUSHI_MARKET_ROWS; row++)
        sMarketScreen->icons[row] = SushiRender_CreateIcon(SUSHI_ICON_SUSHI, gSushiMarketKinds[row], ICON_X, ICON_Y(row));
}

bool32 SushiMarketScreen_Init(const struct SushiShop *shop)
{
    u32 i;

    sMarketScreen = AllocZeroedUnchecked(sizeof(*sMarketScreen));
    if (sMarketScreen == NULL)
        return FALSE;
    sMarketScreen->shop = shop;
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
    SushiRender_LoadIcons();

    SetGpuReg(REG_OFFSET_BLDCNT, 0);
    SetGpuReg(REG_OFFSET_BLDALPHA, 0);
    SetGpuReg(REG_OFFSET_BLDY, 0);
    SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_OBJ_1D_MAP | DISPCNT_OBJ_ON);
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
        sMarketScreen->pending |= 1 << (PART_MSG + 2);
    }
    if (menu->confirm != sMarketScreen->shownConfirm)
    {
        sMarketScreen->shownConfirm = menu->confirm;
        sMarketScreen->pending |= PARTS_MSG | (1 << PART_HINT);
    }
    if (menu->confirm && menu->confirmCursor != sMarketScreen->shownConfirmCursor)
        sMarketScreen->pending |= 1 << (PART_MSG + 2);
    sMarketScreen->shownConfirmCursor = menu->confirmCursor;
    if (SushiShop_Funds(shop) != sMarketScreen->shownFunds || SushiShop_RecipeMask(shop) != sMarketScreen->shownMask)
    {
        // 買ったあと: 資金、どの行の「かえる」「たりない」も変わりうる
        sMarketScreen->shownFunds = SushiShop_Funds(shop);
        sMarketScreen->shownMask = SushiShop_RecipeMask(shop);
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
