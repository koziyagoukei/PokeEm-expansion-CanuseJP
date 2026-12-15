#include "global.h"
#include "bg.h"
#include "menu.h"
#include "palette.h"
#include "string_util.h"
#include "text.h"
#include "window.h"
#include "constants/rgb.h"
#include "sushi/sushi_menu_theme.h"

static const u32 sBelt[] = INCBIN_U32("graphics/sushi/menu_belt.4bpp");
static const u16 sBeltPal[] = INCBIN_U16("graphics/sushi/menu_belt.gbapal");
static const u32 sMascot[] = INCBIN_U32("graphics/sushi/menu_mascot.4bpp");
static const u16 sMascotPal[] = INCBIN_U16("graphics/sushi/menu_mascot.gbapal");

STATIC_ASSERT(sizeof(sBelt) == 32 * 2 * TILE_SIZE_4BPP, SushiMenuBeltSize);
STATIC_ASSERT(sizeof(sMascot) == 13 * 10 * TILE_SIZE_4BPP, SushiMenuMascotSize);

// 1 下地、2 通常、3 影、4 強調、5 不足、6 補足、7 矢印、8 罫線、9 飾り。
// 文字の影と補足の文字は同じ色にせず、薄い紙の上でも補足を読めるようにする。
#define INDIGO RGB(2, 4, 8)
#define PAPER  RGB(31, 30, 26)
static const u16 sPanelPal[16] =
{
    INDIGO, INDIGO, RGB(31, 31, 29), RGB(5, 9, 13), RGB(31, 27, 10), RGB(31, 15, 14), RGB(17, 26, 28),
};
static const u16 sTitlePal[16] =
{
    INDIGO, RGB(25, 5, 8), RGB_WHITE, RGB(18, 4, 8), RGB(31, 29, 13), RGB_WHITE, RGB(31, 30, 26),
    RGB(31, 26, 11), RGB(31, 15, 13), RGB(30, 9, 11),
};
static const u16 sListPal[16] =
{
    INDIGO, PAPER, INDIGO, RGB(28, 26, 22), RGB(0, 12, 12), RGB(25, 4, 8), RGB(11, 13, 15),
    PAPER, RGB(28, 25, 20),
};
static const u16 sSelectedPal[16] =
{
    INDIGO, RGB(31, 26, 9), INDIGO, RGB(30, 21, 8), RGB(0, 10, 11), RGB(22, 2, 6), RGB(8, 10, 14),
    RGB(25, 4, 7), RGB(31, 17, 6),
};
static const u16 sHintPal[16] =
{
    INDIGO, RGB(0, 11, 13), RGB_WHITE, RGB(0, 7, 10), RGB(31, 27, 12), RGB_WHITE, RGB(20, 29, 29),
    RGB(4, 22, 22), RGB(12, 29, 26),
};

void SushiMenu_LoadColors(void)
{
    LoadPalette(sPanelPal, BG_PLTT_ID(0), PLTT_SIZE_4BPP);
    LoadPalette(sPanelPal, BG_PLTT_ID(SUSHI_PAL_PANEL), PLTT_SIZE_4BPP);
    LoadPalette(sTitlePal, BG_PLTT_ID(SUSHI_PAL_TITLE), PLTT_SIZE_4BPP);
    LoadPalette(sListPal, BG_PLTT_ID(SUSHI_PAL_LIST), PLTT_SIZE_4BPP);
    LoadPalette(sSelectedPal, BG_PLTT_ID(SUSHI_PAL_SELECTED), PLTT_SIZE_4BPP);
    LoadPalette(sHintPal, BG_PLTT_ID(SUSHI_PAL_HINT), PLTT_SIZE_4BPP);
}

// 4bpp のタイル1段（8px）がちょうど1ワード。のれんの両端に市松模様を入れる。
void SushiMenu_DrawTitle(u32 windowId)
{
    struct Window *win = &gWindows[windowId];
    u32 *tiles = (u32 *)win->tileData;
    u32 width = win->window.width;
    u32 y;

    FillWindowPixelBuffer(windowId, PIXEL_FILL(1));
    for (y = 0; y < 16; y++)
    {
        u32 *line = tiles + (y / 8) * width * 8 + y % 8;
        u32 check = (y & 4) ? 0x99992222 : 0x22229999;
        line[0] = line[(width - 1) * 8] = check;
        line[8] = 0x11111177;
        line[(width - 2) * 8] = 0x77111111;
    }
}

void SushiMenu_DrawHint(u32 windowId)
{
    struct Window *win = &gWindows[windowId];
    u32 *tiles = (u32 *)win->tileData;
    u32 width = win->window.width;
    u32 y;

    FillWindowPixelBuffer(windowId, PIXEL_FILL(1));
    for (y = 0; y < 16; y++)
        tiles[((y / 8 + 1) * width - 1) * 8 + y % 8] = 0x88711771;
}

void SushiMenu_DrawMascot(u32 windowId)
{
    LoadPalette(sMascotPal, BG_PLTT_ID(SUSHI_PAL_MASCOT), PLTT_SIZE_4BPP);
    CpuFastCopy(sMascot, gWindows[windowId].tileData, sizeof(sMascot));
}

// 256px 全幅の BG1 は最下段だけ。左半分は不透明な BG0 の操作案内で隠す。
// 皿は OBJ を使わず、以降はスクロールレジスタだけで流す。
void SushiMenu_DrawBelt(u32 windowId)
{
    LoadPalette(sBeltPal, BG_PLTT_ID(SUSHI_PAL_BELT), PLTT_SIZE_4BPP);
    CpuFastCopy(sBelt, gWindows[windowId].tileData, sizeof(sBelt));
    ShowBg(SUSHI_BELT_BG);
}

void SushiMenu_ScrollBelt(void)
{
    if (ChangeBgX(SUSHI_BELT_BG, 0x80, BG_COORD_ADD) >= (256 << 8))
        ChangeBgX(SUSHI_BELT_BG, 0, BG_COORD_SET);
}

// 桁埋めの空白と数字は字幅が異なる。単位の直前で金額の右端を揃える。
void SushiMenu_PrintNumber(u32 windowId, u32 right, u32 y, const u8 *color, u32 value, u32 digits)
{
    u8 buf[16];
    u8 *p = StringCopy(buf, COMPOUND_STRING("{ENG}"));

    ConvertIntToDecimalStringN(p, value, STR_CONV_MODE_LEFT_ALIGN, digits);
    AddTextPrinterParameterized3(windowId, FONT_NORMAL, right - GetStringWidth(FONT_NORMAL, buf, 0), y, color, TEXT_SKIP_DRAW, buf);
}

// 文字を描いた後に、左端の矢印と字形の下（15px 目）の罫線を足す。
void SushiMenu_DrawListRow(u32 windowId, u32 row)
{
    struct Window *win = &gWindows[windowId];
    u32 width = win->window.width;
    u32 *top = (u32 *)win->tileData + row * 16 * width;
    u32 *bottom = top + width * 8;
    u32 x;

    // 色7は非選択時には紙と同色。カーソルを消して文字を描き直す必要がない。
    top[4] = 0x11117111;
    top[5] = 0x11177111;
    top[6] = 0x11777111;
    top[7] = 0x17777111;
    bottom[0] = 0x77777111;
    bottom[1] = 0x17777111;
    bottom[2] = 0x11777111;
    bottom[3] = 0x11177111;
    bottom[4] = 0x11117111;
    for (x = 0; x < width; x++)
        bottom[x * 8 + 7] = 0x88888888;
}

// パレットだけを変え、品書き全体のタイル画像は再転送しない。
void SushiMenu_SelectRow(u32 windowId, u32 row)
{
    PutWindowTilemap(windowId);
    PutWindowRectTilemapOverridePalette(windowId, 0, row * 2, gWindows[windowId].window.width, 2, SUSHI_PAL_SELECTED);
    CopyWindowToVram(windowId, COPYWIN_MAP);
}

void SushiMenu_Present(u32 windowCount, u32 listId, u32 row)
{
    u32 i;

    for (i = 0; i < windowCount; i++)
    {
        if (i != listId)
            PutWindowTilemap(i);
        CopyWindowToVram(i, COPYWIN_GFX);
    }
    SushiMenu_SelectRow(listId, row);
    CopyBgTilemapBufferToVram(SUSHI_BELT_BG);
}
