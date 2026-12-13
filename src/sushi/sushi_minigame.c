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
#include "sound.h"
#include "sprite.h"
#include "task.h"
#include "text.h"
#include "window.h"
#include "constants/rgb.h"
#include "constants/songs.h"
#include "sushi/sushi_minigame.h"
#include "sushi/sushi_logic.h"
#include "sushi/sushi_render.h"
#include "sushi/sushi_difficulty_screen.h"
#include "sushi/sushi_help_screen.h"
#include "sushi/sushi_result_screen.h"
#include "sushi/sushi_sound.h"
#include "sushi/sushi_shop.h"

// 鮨屋ミニゲームの画面（CB2）。
// 1フレームの流れ: 入力を読む → SushiLogic_Step を1回 → 描画・音がイベントを読む → エンジン共通処理。
// 画面は（操作案内 →）難易度 → 営業 → 成績 →（もういちど: 営業 / なんいどを かえる: 難易度 / おみせをでる）。
// 操作案内は、起動してから初めて入店したときに出す。難易度の画面の SELECT でいつでも見られる（Phase 5C）。
// どの画面も同じ手順で切り替える: 暗くする → 前の画面を全て解放 → 次の画面を確保 → 明るくする。
// 確保（ヒープ・BG・Window・スプライト・パレット）は各画面の Init / Free に集約する。

enum
{
    STATE_SETUP_RESET,
    STATE_SETUP_SPRITES,
    STATE_SETUP_LOAD,
    STATE_SETUP_DRAW,
    STATE_SETUP_START,
    STATE_FADE_IN,
    STATE_RUN,
    STATE_FADE_OUT,
    STATE_FREE,
};

enum
{
    SCREEN_DIFFICULTY,  // 入店した直後と「なんいどを かえる」（Phase 5A）
    SCREEN_GAME,
    SCREEN_RESULT,
    SCREEN_EXIT,       // フィールドへ戻る
    SCREEN_HELP,       // 操作案内（Phase 5C）。閉じると難易度の画面へ
};

struct SushiMinigame
{
    struct SushiGame game;
    u8 state;
    u8 screen;
    u8 nextScreen;
    struct SushiSession session;
    struct SushiVoiceDirector voice;
    struct SushiReport result;
    struct SushiResultMenu menu;
    struct SushiDifficultyMenu difficultyMenu;
    struct SushiHelpMenu helpMenu;
    bool8 keepDifficultyCursor;   // 操作案内から戻ったときは、難易度の画面のカーソルを元の位置に戻す
    u32 shopTicket;               // 経営の形で始めた営業の番号（Phase 6A）。0 は無し
};

static EWRAM_DATA struct SushiMinigame *sSushi = NULL;
// 難易度ごとのハイスコアと、最後に選んだ難易度。店を出ても残し、電源断やリセットで消える（EWRAM は起動時に0になる）。
static EWRAM_DATA struct SushiRecord sRecord = {0};
// 店舗経営のデータ（Phase 6A）。sRecord とは別に持ち、スコアアタックのハイスコアとは混ぜない。同じく電源断とリセットで消える。
static EWRAM_DATA struct SushiShop sShop = {0};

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
    SushiRecord_Prepare(&sRecord);
    SushiSession_Init(&sSushi->session);
    if (SUSHI_SHOP_TEST_MODE)
    {
        SushiShop_Prepare(&sShop);
        sSushi->session.mode = SUSHI_MODE_SHOP;
    }
    SushiSession_SetDifficulty(&sSushi->session, &sRecord, sRecord.lastDifficulty);
    sSushi->screen = SushiRecord_ShouldShowHelp(&sRecord) ? SCREEN_HELP : SCREEN_DIFFICULTY;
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
    // 本編の乱数は、読むだけで進めない（写しから1つ取り出す）。
    rng_value_t copy = gRngValue;

    return SushiSession_NextSeed(&sSushi->session, LocalRandom32(&copy));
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

// 次の画面を用意する。FALSE なら確保に失敗した。
static bool32 LoadScreen(void)
{
    if (sSushi->screen == SCREEN_GAME)
    {
        u32 seed = ChooseSeed();

        SushiSound_Stop();
        SushiLogic_InitDifficulty(&sSushi->game, seed, sSushi->session.difficulty);
        // 経営の形では、営業ごとに番号を取る。もういちどでも新しい番号になり、前の番号は使えなくなる
        sSushi->shopTicket = sSushi->session.mode == SUSHI_MODE_SHOP ? SushiShop_BeginDay(&sShop) : 0;
        SushiVoice_Init(&sSushi->voice, seed);
        return SushiRender_Init(&sSushi->game);
    }
    if (sSushi->screen == SCREEN_DIFFICULTY)
    {
        SushiDifficultyMenu_Init(&sSushi->difficultyMenu, sSushi->keepDifficultyCursor ? sSushi->difficultyMenu.cursor : sSushi->session.difficulty);
        sSushi->keepDifficultyCursor = FALSE;
        return SushiDifficultyScreen_Init(&sRecord);
    }
    if (sSushi->screen == SCREEN_HELP)
    {
        // 営業はまだ用意しない（時間・客・乱数・肉声は動かない）
        SushiHelpMenu_Init(&sSushi->helpMenu);
        return SushiHelpScreen_Init();
    }
    SushiResultMenu_Init(&sSushi->menu);
    return SushiResultScreen_Init(&sSushi->result, &sRecord);
}

static void FreeScreen(void)
{
    SushiRender_Free();
    SushiResultScreen_Free();
    SushiDifficultyScreen_Free();
    SushiHelpScreen_Free();
}

// startBlend: いまの画面の暗さ（休憩・閉店の画面は少し暗い）
static void LeaveScreen(u32 nextScreen, u32 startBlend)
{
    sSushi->nextScreen = nextScreen;
    BeginNormalPaletteFade(PALETTES_ALL, 0, startBlend, 16, RGB_BLACK);
    sSushi->state = STATE_FADE_OUT;
}

static void RunGame(void)
{
    struct SushiGame *game = &sSushi->game;
    struct SushiSession *session = &sSushi->session;

    SushiLogic_Step(game, ReadSushiKeys());
    if (game->events & (SUSHI_EV_OPTION_PREV | SUSHI_EV_OPTION_NEXT))
    {
        SushiSession_ChangeVoiceMode(session, (game->events & SUSHI_EV_OPTION_NEXT) ? 1 : -1);
        if (!SushiVoice_ModeRule(session->voiceMode)->openClose && !SushiVoice_ModeRule(session->voiceMode)->serve)
            SushiSound_Stop();   // 「なし」にしたら、鳴っている声も止める
    }
    SushiRender_Update(game, session->voiceMode);
    SushiSound_HandleEvents(game);
    SushiSound_PlayVoice(SushiVoice_Step(&sSushi->voice, game, session->voiceMode, SushiSound_IsVoicePlaying()));
    RunEngine();
    if (game->phase != SUSHI_PHASE_EXIT)
        return;
    if (game->exitReason == SUSHI_EXIT_FINISHED)
    {
        SushiReport_Make(&sSushi->result, game);
        if (session->mode == SUSHI_MODE_SHOP)
        {
            // 経営の営業は、店にだけ反映する。スコアアタックのハイスコアには入れない
            sSushi->result.mode = SUSHI_MODE_SHOP;
            SushiShop_ApplyReport(&sShop, &sSushi->result, sSushi->shopTicket);
            sSushi->shopTicket = 0;
        }
        else
        {
            sSushi->result.newRecord = SushiRecord_Submit(&sRecord, &sSushi->result);
        }
        SushiSound_PlayVoice(SushiVoice_Close(&sSushi->voice, game, session->voiceMode));
        LeaveScreen(SCREEN_RESULT, SUSHI_CLOSED_BLEND);
    }
    else
    {
        // 途中の店じまい。店には何も反映しない
        SushiShop_CancelDay(&sShop, sSushi->shopTicket);
        sSushi->shopTicket = 0;
        LeaveScreen(SCREEN_EXIT, SUSHI_PAUSED_BLEND);
    }
}

static void RunResult(void)
{
    enum SushiMenuAction action = SushiResultMenu_Step(&sSushi->menu, ReadSushiKeys());

    SushiResultScreen_Update(&sSushi->menu);
    if (action != SUSHI_MENU_ACTION_NONE)
        PlaySE(SE_SELECT);
    RunEngine();
    if (action == SUSHI_MENU_ACTION_RETRY)
        LeaveScreen(SCREEN_GAME, 0);
    else if (action == SUSHI_MENU_ACTION_DIFFICULTY)
        LeaveScreen(SCREEN_DIFFICULTY, 0);
    else if (action == SUSHI_MENU_ACTION_LEAVE)
        LeaveScreen(SCREEN_EXIT, 0);
}

static void RunDifficulty(void)
{
    struct SushiDifficultyMenu *menu = &sSushi->difficultyMenu;
    enum SushiDifficultyAction action = SushiDifficultyMenu_Step(menu, ReadSushiKeys());

    SushiDifficultyScreen_Update(menu);
    if (action != SUSHI_DIFFICULTY_ACTION_NONE)
        PlaySE(SE_SELECT);
    RunEngine();
    if (action == SUSHI_DIFFICULTY_ACTION_DECIDE)
    {
        SushiSession_SetDifficulty(&sSushi->session, &sRecord, menu->cursor);
        LeaveScreen(SCREEN_GAME, 0);
    }
    else if (action == SUSHI_DIFFICULTY_ACTION_LEAVE)
    {
        LeaveScreen(SCREEN_EXIT, 0);
    }
    else if (action == SUSHI_DIFFICULTY_ACTION_HELP)
    {
        sSushi->keepDifficultyCursor = TRUE;
        LeaveScreen(SCREEN_HELP, 0);
    }
}

static void RunHelp(void)
{
    enum SushiHelpAction action = SushiHelpMenu_Step(&sSushi->helpMenu, ReadSushiKeys());

    SushiHelpScreen_Update(&sSushi->helpMenu);
    if (action != SUSHI_HELP_ACTION_NONE)
        PlaySE(SE_SELECT);
    RunEngine();
    if (action == SUSHI_HELP_ACTION_CLOSE)
    {
        // 閉じたら（最後まで読んでも、途中で閉じても）見たことにする。次の入店からは出さない
        SushiRecord_MarkHelpSeen(&sRecord);
        LeaveScreen(SCREEN_DIFFICULTY, 0);
    }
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
        // メモリ不足などのときは、確保済みのものを解放してフィールドへ戻る。
        sSushi->state = LoadScreen() ? STATE_SETUP_DRAW : STATE_FREE;
        break;
    case STATE_SETUP_DRAW:
        if (sSushi->screen == SCREEN_RESULT ? SushiResultScreen_DrawStep()
          : sSushi->screen == SCREEN_DIFFICULTY ? SushiDifficultyScreen_DrawStep(&sSushi->difficultyMenu)
          : sSushi->screen == SCREEN_HELP ? SushiHelpScreen_DrawStep(&sSushi->helpMenu)
          : TRUE)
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
            if (sSushi->screen == SCREEN_GAME)
                SushiSound_PlayVoice(SushiVoice_Open(&sSushi->voice, sSushi->session.voiceMode));
            sSushi->state++;
        }
        return;
    case STATE_RUN:
        if (sSushi->screen == SCREEN_GAME)
            RunGame();
        else if (sSushi->screen == SCREEN_DIFFICULTY)
            RunDifficulty();
        else if (sSushi->screen == SCREEN_HELP)
            RunHelp();
        else
            RunResult();
        return;
    case STATE_FADE_OUT:
        RunEngine();
        if (gPaletteFade.active)
            return;
        if (sSushi->nextScreen == SCREEN_EXIT)
        {
            sSushi->state = STATE_FREE;
            return;
        }
        SetVBlankCallback(NULL);
        FreeScreen();
        sSushi->screen = sSushi->nextScreen;
        sSushi->state = STATE_SETUP_RESET;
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
    FreeScreen();
    ResetTasks();
    FREE_AND_SET_NULL(sSushi);
}
