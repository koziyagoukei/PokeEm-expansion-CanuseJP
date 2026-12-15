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
#include "sushi/sushi_shop_save.h"
#include "save.h"
#include "sushi/sushi_shop_screen.h"
#include "sushi/sushi_flow.h"
#include "sushi/sushi_market_screen.h"

// 鮨屋ミニゲームの画面（CB2）。
// 1フレームの流れ: 入力を読む → SushiLogic_Step を1回 → 描画・音がイベントを読む → エンジン共通処理。
// 画面は（操作案内 →）モード選択 → 経営画面 または 難易度 → 営業 → 成績 → …。どの画面へ行くかは sushi_flow.c が決める（Phase 6B）。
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

// 画面の番号（Phase 6B から sushi_flow.h の enum SushiScreen）
#define SCREEN_DIFFICULTY SUSHI_SCREEN_DIFFICULTY
#define SCREEN_GAME       SUSHI_SCREEN_GAME
#define SCREEN_RESULT     SUSHI_SCREEN_RESULT
#define SCREEN_EXIT       SUSHI_SCREEN_EXIT
#define SCREEN_HELP       SUSHI_SCREEN_HELP
#define SCREEN_MODE       SUSHI_SCREEN_MODE
#define SCREEN_SHOP       SUSHI_SCREEN_SHOP
#define SCREEN_MARKET     SUSHI_SCREEN_MARKET
#define SCREEN_EQUIP      SUSHI_SCREEN_EQUIP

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
    // Phase 6B。Phase 6A までの項目の位置を変えないよう、末尾に置く。
    struct SushiFlow flow;
    struct SushiListMenu listMenu;   // モード選択と経営画面の選択肢
    u8 modeCursor;                   // モード選択に戻ったときのカーソル。入店したときは「けいえいモード」
    u8 shopCursor;                   // 経営画面に戻ったときのカーソル
    struct SushiResultShopInfo shopInfo;   // 経営の成績画面に出す資金と日
    // Phase 6C
    struct SushiMarketMenu marketMenu;     // 材料を買う画面の操作
    u8 marketCursor;                       // 材料を買う画面に戻ったときの行
    // Phase 6D。設備の画面は材料の画面の操作と描画を共用する（marketMenu の list で見分ける）
    u8 equipCursor;                        // 設備の画面に戻ったときの行
};

static EWRAM_DATA struct SushiMinigame *sSushi = NULL;
// 難易度ごとのハイスコアと、最後に選んだ難易度。店を出ても残し、電源断やリセットで消える（EWRAM は起動時に0になる）。
static EWRAM_DATA struct SushiRecord sRecord = {0};
// 店舗経営のデータ（Phase 6A）。sRecord とは別に持ち、スコアアタックのハイスコアとは混ぜない。
// Phase 6F: 店を変えるたびに、SaveBlock3 の保存ブロック（RAM）に詰め直す。ゲームの通常のレポートで、ほかのデータと一緒に残る。
// ここではフラッシュに書かない。レポートを書かずに電源を切ると、最後のレポートのときの店に戻る
static EWRAM_DATA struct SushiShop sShop = {0};
// 最後に読んだ（書いた）保存ブロックの写し。保存ブロックと違えば（レポートを読み込んだ、新しい冒険）店を読み直す
static EWRAM_DATA u8 sShopSynced[SUSHI_SHOP_SAVE_SIZE] = {0};

// 保存ブロックは SaveBlock3 の既存の項目の後ろ（28バイト目から80バイト）で、セクター0に付く部分（116バイト）に収まる
STATIC_ASSERT(offsetof(struct SaveBlock3, sushiShopSave) == 28, SushiShopSaveOffset);
STATIC_ASSERT(sizeof(((struct SaveBlock3 *)0)->sushiShopSave) == SUSHI_SHOP_SAVE_SIZE, SushiShopSaveSize);
STATIC_ASSERT(offsetof(struct SaveBlock3, sushiShopSave) + SUSHI_SHOP_SAVE_SIZE <= SAVE_BLOCK_3_CHUNK_SIZE, SushiShopSaveInFirstChunk);
STATIC_ASSERT(sizeof(struct SaveBlock3) == 28 + SUSHI_SHOP_SAVE_SIZE, SushiShopSaveNoPadding);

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
    SushiSession_SetDifficulty(&sSushi->session, &sRecord, sRecord.lastDifficulty);
    SushiFlow_Init(&sSushi->flow, SushiRecord_ShouldShowHelp(&sRecord));
    sSushi->modeCursor = SUSHI_MODE_ITEM_SHOP;
    sSushi->shopCursor = SUSHI_SHOP_ITEM_OPEN;
    sSushi->marketCursor = 1;   // サーモン（最初に買える材料）
    sSushi->screen = sSushi->flow.screen;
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
        struct SushiDifficultyParams params;

        SushiSound_Stop();
        // 経営の営業は、店の状態を合わせた営業の値で始める（Phase 6C: 注文に使う鮨は、いま解放済みのレシピ）。
        // 値を作れないとき（店のデータが壊れている）は、全部の鮨で始めることはせず、営業をやめてフィールドへ戻る
        if (sSushi->session.mode == SUSHI_MODE_SHOP)
        {
            if (!SushiShop_MakeParams(&sShop, sSushi->session.difficulty, &params))
                return FALSE;
            SushiLogic_InitWithParams(&sSushi->game, seed, sSushi->session.difficulty, &params);
        }
        else
        {
            SushiLogic_InitDifficulty(&sSushi->game, seed, sSushi->session.difficulty);
        }
        SushiVoice_Init(&sSushi->voice, seed);
        if (!SushiRender_Init(&sSushi->game))
            return FALSE;
        // 経営の形では、営業を始められたときに番号を取る。もういちどでも新しい番号になり、前の番号は使えなくなる
        sSushi->shopTicket = sSushi->session.mode == SUSHI_MODE_SHOP ? SushiShop_BeginDay(&sShop) : 0;
        return TRUE;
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
    if (sSushi->screen == SCREEN_MODE)
    {
        // セーブの店のデータが読めない（知らない版、壊れている）ときは、経営モードを選べない（Phase 6F）
        SushiListMenu_Init(&sSushi->listMenu, SUSHI_MODE_ITEM_COUNT, sSushi->modeCursor,
                           SushiShopSave_IsUsable(gSaveBlock3Ptr->sushiShopSave) ? 0 : 1 << SUSHI_MODE_ITEM_SHOP);
        return SushiShopScreen_Init(SUSHI_SHOP_SCREEN_MODE, &sShop);
    }
    if (sSushi->screen == SCREEN_SHOP)
    {
        // 営業の時間・客・乱数は動かさない。前回の成績がまだ無ければ「まえの せいせき」は選べない
        SushiListMenu_Init(&sSushi->listMenu, SUSHI_SHOP_ITEM_COUNT, sSushi->shopCursor, sShop.lastDay.valid ? 0 : 1 << SUSHI_SHOP_ITEM_VIEW);
        return SushiShopScreen_Init(SUSHI_SHOP_SCREEN_SHOP, &sShop);
    }
    if (sSushi->screen == SCREEN_MARKET)
    {
        SushiMarketMenu_Init(&sSushi->marketMenu, sSushi->marketCursor);
        return SushiMarketScreen_Init(&sShop, SUSHI_MARKET_LIST_RECIPES);
    }
    if (sSushi->screen == SCREEN_EQUIP)
    {
        SushiMarketMenu_InitList(&sSushi->marketMenu, SUSHI_MARKET_LIST_EQUIPMENT, sSushi->equipCursor);
        return SushiMarketScreen_Init(&sShop, SUSHI_MARKET_LIST_EQUIPMENT);
    }
    if (sSushi->flow.viewOnly)
    {
        // 前回の成績を見るだけ。店・ハイスコア・乱数・肉声には触れない
        if (!SushiShop_LastReport(&sShop, &sSushi->result))
            return FALSE;
        sSushi->shopInfo.kind = SUSHI_RESULT_KIND_VIEW;
        sSushi->shopInfo.day = sShop.lastDay.day;
        sSushi->shopInfo.fundsAdded = sShop.lastDay.fundsAdded;
        sSushi->shopInfo.fundsAfter = sShop.lastDay.fundsAfter;
        SushiResultMenu_InitKind(&sSushi->menu, SUSHI_RESULT_KIND_VIEW);
        return SushiResultScreen_Init(&sSushi->result, &sRecord, &sSushi->shopInfo);
    }
    if (sSushi->session.mode == SUSHI_MODE_SHOP)
    {
        SushiResultMenu_InitKind(&sSushi->menu, SUSHI_RESULT_KIND_SHOP);
        return SushiResultScreen_Init(&sSushi->result, &sRecord, &sSushi->shopInfo);
    }
    SushiResultMenu_Init(&sSushi->menu);
    return SushiResultScreen_Init(&sSushi->result, &sRecord, NULL);
}

static void FreeScreen(void)
{
    SushiRender_Free();
    SushiResultScreen_Free();
    SushiDifficultyScreen_Free();
    SushiHelpScreen_Free();
    SushiShopScreen_Free();
    SushiMarketScreen_Free();
}

// startBlend: いまの画面の暗さ（休憩・閉店の画面は少し暗い）
static void LeaveScreen(u32 nextScreen, u32 startBlend)
{
    sSushi->nextScreen = nextScreen;
    BeginNormalPaletteFade(PALETTES_ALL, 0, startBlend, 16, RGB_BLACK);
    sSushi->state = STATE_FADE_OUT;
}

// 画面の移り変わりを sushi_flow.c に聞いて、別の画面になるなら切り替える
static void Go(u32 event, u32 startBlend)
{
    u32 current = sSushi->flow.screen;
    u32 next;

    if (event == SUSHI_FLOW_NONE)
        return;
    next = SushiFlow_Next(&sSushi->flow, &sSushi->session, event);
    if (next != current)
        LeaveScreen(next, startBlend);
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
            // 経営の営業は、店にだけ反映する。スコアアタックのハイスコアには入れない。
            // 反映はここで1回だけ。成績画面を描き直しても、ページを切り替えても、もう一度は反映しない
            u32 day = SushiShop_CurrentDay(&sShop);
            bool32 applied;

            sSushi->result.mode = SUSHI_MODE_SHOP;
            applied = SushiShop_ApplyReport(&sShop, &sSushi->result, sSushi->shopTicket) == SUSHI_SHOP_APPLIED;
            if (applied)
                SushiShopSave_Commit(&sShop, gSaveBlock3Ptr->sushiShopSave, sShopSynced);   // RAM の SaveBlock3 だけ。レポートで残る
            sSushi->shopTicket = 0;
            sSushi->shopInfo.kind = SUSHI_RESULT_KIND_SHOP;
            sSushi->shopInfo.day = applied ? sShop.lastDay.day : day;
            sSushi->shopInfo.fundsAdded = applied ? sShop.lastDay.fundsAdded : 0;
            sSushi->shopInfo.fundsAfter = SushiShop_Funds(&sShop);
        }
        else
        {
            sSushi->result.newRecord = SushiRecord_Submit(&sRecord, &sSushi->result);
        }
        SushiSound_PlayVoice(SushiVoice_Close(&sSushi->voice, game, session->voiceMode));
        Go(SUSHI_FLOW_GAME_FINISHED, SUSHI_CLOSED_BLEND);
    }
    else
    {
        // 途中の店じまい。店には何も反映しない。経営は経営画面へ、スコアアタックはフィールドへ（Phase 5 と同じ）
        SushiShop_CancelDay(&sShop, sSushi->shopTicket);
        sSushi->shopTicket = 0;
        Go(SUSHI_FLOW_GAME_ABORTED, SUSHI_PAUSED_BLEND);
    }
}

static void RunResult(void)
{
    enum SushiMenuAction action = SushiResultMenu_Step(&sSushi->menu, ReadSushiKeys());

    SushiResultScreen_Update(&sSushi->menu);
    if (action != SUSHI_MENU_ACTION_NONE)
        PlaySE(SE_SELECT);
    RunEngine();
    Go(SushiFlow_ResultEvent(action), 0);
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
        SushiSession_SetDifficulty(&sSushi->session, &sRecord, menu->cursor);
    else if (action == SUSHI_DIFFICULTY_ACTION_HELP)
        sSushi->keepDifficultyCursor = TRUE;
    // B は、経営なら経営画面へ、スコアアタックならモード選択へ戻る（Phase 6B）
    Go(SushiFlow_DifficultyEvent(action), 0);
}

// モード選択と経営画面（Phase 6B）。営業の時間・客・乱数・肉声は動かさない
static void RunList(void)
{
    struct SushiListMenu *menu = &sSushi->listMenu;
    enum SushiListAction action = SushiListMenu_Step(menu, ReadSushiKeys());
    u32 event;

    SushiShopScreen_Update(menu);
    if (action == SUSHI_LIST_ACTION_DENIED)
        PlaySE(SE_FAILURE);
    else if (action != SUSHI_LIST_ACTION_NONE)
        PlaySE(SE_SELECT);
    RunEngine();
    if (sSushi->screen == SCREEN_MODE)
    {
        sSushi->modeCursor = menu->cursor;
        event = SushiFlow_ModeEvent(action, menu->cursor);
        if (event == SUSHI_FLOW_MODE_SHOP)
        {
            // セーブの店を読む（Phase 6F）。店のデータが無ければ新しい店を始める（資金0円、1にちめ）。
            // 読めないデータ（知らない版、壊れている）は上書きせず、経営モードに入らない
            enum SushiShopSaveStatus status = SushiShopSave_Open(&sShop, gSaveBlock3Ptr->sushiShopSave, sShopSynced);

            if (status != SUSHI_SHOP_SAVE_OK && status != SUSHI_SHOP_SAVE_EMPTY)
            {
                PlaySE(SE_FAILURE);
                event = SUSHI_FLOW_NONE;
            }
        }
    }
    else
    {
        sSushi->shopCursor = menu->cursor;
        event = SushiFlow_ShopEvent(action, menu->cursor);
    }
    Go(event, 0);
}

// 材料を買う画面（Phase 6C）と設備を強化する画面（Phase 6D）。買うのは「はい」で決めたときの1回だけで、
// 資金と解放（段階）を SushiShop_BuyRecipe（SushiShop_Upgrade）がまとめて変える
static void RunMarket(void)
{
    struct SushiMarketMenu *menu = &sSushi->marketMenu;
    enum SushiMarketAction action = SushiMarketMenu_Step(menu, ReadSushiKeys(), &sShop);
    bool32 equipment = menu->list == SUSHI_MARKET_LIST_EQUIPMENT;

    if (action == SUSHI_MARKET_ACTION_BUY)
    {
        enum SushiShopBuy result = equipment ? SushiShop_Upgrade(&sShop, SushiMarketMenu_Equipment(menu))
                                             : SushiShop_BuyRecipe(&sShop, SushiMarketMenu_Kind(menu));
        if (result == SUSHI_SHOP_BUY_OK)
            SushiShopSave_Commit(&sShop, gSaveBlock3Ptr->sushiShopSave, sShopSynced);   // RAM の SaveBlock3 だけ。レポートで残る
        PlaySE(result == SUSHI_SHOP_BUY_OK ? SE_SHOP : SE_FAILURE);
    }
    else if (action == SUSHI_MARKET_ACTION_DENIED)
        PlaySE(SE_FAILURE);
    else if (action != SUSHI_MARKET_ACTION_NONE)
        PlaySE(SE_SELECT);
    SushiMarketScreen_Update(menu);
    RunEngine();
    if (equipment)
        sSushi->equipCursor = menu->cursor;
    else
        sSushi->marketCursor = menu->cursor;
    if (action != SUSHI_MARKET_ACTION_LEAVE)
        Go(SUSHI_FLOW_NONE, 0);
    else
        Go(equipment ? SUSHI_FLOW_EQUIP_BACK : SUSHI_FLOW_MARKET_BACK, 0);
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
        Go(SUSHI_FLOW_HELP_CLOSE, 0);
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
          : sSushi->screen == SCREEN_MODE || sSushi->screen == SCREEN_SHOP ? SushiShopScreen_DrawStep(&sSushi->listMenu)
          : sSushi->screen == SCREEN_MARKET || sSushi->screen == SCREEN_EQUIP ? SushiMarketScreen_DrawStep(&sSushi->marketMenu)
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
        else if (sSushi->screen == SCREEN_MODE || sSushi->screen == SCREEN_SHOP)
            RunList();
        else if (sSushi->screen == SCREEN_MARKET || sSushi->screen == SCREEN_EQUIP)
            RunMarket();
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
