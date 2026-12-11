#include "global.h"
#include "bg.h"
#include "field_weather.h"
#include "gpu_regs.h"
#include "main.h"
#include "malloc.h"
#include "menu.h"
#include "menu_helpers.h"
#include "overworld.h"
#include "palette.h"
#include "random.h"
#include "scanline_effect.h"
#include "script.h"
#include "sprite.h"
#include "task.h"
#include "text.h"
#include "window.h"
#include "constants/rgb.h"
#include "sushi/sushi_minigame.h"
#include "sushi/sushi_logic.h"
#include "sushi/sushi_render.h"
#include "sushi/sushi_sound.h"

// 鮨屋ミニゲームの画面（CB2）。
// 1フレームの流れ: 入力を読む → SushiLogic_Step を1回 → 描画・音がイベントを読む → エンジン共通処理。
// 確保（ヒープ・BG・Window・スプライト・パレット）は SushiRender_Init / SushiMinigame_Free に集約する。

enum
{
    STATE_SETUP_RESET,
    STATE_SETUP_SPRITES,
    STATE_SETUP_LOAD,
    STATE_SETUP_START,
    STATE_FADE_IN,
    STATE_RUN,
    STATE_FADE_OUT,
    STATE_FREE,
};

struct SushiMinigame
{
    struct SushiGame game;
    u8 state;
};

static EWRAM_DATA struct SushiMinigame *sSushi = NULL;

static void CB2_SushiMinigame(void);
static void VBlankCB_SushiMinigame(void);
static void Task_WaitFadeThenStart(u8 taskId);
static void SushiMinigame_Free(void);

// ---------------- 入口 ----------------
// special StartSushiMinigame（waitstate付き）から呼ばれる。終了後はスクリプトに戻る。
void StartSushiMinigame(void)
{
    LockPlayerFieldControls();
    FadeScreen(FADE_TO_BLACK, 0);
    CreateTask(Task_WaitFadeThenStart, 10);
}

static void Task_WaitFadeThenStart(u8 taskId)
{
    if (!gPaletteFade.active)
    {
        CleanupOverworldWindowsAndTilemaps();
        gMain.savedCallback = CB2_ReturnToFieldContinueScript;
        SetMainCallback2(CB2_StartSushiMinigame);
        DestroyTask(taskId);
    }
}

void CB2_StartSushiMinigame(void)
{
    sSushi = AllocZeroedUnchecked(sizeof(*sSushi)); // AllocZeroed は失敗すると停止画面になる
    if (sSushi == NULL)
    {
        SetMainCallback2(gMain.savedCallback);
        return;
    }
    sSushi->state = STATE_SETUP_RESET;
    SetMainCallback2(CB2_SushiMinigame);
}

// ---------------- 入力 ----------------
// L=A 設定の読み替えを避けるため、生の入力（heldKeysRaw）を使う。
static u16 ReadSushiKeys(void)
{
    u16 raw = gMain.heldKeysRaw;
    u16 keys = 0;

    if (raw & A_BUTTON)     keys |= SUSHI_KEY_A;
    if (raw & B_BUTTON)     keys |= SUSHI_KEY_B;
    if (raw & SELECT_BUTTON) keys |= SUSHI_KEY_SELECT;
    if (raw & START_BUTTON) keys |= SUSHI_KEY_START;
    if (raw & DPAD_RIGHT)   keys |= SUSHI_KEY_RIGHT;
    if (raw & DPAD_LEFT)    keys |= SUSHI_KEY_LEFT;
    if (raw & DPAD_UP)      keys |= SUSHI_KEY_UP;
    if (raw & DPAD_DOWN)    keys |= SUSHI_KEY_DOWN;
    if (raw & R_BUTTON)     keys |= SUSHI_KEY_R;
    if (raw & L_BUTTON)     keys |= SUSHI_KEY_L;
    return keys;
}

static u32 ChooseSeed(void)
{
    if (SUSHI_FIXED_SEED != 0)
        return SUSHI_FIXED_SEED;
    // 本編の乱数は、読むだけで進めない（写しから1つ取り出す）。
    rng_value_t copy = gRngValue;

    return LocalRandom32(&copy);
}

// ---------------- メインループ ----------------
static void RunEngine(void)
{
    RunTasks();
    AnimateSprites();
    BuildOamBuffer();
    DoScheduledBgTilemapCopiesToVram();
    UpdatePaletteFade();
}

static void CB2_SushiMinigame(void)
{
    switch (sSushi->state)
    {
    case STATE_SETUP_RESET:
        SetVBlankCallback(NULL);
        SetVBlankHBlankCallbacksToNull();
        ResetVramOamAndBgCntRegs();
        ResetAllBgsCoordinates();
        ScanlineEffect_Stop();
        sSushi->state++;
        break;
    case STATE_SETUP_SPRITES:
        ResetPaletteFade();
        ResetSpriteData();
        ResetTasks();
        FreeAllSpritePalettes();
        sSushi->state++;
        break;
    case STATE_SETUP_LOAD:
        SushiLogic_Init(&sSushi->game, ChooseSeed());
        if (!SushiRender_Init(&sSushi->game))
        {
            // メモリ不足など。確保済みのものを解放してフィールドへ戻る。
            sSushi->state = STATE_FREE;
            break;
        }
        sSushi->state++;
        break;
    case STATE_SETUP_START:
        BlendPalettes(PALETTES_ALL, 16, RGB_BLACK);
        BeginNormalPaletteFade(PALETTES_ALL, 0, 16, 0, RGB_BLACK);
        EnableInterrupts(INTR_FLAG_VBLANK);
        SushiSound_Begin();
        SetVBlankCallback(VBlankCB_SushiMinigame);
        sSushi->state++;
        break;
    case STATE_FADE_IN:
        RunEngine();
        if (!gPaletteFade.active)
        {
            SushiSound_PlayVoice(SUSHI_VOICE_IRASSHAI);
            sSushi->state++;
        }
        return;
    case STATE_RUN:
        SushiLogic_Step(&sSushi->game, ReadSushiKeys());
        SushiRender_Update(&sSushi->game);
        SushiSound_HandleEvents(&sSushi->game);
        RunEngine();
        if (sSushi->game.phase == SUSHI_PHASE_EXIT)
        {
            BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
            sSushi->state++;
        }
        return;
    case STATE_FADE_OUT:
        RunEngine();
        if (!gPaletteFade.active)
            sSushi->state++;
        return;
    case STATE_FREE:
        SushiMinigame_Free();
        SetMainCallback2(gMain.savedCallback);
        return;
    }
}

static void VBlankCB_SushiMinigame(void)
{
    LoadOam();
    ProcessSpriteCopyRequests();
    TransferPlttBuffer();
}

static void SushiMinigame_Free(void)
{
    SetVBlankCallback(NULL);
    SushiSound_End();
    SushiRender_Free();
    ResetTasks();
    FREE_AND_SET_NULL(sSushi);
}
