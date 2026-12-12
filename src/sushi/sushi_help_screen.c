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
#include "sushi/sushi_help_screen.h"
#include "sushi/sushi_render.h"

// 操作案内の画面 240x160（Phase 5C）。色と文字は難易度の画面と同じ。
//  y   0- 15 見出し（ページの題とページ番号）
//  y  16- 55 絵（営業画面の絵を並べる）
//  y  56-135 説明（5行まで）
//  y 136-151 操作の案内
// ページの中身はすべて下の表 sHelpPages にある。食材や操作が増えたら、この表だけを直せばよい。

#define BG_MAIN   0
#define TEXT_PAL  15

#define HELP_LINES  5   // 1ページの説明の行数
#define HELP_ICONS  4   // 1ページの絵の数
#define HELP_MARKS  3   // 絵の間に置く記号や短い文字の数
#define ICON_Y      36  // 絵の中心の高さ

enum { WIN_TITLE, WIN_PICTURE, WIN_TEXT, WIN_HINT, WIN_COUNT };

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
    [WIN_TITLE]   = { .bg = BG_MAIN, .tilemapLeft = 0, .tilemapTop = 0,  .width = 30, .height = 2,  .paletteNum = TEXT_PAL, .baseBlock = 1 },
    [WIN_PICTURE] = { .bg = BG_MAIN, .tilemapLeft = 0, .tilemapTop = 2,  .width = 30, .height = 5,  .paletteNum = TEXT_PAL, .baseBlock = 61 },
    [WIN_TEXT]    = { .bg = BG_MAIN, .tilemapLeft = 1, .tilemapTop = 7,  .width = 28, .height = 10, .paletteNum = TEXT_PAL, .baseBlock = 211 },
    [WIN_HINT]    = { .bg = BG_MAIN, .tilemapLeft = 0, .tilemapTop = 17, .width = 30, .height = 2,  .paletteNum = TEXT_PAL, .baseBlock = 491 },
    DUMMY_WIN_TEMPLATE,
};

struct SushiHelpIcon
{
    u8 icon;     // enum SushiIcon。0xFF なら無し
    u8 frame;
    u8 x;        // 中心
    s8 dy;       // ICON_Y からのずれ
};

struct SushiHelpMark
{
    u8 x;        // 左端（WIN_PICTURE の中の位置）
    const u8 *text;
};

struct SushiHelpPage
{
    const u8 *title;
    struct SushiHelpIcon icons[HELP_ICONS];
    struct SushiHelpMark marks[HELP_MARKS];
    const u8 *lines[HELP_LINES];
};

#define NO_ICON { 0xFF, 0, 0, 0 }

static const struct SushiHelpPage sHelpPages[] =
{
    {
        .title = COMPOUND_STRING("すしを つくる"),
        .icons =
        {
            { SUSHI_ICON_INGREDIENT, SUSHI_ING_SHARI,  48, 0 },
            { SUSHI_ICON_INGREDIENT, SUSHI_ING_MAGURO, 112, 0 },
            { SUSHI_ICON_SUSHI,      SUSHI_KIND_MAGURO, 184, 0 },
            NO_ICON,
        },
        .marks =
        {
            { 76,  COMPOUND_STRING("{PLUS}") },
            { 140, COMPOUND_STRING("{RIGHT_ARROW}") },
        },
        .lines =
        {
            COMPOUND_STRING("シャリを えらんで {A_BUTTON}"),
            COMPOUND_STRING("つぎに ネタを えらんで {A_BUTTON}"),
            COMPOUND_STRING("できた すしは ていきょうざらへ"),
            COMPOUND_STRING("2かんまで いっしょに にぎれる"),
        },
    },
    {
        .title = COMPOUND_STRING("すしを だす"),
        .icons =
        {
            { SUSHI_ICON_SUSHI,  SUSHI_KIND_MAGURO, 48, 0 },
            { SUSHI_ICON_BUBBLE, 0, 160, 0 },
            { SUSHI_ICON_SUSHI,  SUSHI_KIND_MAGURO, 160, -3 },
            NO_ICON,
        },
        .marks =
        {
            { 76, COMPOUND_STRING("{A_BUTTON} {RIGHT_ARROW}") },
        },
        .lines =
        {
            COMPOUND_STRING("{UP_ARROW}で ていきょうざらへ"),
            COMPOUND_STRING("すしを えらんで {A_BUTTON}で きゃくせきへ"),
            COMPOUND_STRING("ちゅうもんした きゃくを じどうで えらぶ"),
            COMPOUND_STRING("{A_BUTTON}で だす  ぜんぶ そろうと うりあげ"),
            COMPOUND_STRING("ちがう すしは ちゅうもんミス"),
        },
    },
    {
        .title = COMPOUND_STRING("おみせの ルール"),
        .icons =
        {
            { SUSHI_ICON_GAUGE, 5, 40, 0 },
            { SUSHI_ICON_GAUGE, 11, 168, 0 },
            NO_ICON,
            NO_ICON,
        },
        .marks =
        {
            { 64,  COMPOUND_STRING("まちじかん") },
            { 192, COMPOUND_STRING("ボーナス") },
        },
        .lines =
        {
            COMPOUND_STRING("えいぎょうは やく 90びょう"),
            COMPOUND_STRING("おきゃくさんには まちじかんが ある"),
            COMPOUND_STRING("ただしく だしつづけると コンボ"),
            COMPOUND_STRING("はやく おかいけいすると ボーナス"),
            COMPOUND_STRING("{START_BUTTON}で きゅうけい  こえの せっていも"),
        },
    },
};

// ページを足したり減らしたりしたら、sushi_result.h の SUSHI_HELP_PAGE_COUNT も合わせる
STATIC_ASSERT(ARRAY_COUNT(sHelpPages) == SUSHI_HELP_PAGE_COUNT, SushiHelpPageCount);

static const u8 sText_Title[]    = _("あそびかた");
static const u8 sText_Slash[]    = _("/");
static const u8 sText_Hint[]     = _("{A_BUTTON}つぎへ  {LEFT_ARROW}{RIGHT_ARROW}ページ  {B_BUTTON}とじる  {START_BUTTON}スキップ");
static const u8 sText_HintLast[] = _("{A_BUTTON}おわる  {LEFT_ARROW}{RIGHT_ARROW}ページ  {B_BUTTON}とじる");

// ページを描く手順。1フレームに1つずつ進め、描き終えてから画面へ送る（描きかけのページは見せない）。
enum
{
    // 文字を描くのは重い（1文字ごとにタイルへ書く）ので、1フレームに1行ほどに分ける。
    // 描いている間は前のページが画面に残り、DRAW_COPY で文字と絵をまとめて差し替える。
    DRAW_CLEAR,                        // 窓を消す
    DRAW_TITLE,                        // 見出しとページ番号
    DRAW_HINT,                         // いちばん下の操作の案内
    DRAW_MARKS,
    DRAW_LINES,
    DRAW_COPY = DRAW_LINES + HELP_LINES,
    DRAW_DONE,
};

struct SushiHelpScreen
{
    u8 drawStep;
    u8 page;              // 描いている（描いた）ページ
    bool8 windowsInitialized;
    u8 icons[HELP_ICONS];
};

static EWRAM_DATA struct SushiHelpScreen *sHelpScreen = NULL;

static void Print(u32 windowId, u32 x, u32 y, const u8 *color, const u8 *text)
{
    AddTextPrinterParameterized3(windowId, FONT_NORMAL, x, y, color, TEXT_SKIP_DRAW, text);
}

static void DestroyIcons(void)
{
    u32 i;

    for (i = 0; i < HELP_ICONS; i++)
    {
        if (sHelpScreen->icons[i] < MAX_SPRITES)
            DestroySprite(&gSprites[sHelpScreen->icons[i]]);
        sHelpScreen->icons[i] = MAX_SPRITES;
    }
}

static void CreateIcons(const struct SushiHelpPage *page)
{
    u32 i;

    for (i = 0; i < HELP_ICONS; i++)
    {
        const struct SushiHelpIcon *icon = &page->icons[i];

        if (icon->icon >= SUSHI_ICON_COUNT)
            continue;
        sHelpScreen->icons[i] = SushiRender_CreateIcon(icon->icon, icon->frame, icon->x, ICON_Y + icon->dy);
        // 吹き出しの中の鮨が吹き出しより手前に出るよう、後に置いた絵ほど手前にする
        if (sHelpScreen->icons[i] < MAX_SPRITES)
            gSprites[sHelpScreen->icons[i]].subpriority = HELP_ICONS - i;
    }
}

static void DrawTitle(u32 page)
{
    u8 buf[12], num[4];

    Print(WIN_TITLE, 4, 1, sTextColor_Normal, sText_Title);
    Print(WIN_TITLE, 64, 1, sTextColor_Accent, sHelpPages[page].title);
    // ページ番号「1/3」
    ConvertIntToDecimalStringN(buf, page + 1, STR_CONV_MODE_LEFT_ALIGN, 2);
    StringAppend(buf, sText_Slash);
    ConvertIntToDecimalStringN(num, SUSHI_HELP_PAGE_COUNT, STR_CONV_MODE_LEFT_ALIGN, 2);
    StringAppend(buf, num);
    Print(WIN_TITLE, 204, 1, sTextColor_Dim, buf);
}

// 1段ずつ描く。描き終えたら TRUE
static bool32 DrawPageStep(void)
{
    const struct SushiHelpPage *page = &sHelpPages[sHelpScreen->page];
    u32 i, step = sHelpScreen->drawStep;

    if (step == DRAW_CLEAR)
    {
        for (i = 0; i < WIN_COUNT; i++)
            FillWindowPixelBuffer(i, PIXEL_FILL(1));
    }
    else if (step == DRAW_TITLE)
    {
        DrawTitle(sHelpScreen->page);
    }
    else if (step == DRAW_HINT)
    {
        Print(WIN_HINT, 8, 1, sTextColor_Normal, sHelpScreen->page + 1 < SUSHI_HELP_PAGE_COUNT ? sText_Hint : sText_HintLast);
    }
    else if (step == DRAW_MARKS)
    {
        for (i = 0; i < HELP_MARKS; i++)
            if (page->marks[i].text != NULL)
                Print(WIN_PICTURE, page->marks[i].x, 12, sTextColor_Normal, page->marks[i].text);
    }
    else if (step < DRAW_COPY)
    {
        i = step - DRAW_LINES;
        if (page->lines[i] != NULL)
            Print(WIN_TEXT, 8, i * 16, sTextColor_Normal, page->lines[i]);
    }
    else if (step == DRAW_COPY)
    {
        for (i = 0; i < WIN_COUNT; i++)
            CopyWindowToVram(i, COPYWIN_GFX);
        // 絵は文字と同じフレームで差し替える
        DestroyIcons();
        CreateIcons(page);
    }
    else
    {
        return TRUE;
    }
    sHelpScreen->drawStep++;
    return FALSE;
}

bool32 SushiHelpScreen_Init(void)
{
    u32 i;

    sHelpScreen = AllocZeroedUnchecked(sizeof(*sHelpScreen));
    if (sHelpScreen == NULL)
        return FALSE;
    for (i = 0; i < HELP_ICONS; i++)
        sHelpScreen->icons[i] = MAX_SPRITES;

    ResetBgsAndClearDma3BusyFlags(0);
    InitBgsFromTemplates(0, sBgTemplates, ARRAY_COUNT(sBgTemplates));
    sHelpScreen->windowsInitialized = TRUE; // 途中で失敗しても、作れた分は FreeAllWindowBuffers が解放する
    if (!InitWindowsUnchecked(sWindowTemplates))
        return FALSE;
    DeactivateAllTextPrinters();
    for (i = 0; i < WIN_COUNT; i++)
    {
        FillWindowPixelBuffer(i, PIXEL_FILL(1));
        PutWindowTilemap(i);
        CopyWindowToVram(i, COPYWIN_FULL);
    }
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

bool32 SushiHelpScreen_DrawStep(const struct SushiHelpMenu *menu)
{
    sHelpScreen->page = menu->page;
    return DrawPageStep();
}

void SushiHelpScreen_Update(const struct SushiHelpMenu *menu)
{
    if (menu->page != sHelpScreen->page)
    {
        // 描きかけでも、新しいページを最初から描き直す。前のページは描き終えるまで残る
        sHelpScreen->page = menu->page;
        sHelpScreen->drawStep = DRAW_CLEAR;
    }
    DrawPageStep();
}

void SushiHelpScreen_Free(void)
{
    if (sHelpScreen == NULL)
        return;
    // スプライト・パレット・OBJタイルは個別に消さず、まとめて初期化する。
    ResetSpriteData();
    FreeAllSpritePalettes();
    if (sHelpScreen->windowsInitialized)
        FreeAllWindowBuffers();
    FREE_AND_SET_NULL(sHelpScreen);
}
