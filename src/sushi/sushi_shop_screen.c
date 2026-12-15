#include "global.h"
#include "bg.h"
#include "gpu_regs.h"
#include "malloc.h"
#include "menu.h"
#include "palette.h"
#include "string_util.h"
#include "text.h"
#include "window.h"
#include "sushi/sushi_menu_theme.h"
#include "sushi/sushi_shop_screen.h"

// モード選択と経営画面 240x160（Phase 6B）。
//  y   0- 15 見出し（経営画面は右に「Nにちめ」）
//  y  16- 63 経営画面: 資金・前回の売上・店の段階と設備 / モード選択: 選んでいるモードの説明
//  y  64-143 選択肢（経営画面は5つ）と看板のまぐろ
//  y 144-159 操作の案内と回転レーン
// Phase 6D: 「せつびを きょうか」を足して選択肢が5つになったので、情報を3行にした。営業した回数は見出しの「Nにちめ」で分かるので外し、
// 電源を切ると資金が消える注意は、モード選択の「けいえいモード」の説明に残した。3行目に店の段階、メニューの数、設備の段階を出す。

#define BG_MAIN   0
#define INFO_ROWS 3

enum { WIN_TITLE, WIN_INFO, WIN_LIST, WIN_HINT, WIN_MASCOT, WIN_BELT, WIN_COUNT };

static const u8 sTextColor_Normal[] = { 1, 2, 3 };
static const u8 sTextColor_Accent[] = { 1, 4, 3 };
static const u8 sTextColor_Dim[]    = { 1, 6, 1 };

static const struct BgTemplate sBgTemplates[] =
{
    SUSHI_BELT_BG_TEMPLATE,
    { .bg = BG_MAIN, .charBaseIndex = 2, .mapBaseIndex = 31, .screenSize = 0, .paletteMode = 0, .priority = 0, .baseTile = 0 },
};

static const struct WindowTemplate sWindowTemplates[] =
{
    [WIN_TITLE] = { .bg = BG_MAIN, .tilemapLeft = 0, .tilemapTop = 0,  .width = 30, .height = 2, .paletteNum = SUSHI_PAL_TITLE, .baseBlock = 1 },
    [WIN_INFO]  = { .bg = BG_MAIN, .tilemapLeft = 1, .tilemapTop = 2,  .width = 28, .height = 2 * INFO_ROWS, .paletteNum = SUSHI_PAL_PANEL, .baseBlock = 61 },
    [WIN_LIST]  = { .bg = BG_MAIN, .tilemapLeft = 1, .tilemapTop = 2 + 2 * INFO_ROWS, .width = 15, .height = 2 * SUSHI_LIST_MAX_ITEMS, .paletteNum = SUSHI_PAL_LIST, .baseBlock = 61 + 28 * 2 * INFO_ROWS },
    [WIN_HINT]  = { .bg = BG_MAIN, .tilemapLeft = 0, .tilemapTop = 18, .width = 15, .height = 2, .paletteNum = SUSHI_PAL_HINT, .baseBlock = 61 + 28 * 2 * INFO_ROWS + 15 * 2 * SUSHI_LIST_MAX_ITEMS },
    [WIN_MASCOT] = { .bg = BG_MAIN, .tilemapLeft = 16, .tilemapTop = 8, .width = 13, .height = 10, .paletteNum = SUSHI_PAL_MASCOT, .baseBlock = 61 + 28 * 2 * INFO_ROWS + 15 * 2 * SUSHI_LIST_MAX_ITEMS + 30 },
    [WIN_BELT] = SUSHI_BELT_WINDOW,
    DUMMY_WIN_TEMPLATE,
};

static const u8 sText_Hint[]      = _("{A_BUTTON}けってい  {B_BUTTON}もどる");
static const u8 sText_ModeTitle[] = _("モードを えらんでね");
static const u8 sText_ShopTitle[] = _("おすしやさんの けいえい");
static const u8 sText_Day[]       = _("にちめ");
static const u8 sText_Yen[]       = _("えん");
static const u8 sText_Stage[]     = _("おみせ");
static const u8 sText_Menu[]      = _("メニュー");
static const u8 sText_Counter[]   = _("ちょうり");
static const u8 sText_Seating[]   = _("せき");
static const u8 sText_NoRecord[]  = _("まだ ありません");

static const u8 *const sModeItems[SUSHI_MODE_ITEM_COUNT] =
{
    [SUSHI_MODE_ITEM_SHOP]  = COMPOUND_STRING("けいえいモード"),
    [SUSHI_MODE_ITEM_SCORE] = COMPOUND_STRING("スコアアタック"),
    [SUSHI_MODE_ITEM_LEAVE] = COMPOUND_STRING("もどる"),
};

static const u8 *const sShopItems[SUSHI_SHOP_ITEM_COUNT] =
{
    [SUSHI_SHOP_ITEM_OPEN]  = COMPOUND_STRING("えいぎょうする"),
    [SUSHI_SHOP_ITEM_MARKET] = COMPOUND_STRING("ざいりょうを かう"),
    [SUSHI_SHOP_ITEM_EQUIP] = COMPOUND_STRING("せつびを きょうか"),
    [SUSHI_SHOP_ITEM_VIEW]  = COMPOUND_STRING("まえの せいせき"),
    [SUSHI_SHOP_ITEM_LEAVE] = COMPOUND_STRING("おみせを でる"),
};

#define DESC_LINES 3
static const u8 *const sModeDescriptions[SUSHI_MODE_ITEM_COUNT][DESC_LINES] =
{
    [SUSHI_MODE_ITEM_SHOP] =
    {
        COMPOUND_STRING("うりあげを おみせの しきんに して"),
        COMPOUND_STRING("まいにち えいぎょうを つづける"),
        COMPOUND_STRING("きろくは レポートを かくと のこります"),
    },
    [SUSHI_MODE_ITEM_SCORE] =
    {
        COMPOUND_STRING("なんいどを えらんで 1にちの"),
        COMPOUND_STRING("うりあげの ハイスコアを めざす"),
        COMPOUND_STRING(""),
    },
    [SUSHI_MODE_ITEM_LEAVE] =
    {
        COMPOUND_STRING("おみせを でる"),
        COMPOUND_STRING(""),
        COMPOUND_STRING(""),
    },
};

static const u8 *const sShopLabels[] =
{
    COMPOUND_STRING("おみせの しきん"),
    COMPOUND_STRING("まえの うりあげ"),
};

enum
{
    DRAW_TITLE,
    DRAW_INFO,
    DRAW_ITEMS = DRAW_INFO + INFO_ROWS,
    DRAW_SELECTION = DRAW_ITEMS + SUSHI_LIST_MAX_ITEMS,
    DRAW_DESCRIPTION,                                 // モード選択の説明（1行ずつ）
    DRAW_COPY = DRAW_DESCRIPTION + DESC_LINES,
    DRAW_DONE,
};

struct SushiShopScreen
{
    const struct SushiShop *shop;
    u8 kind;
    u8 drawStep;
    u8 shown;          // 矢印（とモードの説明）を描いた項目。SUSHI_LIST_MAX_ITEMS ならまだ描いていない
    u8 descLine;       // モードの説明を描き直している行。DESC_LINES なら描き直しは無い
    bool8 windowsInitialized;
};

static EWRAM_DATA struct SushiShopScreen *sShopScreen = NULL;

static void Print(u32 windowId, u32 x, u32 y, const u8 *color, const u8 *text)
{
    AddTextPrinterParameterized3(windowId, FONT_NORMAL, x, y, color, TEXT_SKIP_DRAW, text);
}

// 「名前Lv.N」を描く（N は 1 から）
static void PrintLevel(u32 x, u32 y, const u8 *label, u32 level)
{
    u8 buf[32];
    u8 *p = StringCopy(buf, label);

    p = StringCopy(p, COMPOUND_STRING("{ENG}Lv."));
    ConvertIntToDecimalStringN(p, level, STR_CONV_MODE_LEFT_ALIGN, 1);
    Print(WIN_INFO, x, y, sTextColor_Normal, buf);
}

static void DrawInfoRow(u32 row)
{
    const struct SushiShop *shop = sShopScreen->shop;
    u32 y = row * 16 + 1;

    if (sShopScreen->kind != SUSHI_SHOP_SCREEN_SHOP)
        return;
    if (row < ARRAY_COUNT(sShopLabels))
        Print(WIN_INFO, 8, y, sTextColor_Dim, sShopLabels[row]);
    switch (row)
    {
    case 0:
        SushiMenu_PrintNumber(WIN_INFO, 176, y, sTextColor_Accent, SushiShop_Funds(shop), 6);
        Print(WIN_INFO, 180, y, sTextColor_Accent, sText_Yen);
        break;
    case 2:
    {
        // 店の段階、メニューの数、調理台と客席の段階（Phase 6D）
        u8 buf[24];
        u8 *p = StringCopy(buf, sText_Menu);

        PrintLevel(8, y, sText_Stage, SushiShop_Stage(shop));
        p = StringCopy(p, COMPOUND_STRING("{ENG}"));
        ConvertIntToDecimalStringN(p, SushiShop_RecipeCount(shop), STR_CONV_MODE_LEFT_ALIGN, 1);
        Print(WIN_INFO, 64, y, sTextColor_Normal, buf);
        PrintLevel(120, y, sText_Counter, SushiShop_EquipmentLevel(shop, SUSHI_EQUIP_COUNTER) + 1);
        PrintLevel(176, y, sText_Seating, SushiShop_EquipmentLevel(shop, SUSHI_EQUIP_SEATING) + 1);
        break;
    }
    case 1:
        if (!shop->lastDay.valid)
        {
            Print(WIN_INFO, 140, y, sTextColor_Dim, sText_NoRecord);
            break;
        }
        SushiMenu_PrintNumber(WIN_INFO, 176, y, sTextColor_Normal, shop->lastDay.totalSales, 6);
        Print(WIN_INFO, 180, y, sTextColor_Normal, sText_Yen);
        break;
    }
}

static void DrawItem(const struct SushiListMenu *menu, u32 item)
{
    const u8 *const *items = sShopScreen->kind == SUSHI_SHOP_SCREEN_SHOP ? sShopItems : sModeItems;

    if (item >= menu->count)
        return;
    Print(WIN_LIST, 16, item * 16 + 1, SushiListMenu_IsEnabled(menu, item) ? sTextColor_Normal : sTextColor_Dim, items[item]);
    SushiMenu_DrawListRow(WIN_LIST, item);
}

// モードの説明を1行描く。1行目の前に窓を消す。転送は呼んだ側が行う
// セーブの店のデータが読めず、経営モードを選べないとき（Phase 6F）の3行目
static const u8 sText_ShopLocked[] = _("きろくが よめないため つかえません");

static void DrawDescriptionLine(const struct SushiListMenu *menu, u32 item, u32 line)
{
    const u8 *text = sModeDescriptions[item][line];

    if (line == 0)
        FillWindowPixelBuffer(WIN_INFO, PIXEL_FILL(1));
    if (item == SUSHI_MODE_ITEM_SHOP && line == DESC_LINES - 1 && !SushiListMenu_IsEnabled(menu, item))
        text = sText_ShopLocked;
    Print(WIN_INFO, 8, line * 16 + 1, line == DESC_LINES - 1 ? sTextColor_Dim : sTextColor_Normal, text);
}

bool32 SushiShopScreen_Init(u32 kind, const struct SushiShop *shop)
{
    u32 i;

    sShopScreen = AllocZeroedUnchecked(sizeof(*sShopScreen));
    if (sShopScreen == NULL)
        return FALSE;
    sShopScreen->shop = shop;
    sShopScreen->kind = kind;
    sShopScreen->shown = SUSHI_LIST_MAX_ITEMS; // まだ描いていない
    sShopScreen->descLine = DESC_LINES;

    ResetBgsAndClearDma3BusyFlags(0);
    InitBgsFromTemplates(0, sBgTemplates, ARRAY_COUNT(sBgTemplates));
    sShopScreen->windowsInitialized = TRUE; // 途中で失敗しても、作れた分は FreeAllWindowBuffers が解放する
    if (!InitWindowsUnchecked(sWindowTemplates))
        return FALSE;
    DeactivateAllTextPrinters();
    for (i = 0; i < WIN_COUNT; i++)
        FillWindowPixelBuffer(i, PIXEL_FILL(1));
    SushiMenu_LoadColors();

    SetGpuReg(REG_OFFSET_BLDCNT, 0);
    SetGpuReg(REG_OFFSET_BLDALPHA, 0);
    SetGpuReg(REG_OFFSET_BLDY, 0);
    SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_OBJ_1D_MAP);
    ShowBg(BG_MAIN);
    SushiMenu_DrawBelt(WIN_BELT);
    return TRUE;
}

bool32 SushiShopScreen_DrawStep(const struct SushiListMenu *menu)
{
    u32 step = sShopScreen->drawStep;

    if (step == DRAW_TITLE)
    {
        SushiMenu_DrawTitle(WIN_TITLE);
        SushiMenu_DrawHint(WIN_HINT);
        if (sShopScreen->kind == SUSHI_SHOP_SCREEN_SHOP)
        {
            Print(WIN_TITLE, 16, 1, sTextColor_Normal, sText_ShopTitle);
            SushiMenu_PrintNumber(WIN_TITLE, 184, 1, sTextColor_Accent, SushiShop_CurrentDay(sShopScreen->shop), 4);
            Print(WIN_TITLE, 188, 1, sTextColor_Accent, sText_Day);
        }
        else
        {
            Print(WIN_TITLE, 16, 1, sTextColor_Normal, sText_ModeTitle);
        }
        Print(WIN_HINT, 8, 1, sTextColor_Normal, sText_Hint);
    }
    else if (step < DRAW_ITEMS)
    {
        DrawInfoRow(step - DRAW_INFO);
    }
    else if (step < DRAW_SELECTION)
    {
        DrawItem(menu, step - DRAW_ITEMS);
    }
    else if (step == DRAW_SELECTION)
    {
        sShopScreen->shown = menu->cursor;
        SushiMenu_DrawMascot(WIN_MASCOT);
    }
    else if (step < DRAW_COPY)
    {
        if (sShopScreen->kind == SUSHI_SHOP_SCREEN_MODE)
            DrawDescriptionLine(menu, sShopScreen->shown, step - DRAW_DESCRIPTION);
    }
    else if (step == DRAW_COPY)
    {
        SushiMenu_Present(WIN_COUNT, WIN_LIST, menu->cursor);
    }
    else
    {
        return TRUE;
    }
    sShopScreen->drawStep++;
    return FALSE;
}

// 矢印はすぐ動かす。モードの説明は1フレームに1行ずつ描き直し、描き終えてから転送する
// （3行を1フレームで描くと、1フレームに収まらないことがあったため）。描いている間は前の説明が見えている
void SushiShopScreen_Update(const struct SushiListMenu *menu)
{
    SushiMenu_ScrollBelt();
    if (menu->cursor != sShopScreen->shown)
    {
        sShopScreen->shown = menu->cursor;
        SushiMenu_SelectRow(WIN_LIST, menu->cursor);
        if (sShopScreen->kind == SUSHI_SHOP_SCREEN_MODE)
            sShopScreen->descLine = 0;   // 途中でも、最初から描き直す
        return;
    }
    if (sShopScreen->descLine < DESC_LINES)
    {
        DrawDescriptionLine(menu, sShopScreen->shown, sShopScreen->descLine++);
        if (sShopScreen->descLine == DESC_LINES)
            CopyWindowToVram(WIN_INFO, COPYWIN_GFX);
    }
}

void SushiShopScreen_Free(void)
{
    if (sShopScreen == NULL)
        return;
    if (sShopScreen->windowsInitialized)
        FreeAllWindowBuffers();
    FREE_AND_SET_NULL(sShopScreen);
}
