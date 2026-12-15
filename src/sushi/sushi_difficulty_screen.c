#include "global.h"
#include "bg.h"
#include "gpu_regs.h"
#include "malloc.h"
#include "menu.h"
#include "palette.h"
#include "string_util.h"
#include "text.h"
#include "window.h"
#include "constants/rgb.h"
#include "sushi/sushi_difficulty_screen.h"

// 難易度の画面 240x160（Phase 5A、5A-2 で2行にした）。色と文字は成績画面と同じ。
//  y   0- 15 見出し（右に操作案内の入口、Phase 5C）
//  y  24- 55 難易度2行（名前とハイスコア）
//  y  72-119 選んでいる難易度の説明3行
//  y 136-151 操作の案内

#define BG_MAIN   0
#define TEXT_PAL  15

enum { WIN_TITLE, WIN_LIST, WIN_DESC, WIN_HINT, WIN_COUNT };

// 0 背景, 1 紺, 2 白, 3 灰, 4 黄
static const u16 sText_Pal[16] =
{
    RGB(3, 4, 8), RGB(3, 4, 8), RGB(31, 31, 31), RGB(14, 14, 16), RGB(31, 27, 4),
};
static const u8 sTextColor_Normal[] = { 1, 2, 3 };
static const u8 sTextColor_Accent[] = { 1, 4, 3 };
static const u8 sTextColor_Dim[]    = { 1, 3, 1 };

static const struct BgTemplate sBgTemplates[] =
{
    { .bg = BG_MAIN, .charBaseIndex = 2, .mapBaseIndex = 31, .screenSize = 0, .paletteMode = 0, .priority = 0, .baseTile = 0 },
};

static const struct WindowTemplate sWindowTemplates[] =
{
    [WIN_TITLE] = { .bg = BG_MAIN, .tilemapLeft = 0, .tilemapTop = 0,  .width = 30, .height = 2, .paletteNum = TEXT_PAL, .baseBlock = 1 },
    [WIN_LIST]  = { .bg = BG_MAIN, .tilemapLeft = 1, .tilemapTop = 3,  .width = 28, .height = 2 * SUSHI_DIFFICULTY_COUNT, .paletteNum = TEXT_PAL, .baseBlock = 61 },
    [WIN_DESC]  = { .bg = BG_MAIN, .tilemapLeft = 1, .tilemapTop = 9,  .width = 28, .height = 6, .paletteNum = TEXT_PAL, .baseBlock = 61 + 28 * 2 * SUSHI_DIFFICULTY_COUNT },
    [WIN_HINT]  = { .bg = BG_MAIN, .tilemapLeft = 0, .tilemapTop = 17, .width = 30, .height = 2, .paletteNum = TEXT_PAL, .baseBlock = 61 + 28 * 2 * SUSHI_DIFFICULTY_COUNT + 28 * 6 },
    DUMMY_WIN_TEMPLATE,
};

const u8 *const gSushiDifficultyNames[SUSHI_DIFFICULTY_COUNT] =
{
    [SUSHI_DIFFICULTY_EASY]   = COMPOUND_STRING("やさしい"),
    [SUSHI_DIFFICULTY_NORMAL] = COMPOUND_STRING("ふつう"),
};

#define DESC_LINES 3
static const u8 *const sDescriptions[SUSHI_DIFFICULTY_COUNT][DESC_LINES] =
{
    [SUSHI_DIFFICULTY_EASY] =
    {
        COMPOUND_STRING("おきゃくさんが ゆっくり くる"),
        COMPOUND_STRING("ちゅうもんは 1かんか 2かん"),
        COMPOUND_STRING("まちじかんが ながい"),
    },
    [SUSHI_DIFFICULTY_NORMAL] =
    {
        COMPOUND_STRING("いつもの おみせ"),
        COMPOUND_STRING("ちゅうもんは 1かんから 3かん"),
        COMPOUND_STRING("まちじかんは ふつう"),
    },
};

static const u8 sText_Title[] = _("なんいどを えらんでね");
static const u8 sText_Help[]  = _("{SELECT_BUTTON}あそびかた");   // Phase 5C: 操作案内を見る
static const u8 sText_Best[]  = _("ハイスコア");
static const u8 sText_Yen[]   = _("えん");
static const u8 sText_Arrow[] = _("▶");
static const u8 sText_Hint[]  = _("{A_BUTTON}けってい  {B_BUTTON}もどる");   // Phase 6B: B はモード選択か経営画面へ戻る

enum
{
    DRAW_TITLE,
    DRAW_ROWS,
    DRAW_DESC = DRAW_ROWS + SUSHI_DIFFICULTY_COUNT,
    DRAW_COPY,
    DRAW_DONE,
};

struct SushiDifficultyScreen
{
    const struct SushiRecord *record;
    u8 drawStep;
    u8 shown;          // 説明と矢印を描いた難易度
    bool8 windowsInitialized;
};

static EWRAM_DATA struct SushiDifficultyScreen *sDifficultyScreen = NULL;

static void Print(u32 windowId, u32 x, u32 y, const u8 *color, const u8 *text)
{
    AddTextPrinterParameterized3(windowId, FONT_NORMAL, x, y, color, TEXT_SKIP_DRAW, text);
}

static void DrawRow(u32 difficulty)
{
    u32 y = difficulty * 16 + 1;
    u8 buf[16];
    u8 *p = StringCopy(buf, COMPOUND_STRING("{ENG}"));

    Print(WIN_LIST, 16, y, sTextColor_Normal, gSushiDifficultyNames[difficulty]);
    Print(WIN_LIST, 100, y, sTextColor_Dim, sText_Best);
    ConvertIntToDecimalStringN(p, SushiRecord_Best(sDifficultyScreen->record, difficulty), STR_CONV_MODE_RIGHT_ALIGN, 5);
    Print(WIN_LIST, 156, y, sTextColor_Normal, buf);
    Print(WIN_LIST, 188, y, sTextColor_Normal, sText_Yen);
}

// 矢印と説明を、選んでいる難易度に合わせる。転送は呼んだ側が行う。
static void DrawSelection(u32 difficulty)
{
    u32 i;

    if (sDifficultyScreen->shown < SUSHI_DIFFICULTY_COUNT)
        FillWindowPixelRect(WIN_LIST, PIXEL_FILL(1), 4, sDifficultyScreen->shown * 16, 10, 16);
    Print(WIN_LIST, 4, difficulty * 16 + 1, sTextColor_Accent, sText_Arrow);
    FillWindowPixelBuffer(WIN_DESC, PIXEL_FILL(1));
    for (i = 0; i < DESC_LINES; i++)
        Print(WIN_DESC, 8, i * 16 + 1, sTextColor_Normal, sDescriptions[difficulty][i]);
    sDifficultyScreen->shown = difficulty;
}

bool32 SushiDifficultyScreen_Init(const struct SushiRecord *record)
{
    u32 i;

    sDifficultyScreen = AllocZeroedUnchecked(sizeof(*sDifficultyScreen));
    if (sDifficultyScreen == NULL)
        return FALSE;
    sDifficultyScreen->record = record;
    sDifficultyScreen->shown = SUSHI_DIFFICULTY_COUNT; // まだ描いていない

    ResetBgsAndClearDma3BusyFlags(0);
    InitBgsFromTemplates(0, sBgTemplates, ARRAY_COUNT(sBgTemplates));
    sDifficultyScreen->windowsInitialized = TRUE; // 途中で失敗しても、作れた分は FreeAllWindowBuffers が解放する
    if (!InitWindowsUnchecked(sWindowTemplates))
        return FALSE;
    DeactivateAllTextPrinters();
    for (i = 0; i < WIN_COUNT; i++)
        FillWindowPixelBuffer(i, PIXEL_FILL(1));
    LoadPalette(sText_Pal, BG_PLTT_ID(TEXT_PAL), PLTT_SIZE_4BPP);
    LoadPalette(sText_Pal, BG_PLTT_ID(0), PLTT_SIZE_4BPP); // 背景色

    SetGpuReg(REG_OFFSET_BLDCNT, 0);
    SetGpuReg(REG_OFFSET_BLDALPHA, 0);
    SetGpuReg(REG_OFFSET_BLDY, 0);
    SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_OBJ_1D_MAP);
    ShowBg(BG_MAIN);
    return TRUE;
}

bool32 SushiDifficultyScreen_DrawStep(const struct SushiDifficultyMenu *menu)
{
    u32 i, step = sDifficultyScreen->drawStep;

    if (step == DRAW_TITLE)
    {
        Print(WIN_TITLE, 4, 1, sTextColor_Normal, sText_Title);
        Print(WIN_TITLE, 160, 1, sTextColor_Normal, sText_Help);
        Print(WIN_HINT, 8, 1, sTextColor_Normal, sText_Hint);
    }
    else if (step < DRAW_DESC)
    {
        DrawRow(step - DRAW_ROWS);
    }
    else if (step == DRAW_DESC)
    {
        DrawSelection(menu->cursor);
    }
    else if (step == DRAW_COPY)
    {
        for (i = 0; i < WIN_COUNT; i++)
        {
            PutWindowTilemap(i);
            CopyWindowToVram(i, COPYWIN_FULL);
        }
    }
    else
    {
        return TRUE;
    }
    sDifficultyScreen->drawStep++;
    return FALSE;
}

void SushiDifficultyScreen_Update(const struct SushiDifficultyMenu *menu)
{
    if (menu->cursor == sDifficultyScreen->shown)
        return;
    DrawSelection(menu->cursor);
    CopyWindowToVram(WIN_LIST, COPYWIN_GFX);
    CopyWindowToVram(WIN_DESC, COPYWIN_GFX);
}

void SushiDifficultyScreen_Free(void)
{
    if (sDifficultyScreen == NULL)
        return;
    if (sDifficultyScreen->windowsInitialized)
        FreeAllWindowBuffers();
    FREE_AND_SET_NULL(sDifficultyScreen);
}
