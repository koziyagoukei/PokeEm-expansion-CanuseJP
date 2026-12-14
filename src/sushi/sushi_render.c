#include "global.h"
#include "bg.h"
#include "decompress.h"
#include "event_object_movement.h"
#include "gpu_regs.h"
#include "malloc.h"
#include "menu.h"
#include "palette.h"
#include "sprite.h"
#include "string_util.h"
#include "text.h"
#include "window.h"
#include "constants/event_objects.h"
#include "constants/event_object_movement.h"
#include "constants/rgb.h"
#include "sushi/sushi_render.h"

// 画面 240x160（30x20タイル）
//  y   0- 15 HUD（BG0 Window）
//  y  16- 71 客席3枠（OBJ: 客・吹き出し・注文アイコン・待ち時間ゲージ）
//  y  72- 87 カウンター（BG3）
//  y  88-111 調理枠2・提供皿3（BG3 + OBJ）
//  y 112-159 食材6種（BG3 + OBJ）

enum
{
    TAG_FOOD = 0x5300,     // 食材・鮨の共用パレット
    TAG_UI,
    TAG_INGREDIENTS,
    TAG_SUSHI,
    TAG_CURSOR,
    TAG_GAUGE,
    TAG_BUBBLE,
    TAG_FOOD_DARK,         // 使えない食材の暗いパレット（Phase 6C）。使えない食材がある営業だけで読む
};

enum { WIN_HUD, WIN_MESSAGE, WIN_VOICE, WIN_COUNT };

#define BG_TEXT    0
#define BG_SCENE   3
#define TEXT_PAL   15

// BG3 のタイル番号（tools/sushi/gen_placeholder_gfx.py の BG_TILES と同じ順）
enum
{
    T_EMPTY, T_WALL, T_WALL_BEAM, T_NOREN_TOP, T_NOREN_BODY, T_COUNTER_TOP,
    T_COUNTER_EDGE, T_COUNTER_FRONT, T_BOARD, T_BOARD_TOP, T_BOARD_BOTTOM, T_BOARD_SIDE,
    T_PLATE_TL, T_PLATE_T, T_PLATE_BL, T_PLATE_B, T_TRAY, T_TRAY_SLOT_TL, T_TRAY_SLOT_T,
    T_TRAY_SLOT_L, T_TRAY_SLOT_FILL, T_HUD, T_FLOOR,
};
#define TILE_HFLIP (1 << 10)

static const u32 sBgTiles_Gfx[]     = INCBIN_U32("graphics/sushi/bg_tiles.4bpp");
static const u16 sBgTiles_Pal[]     = INCBIN_U16("graphics/sushi/bg_tiles.gbapal");
static const u32 sIngredients_Gfx[] = INCBIN_U32("graphics/sushi/ingredients.4bpp");
static const u16 sFood_Pal[]        = INCBIN_U16("graphics/sushi/ingredients.gbapal");
static const u32 sSushi_Gfx[]       = INCBIN_U32("graphics/sushi/sushi.4bpp");
static const u32 sCursor_Gfx[]      = INCBIN_U32("graphics/sushi/cursor.4bpp");
static const u16 sUi_Pal[]          = INCBIN_U16("graphics/sushi/cursor.gbapal");
static const u32 sGauge_Gfx[]       = INCBIN_U32("graphics/sushi/gauge.4bpp");
static const u32 sBubble_Gfx[]      = INCBIN_U32("graphics/sushi/bubble.4bpp");

// 文字用パレット: 0 透明, 1 紺, 2 白, 3 灰, 4 黄
static const u16 sText_Pal[16] =
{
    RGB(0, 0, 0), RGB(3, 4, 8), RGB(31, 31, 31), RGB(14, 14, 16), RGB(31, 27, 4),
};
static const u8 sTextColor_Normal[] = { 1, 2, 3 };
static const u8 sTextColor_Accent[] = { 1, 4, 3 };

static const struct BgTemplate sBgTemplates[] =
{
    { .bg = BG_TEXT,  .charBaseIndex = 2, .mapBaseIndex = 31, .screenSize = 0, .paletteMode = 0, .priority = 0, .baseTile = 0 },
    { .bg = BG_SCENE, .charBaseIndex = 0, .mapBaseIndex = 30, .screenSize = 0, .paletteMode = 0, .priority = 3, .baseTile = 0 },
};

static const struct WindowTemplate sWindowTemplates[] =
{
    [WIN_HUD]     = { .bg = BG_TEXT, .tilemapLeft = 0, .tilemapTop = 0, .width = 30, .height = 2, .paletteNum = TEXT_PAL, .baseBlock = 1 },
    [WIN_MESSAGE] = { .bg = BG_TEXT, .tilemapLeft = 5, .tilemapTop = 7, .width = 20, .height = 4, .paletteNum = TEXT_PAL, .baseBlock = 61 },
    [WIN_VOICE]   = { .bg = BG_TEXT, .tilemapLeft = 5, .tilemapTop = 11, .width = 20, .height = 2, .paletteNum = TEXT_PAL, .baseBlock = 141 },
    DUMMY_WIN_TEMPLATE,
};

static const struct SpriteSheet sSpriteSheets[] =
{
    { sIngredients_Gfx, sizeof(sIngredients_Gfx), TAG_INGREDIENTS },
    { sSushi_Gfx,       sizeof(sSushi_Gfx),       TAG_SUSHI },
    { sCursor_Gfx,      sizeof(sCursor_Gfx),      TAG_CURSOR },
    { sGauge_Gfx,       sizeof(sGauge_Gfx),       TAG_GAUGE },
    { sBubble_Gfx,      sizeof(sBubble_Gfx),      TAG_BUBBLE },
    {},
};

static const struct SpritePalette sSpritePalettes[] =
{
    { sFood_Pal, TAG_FOOD },
    { sUi_Pal,   TAG_UI },
    {},
};

static const struct OamData sOam_32x32 = { .shape = SPRITE_SHAPE(32x32), .size = SPRITE_SIZE(32x32), .priority = 1 };
static const struct OamData sOam_16x16 = { .shape = SPRITE_SHAPE(16x16), .size = SPRITE_SIZE(16x16), .priority = 1 };
static const struct OamData sOam_32x8  = { .shape = SPRITE_SHAPE(32x8),  .size = SPRITE_SIZE(32x8),  .priority = 1 };
static const struct OamData sOam_64x32 = { .shape = SPRITE_SHAPE(64x32), .size = SPRITE_SIZE(64x32), .priority = 2 };

// フレームごとのアニメ（画像の切り替え用。時間的なアニメはしない）
#define FRAME_ANIM(name, tiles) static const union AnimCmd name[] = { ANIMCMD_FRAME((tiles), 1), ANIMCMD_END }
FRAME_ANIM(sAnim_T32_0, 0);   FRAME_ANIM(sAnim_T32_1, 16);  FRAME_ANIM(sAnim_T32_2, 32);
FRAME_ANIM(sAnim_T32_3, 48);  FRAME_ANIM(sAnim_T32_4, 64);  FRAME_ANIM(sAnim_T32_5, 80);
FRAME_ANIM(sAnim_T16_0, 0);   FRAME_ANIM(sAnim_T16_1, 4);   FRAME_ANIM(sAnim_T16_2, 8);
FRAME_ANIM(sAnim_T16_3, 12);  FRAME_ANIM(sAnim_T16_4, 16);  FRAME_ANIM(sAnim_T16_5, 20);
FRAME_ANIM(sAnim_T16_6, 24);  FRAME_ANIM(sAnim_T16_7, 28);  FRAME_ANIM(sAnim_T16_8, 32);
FRAME_ANIM(sAnim_T16_9, 36);  FRAME_ANIM(sAnim_T16_10, 40); FRAME_ANIM(sAnim_T16_11, 44);
FRAME_ANIM(sAnim_T16_12, 48);
FRAME_ANIM(sAnim_G0, 0);  FRAME_ANIM(sAnim_G1, 4);  FRAME_ANIM(sAnim_G2, 8);
FRAME_ANIM(sAnim_G3, 12); FRAME_ANIM(sAnim_G4, 16); FRAME_ANIM(sAnim_G5, 20);
FRAME_ANIM(sAnim_G6, 24); FRAME_ANIM(sAnim_G7, 28); FRAME_ANIM(sAnim_G8, 32);
FRAME_ANIM(sAnim_GOk, 36); FRAME_ANIM(sAnim_GFull, 40); FRAME_ANIM(sAnim_GFast, 44);

static const union AnimCmd *const sAnims_32[] = { sAnim_T32_0, sAnim_T32_1, sAnim_T32_2, sAnim_T32_3, sAnim_T32_4, sAnim_T32_5 };
static const union AnimCmd *const sAnims_16[] =
{
    sAnim_T16_0, sAnim_T16_1, sAnim_T16_2, sAnim_T16_3, sAnim_T16_4, sAnim_T16_5,
    sAnim_T16_6, sAnim_T16_7, sAnim_T16_8, sAnim_T16_9, sAnim_T16_10, sAnim_T16_11, sAnim_T16_12,
};
#define SUSHI_ANIM_SERVED(kind)  ((kind) + 5)   // 提供済み（薄くして緑の印を重ねた絵）
#define SUSHI_ANIM_HAPPY         11
#define SUSHI_ANIM_ANGRY         12
static const union AnimCmd *const sAnims_Gauge[] = { sAnim_G0, sAnim_G1, sAnim_G2, sAnim_G3, sAnim_G4, sAnim_G5, sAnim_G6, sAnim_G7, sAnim_G8, sAnim_GOk, sAnim_GFull, sAnim_GFast };
#define GAUGE_LEVELS     8
#define GAUGE_ANIM_OK    9    // 完成したが提供皿が満杯で待っている
#define GAUGE_ANIM_FULL  10   // 提供皿が満杯
#define GAUGE_ANIM_FAST  11   // スピードボーナスが付いた会計

enum { CURSOR_ANIM_BRACKET, CURSOR_ANIM_ARROW };

static const struct SpriteTemplate sTemplate_Ingredient = { TAG_INGREDIENTS, TAG_FOOD, &sOam_32x32, sAnims_32, NULL, gDummySpriteAffineAnimTable, SpriteCallbackDummy };
static const struct SpriteTemplate sTemplate_Sushi      = { TAG_SUSHI,       TAG_FOOD, &sOam_16x16, sAnims_16, NULL, gDummySpriteAffineAnimTable, SpriteCallbackDummy };
static const struct SpriteTemplate sTemplate_Cursor     = { TAG_CURSOR,      TAG_UI,   &sOam_32x32, sAnims_32, NULL, gDummySpriteAffineAnimTable, SpriteCallbackDummy };
static const struct SpriteTemplate sTemplate_Gauge      = { TAG_GAUGE,       TAG_UI,   &sOam_32x8,  sAnims_Gauge, NULL, gDummySpriteAffineAnimTable, SpriteCallbackDummy };
static const struct SpriteTemplate sTemplate_Bubble     = { TAG_BUBBLE,      TAG_UI,   &sOam_64x32, gDummySpriteAnimTable, NULL, gDummySpriteAffineAnimTable, SpriteCallbackDummy };

// 客の見た目（暫定: 既存NPC素材）
static const u16 sCustomerGfx[SUSHI_LOOK_COUNT] =
{
    OBJ_EVENT_GFX_MAN_1, OBJ_EVENT_GFX_WOMAN_2, OBJ_EVENT_GFX_EXPERT_M,
    OBJ_EVENT_GFX_FAT_MAN, OBJ_EVENT_GFX_LITTLE_GIRL, OBJ_EVENT_GFX_GENTLEMAN,
};

// ---- 座標 ----
#define SEAT_X(i)         (40 + 80 * (i))
#define CUSTOMER_Y        56
#define BUBBLE_Y          26
#define ORDER_Y           23
#define PATIENCE_X(i)     (SEAT_X(i) + 24)
#define PATIENCE_Y        66
#define COOK_X(i)         (32 + 56 * (i))
#define COOK_Y            96
#define COOK_GAUGE_Y      108
#define PLATE_X(i)        (144 + 32 * (i))
#define PLATE_Y           100
#define HOLD_GAUGE_Y      88
#define FULL_LABEL_Y      88
#define INGREDIENT_X(i)   (20 + 40 * (i))
#define INGREDIENT_Y      136

// 操作の手ごたえを返す短い演出（フレーム数）。ロジックには影響しない。
#define FX_POP_FRAMES     8    // 完成・搬出した鮨が跳ねる
#define FX_BLINK_FRAMES   16   // 拒否されたときの点滅
#define FX_SHAKE_FRAMES   20   // 注文と違う鮨を出された客が首を振る

// HUD の数字は1つずつ描き直す（1フレームに重ねない）
enum { HUD_TIME, HUD_COMBO, HUD_SALES, HUD_COUNT };
static const struct { u8 x, digits; } sHudNumbers[HUD_COUNT] =
{
    [HUD_TIME]  = { 36, 2 },
    [HUD_COMBO] = { 102, 2 },
    [HUD_SALES] = { 182, 5 },
};

enum { MESSAGE_DONE, MESSAGE_TITLE, MESSAGE_HELP, MESSAGE_VOICE };

struct SushiRenderData
{
    u16 *sceneTilemap;
    struct SpriteTemplate customerTemplate;
    u32 seatSignature[SUSHI_SEATS];   // 前に描いた客の状態。変わったときだけ描き直す
    u8 customer[SUSHI_SEATS];
    u8 shake[SUSHI_SEATS];
    u8 bubble[SUSHI_SEATS];
    u8 order[SUSHI_SEATS][SUSHI_MAX_ORDER];
    u8 patience[SUSHI_SEATS];
    u8 cookSushi[SUSHI_COOK_SLOTS];
    u8 cookGauge[SUSHI_COOK_SLOTS];
    u8 plateSushi[SUSHI_PLATES];
    u8 ingredient[SUSHI_ING_COUNT];
    u8 cursor;
    u8 heldArrow;
    u8 holdGauge;
    u8 fullLabel;
    u8 cookPop[SUSHI_COOK_SLOTS];
    u8 platePop[SUSHI_PLATES];
    u8 cookBlink;      // 空いた調理枠が無い
    u8 shariBlink;     // 先にシャリが必要
    u8 lastPhase;
    u32 lastSeconds;
    u32 lastSales;
    u16 lastCombo;
    u8 lastVoiceMode;
    u8 messageStep;
    bool8 closeHelpShown;
    bool8 lastOrderShown;   // 「のこり」の見出しを「ラスト」に変えて描いたか（Phase 5F）
    bool8 windowsInitialized;
};

static EWRAM_DATA struct SushiRenderData *sRender = NULL;

// ---------------- BG ----------------
static void FillScene(u32 x, u32 y, u32 w, u32 h, u16 tile)
{
    u32 i, j;

    for (j = y; j < y + h; j++)
        for (i = x; i < x + w; i++)
            sRender->sceneTilemap[j * 32 + i] = tile;
}

static void DrawBoard(u32 x, u32 y, u32 w)
{
    FillScene(x, y, w, 1, T_BOARD_TOP);
    FillScene(x, y + 1, w, 1, T_BOARD);
    FillScene(x, y + 2, w, 1, T_BOARD_BOTTOM);
    FillScene(x, y + 1, 1, 1, T_BOARD_SIDE);
    FillScene(x + w - 1, y + 1, 1, 1, T_BOARD_SIDE | TILE_HFLIP);
}

static void DrawPlate(u32 x, u32 y)
{
    FillScene(x,     y,     1, 1, T_PLATE_TL);
    FillScene(x + 1, y,     1, 1, T_PLATE_T);
    FillScene(x + 2, y,     1, 1, T_PLATE_T | TILE_HFLIP);
    FillScene(x + 3, y,     1, 1, T_PLATE_TL | TILE_HFLIP);
    FillScene(x,     y + 1, 1, 1, T_PLATE_BL);
    FillScene(x + 1, y + 1, 1, 1, T_PLATE_B);
    FillScene(x + 2, y + 1, 1, 1, T_PLATE_B | TILE_HFLIP);
    FillScene(x + 3, y + 1, 1, 1, T_PLATE_BL | TILE_HFLIP);
}

static void BuildScene(void)
{
    u32 i;

    FillScene(0, 0, 32, 32, T_EMPTY);
    FillScene(0, 0, 30, 2, T_HUD);
    FillScene(0, 2, 30, 1, T_NOREN_TOP);
    FillScene(0, 3, 30, 1, T_NOREN_BODY);
    FillScene(0, 4, 30, 5, T_WALL);
    FillScene(0, 2, 1, 7, T_WALL_BEAM);
    FillScene(29, 2, 1, 7, T_WALL_BEAM | TILE_HFLIP);
    FillScene(0, 9, 30, 1, T_COUNTER_EDGE);
    FillScene(0, 10, 30, 1, T_COUNTER_TOP);
    FillScene(0, 11, 30, 3, T_COUNTER_FRONT);
    DrawBoard(1, 11, 6);   // 調理枠1（x 8-55）
    DrawBoard(8, 11, 6);   // 調理枠2（x 64-111）
    for (i = 0; i < SUSHI_PLATES; i++)
        DrawPlate(16 + 4 * i, 12);
    FillScene(0, 14, 30, 1, T_COUNTER_EDGE);
    FillScene(0, 15, 30, 5, T_TRAY);
    CopyBgTilemapBufferToVram(BG_SCENE);
}

// ---------------- HUD・文言 ----------------
static const u8 sText_Time[]    = _("のこり");
static const u8 sText_LastOrder[] = _("ラスト");   // ラストオーダーを過ぎた（新しい客が来ない）
static const u8 sText_Combo[]   = _("コンボ");
static const u8 sText_Sales[]   = _("うりあげ");
static const u8 sText_Yen[]     = _("えん");
static const u8 sText_Paused[]  = _("きゅうけいちゅう");
static const u8 sText_PauseHelp[] = _("{START_BUTTON}さいかい  {SELECT_BUTTON}みせを しめる");
static const u8 sText_Closed[]  = _("えいぎょう しゅうりょう！");
static const u8 sText_ClosedHelp[] = _("{A_BUTTON}せいせきを みる");
static const u8 *const sText_VoiceModes[SUSHI_VOICE_MODE_COUNT] =
{
    [SUSHI_VOICE_MODE_NORMAL] = COMPOUND_STRING("こえ  {LEFT_ARROW} ふつう {RIGHT_ARROW}"),
    [SUSHI_VOICE_MODE_QUIET]  = COMPOUND_STRING("こえ  {LEFT_ARROW} ひかえめ {RIGHT_ARROW}"),
    [SUSHI_VOICE_MODE_OFF]    = COMPOUND_STRING("こえ  {LEFT_ARROW} なし {RIGHT_ARROW}"),
    [SUSHI_VOICE_MODE_LIVELY] = COMPOUND_STRING("こえ  {LEFT_ARROW} にぎやか {RIGHT_ARROW}"),
};

static void DrawHudNumber(const struct SushiGame *game, u32 id)
{
    u32 x = sHudNumbers[id].x, digits = sHudNumbers[id].digits;
    u32 left = x / 8, right = (x + digits * 6 + 7) / 8;
    u32 value;
    const u8 *color = sTextColor_Normal;
    u8 buf[16];
    u8 *p = StringCopy(buf, COMPOUND_STRING("{ENG}"));

    if (id == HUD_TIME)
    {
        value = sRender->lastSeconds = SushiLogic_SecondsLeft(game);
        if (value <= 10)
            color = sTextColor_Accent;
    }
    else if (id == HUD_COMBO)
    {
        value = sRender->lastCombo = game->stats.combo;
        if (Sushi_ComboBonusPercent(value) > 0)
            color = sTextColor_Accent; // ボーナスが付いている
    }
    else
    {
        value = sRender->lastSales = SushiLogic_TotalSales(&game->stats);
    }
    ConvertIntToDecimalStringN(p, value, STR_CONV_MODE_RIGHT_ALIGN, digits);
    FillWindowPixelRect(WIN_HUD, PIXEL_FILL(1), x, 0, digits * 6, 16);
    AddTextPrinterParameterized3(WIN_HUD, FONT_NORMAL, x, 1, color, TEXT_SKIP_DRAW, buf);
    CopyWindowRectToVram(WIN_HUD, COPYWIN_GFX, left, 0, right - left, 2);
}

// 残り時間の見出し。ラストオーダーを過ぎたら「のこり」を目立つ色の「ラスト」に替え、新しい客が来ないことを知らせる（Phase 5F）。
// 見出しの幅（x 0〜35）だけを描き直し、数字と操作には触れない。
static void DrawTimeLabel(const struct SushiGame *game, bool32 copy)
{
    bool32 lastOrder = SushiLogic_LastOrderPassed(game);

    sRender->lastOrderShown = lastOrder;
    FillWindowPixelRect(WIN_HUD, PIXEL_FILL(1), 0, 0, 36, 16);
    AddTextPrinterParameterized3(WIN_HUD, FONT_NORMAL, 4, 1, lastOrder ? sTextColor_Accent : sTextColor_Normal, TEXT_SKIP_DRAW,
                                 lastOrder ? sText_LastOrder : sText_Time);
    if (copy)
        CopyWindowRectToVram(WIN_HUD, COPYWIN_GFX, 0, 0, 5, 2);
}

static void DrawHud(const struct SushiGame *game)
{
    u32 i;

    FillWindowPixelBuffer(WIN_HUD, PIXEL_FILL(1));
    DrawTimeLabel(game, FALSE);
    AddTextPrinterParameterized3(WIN_HUD, FONT_NORMAL, 70, 1, sTextColor_Normal, TEXT_SKIP_DRAW, sText_Combo);
    AddTextPrinterParameterized3(WIN_HUD, FONT_NORMAL, 140, 1, sTextColor_Normal, TEXT_SKIP_DRAW, sText_Sales);
    AddTextPrinterParameterized3(WIN_HUD, FONT_NORMAL, 214, 1, sTextColor_Normal, TEXT_SKIP_DRAW, sText_Yen);
    for (i = 0; i < HUD_COUNT; i++)
        DrawHudNumber(game, i);
    PutWindowTilemap(WIN_HUD);
    CopyWindowToVram(WIN_HUD, COPYWIN_FULL);
}

// 変わった数字を1つだけ描く。描いたら TRUE。
static bool32 UpdateHud(const struct SushiGame *game)
{
    if (sRender->lastOrderShown != SushiLogic_LastOrderPassed(game))
        DrawTimeLabel(game, TRUE);
    else if (sRender->lastSales != SushiLogic_TotalSales(&game->stats))
        DrawHudNumber(game, HUD_SALES);
    else if (sRender->lastCombo != game->stats.combo)
        DrawHudNumber(game, HUD_COMBO);
    else if (sRender->lastSeconds != SushiLogic_SecondsLeft(game))
        DrawHudNumber(game, HUD_TIME);
    else
        return FALSE;
    return TRUE;
}

// 1行目と2行目は別のフレームに描く（1フレームの処理時間を抑えるため）
static void ShowMessage(const u8 *line1)
{
    FillWindowPixelBuffer(WIN_MESSAGE, PIXEL_FILL(1));
    AddTextPrinterParameterized3(WIN_MESSAGE, FONT_NORMAL, 8, 1, sTextColor_Accent, TEXT_SKIP_DRAW, line1);
    PutWindowTilemap(WIN_MESSAGE);
    CopyWindowToVram(WIN_MESSAGE, COPYWIN_FULL);
}

static void ShowMessageHelp(const u8 *line2)
{
    AddTextPrinterParameterized3(WIN_MESSAGE, FONT_NORMAL, 8, 17, sTextColor_Normal, TEXT_SKIP_DRAW, line2);
    CopyWindowToVram(WIN_MESSAGE, COPYWIN_GFX);
}

static void ShowVoiceMode(u32 voiceMode)
{
    sRender->lastVoiceMode = voiceMode;
    FillWindowPixelBuffer(WIN_VOICE, PIXEL_FILL(1));
    AddTextPrinterParameterized3(WIN_VOICE, FONT_NORMAL, 8, 1, sTextColor_Normal, TEXT_SKIP_DRAW, sText_VoiceModes[voiceMode]);
    PutWindowTilemap(WIN_VOICE);
    CopyWindowToVram(WIN_VOICE, COPYWIN_FULL);
}

static void HideMessage(void)
{
    ClearWindowTilemap(WIN_VOICE);
    ClearWindowTilemap(WIN_MESSAGE);
    CopyWindowToVram(WIN_MESSAGE, COPYWIN_MAP);
}

// ---------------- スプライト ----------------
static u8 MakeSprite(const struct SpriteTemplate *template, s16 x, s16 y, u8 subpriority)
{
    return CreateSprite(template, x, y, subpriority);
}

static void SetFrame(u8 spriteId, u8 anim)
{
    if (spriteId < MAX_SPRITES)
        StartSpriteAnimIfDifferent(&gSprites[spriteId], anim);
}

static void SetVisible(u8 spriteId, bool32 visible)
{
    if (spriteId < MAX_SPRITES)
        gSprites[spriteId].invisible = !visible;
}

static void SetPos(u8 spriteId, s16 x, s16 y)
{
    if (spriteId < MAX_SPRITES)
    {
        gSprites[spriteId].x = x;
        gSprites[spriteId].y = y;
    }
}

static u8 GaugeLevel(u32 value, u32 max)
{
    if (max == 0)
        return 0;
    return (value * GAUGE_LEVELS + max - 1) / max;
}

// 客のスプライトは3つだけ作り、来店のたびに絵とパレットを差し替える。
// 6種の見た目のパレットは開始時に読み込んでおくので、営業中に確保や解放は起きない。
static void SetCustomerLook(u8 spriteId, u32 look)
{
    const struct ObjectEventGraphicsInfo *info = GetObjectEventGraphicsInfo(sCustomerGfx[look]);
    struct Sprite *sprite;

    if (spriteId >= MAX_SPRITES)
        return;
    sprite = &gSprites[spriteId];
    sprite->images = info->images;
    sprite->oam.paletteNum = IndexOfSpritePaletteTag(info->paletteTag);
    // 見た目ごとに絵の大きさが違う（小さな女の子だけ 16x16、ほかは 16x32）。Phase 5C までは 16x32 のまま出していたので、
    // 16x16 の絵の下に次のこまと前の客の絵の残りが重なっていた。形を絵に合わせ、足元の高さをそろえる。
    sprite->oam.shape = info->oam->shape;
    sprite->oam.size = info->oam->size;
    CalcCenterToCornerVec(sprite, info->oam->shape, info->oam->size, sprite->oam.affineMode);
    sprite->y = CUSTOMER_Y + (32 - info->height) / 2;
}

static void CreateCustomerSprites(void)
{
    const struct ObjectEventGraphicsInfo *info = GetObjectEventGraphicsInfo(sCustomerGfx[0]);
    u32 i;

    for (i = 0; i < SUSHI_LOOK_COUNT; i++)
        LoadObjectEventPalette(GetObjectEventGraphicsInfo(sCustomerGfx[i])->paletteTag);
    // CreateObjectGraphicsSprite は中で Alloc を使い、失敗すると停止画面になるので、雛形を自前で用意する
    sRender->customerTemplate.tileTag = TAG_NONE;
    sRender->customerTemplate.paletteTag = info->paletteTag;
    sRender->customerTemplate.oam = info->oam;
    sRender->customerTemplate.anims = info->anims;
    sRender->customerTemplate.images = info->images;
    sRender->customerTemplate.affineAnims = gDummySpriteAffineAnimTable;
    sRender->customerTemplate.callback = SpriteCallbackDummy;
    for (i = 0; i < SUSHI_SEATS; i++)
    {
        sRender->customer[i] = CreateSprite(&sRender->customerTemplate, SEAT_X(i), CUSTOMER_Y, 4);
        if (sRender->customer[i] < MAX_SPRITES)
            gSprites[sRender->customer[i]].oam.priority = 2;
    }
}

// その日に使えない食材（まだ買っていない材料）を暗く描く（Phase 6C）。位置と大きさは変えない。
// 暗いパレットは、使えない食材があるときだけ読む。全部使える営業（スコアアタック）の資源は Phase 6B と同じ。
static void SetLockedIngredients(const struct SushiGame *game)
{
    u16 dark[16];
    struct SpritePalette palette = { dark, TAG_FOOD_DARK };
    u32 i, paletteNum;

    for (i = 0; i < SUSHI_ING_COUNT; i++)
    {
        if (!SushiLogic_IngredientAvailable(game, i))
            break;
    }
    if (i == SUSHI_ING_COUNT)
        return;
    // 灰色にして明るさを4割ほどに落とす（0番は透明なのでそのまま）
    for (i = 0; i < 16; i++)
    {
        u32 c = sFood_Pal[i];
        u32 gray = (((c & 0x1F) + ((c >> 5) & 0x1F) + ((c >> 10) & 0x1F)) / 3) * 2 / 5;

        dark[i] = i == 0 ? c : RGB(gray, gray, gray + 2 > 31 ? 31 : gray + 2);
    }
    paletteNum = LoadSpritePalette(&palette);
    if (paletteNum >= 16)
        return;   // 読めなければ、いつもの色のまま（操作は SushiLogic 側で止まる）
    for (i = 0; i < SUSHI_ING_COUNT; i++)
    {
        if (!SushiLogic_IngredientAvailable(game, i) && sRender->ingredient[i] < MAX_SPRITES)
            gSprites[sRender->ingredient[i]].oam.paletteNum = paletteNum;
    }
}

static void CreateSprites(const struct SushiGame *game)
{
    u32 i, j;

    CreateCustomerSprites();
    for (i = 0; i < SUSHI_SEATS; i++)
    {
        sRender->bubble[i] = MakeSprite(&sTemplate_Bubble, SEAT_X(i), BUBBLE_Y, 10);
        for (j = 0; j < SUSHI_MAX_ORDER; j++)
            sRender->order[i][j] = MakeSprite(&sTemplate_Sushi, SEAT_X(i), ORDER_Y, 2);
        sRender->patience[i] = MakeSprite(&sTemplate_Gauge, PATIENCE_X(i), PATIENCE_Y, 2);
    }
    for (i = 0; i < SUSHI_COOK_SLOTS; i++)
    {
        sRender->cookSushi[i] = MakeSprite(&sTemplate_Sushi, COOK_X(i), COOK_Y, 3);
        sRender->cookGauge[i] = MakeSprite(&sTemplate_Gauge, COOK_X(i), COOK_GAUGE_Y, 3);
    }
    for (i = 0; i < SUSHI_PLATES; i++)
        sRender->plateSushi[i] = MakeSprite(&sTemplate_Sushi, PLATE_X(i), PLATE_Y, 3);
    for (i = 0; i < SUSHI_ING_COUNT; i++)
    {
        sRender->ingredient[i] = MakeSprite(&sTemplate_Ingredient, INGREDIENT_X(i), INGREDIENT_Y, 3);
        SetFrame(sRender->ingredient[i], i);
    }
    SetLockedIngredients(game);
    sRender->cursor = MakeSprite(&sTemplate_Cursor, INGREDIENT_X(0), INGREDIENT_Y, 0);
    sRender->heldArrow = MakeSprite(&sTemplate_Cursor, PLATE_X(0), PLATE_Y - 18, 0);
    SetFrame(sRender->heldArrow, CURSOR_ANIM_ARROW);
    sRender->holdGauge = MakeSprite(&sTemplate_Gauge, COOK_X(0), HOLD_GAUGE_Y, 1);
    sRender->fullLabel = MakeSprite(&sTemplate_Gauge, PLATE_X(1), FULL_LABEL_Y, 2);
    SetFrame(sRender->fullLabel, GAUGE_ANIM_FULL);
}

static void SetOffset(u8 spriteId, s16 x2, s16 y2)
{
    if (spriteId < MAX_SPRITES)
    {
        gSprites[spriteId].x2 = x2;
        gSprites[spriteId].y2 = y2;
    }
}

// 来店・退店で席とのれんの間を動く距離
#define WALK_DISTANCE 14

static void DrawSeat(const struct SushiGame *game, u32 i, u8 heldKind)
{
    const struct SushiCustomer *c = &game->seat[i];
    bool32 waiting = c->state == SUSHI_SEAT_WAITING;
    bool32 reacting = c->state == SUSHI_SEAT_COMPLETED || c->state == SUSHI_SEAT_TIMED_OUT;
    s32 j, count = c->orderCount;

    SetVisible(sRender->customer[i], c->state != SUSHI_SEAT_EMPTY);
    SetVisible(sRender->bubble[i], waiting || reacting);
    // ゲージの場所は、会計の演出中はスピードボーナスの札に使う
    SetVisible(sRender->patience[i], waiting || (c->state == SUSHI_SEAT_COMPLETED && c->speedBonus > 0));
    if (c->state == SUSHI_SEAT_COMPLETED)
        SetFrame(sRender->patience[i], GAUGE_ANIM_FAST);
    if (c->state != SUSHI_SEAT_EMPTY)
    {
        SetCustomerLook(sRender->customer[i], c->look);
        if (sRender->customer[i] < MAX_SPRITES)
            StartSpriteAnim(&gSprites[sRender->customer[i]], c->state == SUSHI_SEAT_ARRIVING ? ANIM_STD_GO_SOUTH
                                                           : c->state == SUSHI_SEAT_LEAVING ? ANIM_STD_GO_NORTH
                                                           : ANIM_STD_FACE_SOUTH);
        SetOffset(sRender->customer[i], 0, 0);
    }
    for (j = 0; j < SUSHI_MAX_ORDER; j++)
    {
        u8 id = sRender->order[i][j];

        if (reacting)
        {
            // 会計済みは音符、時間切れは怒りの印を吹き出しに出す
            SetVisible(id, j == 0);
            SetFrame(id, c->state == SUSHI_SEAT_COMPLETED ? SUSHI_ANIM_HAPPY : SUSHI_ANIM_ANGRY);
            SetPos(id, SEAT_X(i), ORDER_Y);
            SetOffset(id, 0, 0);
            continue;
        }
        SetVisible(id, waiting && j < count);
        if (!waiting || j >= count)
            continue;
        // 3個まで中央揃えで18px間隔
        SetPos(id, SEAT_X(i) + (2 * j - (count - 1)) * 9, ORDER_Y);
        if (c->servedMask & (1 << j))
        {
            SetFrame(id, SUSHI_ANIM_SERVED(c->order[j]));
            SetOffset(id, 0, 0);
        }
        else
        {
            SetFrame(id, c->order[j]);
            SetOffset(id, 0, c->order[j] == heldKind ? -2 : 0); // 持っている鮨を待っている注文を少し持ち上げる
        }
    }
}

static void UpdateCustomers(const struct SushiGame *game, bool32 force)
{
    u8 heldKind = (game->phase == SUSHI_PHASE_PLAYING && game->focus == SUSHI_FOCUS_SEAT) ? game->plate[game->plateCursor] : SUSHI_KIND_NONE;
    u32 i;

    for (i = 0; i < SUSHI_SEATS; i++)
    {
        const struct SushiCustomer *c = &game->seat[i];
        u32 signature = c->state | (c->servedMask << 4) | (heldKind << 8) | (c->visitId << 16);

        if (force || signature != sRender->seatSignature[i])
        {
            sRender->seatSignature[i] = signature;
            DrawSeat(game, i, heldKind);
        }
        switch (c->state)
        {
        case SUSHI_SEAT_ARRIVING:
            SetOffset(sRender->customer[i], 0, -(s16)(c->timer * WALK_DISTANCE / SUSHI_ARRIVE_FRAMES));
            break;
        case SUSHI_SEAT_WAITING:
            SetFrame(sRender->patience[i], GaugeLevel(c->patience, c->patienceMax));
            SetOffset(sRender->customer[i], sRender->shake[i] == 0 ? 0 : (sRender->shake[i] & 4) ? 2 : -2, 0);
            break;
        case SUSHI_SEAT_COMPLETED:
            SetOffset(sRender->customer[i], 0, (c->timer & 8) ? -2 : 0);
            break;
        case SUSHI_SEAT_TIMED_OUT:
            SetOffset(sRender->customer[i], (c->timer & 2) ? 1 : -1, 0);
            break;
        case SUSHI_SEAT_LEAVING:
            SetOffset(sRender->customer[i], 0, (s16)(c->timer * WALK_DISTANCE / SUSHI_LEAVE_FRAMES) - WALK_DISTANCE);
            break;
        }
    }
}

static void TickDown(u8 *timer)
{
    if (*timer > 0)
        (*timer)--;
}

// イベントから演出を始め、営業中だけ進める。休憩・終了中は点滅を止めて必ず見える状態にする。
static void UpdateEffects(const struct SushiGame *game)
{
    u32 i;

    if (game->phase != SUSHI_PHASE_PLAYING)
    {
        sRender->cookBlink = 0;
        sRender->shariBlink = 0;
        for (i = 0; i < SUSHI_COOK_SLOTS; i++)
            sRender->cookPop[i] = 0;
        for (i = 0; i < SUSHI_PLATES; i++)
            sRender->platePop[i] = 0;
        for (i = 0; i < SUSHI_SEATS; i++)
            sRender->shake[i] = 0;
        return;
    }
    TickDown(&sRender->cookBlink);
    TickDown(&sRender->shariBlink);
    for (i = 0; i < SUSHI_COOK_SLOTS; i++)
    {
        TickDown(&sRender->cookPop[i]);
        if ((game->eventDoneSlots | game->eventSlots) & (1 << i))
            sRender->cookPop[i] = FX_POP_FRAMES;
    }
    for (i = 0; i < SUSHI_PLATES; i++)
    {
        TickDown(&sRender->platePop[i]);
        if (game->eventPlates & (1 << i))
            sRender->platePop[i] = FX_POP_FRAMES;
    }
    for (i = 0; i < SUSHI_SEATS; i++)
        TickDown(&sRender->shake[i]);
    if (game->events & SUSHI_EV_SERVE_WRONG)
        sRender->shake[game->eventArg2] = FX_SHAKE_FRAMES;
    if (game->events & SUSHI_EV_NO_SLOT)
        sRender->cookBlink = FX_BLINK_FRAMES;
    if (game->events & SUSHI_EV_NO_SHARI)
        sRender->shariBlink = FX_BLINK_FRAMES;
}

static s16 PopOffset(u8 timer)
{
    return -(s16)((timer + 1) / 2);
}

static void UpdateKitchen(const struct SushiGame *game)
{
    // 長押し中は、捨てる対象の品だけを左右に揺らす
    bool32 holding = game->holdFrames > 0 && game->holdHasItem;
    s16 shake = (game->holdFrames & 2) ? 1 : -1;
    u32 i;

    for (i = 0; i < SUSHI_COOK_SLOTS; i++)
    {
        const struct SushiCookSlot *slot = &game->cook[i];
        bool32 target = holding && game->focus == SUSHI_FOCUS_COOK && game->cookCursor == i;
        s16 y2 = PopOffset(sRender->cookPop[i]);

        SetVisible(sRender->cookSushi[i], slot->state != SUSHI_COOK_EMPTY && !(sRender->cookBlink & 4));
        SetFrame(sRender->cookSushi[i], slot->state == SUSHI_COOK_SHARI ? 0 : slot->kind);
        SetVisible(sRender->cookGauge[i], slot->state == SUSHI_COOK_COOKING || slot->state == SUSHI_COOK_DONE);
        if (slot->state == SUSHI_COOK_COOKING)
        {
            SetFrame(sRender->cookGauge[i], GaugeLevel(slot->timerMax - slot->timer, slot->timerMax));
            y2 = (slot->timer & 4) ? -1 : 0; // 握っている間の小さな動き（調理が止まれば止まる）
        }
        else if (slot->state == SUSHI_COOK_DONE)
        {
            SetFrame(sRender->cookGauge[i], GAUGE_ANIM_OK);
        }
        SetOffset(sRender->cookSushi[i], target ? shake : 0, y2);
    }
    for (i = 0; i < SUSHI_PLATES; i++)
    {
        bool32 target = holding && game->focus == SUSHI_FOCUS_PLATE && game->plateCursor == i;

        SetVisible(sRender->plateSushi[i], game->plate[i] != SUSHI_KIND_NONE);
        SetFrame(sRender->plateSushi[i], game->plate[i]);
        SetOffset(sRender->plateSushi[i], target ? shake : 0, PopOffset(sRender->platePop[i]));
    }
    // 休憩・閉店の文言の枠と重なるので、営業中だけ出す
    SetVisible(sRender->fullLabel, game->phase == SUSHI_PHASE_PLAYING && SushiLogic_PlatesFull(game));
    SetVisible(sRender->ingredient[SUSHI_ING_SHARI], !(sRender->shariBlink & 4));

    // 捨てるまでの残り。満タンから減っていき、空になると捨てる
    SetVisible(sRender->holdGauge, holding);
    if (holding)
    {
        SetPos(sRender->holdGauge, game->focus == SUSHI_FOCUS_COOK ? COOK_X(game->cookCursor) : PLATE_X(game->plateCursor), HOLD_GAUGE_Y);
        SetFrame(sRender->holdGauge, GaugeLevel(SUSHI_DISCARD_HOLD_FRAMES - game->holdFrames, SUSHI_DISCARD_HOLD_FRAMES));
    }
}

static void UpdateCursor(const struct SushiGame *game)
{
    s16 x, y;

    switch (game->focus)
    {
    default:
    case SUSHI_FOCUS_INGREDIENT:
        x = INGREDIENT_X(game->ingredientCursor);
        y = INGREDIENT_Y;
        break;
    case SUSHI_FOCUS_PLATE:
        x = PLATE_X(game->plateCursor);
        y = PLATE_Y + 2;
        break;
    case SUSHI_FOCUS_COOK:
        x = COOK_X(game->cookCursor);
        y = COOK_Y + 4;
        break;
    case SUSHI_FOCUS_SEAT:
        x = SEAT_X(game->seatCursor);
        y = CUSTOMER_Y;
        break;
    }
    bool32 showSelection = game->phase == SUSHI_PHASE_PLAYING;

    SetPos(sRender->cursor, x, y);
    SetVisible(sRender->cursor, showSelection);
    // 営業中に客席を選んでいる間だけ、持っている皿に矢印を出す
    SetPos(sRender->heldArrow, PLATE_X(game->plateCursor), PLATE_Y - 20);
    SetVisible(sRender->heldArrow, showSelection && game->focus == SUSHI_FOCUS_SEAT);
}

// ---------------- 公開関数 ----------------
bool32 SushiRender_Init(const struct SushiGame *game)
{
    // Alloc・InitWindows は失敗すると停止画面になる。戻り値で失敗がわかる Unchecked 版を使い、
    // FALSE を返したら呼び出し側が SushiRender_Free で途中までの確保を解放する。
    sRender = AllocZeroedUnchecked(sizeof(*sRender));
    if (sRender == NULL)
        return FALSE;
    sRender->sceneTilemap = AllocZeroedUnchecked(BG_SCREEN_SIZE);
    if (sRender->sceneTilemap == NULL)
        return FALSE;

    ResetBgsAndClearDma3BusyFlags(0);
    InitBgsFromTemplates(0, sBgTemplates, ARRAY_COUNT(sBgTemplates));
    SetBgTilemapBuffer(BG_SCENE, sRender->sceneTilemap);
    sRender->windowsInitialized = TRUE; // 途中で失敗しても、作れた分は FreeAllWindowBuffers が解放する
    if (!InitWindowsUnchecked(sWindowTemplates))
        return FALSE;
    DeactivateAllTextPrinters();

    LoadBgTiles(BG_SCENE, sBgTiles_Gfx, sizeof(sBgTiles_Gfx), 0);
    LoadPalette(sBgTiles_Pal, BG_PLTT_ID(0), PLTT_SIZE_4BPP);
    LoadPalette(sText_Pal, BG_PLTT_ID(TEXT_PAL), PLTT_SIZE_4BPP);
    BuildScene();

    LoadSpriteSheets(sSpriteSheets);
    LoadSpritePalettes(sSpritePalettes);
    CreateSprites(game);

    sRender->lastPhase = game->phase;
    DrawHud(game);
    UpdateCustomers(game, TRUE);
    UpdateKitchen(game);
    UpdateCursor(game);

    SetGpuReg(REG_OFFSET_BLDCNT, 0);
    SetGpuReg(REG_OFFSET_BLDALPHA, 0);
    SetGpuReg(REG_OFFSET_BLDY, 0);
    SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_OBJ_1D_MAP | DISPCNT_OBJ_ON);
    ShowBg(BG_TEXT);
    ShowBg(BG_SCENE);
    return TRUE;
}

void SushiRender_Update(const struct SushiGame *game, u32 voiceMode)
{
    if (sRender == NULL)
        return;

    // 重い描画（明暗の切り替え・HUD の数字・文言）は、1フレームに1つまで。
    if (game->phase != sRender->lastPhase)
    {
        sRender->messageStep = (game->phase == SUSHI_PHASE_PAUSED || game->phase == SUSHI_PHASE_CLOSED) ? MESSAGE_TITLE : MESSAGE_DONE;
        if (game->phase == SUSHI_PHASE_PAUSED)
        {
            // 文字用パレット以外を暗くする
            BlendPalettes(PALETTES_ALL & ~(1 << TEXT_PAL), SUSHI_PAUSED_BLEND, RGB_BLACK);
        }
        else if (game->phase == SUSHI_PHASE_PLAYING)
        {
            BlendPalettes(PALETTES_ALL & ~(1 << TEXT_PAL), 0, RGB_BLACK);
            HideMessage();
        }
        else if (game->phase == SUSHI_PHASE_CLOSED)
        {
            BlendPalettes(PALETTES_ALL & ~(1 << TEXT_PAL), SUSHI_CLOSED_BLEND, RGB_BLACK);
        }
        sRender->lastPhase = game->phase;
    }
    else if (UpdateHud(game))
    {
    }
    else if (sRender->messageStep == MESSAGE_TITLE)
    {
        bool32 paused = game->phase == SUSHI_PHASE_PAUSED;

        ShowMessage(paused ? sText_Paused : sText_Closed);
        sRender->messageStep = paused ? MESSAGE_HELP : MESSAGE_DONE;
    }
    else if (sRender->messageStep == MESSAGE_HELP)
    {
        ShowMessageHelp(sText_PauseHelp);
        sRender->messageStep = MESSAGE_VOICE;
    }
    else if (sRender->messageStep == MESSAGE_VOICE
          || (game->phase == SUSHI_PHASE_PAUSED && sRender->messageStep == MESSAGE_DONE && voiceMode != sRender->lastVoiceMode))
    {
        ShowVoiceMode(voiceMode);
        sRender->messageStep = MESSAGE_DONE;
    }
    else if (SushiLogic_CanClose(game) && !sRender->closeHelpShown)
    {
        // 閉店の案内は、退出できるようになってから出す
        ShowMessageHelp(sText_ClosedHelp);
        sRender->closeHelpShown = TRUE;
    }

    UpdateEffects(game);
    UpdateCustomers(game, FALSE);
    UpdateKitchen(game);
    UpdateCursor(game);
}

// ---------------- ほかの画面で使う絵（Phase 5C） ----------------
static const struct SpriteTemplate *const sIconTemplates[SUSHI_ICON_COUNT] =
{
    [SUSHI_ICON_INGREDIENT] = &sTemplate_Ingredient,
    [SUSHI_ICON_SUSHI]      = &sTemplate_Sushi,
    [SUSHI_ICON_GAUGE]      = &sTemplate_Gauge,
    [SUSHI_ICON_BUBBLE]     = &sTemplate_Bubble,
    [SUSHI_ICON_CURSOR]     = &sTemplate_Cursor,
};

void SushiRender_LoadIcons(void)
{
    LoadSpriteSheets(sSpriteSheets);
    LoadSpritePalettes(sSpritePalettes);
}

u8 SushiRender_CreateIcon(u32 icon, u32 frame, s16 x, s16 y)
{
    u8 spriteId;

    if (icon >= SUSHI_ICON_COUNT)
        return MAX_SPRITES;
    spriteId = MakeSprite(sIconTemplates[icon], x, y, 0);
    if (spriteId < MAX_SPRITES)
    {
        gSprites[spriteId].oam.priority = 0;
        SetFrame(spriteId, frame);
    }
    return spriteId;
}

void SushiRender_Free(void)
{
    if (sRender == NULL)
        return;
    // スプライト・パレット・OBJタイルは個別に消さず、まとめて初期化する。
    ResetSpriteData();
    FreeAllSpritePalettes();
    if (sRender->windowsInitialized)
        FreeAllWindowBuffers();
    UnsetBgTilemapBuffer(BG_SCENE);
    FREE_AND_SET_NULL(sRender->sceneTilemap);
    FREE_AND_SET_NULL(sRender);
}
