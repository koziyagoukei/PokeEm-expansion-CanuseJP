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
#include "sushi/sushi_result_screen.h"
#include "sushi/sushi_difficulty_screen.h"

// 成績画面 240x160
//  y   0- 15 見出し（難易度の名前も出す）
//  y  16-127 左: 評価（OBJ） / 右: 成績7行。まとめ（BG0）と くわしく（BG1）は先に両方描き、表示だけを切り替える
//  y 128-159 選択肢3つ。左の列に「もういちど」「なんいどを かえる」、右の列に「おみせをでる」（Phase 5A）
// 経営の成績画面（Phase 6B）: まとめの2行目を「しきんに はいった」額にし、選択肢は「おみせに もどる」「おみせを でる」。
// 選択肢の下の行に、営業のあとの資金と何日目かを出す。前回の成績を見るときは、見出しを「まえの せいせき」にする。

#define BG_MAIN    0
#define BG_DETAIL  1
#define TEXT_PAL   15
#define TAG_RANK   0x5310
#define ROWS       7

enum { WIN_TITLE, WIN_RANK, WIN_SUMMARY, WIN_MENU, WIN_DETAIL };

static const u32 sRank_Gfx[] = INCBIN_U32("graphics/sushi/rank.4bpp");
static const u16 sRank_Pal[] = INCBIN_U16("graphics/sushi/cursor.gbapal");

// 0 背景, 1 紺, 2 白, 3 灰, 4 黄
static const u16 sText_Pal[16] =
{
    RGB(3, 4, 8), RGB(3, 4, 8), RGB(31, 31, 31), RGB(14, 14, 16), RGB(31, 27, 4),
};
static const u8 sTextColor_Normal[] = { 1, 2, 3 };
static const u8 sTextColor_Accent[] = { 1, 4, 3 };

static const struct BgTemplate sBgTemplates[] =
{
    { .bg = BG_MAIN,   .charBaseIndex = 2, .mapBaseIndex = 31, .screenSize = 0, .paletteMode = 0, .priority = 0, .baseTile = 0 },
    { .bg = BG_DETAIL, .charBaseIndex = 1, .mapBaseIndex = 30, .screenSize = 0, .paletteMode = 0, .priority = 1, .baseTile = 0 },
};

static const struct WindowTemplate sWindowTemplates[] =
{
    [WIN_TITLE]   = { .bg = BG_MAIN,   .tilemapLeft = 0, .tilemapTop = 0,  .width = 30, .height = 2,  .paletteNum = TEXT_PAL, .baseBlock = 1 },
    [WIN_RANK]    = { .bg = BG_MAIN,   .tilemapLeft = 1, .tilemapTop = 4,  .width = 6,  .height = 2,  .paletteNum = TEXT_PAL, .baseBlock = 61 },
    [WIN_SUMMARY] = { .bg = BG_MAIN,   .tilemapLeft = 8, .tilemapTop = 2,  .width = 22, .height = 14, .paletteNum = TEXT_PAL, .baseBlock = 73 },
    [WIN_MENU]    = { .bg = BG_MAIN,   .tilemapLeft = 0, .tilemapTop = 16, .width = 30, .height = 4,  .paletteNum = TEXT_PAL, .baseBlock = 381 },
    [WIN_DETAIL]  = { .bg = BG_DETAIL, .tilemapLeft = 8, .tilemapTop = 2,  .width = 22, .height = 14, .paletteNum = TEXT_PAL, .baseBlock = 1 },
    DUMMY_WIN_TEMPLATE,
};

static const struct SpriteSheet sRankSheet = { sRank_Gfx, sizeof(sRank_Gfx), TAG_RANK };
static const struct SpritePalette sRankPalette = { sRank_Pal, TAG_RANK };
static const struct OamData sOam_32x32 = { .shape = SPRITE_SHAPE(32x32), .size = SPRITE_SIZE(32x32), .priority = 0 };

#define RANK_ANIM(i) static const union AnimCmd sAnim_Rank##i[] = { ANIMCMD_FRAME((i) * 16, 1), ANIMCMD_END }
RANK_ANIM(0); RANK_ANIM(1); RANK_ANIM(2); RANK_ANIM(3); RANK_ANIM(4); RANK_ANIM(5);
static const union AnimCmd *const sAnims_Rank[SUSHI_RANK_COUNT] = { sAnim_Rank0, sAnim_Rank1, sAnim_Rank2, sAnim_Rank3, sAnim_Rank4, sAnim_Rank5 };
static const struct SpriteTemplate sTemplate_Rank = { TAG_RANK, TAG_RANK, &sOam_32x32, sAnims_Rank, NULL, gDummySpriteAffineAnimTable, SpriteCallbackDummy };

static const u8 sText_Title[]     = _("えいぎょう せいせき");
static const u8 sText_Page[]      = _("{LEFT_ARROW}{RIGHT_ARROW} ページ");
static const u8 sText_Rank[]      = _("ひょうか");
static const u8 sText_NewRecord[] = _("ハイスコア こうしん！");
static const u8 sText_Retry[]     = _("もういちど");
static const u8 sText_Difficulty[] = _("なんいどを かえる");
static const u8 sText_Leave[]     = _("おみせをでる");
static const u8 sText_ViewTitle[] = _("まえの せいせき");
static const u8 sText_BackShop[]  = _("おみせに もどる");
static const u8 sText_LeaveShop[] = _("おみせを でる");
static const u8 sText_Funds[]     = _("おみせの しきん");
static const u8 sText_FundsAdded[] = _("しきんに はいった");
static const u8 sText_Day[]       = _("にちめ");

// 選択肢の矢印の位置（文字はその 10px 右）
static const u8 sMenuPos[SUSHI_RESULT_KIND_COUNT][SUSHI_MENU_COUNT][2] =
{
    [SUSHI_RESULT_KIND_SCORE] =
    {
        [SUSHI_MENU_RETRY]      = { 4, 1 },
        [SUSHI_MENU_DIFFICULTY] = { 4, 17 },
        [SUSHI_MENU_LEAVE]      = { 124, 1 },
    },
    [SUSHI_RESULT_KIND_SHOP] =
    {
        [SUSHI_SHOP_MENU_BACK]  = { 4, 1 },
        [SUSHI_SHOP_MENU_LEAVE] = { 124, 1 },
    },
    [SUSHI_RESULT_KIND_VIEW] = { { 4, 1 } },
};
static const u8 *const sMenuTexts[SUSHI_RESULT_KIND_COUNT][SUSHI_MENU_COUNT] =
{
    [SUSHI_RESULT_KIND_SCORE] = { sText_Retry, sText_Difficulty, sText_Leave },
    [SUSHI_RESULT_KIND_SHOP]  = { [SUSHI_SHOP_MENU_BACK] = sText_BackShop, [SUSHI_SHOP_MENU_LEAVE] = sText_LeaveShop },
    [SUSHI_RESULT_KIND_VIEW]  = { sText_BackShop },
};
static const u8 sMenuCounts[SUSHI_RESULT_KIND_COUNT] = { SUSHI_MENU_COUNT, SUSHI_SHOP_MENU_COUNT, 1 };
static const u8 sText_Arrow[]     = _("▶");

static const u8 sUnit_Yen[]     = _("えん");
static const u8 sUnit_People[]  = _("にん");
static const u8 sUnit_Pieces[]  = _("かん");
static const u8 sUnit_Times[]   = _("かい");
static const u8 sUnit_Percent[] = _("{ENG}%");
static const u8 sUnit_None[]    = _("");

static const u8 *const sLabels[SUSHI_PAGE_COUNT][ROWS] =
{
    [SUSHI_PAGE_SUMMARY] =
    {
        COMPOUND_STRING("さいしゅう うりあげ"),
        COMPOUND_STRING("ハイスコア"),
        COMPOUND_STRING("おきゃくさん"),
        COMPOUND_STRING("だした おすし"),
        COMPOUND_STRING("ちゅうもんミス"),
        COMPOUND_STRING("じかんぎれ"),
        COMPOUND_STRING("さいだいコンボ"),
    },
    [SUSHI_PAGE_DETAIL] =
    {
        COMPOUND_STRING("きほん うりあげ"),
        COMPOUND_STRING("コンボ ボーナス"),
        COMPOUND_STRING("はやさ ボーナス"),
        COMPOUND_STRING("ちゅうもんの おすし"),
        COMPOUND_STRING("すてた おすし"),
        COMPOUND_STRING("のこった おきゃくさん"),
        COMPOUND_STRING("たっせいりつ"),
    },
};

enum
{
    DRAW_TITLE,
    DRAW_MENU,
    DRAW_ROWS,
    DRAW_COPY = DRAW_ROWS + ROWS * SUSHI_PAGE_COUNT,
    DRAW_DONE,
};

struct SushiResultScreen
{
    const struct SushiReport *result;
    const struct SushiRecord *record;
    struct SushiResultShopInfo shop;   // kind が SUSHI_RESULT_KIND_SCORE なら使わない
    u8 drawStep;
    u8 page;
    u8 arrow;          // 矢印を描いた行。ARROW_HIDDEN ならまだ出していない
    bool8 windowsInitialized;
};
#define ARROW_HIDDEN 0xFF

static EWRAM_DATA struct SushiResultScreen *sScreen = NULL;

static void Print(u32 windowId, u32 x, u32 y, const u8 *color, const u8 *text)
{
    AddTextPrinterParameterized3(windowId, FONT_NORMAL, x, y, color, TEXT_SKIP_DRAW, text);
}

static void PrintNumber(u32 windowId, u32 x, u32 y, const u8 *color, u32 value, u32 digits)
{
    u8 buf[16];
    u8 *p = StringCopy(buf, COMPOUND_STRING("{ENG}"));

    ConvertIntToDecimalStringN(p, value, STR_CONV_MODE_RIGHT_ALIGN, digits);
    Print(windowId, x, y, color, buf);
}

static void DrawRow(u32 page, u32 row)
{
    const struct SushiReport *result = sScreen->result;
    const struct SushiStats *stats = &result->stats;
    u32 windowId = page == SUSHI_PAGE_SUMMARY ? WIN_SUMMARY : WIN_DETAIL;
    const u8 *color = sTextColor_Normal;
    const u8 *unit = sUnit_None;
    u32 y = row * 16 + 1, value = 0;
    u8 buf[32];
    u8 *p = StringCopy(buf, COMPOUND_STRING("{ENG}"));

    if (page == SUSHI_PAGE_SUMMARY)
    {
        switch (row)
        {
        case 0: value = result->totalSales; unit = sUnit_Yen; color = sTextColor_Accent; break;
        case 1:
            if (sScreen->shop.kind != SUSHI_RESULT_KIND_SCORE)
            {
                // 経営: 資金に実際に入った額。資金の上限に着くと、最終売上より少ない
                Print(windowId, 4, y, sTextColor_Normal, sText_FundsAdded);
                PrintNumber(windowId, 112, y, sTextColor_Normal, sScreen->shop.fundsAdded, 6);
                Print(windowId, 150, y, sTextColor_Normal, sUnit_Yen);
                return;
            }
            if (result->newRecord)
            {
                Print(windowId, 4, y, sTextColor_Accent, sText_NewRecord);
                return;
            }
            value = SushiRecord_Best(sScreen->record, result->difficulty); unit = sUnit_Yen;
            break;
        case 2: value = stats->visitors; unit = sUnit_People; break;
        case 3: value = stats->sushiServed; unit = sUnit_Pieces; break;
        case 4: value = stats->mistakes; unit = sUnit_Times; break;
        case 5: value = stats->timeouts; unit = sUnit_People; break;
        case 6: value = stats->maxCombo; break;
        }
    }
    else
    {
        switch (row)
        {
        case 0: value = stats->sales; unit = sUnit_Yen; break;
        case 1: value = stats->comboBonus; unit = sUnit_Yen; break;
        case 2: value = stats->speedBonus; unit = sUnit_Yen; break;
        case 3: value = stats->sushiOrdered; unit = sUnit_Pieces; break;
        case 4: value = stats->discarded; unit = sUnit_Pieces; break;
        case 5: value = stats->unfinished; unit = sUnit_People; break;
        case 6: value = result->achievement; unit = sUnit_Percent; break;
        }
    }
    Print(windowId, 4, y, color, sLabels[page][row]);
    if (page == SUSHI_PAGE_SUMMARY && row == 2)
    {
        p = ConvertIntToDecimalStringN(p, stats->completed, STR_CONV_MODE_RIGHT_ALIGN, 2); // 会計まで済んだ客／来た客
        p = StringCopy(p, COMPOUND_STRING("/"));
        ConvertIntToDecimalStringN(p, value, STR_CONV_MODE_LEFT_ALIGN, 2);
    }
    else
    {
        ConvertIntToDecimalStringN(p, value, STR_CONV_MODE_RIGHT_ALIGN, 5);
    }
    Print(windowId, 118, y, color, buf);
    Print(windowId, 150, y, color, unit);
}

static void DrawArrow(u32 row)
{
    const u8 (*pos)[2] = sMenuPos[sScreen->shop.kind];

    if (sScreen->arrow == row || row >= sMenuCounts[sScreen->shop.kind])
        return;
    if (sScreen->arrow != ARROW_HIDDEN)
        FillWindowPixelRect(WIN_MENU, PIXEL_FILL(1), pos[sScreen->arrow][0], pos[sScreen->arrow][1] - 1, 10, 16);
    sScreen->arrow = row;
    Print(WIN_MENU, pos[row][0], pos[row][1], sTextColor_Accent, sText_Arrow);
    CopyWindowToVram(WIN_MENU, COPYWIN_GFX);
}

bool32 SushiResultScreen_Init(const struct SushiReport *result, const struct SushiRecord *record, const struct SushiResultShopInfo *shop)
{
    u32 i, spriteId;

    sScreen = AllocZeroedUnchecked(sizeof(*sScreen));
    if (sScreen == NULL)
        return FALSE;
    sScreen->result = result;
    sScreen->record = record;
    sScreen->arrow = ARROW_HIDDEN;
    if (shop != NULL && (shop->kind == SUSHI_RESULT_KIND_SHOP || shop->kind == SUSHI_RESULT_KIND_VIEW))
        sScreen->shop = *shop;
    else
        sScreen->shop.kind = SUSHI_RESULT_KIND_SCORE;

    ResetBgsAndClearDma3BusyFlags(0);
    InitBgsFromTemplates(0, sBgTemplates, ARRAY_COUNT(sBgTemplates));
    sScreen->windowsInitialized = TRUE; // 途中で失敗しても、作れた分は FreeAllWindowBuffers が解放する
    if (!InitWindowsUnchecked(sWindowTemplates))
        return FALSE;
    DeactivateAllTextPrinters();
    for (i = 0; i < ARRAY_COUNT(sWindowTemplates) - 1; i++)
        FillWindowPixelBuffer(i, PIXEL_FILL(1));
    LoadPalette(sText_Pal, BG_PLTT_ID(TEXT_PAL), PLTT_SIZE_4BPP);
    LoadPalette(sText_Pal, BG_PLTT_ID(0), PLTT_SIZE_4BPP); // 背景色

    LoadSpriteSheet(&sRankSheet);
    LoadSpritePalette(&sRankPalette);
    spriteId = CreateSprite(&sTemplate_Rank, 32, 68, 0);
    if (spriteId < MAX_SPRITES)
        StartSpriteAnim(&gSprites[spriteId], result->rank);

    SetGpuReg(REG_OFFSET_BLDCNT, 0);
    SetGpuReg(REG_OFFSET_BLDALPHA, 0);
    SetGpuReg(REG_OFFSET_BLDY, 0);
    SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_OBJ_1D_MAP | DISPCNT_OBJ_ON);
    ShowBg(BG_MAIN);
    HideBg(BG_DETAIL);
    return TRUE;
}

bool32 SushiResultScreen_DrawStep(void)
{
    u32 i, step = sScreen->drawStep;

    if (step == DRAW_TITLE)
    {
        Print(WIN_TITLE, 4, 1, sTextColor_Normal, sScreen->shop.kind == SUSHI_RESULT_KIND_VIEW ? sText_ViewTitle : sText_Title);
        Print(WIN_TITLE, 104, 1, sTextColor_Accent, gSushiDifficultyNames[Sushi_ValidDifficulty(sScreen->result->difficulty)]);
        Print(WIN_TITLE, 180, 1, sTextColor_Normal, sText_Page);
        Print(WIN_RANK, 4, 1, sTextColor_Normal, sText_Rank);
    }
    else if (step == DRAW_MENU)
    {
        u32 kind = sScreen->shop.kind;

        for (i = 0; i < sMenuCounts[kind]; i++)
            Print(WIN_MENU, sMenuPos[kind][i][0] + 10, sMenuPos[kind][i][1], sTextColor_Normal, sMenuTexts[kind][i]);
        if (kind != SUSHI_RESULT_KIND_SCORE)
        {
            // 選択肢の下の行: 営業のあとの資金と、何日目の営業か
            Print(WIN_MENU, 14, 17, sTextColor_Normal, sText_Funds);
            PrintNumber(WIN_MENU, 98, 17, sTextColor_Accent, sScreen->shop.fundsAfter, 6);
            Print(WIN_MENU, 136, 17, sTextColor_Accent, sUnit_Yen);
            PrintNumber(WIN_MENU, 168, 17, sTextColor_Normal, sScreen->shop.day, 4);
            Print(WIN_MENU, 196, 17, sTextColor_Normal, sText_Day);
        }
    }
    else if (step < DRAW_COPY)
    {
        DrawRow((step - DRAW_ROWS) / ROWS, (step - DRAW_ROWS) % ROWS);
    }
    else if (step == DRAW_COPY)
    {
        for (i = 0; i < ARRAY_COUNT(sWindowTemplates) - 1; i++)
        {
            PutWindowTilemap(i);
            CopyWindowToVram(i, COPYWIN_FULL);
        }
    }
    else
    {
        return TRUE;
    }
    sScreen->drawStep++;
    return FALSE;
}

void SushiResultScreen_Update(const struct SushiResultMenu *menu)
{
    if (menu->lock == 0)
        DrawArrow(menu->cursor); // 矢印は、A を受け付けるようになってから出す
    if (menu->page != sScreen->page)
    {
        sScreen->page = menu->page;
        if (menu->page == SUSHI_PAGE_DETAIL)
        {
            ShowBg(BG_DETAIL);
            ClearWindowTilemap(WIN_SUMMARY);
        }
        else
        {
            HideBg(BG_DETAIL);
            PutWindowTilemap(WIN_SUMMARY);
        }
        CopyWindowToVram(WIN_SUMMARY, COPYWIN_MAP);
    }
}

void SushiResultScreen_Free(void)
{
    if (sScreen == NULL)
        return;
    ResetSpriteData();
    FreeAllSpritePalettes();
    if (sScreen->windowsInitialized)
        FreeAllWindowBuffers();
    FREE_AND_SET_NULL(sScreen);
}
