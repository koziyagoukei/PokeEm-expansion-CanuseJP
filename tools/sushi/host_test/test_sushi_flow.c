// Phase 6B の試験: モード選択、経営画面、画面の移り変わり、経営の営業サイクル（店舗経営画面 → 営業 → 閉店 → 売上 → 店舗経営画面）。
// 入店から店を出るまでを、sushi_minigame.c と同じ順で行う Machine で動かす（GBA の描画・音・フェードを除いたもの）。
#include <stdio.h>
#include <string.h>
#include "sushi/sushi_flow.h"
#include "sushi/sushi_shop.h"
#include "sushi/sushi_shop_save.h"
#include "sushi/sushi_market.h"
#include "sushi/sushi_result_screen.h"
#include "sushi_bot.h"

static u32 sChecks, sFailures;
#define CHECK(cond) do { sChecks++; if (!(cond)) { sFailures++; printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

// ---- sushi_minigame.c の写し（画面の用意と、各画面の1フレーム） ----
// EWRAM の sRecord・sShop に当たるもの。電源を入れ直す（リセット）と0に戻る
static struct SushiRecord sRecord;
static struct SushiShop sShop;
// Phase 6F: SaveBlock3 の保存ブロック（RAM）と、最後に読み書きした写し（EWRAM の sShopSynced）に当たるもの
static u8 sBlock[SUSHI_SHOP_SAVE_SIZE];
static u8 sSynced[SUSHI_SHOP_SAVE_SIZE];

struct Machine
{
    struct SushiGame game;
    struct SushiSession session;
    struct SushiReport result;
    struct SushiResultMenu menu;
    struct SushiDifficultyMenu difficultyMenu;
    struct SushiHelpMenu helpMenu;
    bool8 keepDifficultyCursor;
    u32 shopTicket;
    struct SushiFlow flow;
    struct SushiListMenu listMenu;
    u8 modeCursor;
    u8 shopCursor;
    struct SushiResultShopInfo shopInfo;
    struct SushiMarketMenu marketMenu;
    u8 marketCursor;
    u8 equipCursor;
    // 試験のための記録
    u32 screen;          // いまの画面（SUSHI_SCREEN_EXIT ならフィールドに戻った）
    u32 entropy;         // 本編の乱数の代わり
    u32 loads[SUSHI_SCREEN_COUNT];
    u32 denied;          // 選べない項目で A を押した数（SE_FAILURE）
    bool8 failNextLoad;  // 次の画面の用意を失敗させる（メモリ不足の代わり）
    bool8 voiceClosed;   // 閉店の肉声を鳴らした
    u32 bought;          // 買えた回数（SE_SHOP）
    u32 buyFailed;       // 「はい」で決めたのに買えなかった回数（起きないはず）
    u32 upgraded;        // 設備を強化できた回数（Phase 6D）
};

static bool32 M_LoadScreen(struct Machine *m)
{
    m->loads[m->screen]++;
    if (m->failNextLoad)
    {
        m->failNextLoad = FALSE;
        return FALSE;
    }
    switch (m->screen)
    {
    case SUSHI_SCREEN_GAME:
    {
        u32 seed = SushiSession_NextSeed(&m->session, m->entropy++);
        struct SushiDifficultyParams params;

        if (m->session.mode == SUSHI_MODE_SHOP)
        {
            if (!SushiShop_MakeParams(&sShop, m->session.difficulty, &params))
                return FALSE;
            SushiLogic_InitWithParams(&m->game, seed, m->session.difficulty, &params);
        }
        else
        {
            SushiLogic_InitDifficulty(&m->game, seed, m->session.difficulty);
        }
        m->shopTicket = m->session.mode == SUSHI_MODE_SHOP ? SushiShop_BeginDay(&sShop) : 0;
        return TRUE;
    }
    case SUSHI_SCREEN_DIFFICULTY:
        SushiDifficultyMenu_Init(&m->difficultyMenu, m->keepDifficultyCursor ? m->difficultyMenu.cursor : m->session.difficulty);
        m->keepDifficultyCursor = FALSE;
        return TRUE;
    case SUSHI_SCREEN_HELP:
        SushiHelpMenu_Init(&m->helpMenu);
        return TRUE;
    case SUSHI_SCREEN_MODE:
        SushiListMenu_Init(&m->listMenu, SUSHI_MODE_ITEM_COUNT, m->modeCursor, SushiShopSave_IsUsable(sBlock) ? 0 : 1 << SUSHI_MODE_ITEM_SHOP);
        return TRUE;
    case SUSHI_SCREEN_SHOP:
        SushiListMenu_Init(&m->listMenu, SUSHI_SHOP_ITEM_COUNT, m->shopCursor, sShop.lastDay.valid ? 0 : 1 << SUSHI_SHOP_ITEM_VIEW);
        return TRUE;
    case SUSHI_SCREEN_MARKET:
        SushiMarketMenu_Init(&m->marketMenu, m->marketCursor);
        return TRUE;
    case SUSHI_SCREEN_EQUIP:
        SushiMarketMenu_InitList(&m->marketMenu, SUSHI_MARKET_LIST_EQUIPMENT, m->equipCursor);
        return TRUE;
    case SUSHI_SCREEN_RESULT:
        if (m->flow.viewOnly)
        {
            if (!SushiShop_LastReport(&sShop, &m->result))
                return FALSE;
            m->shopInfo.kind = SUSHI_RESULT_KIND_VIEW;
            m->shopInfo.day = sShop.lastDay.day;
            m->shopInfo.fundsAdded = sShop.lastDay.fundsAdded;
            m->shopInfo.fundsAfter = sShop.lastDay.fundsAfter;
            SushiResultMenu_InitKind(&m->menu, SUSHI_RESULT_KIND_VIEW);
        }
        else if (m->session.mode == SUSHI_MODE_SHOP)
        {
            SushiResultMenu_InitKind(&m->menu, SUSHI_RESULT_KIND_SHOP);
        }
        else
        {
            SushiResultMenu_Init(&m->menu);
        }
        return TRUE;
    }
    return TRUE;
}

// LeaveScreen → 暗くなったら FreeScreen → 次の画面を用意。用意に失敗したらフィールドへ
static void M_Switch(struct Machine *m, u32 next)
{
    m->screen = next;
    if (next == SUSHI_SCREEN_EXIT)
        return;
    if (!M_LoadScreen(m))
        m->screen = SUSHI_SCREEN_EXIT;
}

static void M_Go(struct Machine *m, u32 event)
{
    u32 current = m->flow.screen;
    u32 next;

    if (event == SUSHI_FLOW_NONE)
        return;
    next = SushiFlow_Next(&m->flow, &m->session, event);
    if (next != current)
        M_Switch(m, next);
}

static void M_Enter(struct Machine *m)
{
    u32 entropy = m->entropy;

    memset(m, 0, sizeof(*m));
    m->entropy = entropy;
    SushiRecord_Prepare(&sRecord);
    SushiSession_Init(&m->session);
    SushiSession_SetDifficulty(&m->session, &sRecord, sRecord.lastDifficulty);
    SushiFlow_Init(&m->flow, SushiRecord_ShouldShowHelp(&sRecord));
    m->modeCursor = SUSHI_MODE_ITEM_SHOP;
    m->shopCursor = SUSHI_SHOP_ITEM_OPEN;
    m->marketCursor = 1;
    M_Switch(m, m->flow.screen);
}

// 営業以外の画面の1フレーム
static void M_Frame(struct Machine *m, u16 keys)
{
    switch (m->screen)
    {
    case SUSHI_SCREEN_MODE:
    case SUSHI_SCREEN_SHOP:
    {
        enum SushiListAction action = SushiListMenu_Step(&m->listMenu, keys);
        u32 event;

        if (action == SUSHI_LIST_ACTION_DENIED)
            m->denied++;
        if (m->screen == SUSHI_SCREEN_MODE)
        {
            m->modeCursor = m->listMenu.cursor;
            event = SushiFlow_ModeEvent(action, m->listMenu.cursor);
            if (event == SUSHI_FLOW_MODE_SHOP)
            {
                enum SushiShopSaveStatus status = SushiShopSave_Open(&sShop, sBlock, sSynced);

                if (status != SUSHI_SHOP_SAVE_OK && status != SUSHI_SHOP_SAVE_EMPTY)
                {
                    m->denied++;
                    event = SUSHI_FLOW_NONE;
                }
            }
        }
        else
        {
            m->shopCursor = m->listMenu.cursor;
            event = SushiFlow_ShopEvent(action, m->listMenu.cursor);
        }
        M_Go(m, event);
        break;
    }
    case SUSHI_SCREEN_DIFFICULTY:
    {
        enum SushiDifficultyAction action = SushiDifficultyMenu_Step(&m->difficultyMenu, keys);

        if (action == SUSHI_DIFFICULTY_ACTION_DECIDE)
            SushiSession_SetDifficulty(&m->session, &sRecord, m->difficultyMenu.cursor);
        else if (action == SUSHI_DIFFICULTY_ACTION_HELP)
            m->keepDifficultyCursor = TRUE;
        M_Go(m, SushiFlow_DifficultyEvent(action));
        break;
    }
    case SUSHI_SCREEN_HELP:
        if (SushiHelpMenu_Step(&m->helpMenu, keys) == SUSHI_HELP_ACTION_CLOSE)
        {
            SushiRecord_MarkHelpSeen(&sRecord);
            M_Go(m, SUSHI_FLOW_HELP_CLOSE);
        }
        break;
    case SUSHI_SCREEN_RESULT:
        M_Go(m, SushiFlow_ResultEvent(SushiResultMenu_Step(&m->menu, keys)));
        break;
    case SUSHI_SCREEN_MARKET:
    case SUSHI_SCREEN_EQUIP:
    {
        enum SushiMarketAction action = SushiMarketMenu_Step(&m->marketMenu, keys, &sShop);
        bool32 equipment = m->marketMenu.list == SUSHI_MARKET_LIST_EQUIPMENT;

        if (action == SUSHI_MARKET_ACTION_BUY)
        {
            if (equipment ? SushiShop_Upgrade(&sShop, SushiMarketMenu_Equipment(&m->marketMenu)) == SUSHI_SHOP_BUY_OK
                          : SushiShop_BuyRecipe(&sShop, SushiMarketMenu_Kind(&m->marketMenu)) == SUSHI_SHOP_BUY_OK)
            {
                SushiShopSave_Commit(&sShop, sBlock, sSynced);
                if (equipment)
                    m->upgraded++;
                else
                    m->bought++;
            }
            else
            {
                m->buyFailed++;
            }
        }
        else if (action == SUSHI_MARKET_ACTION_DENIED)
        {
            m->denied++;
        }
        if (equipment)
            m->equipCursor = m->marketMenu.cursor;
        else
            m->marketCursor = m->marketMenu.cursor;
        if (action == SUSHI_MARKET_ACTION_LEAVE)
            M_Go(m, equipment ? SUSHI_FLOW_EQUIP_BACK : SUSHI_FLOW_MARKET_BACK);
        break;
    }
    }
}

// 営業の画面: 自動操作で最後まで（quitAt が 0 でなければ、残りがそれより少なくなったら休憩から店じまい）
// style: 0 速い自動操作、1 ふつうの自動操作、2 何も押さない（売上0円）
static void M_Play(struct Machine *m, u32 style, u32 quitAt)
{
    struct SushiGame *g = &m->game;
    struct SushiBot bot;
    u32 i, guard = 0;

    CHECK(m->screen == SUSHI_SCREEN_GAME);
    SushiBot_Init(&bot, style == 0 ? 4 : 12, style == 0 ? 0 : 15, 0, m->entropy);
    // 遷移が壊れて営業が始まっていないときに止まらないよう、1日より十分長い回数で打ち切る
    while (g->phase != SUSHI_PHASE_EXIT && guard++ < 20000)
    {
        u16 keys = 0;

        if (g->phase == SUSHI_PHASE_PLAYING)
        {
            if (quitAt != 0 && g->framesLeft < quitAt)
            {
                SushiLogic_Step(g, SUSHI_KEY_START);
                SushiLogic_Step(g, 0);
                keys = SUSHI_KEY_SELECT;
            }
            else if (style != 2)
            {
                keys = SushiBot_NextKeys(&bot, g);
            }
        }
        else if (g->phase == SUSHI_PHASE_CLOSED)
        {
            for (i = 0; i < SUSHI_CLOSE_LOCK_FRAMES + 10; i++)
                SushiLogic_Step(g, 0);
            keys = SUSHI_KEY_A;
        }
        SushiLogic_Step(g, keys);
    }
    CHECK(g->phase == SUSHI_PHASE_EXIT);
    // RunGame の終わりの部分
    if (g->exitReason == SUSHI_EXIT_FINISHED)
    {
        SushiReport_Make(&m->result, g);
        if (m->session.mode == SUSHI_MODE_SHOP)
        {
            u32 day = SushiShop_CurrentDay(&sShop);
            bool32 applied;

            m->result.mode = SUSHI_MODE_SHOP;
            applied = SushiShop_ApplyReport(&sShop, &m->result, m->shopTicket) == SUSHI_SHOP_APPLIED;
            if (applied)
                SushiShopSave_Commit(&sShop, sBlock, sSynced);
            m->shopTicket = 0;
            m->shopInfo.kind = SUSHI_RESULT_KIND_SHOP;
            m->shopInfo.day = applied ? sShop.lastDay.day : day;
            m->shopInfo.fundsAdded = applied ? sShop.lastDay.fundsAdded : 0;
            m->shopInfo.fundsAfter = SushiShop_Funds(&sShop);
        }
        else
        {
            m->result.newRecord = SushiRecord_Submit(&sRecord, &m->result);
        }
        m->voiceClosed = TRUE;
        M_Go(m, SUSHI_FLOW_GAME_FINISHED);
    }
    else
    {
        SushiShop_CancelDay(&sShop, m->shopTicket);
        m->shopTicket = 0;
        M_Go(m, SUSHI_FLOW_GAME_ABORTED);
    }
}

// ---- 操作の補助 ----
static void M_Wait(struct Machine *m, u32 frames)
{
    while (frames-- > 0 && m->screen != SUSHI_SCREEN_EXIT && m->screen != SUSHI_SCREEN_GAME)
        M_Frame(m, 0);
}

// 押して離す（その前に、受け付けるまで待つ）
static void M_Tap(struct Machine *m, u16 key)
{
    M_Wait(m, SUSHI_RESULT_LOCK_FRAMES + 5);
    if (m->screen == SUSHI_SCREEN_EXIT || m->screen == SUSHI_SCREEN_GAME)
        return;
    M_Frame(m, key);
    M_Frame(m, 0);
}

static void M_Choose(struct Machine *m, u32 item)
{
    u32 guard = 0;

    M_Wait(m, SUSHI_RESULT_LOCK_FRAMES + 5);
    while (m->listMenu.cursor != item && guard++ < 10)
    {
        M_Frame(m, SUSHI_KEY_DOWN);
        M_Frame(m, 0);
    }
    M_Tap(m, SUSHI_KEY_A);
}

// 経営画面から1日営業して、経営画面に戻る
static void M_ShopDay(struct Machine *m, u32 difficulty, u32 style)
{
    u32 guard = 0;

    CHECK(m->screen == SUSHI_SCREEN_SHOP);
    M_Choose(m, SUSHI_SHOP_ITEM_OPEN);
    CHECK(m->screen == SUSHI_SCREEN_DIFFICULTY);
    M_Wait(m, SUSHI_RESULT_LOCK_FRAMES);
    while (m->difficultyMenu.cursor != difficulty && guard++ < 10)
    {
        M_Frame(m, SUSHI_KEY_DOWN);
        M_Frame(m, 0);
    }
    M_Tap(m, SUSHI_KEY_A);
    M_Play(m, style, 0);
    CHECK(m->screen == SUSHI_SCREEN_RESULT && m->menu.kind == SUSHI_RESULT_KIND_SHOP);
    M_Tap(m, SUSHI_KEY_A);   // おみせに もどる
    CHECK(m->screen == SUSHI_SCREEN_SHOP);
}

static void Reset(void)
{
    memset(&sRecord, 0, sizeof(sRecord));
    memset(&sShop, 0, sizeof(sShop));
    memset(sBlock, 0, sizeof(sBlock));     // 店のデータが無いセーブ（新しい冒険）
    memset(sSynced, 0, sizeof(sSynced));
}

// ---- 画面の移り変わりの表 ----
static void Test_FlowTable(void)
{
    struct SushiFlow flow;
    struct SushiSession session;
    u32 screen, mode, view, event, next;

    printf("Test_FrontierShopEntry\n");
    SushiSession_Init(&session);
    SushiFlow_InitShop(&flow, &session, TRUE);
    CHECK(flow.screen == SUSHI_SCREEN_HELP && session.mode == SUSHI_MODE_SHOP);
    CHECK(SushiFlow_Next(&flow, &session, SUSHI_FLOW_HELP_CLOSE) == SUSHI_SCREEN_SHOP);
    CHECK(SushiFlow_Next(&flow, &session, SUSHI_FLOW_SHOP_OPEN) == SUSHI_SCREEN_DIFFICULTY);
    CHECK(SushiFlow_Next(&flow, &session, SUSHI_FLOW_DIFFICULTY_HELP) == SUSHI_SCREEN_HELP);
    CHECK(SushiFlow_Next(&flow, &session, SUSHI_FLOW_HELP_CLOSE) == SUSHI_SCREEN_DIFFICULTY);
    CHECK(SushiFlow_Next(&flow, &session, SUSHI_FLOW_DIFFICULTY_DECIDE) == SUSHI_SCREEN_GAME);
    CHECK(SushiFlow_Next(&flow, &session, SUSHI_FLOW_GAME_FINISHED) == SUSHI_SCREEN_RESULT);
    CHECK(SushiFlow_Next(&flow, &session, SUSHI_FLOW_RESULT_SHOP) == SUSHI_SCREEN_SHOP);
    CHECK(SushiFlow_Next(&flow, &session, SUSHI_FLOW_SHOP_BACK) == SUSHI_SCREEN_EXIT);
    SushiSession_Init(&session);
    SushiFlow_InitShop(&flow, &session, FALSE);
    CHECK(flow.screen == SUSHI_SCREEN_SHOP && session.mode == SUSHI_MODE_SHOP);
    CHECK(SushiFlow_Next(&flow, &session, SUSHI_FLOW_SHOP_LEAVE) == SUSHI_SCREEN_EXIT);

    printf("Test_FlowTable\n");
    SushiFlow_Init(&flow, TRUE);
    CHECK(flow.screen == SUSHI_SCREEN_HELP && flow.helpReturn == SUSHI_SCREEN_MODE && !flow.viewOnly);
    SushiFlow_Init(&flow, FALSE);
    CHECK(flow.screen == SUSHI_SCREEN_MODE);

    for (screen = 0; screen < SUSHI_SCREEN_COUNT; screen++)
        for (mode = 0; mode < SUSHI_MODE_COUNT; mode++)
            for (view = 0; view < 2; view++)
                for (event = 0; event < SUSHI_FLOW_EVENT_COUNT; event++)
                {
                    u32 expect = screen, expectMode = mode;
                    bool32 shop = mode == SUSHI_MODE_SHOP, expectView = view;

                    SushiSession_Init(&session);
                    session.mode = mode;
                    flow.screen = screen;
                    flow.helpReturn = view ? SUSHI_SCREEN_DIFFICULTY : SUSHI_SCREEN_MODE;
                    flow.viewOnly = view;
                    if (event == SUSHI_FLOW_LOAD_FAILED)
                        expect = SUSHI_SCREEN_EXIT;
                    else switch (screen)
                    {
                    case SUSHI_SCREEN_HELP:
                        if (event == SUSHI_FLOW_HELP_CLOSE) expect = flow.helpReturn;
                        break;
                    case SUSHI_SCREEN_MODE:
                        if (event == SUSHI_FLOW_MODE_SHOP) { expect = SUSHI_SCREEN_SHOP; expectMode = SUSHI_MODE_SHOP; }
                        if (event == SUSHI_FLOW_MODE_SCORE) { expect = SUSHI_SCREEN_DIFFICULTY; expectMode = SUSHI_MODE_SCORE_ATTACK; }
                        if (event == SUSHI_FLOW_MODE_LEAVE) expect = SUSHI_SCREEN_EXIT;
                        break;
                    case SUSHI_SCREEN_SHOP:
                        if (event == SUSHI_FLOW_SHOP_OPEN) expect = SUSHI_SCREEN_DIFFICULTY;
                        if (event == SUSHI_FLOW_SHOP_VIEW) { expect = SUSHI_SCREEN_RESULT; expectView = TRUE; }
                        if (event == SUSHI_FLOW_SHOP_LEAVE) expect = SUSHI_SCREEN_EXIT;
                        if (event == SUSHI_FLOW_SHOP_BACK) expect = SUSHI_SCREEN_MODE;
                        if (event == SUSHI_FLOW_SHOP_MARKET) expect = SUSHI_SCREEN_MARKET;
                        if (event == SUSHI_FLOW_SHOP_EQUIP) expect = SUSHI_SCREEN_EQUIP;
                        break;
                    case SUSHI_SCREEN_MARKET:
                        if (event == SUSHI_FLOW_MARKET_BACK) expect = SUSHI_SCREEN_SHOP;
                        break;
                    case SUSHI_SCREEN_EQUIP:
                        if (event == SUSHI_FLOW_EQUIP_BACK) expect = SUSHI_SCREEN_SHOP;
                        break;
                    case SUSHI_SCREEN_DIFFICULTY:
                        if (event == SUSHI_FLOW_DIFFICULTY_DECIDE) expect = SUSHI_SCREEN_GAME;
                        if (event == SUSHI_FLOW_DIFFICULTY_BACK) expect = shop ? SUSHI_SCREEN_SHOP : SUSHI_SCREEN_MODE;
                        if (event == SUSHI_FLOW_DIFFICULTY_HELP) expect = SUSHI_SCREEN_HELP;
                        break;
                    case SUSHI_SCREEN_GAME:
                        if (event == SUSHI_FLOW_GAME_FINISHED) { expect = SUSHI_SCREEN_RESULT; expectView = FALSE; }
                        if (event == SUSHI_FLOW_GAME_ABORTED) expect = shop ? SUSHI_SCREEN_SHOP : SUSHI_SCREEN_EXIT;
                        break;
                    case SUSHI_SCREEN_RESULT:
                        if (view)
                        {
                            if (event == SUSHI_FLOW_RESULT_SHOP) { expect = SUSHI_SCREEN_SHOP; expectView = FALSE; }
                            break;
                        }
                        if (event == SUSHI_FLOW_RESULT_LEAVE) expect = SUSHI_SCREEN_EXIT;
                        if (event == SUSHI_FLOW_RESULT_SHOP && shop) expect = SUSHI_SCREEN_SHOP;
                        if (event == SUSHI_FLOW_RESULT_RETRY && !shop) expect = SUSHI_SCREEN_GAME;
                        if (event == SUSHI_FLOW_RESULT_DIFFICULTY && !shop) expect = SUSHI_SCREEN_DIFFICULTY;
                        break;
                    }
                    next = SushiFlow_Next(&flow, &session, event);
                    CHECK(next == expect && flow.screen == expect);
                    CHECK(session.mode == expectMode && flow.viewOnly == expectView);
                    if (screen == SUSHI_SCREEN_DIFFICULTY && event == SUSHI_FLOW_DIFFICULTY_HELP)
                        CHECK(flow.helpReturn == SUSHI_SCREEN_DIFFICULTY);
                    // 経営の成績画面から、もういちど・なんいどを かえる には行けない（スコアアタックの遷移と混ぜない）
                    if (screen == SUSHI_SCREEN_RESULT && (shop || view))
                        CHECK(next != SUSHI_SCREEN_GAME && next != SUSHI_SCREEN_DIFFICULTY);
                }
}

// ---- 選択肢の操作 ----
static void Test_ListMenu(void)
{
    struct SushiListMenu menu;
    u32 i;

    printf("Test_ListMenu\n");
    // 前の画面から押しっぱなしの A・B は効かない。受け付けるまでの間に押した A・B は待ちを延ばす
    SushiListMenu_Init(&menu, 3, 0, 0);
    CHECK(menu.lock == SUSHI_DIFFICULTY_LOCK_FRAMES && menu.count == 3 && menu.cursor == 0 && !menu.decided);
    for (i = 0; i < 100; i++)
        CHECK(SushiListMenu_Step(&menu, SUSHI_KEY_A) == SUSHI_LIST_ACTION_NONE);
    CHECK(SushiListMenu_Step(&menu, 0) == SUSHI_LIST_ACTION_NONE);
    CHECK(SushiListMenu_Step(&menu, SUSHI_KEY_A) == SUSHI_LIST_ACTION_DECIDE && menu.decided);
    CHECK(SushiListMenu_Step(&menu, 0) == SUSHI_LIST_ACTION_NONE && SushiListMenu_Step(&menu, SUSHI_KEY_B) == SUSHI_LIST_ACTION_NONE);
    SushiListMenu_Init(&menu, 3, 0, 0);
    for (i = 0; i < SUSHI_DIFFICULTY_LOCK_FRAMES - 2; i++)
        SushiListMenu_Step(&menu, 0);
    SushiListMenu_Step(&menu, SUSHI_KEY_B);   // 待ちの終わりぎわの B は効かず、待ちが延びる
    CHECK(menu.lock == SUSHI_RESULT_QUIET_FRAMES && !menu.decided);
    for (i = 0; i < SUSHI_RESULT_QUIET_FRAMES; i++)
        CHECK(SushiListMenu_Step(&menu, 0) == SUSHI_LIST_ACTION_NONE);
    CHECK(SushiListMenu_Step(&menu, SUSHI_KEY_B) == SUSHI_LIST_ACTION_CANCEL && menu.decided);
    // 上下は回り込む。待っている間も動かせる。同時に押したら下
    SushiListMenu_Init(&menu, 3, 2, 0);
    CHECK(SushiListMenu_Step(&menu, SUSHI_KEY_DOWN) == SUSHI_LIST_ACTION_NONE);   // 押しっぱなし
    SushiListMenu_Step(&menu, 0);
    CHECK(SushiListMenu_Step(&menu, SUSHI_KEY_DOWN) == SUSHI_LIST_ACTION_CURSOR && menu.cursor == 0);
    SushiListMenu_Step(&menu, 0);
    CHECK(SushiListMenu_Step(&menu, SUSHI_KEY_UP) == SUSHI_LIST_ACTION_CURSOR && menu.cursor == 2);
    SushiListMenu_Step(&menu, 0);
    CHECK(SushiListMenu_Step(&menu, SUSHI_KEY_UP | SUSHI_KEY_DOWN) == SUSHI_LIST_ACTION_CURSOR && menu.cursor == 0);
    // 選べない項目では A が効かず、決まらない
    SushiListMenu_Init(&menu, 3, 1, 1 << 1);
    for (i = 0; i < SUSHI_DIFFICULTY_LOCK_FRAMES; i++)
        SushiListMenu_Step(&menu, 0);
    CHECK(!SushiListMenu_IsEnabled(&menu, 1) && SushiListMenu_IsEnabled(&menu, 0) && !SushiListMenu_IsEnabled(&menu, 3));
    CHECK(SushiListMenu_Step(&menu, SUSHI_KEY_A) == SUSHI_LIST_ACTION_DENIED && !menu.decided);
    SushiListMenu_Step(&menu, 0);
    CHECK(SushiListMenu_Step(&menu, SUSHI_KEY_A) == SUSHI_LIST_ACTION_DENIED);
    SushiListMenu_Step(&menu, 0);
    SushiListMenu_Step(&menu, SUSHI_KEY_DOWN);
    SushiListMenu_Step(&menu, 0);
    CHECK(SushiListMenu_Step(&menu, SUSHI_KEY_A) == SUSHI_LIST_ACTION_DECIDE && menu.cursor == 2);
    // 項目が2つのリストも、その数で回り込む（6C で項目の数が変わっても使えるように）
    SushiListMenu_Init(&menu, 2, 1, 0);
    SushiListMenu_Step(&menu, 0);
    CHECK(SushiListMenu_Step(&menu, SUSHI_KEY_DOWN) == SUSHI_LIST_ACTION_CURSOR && menu.cursor == 0);
    SushiListMenu_Step(&menu, 0);
    CHECK(SushiListMenu_Step(&menu, SUSHI_KEY_UP) == SUSHI_LIST_ACTION_CURSOR && menu.cursor == 1);
    SushiListMenu_Step(&menu, 0);
    CHECK(SushiListMenu_Step(&menu, SUSHI_KEY_UP) == SUSHI_LIST_ACTION_CURSOR && menu.cursor == 0);
    // 範囲外の値は直す
    SushiListMenu_Init(&menu, 3, 7, 0xFF);
    CHECK(menu.cursor == 0 && menu.disabled == 7);
    SushiListMenu_Init(&menu, 0, 0, 0);
    CHECK(menu.count == 1);
    SushiListMenu_Init(&menu, SUSHI_LIST_MAX_ITEMS + 1, 0, 0);
    CHECK(menu.count == 1);
    // 選択肢と画面の移り変わりの対応
    CHECK(SushiFlow_ModeEvent(SUSHI_LIST_ACTION_DECIDE, SUSHI_MODE_ITEM_SHOP) == SUSHI_FLOW_MODE_SHOP);
    CHECK(SushiFlow_ModeEvent(SUSHI_LIST_ACTION_DECIDE, SUSHI_MODE_ITEM_SCORE) == SUSHI_FLOW_MODE_SCORE);
    CHECK(SushiFlow_ModeEvent(SUSHI_LIST_ACTION_DECIDE, SUSHI_MODE_ITEM_LEAVE) == SUSHI_FLOW_MODE_LEAVE);
    CHECK(SushiFlow_ModeEvent(SUSHI_LIST_ACTION_CANCEL, SUSHI_MODE_ITEM_SHOP) == SUSHI_FLOW_MODE_LEAVE);
    CHECK(SushiFlow_ShopEvent(SUSHI_LIST_ACTION_DECIDE, SUSHI_SHOP_ITEM_OPEN) == SUSHI_FLOW_SHOP_OPEN);
    CHECK(SushiFlow_ShopEvent(SUSHI_LIST_ACTION_DECIDE, SUSHI_SHOP_ITEM_VIEW) == SUSHI_FLOW_SHOP_VIEW);
    CHECK(SushiFlow_ShopEvent(SUSHI_LIST_ACTION_DECIDE, SUSHI_SHOP_ITEM_MARKET) == SUSHI_FLOW_SHOP_MARKET);
    CHECK(SushiFlow_ShopEvent(SUSHI_LIST_ACTION_DECIDE, SUSHI_SHOP_ITEM_EQUIP) == SUSHI_FLOW_SHOP_EQUIP);
    CHECK(SushiFlow_ShopEvent(SUSHI_LIST_ACTION_DECIDE, SUSHI_SHOP_ITEM_LEAVE) == SUSHI_FLOW_SHOP_LEAVE);
    CHECK(SushiFlow_ShopEvent(SUSHI_LIST_ACTION_CANCEL, SUSHI_SHOP_ITEM_VIEW) == SUSHI_FLOW_SHOP_BACK);
    for (i = SUSHI_LIST_ACTION_NONE; i <= SUSHI_LIST_ACTION_DENIED; i++)
        if (i != SUSHI_LIST_ACTION_DECIDE && i != SUSHI_LIST_ACTION_CANCEL)
            CHECK(SushiFlow_ModeEvent(i, 0) == SUSHI_FLOW_NONE && SushiFlow_ShopEvent(i, 0) == SUSHI_FLOW_NONE);
    CHECK(SushiFlow_DifficultyEvent(SUSHI_DIFFICULTY_ACTION_DECIDE) == SUSHI_FLOW_DIFFICULTY_DECIDE);
    CHECK(SushiFlow_DifficultyEvent(SUSHI_DIFFICULTY_ACTION_LEAVE) == SUSHI_FLOW_DIFFICULTY_BACK);
    CHECK(SushiFlow_DifficultyEvent(SUSHI_DIFFICULTY_ACTION_HELP) == SUSHI_FLOW_DIFFICULTY_HELP);
    CHECK(SushiFlow_DifficultyEvent(SUSHI_DIFFICULTY_ACTION_CURSOR) == SUSHI_FLOW_NONE);
    CHECK(SushiFlow_ResultEvent(SUSHI_MENU_ACTION_RETRY) == SUSHI_FLOW_RESULT_RETRY);
    CHECK(SushiFlow_ResultEvent(SUSHI_MENU_ACTION_DIFFICULTY) == SUSHI_FLOW_RESULT_DIFFICULTY);
    CHECK(SushiFlow_ResultEvent(SUSHI_MENU_ACTION_SHOP) == SUSHI_FLOW_RESULT_SHOP);
    CHECK(SushiFlow_ResultEvent(SUSHI_MENU_ACTION_LEAVE) == SUSHI_FLOW_RESULT_LEAVE);
    CHECK(SushiFlow_ResultEvent(SUSHI_MENU_ACTION_PAGE) == SUSHI_FLOW_NONE && SushiFlow_ResultEvent(SUSHI_MENU_ACTION_CURSOR) == SUSHI_FLOW_NONE);
}

// 成績画面の選択肢（スコアアタックは Phase 5 のまま、経営は2つ、前回の成績は1つで B でも戻る）
static void Test_ResultKinds(void)
{
    struct SushiResultMenu menu;
    u32 i, kind;

    printf("Test_ResultKinds\n");
    SushiResultMenu_Init(&menu);
    CHECK(menu.kind == SUSHI_RESULT_KIND_SCORE && SushiResultMenu_Count(&menu) == 3 && menu.cursor == SUSHI_MENU_RETRY);
    for (kind = 0; kind < SUSHI_RESULT_KIND_COUNT; kind++)
    {
        static const u8 expect[SUSHI_RESULT_KIND_COUNT][3] =
        {
            { SUSHI_MENU_ACTION_RETRY, SUSHI_MENU_ACTION_DIFFICULTY, SUSHI_MENU_ACTION_LEAVE },
            { SUSHI_MENU_ACTION_SHOP, SUSHI_MENU_ACTION_LEAVE },
            { SUSHI_MENU_ACTION_SHOP },
        };
        u32 item, count;

        SushiResultMenu_InitKind(&menu, kind);
        count = SushiResultMenu_Count(&menu);
        CHECK(count == (kind == 0 ? 3u : kind == 1 ? 2u : 1u) && menu.lock == SUSHI_RESULT_LOCK_FRAMES && menu.cursor == 0);
        for (item = 0; item < count; item++)
        {
            SushiResultMenu_InitKind(&menu, kind);
            for (i = 0; i < SUSHI_RESULT_LOCK_FRAMES; i++)
                CHECK(SushiResultMenu_Step(&menu, 0) == SUSHI_MENU_ACTION_NONE);
            for (i = 0; i < item; i++)
            {
                CHECK(SushiResultMenu_Step(&menu, SUSHI_KEY_DOWN) == SUSHI_MENU_ACTION_CURSOR);
                SushiResultMenu_Step(&menu, 0);
            }
            CHECK(SushiResultMenu_Step(&menu, SUSHI_KEY_B) == (kind == SUSHI_RESULT_KIND_VIEW ? SUSHI_MENU_ACTION_SHOP : SUSHI_MENU_ACTION_NONE));
            if (kind == SUSHI_RESULT_KIND_VIEW)
                continue;
            SushiResultMenu_Step(&menu, 0);
            CHECK(SushiResultMenu_Step(&menu, SUSHI_KEY_A) == expect[kind][item]);
            CHECK(SushiResultMenu_Step(&menu, 0) == SUSHI_MENU_ACTION_NONE && SushiResultMenu_Step(&menu, SUSHI_KEY_A) == SUSHI_MENU_ACTION_NONE);
        }
        // 下で一周する。前回の成績では動かず、カーソルの音も鳴らさない（何度押しても NONE）
        SushiResultMenu_InitKind(&menu, kind);
        for (i = 0; i <= count + 1; i++)
        {
            CHECK(SushiResultMenu_Step(&menu, SUSHI_KEY_DOWN) == (i == 0 ? SUSHI_MENU_ACTION_NONE : count > 1 ? SUSHI_MENU_ACTION_CURSOR : SUSHI_MENU_ACTION_NONE));
            SushiResultMenu_Step(&menu, 0);
        }
        // ページは切り替えられる
        SushiResultMenu_InitKind(&menu, kind);
        SushiResultMenu_Step(&menu, 0);
        CHECK(SushiResultMenu_Step(&menu, SUSHI_KEY_RIGHT) == SUSHI_MENU_ACTION_PAGE && menu.page == SUSHI_PAGE_DETAIL);
        // 受け付ける前の A・B は待ちを延ばす（前回の成績では B も）
        SushiResultMenu_InitKind(&menu, kind);
        for (i = 0; i < SUSHI_RESULT_LOCK_FRAMES - 1; i++)
            SushiResultMenu_Step(&menu, 0);
        SushiResultMenu_Step(&menu, SUSHI_KEY_B);
        CHECK(menu.lock == (kind == SUSHI_RESULT_KIND_VIEW ? SUSHI_RESULT_QUIET_FRAMES : 0));
    }
    SushiResultMenu_InitKind(&menu, SUSHI_RESULT_KIND_COUNT);
    CHECK(menu.kind == SUSHI_RESULT_KIND_SCORE);
    menu.kind = 200;
    CHECK(SushiResultMenu_Count(&menu) == 3);
}

// 初めて入店したとき: 操作案内 → モード選択。案内は1回だけで、入り直したときは出ない
static void Test_FirstEntry(void)
{
    static struct Machine m;

    printf("Test_FirstEntry\n");
    Reset();
    M_Enter(&m);
    CHECK(m.screen == SUSHI_SCREEN_HELP && m.loads[SUSHI_SCREEN_HELP] == 1);
    M_Tap(&m, SUSHI_KEY_B);
    CHECK(m.screen == SUSHI_SCREEN_MODE && sRecord.helpSeen && m.listMenu.cursor == SUSHI_MODE_ITEM_SHOP);
    // モード選択では店を始めない
    CHECK(!SushiShop_IsReady(&sShop));
    // B で店を出る
    M_Tap(&m, SUSHI_KEY_B);
    CHECK(m.screen == SUSHI_SCREEN_EXIT && m.loads[SUSHI_SCREEN_HELP] == 1);
    M_Enter(&m);
    CHECK(m.screen == SUSHI_SCREEN_MODE && m.loads[SUSHI_SCREEN_HELP] == 0);
    // もどる でも店を出る
    M_Choose(&m, SUSHI_MODE_ITEM_LEAVE);
    CHECK(m.screen == SUSHI_SCREEN_EXIT && !SushiShop_IsReady(&sShop));
    // スコアアタックの難易度の画面からは、SELECT で案内を見て、閉じると難易度の画面に戻る（カーソルはそのまま）
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SCORE);
    CHECK(m.screen == SUSHI_SCREEN_DIFFICULTY && m.session.mode == SUSHI_MODE_SCORE_ATTACK);
    M_Wait(&m, 30);
    M_Frame(&m, SUSHI_KEY_UP);
    M_Frame(&m, 0);
    CHECK(m.difficultyMenu.cursor == SUSHI_DIFFICULTY_EASY);
    M_Tap(&m, SUSHI_KEY_SELECT);
    CHECK(m.screen == SUSHI_SCREEN_HELP);
    M_Tap(&m, SUSHI_KEY_START);
    CHECK(m.screen == SUSHI_SCREEN_DIFFICULTY && m.difficultyMenu.cursor == SUSHI_DIFFICULTY_EASY && m.loads[SUSHI_SCREEN_HELP] == 1);
    // B でモード選択へ戻り、カーソルはスコアアタック
    M_Tap(&m, SUSHI_KEY_B);
    CHECK(m.screen == SUSHI_SCREEN_MODE && m.listMenu.cursor == SUSHI_MODE_ITEM_SCORE);
    CHECK(!SushiShop_IsReady(&sShop));
}

// 経営の営業サイクル: 経営画面 → 難易度 → 営業 → 閉店 → 成績 → 経営画面
static void Test_ShopCycle(void)
{
    static struct Machine m;
    static struct SushiShop copy;
    static struct SushiRecord recordCopy;
    struct SushiReport view;
    u32 day, funds, total = 0, round;

    printf("Test_ShopCycle\n");
    Reset();
    sRecord.helpSeen = TRUE;   // 案内は Test_FirstEntry で見た
    sRecord.initialized = TRUE;
    sRecord.lastDifficulty = SUSHI_DIFFICULTY_NORMAL;
    sRecord.bestSales[SUSHI_DIFFICULTY_NORMAL] = 1;   // 経営の売上が記録を超えても、ハイスコアは変わらない
    recordCopy = sRecord;
    m.entropy = 1000;
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    // 初めての経営画面: 資金0円、1にちめ、0回、前回の成績なし（「まえの せいせき」は選べない）
    CHECK(m.screen == SUSHI_SCREEN_SHOP && m.session.mode == SUSHI_MODE_SHOP);
    CHECK(SushiShop_IsReady(&sShop) && sShop.funds == 0 && SushiShop_CurrentDay(&sShop) == 1 && sShop.daysCompleted == 0 && !sShop.lastDay.valid);
    CHECK(!SushiListMenu_IsEnabled(&m.listMenu, SUSHI_SHOP_ITEM_VIEW) && m.listMenu.cursor == SUSHI_SHOP_ITEM_OPEN);
    copy = sShop;
    M_Choose(&m, SUSHI_SHOP_ITEM_VIEW);
    CHECK(m.screen == SUSHI_SCREEN_SHOP && m.denied == 1 && memcmp(&sShop, &copy, sizeof(copy)) == 0);
    // 難易度の画面の B は経営画面へ戻り、日数は進まない
    M_Choose(&m, SUSHI_SHOP_ITEM_OPEN);
    CHECK(m.screen == SUSHI_SCREEN_DIFFICULTY);
    round = m.session.round;
    M_Tap(&m, SUSHI_KEY_B);
    CHECK(m.screen == SUSHI_SCREEN_SHOP && memcmp(&sShop, &copy, sizeof(copy)) == 0 && m.session.round == round);

    // 3日以上、両方の難易度で続けて営業する
    for (day = 1; day <= 6; day++)
    {
        u32 difficulty = day % 2 ? SUSHI_DIFFICULTY_NORMAL : SUSHI_DIFFICULTY_EASY;

        funds = sShop.funds;
        M_ShopDay(&m, difficulty, day == 4 ? 2 : day % 2);
        total += m.result.totalSales;
        CHECK(sShop.daysCompleted == day && SushiShop_CurrentDay(&sShop) == day + 1);
        CHECK(sShop.funds == funds + m.result.totalSales && sShop.totalSales == total);
        CHECK(m.shopInfo.kind == SUSHI_RESULT_KIND_SHOP && m.shopInfo.day == day && m.shopInfo.fundsAdded == m.result.totalSales && m.shopInfo.fundsAfter == sShop.funds);
        CHECK(sShop.lastDay.valid && sShop.lastDay.day == day && sShop.lastDay.difficulty == difficulty && sShop.lastDay.totalSales == m.result.totalSales);
        CHECK(m.result.mode == SUSHI_MODE_SHOP && !m.result.newRecord && m.voiceClosed && m.shopTicket == 0 && sShop.openTicket == 0);
        CHECK(memcmp(&sRecord.bestSales, &recordCopy.bestSales, sizeof(recordCopy.bestSales)) == 0);
        CHECK(SushiListMenu_IsEnabled(&m.listMenu, SUSHI_SHOP_ITEM_VIEW));
        if (day == 4)
            CHECK(m.result.totalSales == 0);   // 売上0円でも1日
        else
            CHECK(m.result.totalSales > 0);
    }

    // 途中の店じまい: 経営画面に戻り、資金・累計・日数・前回の成績は変わらない
    copy = sShop;
    M_Choose(&m, SUSHI_SHOP_ITEM_OPEN);
    M_Tap(&m, SUSHI_KEY_A);
    M_Play(&m, 0, 2500);
    CHECK(m.screen == SUSHI_SCREEN_SHOP && m.game.stats.sales > 0);
    CHECK(sShop.funds == copy.funds && sShop.totalSales == copy.totalSales && sShop.daysCompleted == copy.daysCompleted);
    CHECK(memcmp(&sShop.lastDay, &copy.lastDay, sizeof(copy.lastDay)) == 0 && sShop.openTicket == 0);

    // 前回の成績を何度見ても、何も変わらない（売上・日数・ハイスコア・前回の成績・肉声・営業の乱数）
    copy = sShop;
    recordCopy = sRecord;
    round = m.session.round;
    for (day = 0; day < 12; day++)
    {
        static struct SushiGame gameCopy;

        gameCopy = m.game;
        m.voiceClosed = FALSE;
        M_Choose(&m, SUSHI_SHOP_ITEM_VIEW);
        CHECK(m.screen == SUSHI_SCREEN_RESULT && m.flow.viewOnly && m.menu.kind == SUSHI_RESULT_KIND_VIEW);
        CHECK(SushiShop_LastReport(&sShop, &view) && memcmp(&view, &m.result, sizeof(view)) == 0);
        CHECK(m.result.mode == SUSHI_MODE_SHOP && m.result.finished && !m.result.newRecord);
        CHECK(m.shopInfo.kind == SUSHI_RESULT_KIND_VIEW && m.shopInfo.day == sShop.lastDay.day && m.shopInfo.fundsAfter == sShop.lastDay.fundsAfter);
        M_Frame(&m, SUSHI_KEY_RIGHT);   // ページの切り替え
        M_Frame(&m, 0);
        M_Tap(&m, day % 2 ? SUSHI_KEY_A : SUSHI_KEY_B);
        CHECK(m.screen == SUSHI_SCREEN_SHOP && !m.flow.viewOnly && m.listMenu.cursor == SUSHI_SHOP_ITEM_VIEW);
        CHECK(memcmp(&sShop, &copy, sizeof(copy)) == 0 && memcmp(&sRecord, &recordCopy, sizeof(recordCopy)) == 0);
        CHECK(m.session.round == round && memcmp(&gameCopy, &m.game, sizeof(gameCopy)) == 0 && !m.voiceClosed);
    }
    // 見たあとに営業すると、新しい成績になる
    M_ShopDay(&m, SUSHI_DIFFICULTY_NORMAL, 0);
    CHECK(sShop.daysCompleted == 7 && sShop.lastDay.day == 7);

    // 経営画面の B はモード選択へ、おみせを でる はフィールドへ。店はそのまま
    copy = sShop;
    M_Tap(&m, SUSHI_KEY_B);
    CHECK(m.screen == SUSHI_SCREEN_MODE && m.listMenu.cursor == SUSHI_MODE_ITEM_SHOP);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    CHECK(m.screen == SUSHI_SCREEN_SHOP && memcmp(&sShop, &copy, sizeof(copy)) == 0);
    M_Choose(&m, SUSHI_SHOP_ITEM_LEAVE);
    CHECK(m.screen == SUSHI_SCREEN_EXIT && memcmp(&sShop, &copy, sizeof(copy)) == 0);
    // 入り直しても店は残る
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    CHECK(m.screen == SUSHI_SCREEN_SHOP && memcmp(&sShop, &copy, sizeof(copy)) == 0);
    // 経営の成績画面の おみせを でる
    M_Choose(&m, SUSHI_SHOP_ITEM_OPEN);
    M_Tap(&m, SUSHI_KEY_A);
    M_Play(&m, 1, 0);
    CHECK(m.screen == SUSHI_SCREEN_RESULT && sShop.daysCompleted == 8);
    M_Wait(&m, SUSHI_RESULT_LOCK_FRAMES);
    M_Frame(&m, SUSHI_KEY_DOWN);
    M_Frame(&m, 0);
    copy = sShop;
    M_Tap(&m, SUSHI_KEY_A);
    CHECK(m.screen == SUSHI_SCREEN_EXIT && memcmp(&sShop, &copy, sizeof(copy)) == 0);

    // リセット（電源の入れ直し）で店は消え、次は新しい店になる
    Reset();
    M_Enter(&m);
    CHECK(m.screen == SUSHI_SCREEN_HELP);
    M_Tap(&m, SUSHI_KEY_B);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    CHECK(sShop.funds == 0 && sShop.daysCompleted == 0 && SushiShop_CurrentDay(&sShop) == 1 && !sShop.lastDay.valid && sShop.totalSales == 0);
}

// モードの切り替えと、経営とスコアアタックの独立
static void Test_Modes(void)
{
    static struct Machine m;
    static struct SushiShop copy;
    struct SushiRecord recordCopy;
    u32 i;

    printf("Test_Modes\n");
    Reset();
    SushiRecord_Prepare(&sRecord);
    sRecord.helpSeen = TRUE;
    m.entropy = 5000;
    // スコアアタックだけ遊んだ店は始まらない（sShop は0のまま）
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SCORE);
    M_Tap(&m, SUSHI_KEY_A);
    M_Play(&m, 0, 0);
    CHECK(m.screen == SUSHI_SCREEN_RESULT && m.menu.kind == SUSHI_RESULT_KIND_SCORE && m.result.newRecord);
    CHECK(sRecord.bestSales[SUSHI_DIFFICULTY_NORMAL] == m.result.totalSales && m.result.mode == SUSHI_MODE_SCORE_ATTACK);
    // もういちど・なんいどを かえる・途中の店じまい（フィールドへ、Phase 5 と同じ）
    M_Tap(&m, SUSHI_KEY_A);
    CHECK(m.screen == SUSHI_SCREEN_GAME && m.shopTicket == 0);
    M_Play(&m, 1, 0);
    M_Wait(&m, SUSHI_RESULT_LOCK_FRAMES);
    M_Frame(&m, SUSHI_KEY_DOWN);
    M_Frame(&m, 0);
    M_Tap(&m, SUSHI_KEY_A);
    CHECK(m.screen == SUSHI_SCREEN_DIFFICULTY);
    M_Tap(&m, SUSHI_KEY_A);
    M_Play(&m, 0, 3000);
    CHECK(m.screen == SUSHI_SCREEN_EXIT);
    CHECK(memcmp(&sShop, &(struct SushiShop){0}, sizeof(sShop)) == 0);

    // 経営とスコアアタックを行き来する
    for (i = 0; i < 4; i++)
    {
        M_Enter(&m);
        M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
        M_ShopDay(&m, SUSHI_DIFFICULTY_NORMAL, 0);
        copy = sShop;
        recordCopy = sRecord;
        CHECK(sShop.daysCompleted == i + 1);
        // 経営画面の B → モード選択 → スコアアタック
        M_Tap(&m, SUSHI_KEY_B);
        M_Choose(&m, SUSHI_MODE_ITEM_SCORE);
        CHECK(m.screen == SUSHI_SCREEN_DIFFICULTY && m.session.mode == SUSHI_MODE_SCORE_ATTACK);
        sRecord.bestSales[SUSHI_DIFFICULTY_NORMAL] = 1;
        M_Tap(&m, SUSHI_KEY_A);
        M_Play(&m, 0, 0);
        CHECK(m.menu.kind == SUSHI_RESULT_KIND_SCORE && m.result.newRecord && sRecord.bestSales[SUSHI_DIFFICULTY_NORMAL] == m.result.totalSales);
        CHECK(memcmp(&sShop, &copy, sizeof(copy)) == 0);
        sRecord = recordCopy;
        // 成績画面の おみせをでる
        M_Wait(&m, SUSHI_RESULT_LOCK_FRAMES);
        M_Frame(&m, SUSHI_KEY_UP);
        M_Frame(&m, 0);
        M_Tap(&m, SUSHI_KEY_A);
        CHECK(m.screen == SUSHI_SCREEN_EXIT && memcmp(&sShop, &copy, sizeof(copy)) == 0);
        // 難易度の画面から戻ってモードを変える
        M_Enter(&m);
        M_Choose(&m, SUSHI_MODE_ITEM_SCORE);
        M_Tap(&m, SUSHI_KEY_B);
        CHECK(m.screen == SUSHI_SCREEN_MODE);
        M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
        CHECK(m.screen == SUSHI_SCREEN_SHOP && m.session.mode == SUSHI_MODE_SHOP);
        M_Choose(&m, SUSHI_SHOP_ITEM_LEAVE);
    }
    // 難易度は経営とスコアアタックで共通（最後に選んだもの）
    CHECK(sRecord.lastDifficulty == SUSHI_DIFFICULTY_NORMAL);
}

// 画面の用意の失敗（メモリ不足）: どこでもフィールドへ戻り、店は変わらない
static void Test_LoadFailure(void)
{
    static struct Machine m;
    static struct SushiShop copy;
    u32 target;

    printf("Test_LoadFailure\n");
    for (target = 0; target < 6; target++)
    {
        Reset();
        SushiRecord_Prepare(&sRecord);
        sRecord.helpSeen = TRUE;
        M_Enter(&m);
        M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
        M_ShopDay(&m, SUSHI_DIFFICULTY_EASY, 0);
        copy = sShop;
        m.failNextLoad = TRUE;
        switch (target)
        {
        case 0: M_Choose(&m, SUSHI_SHOP_ITEM_OPEN); break;   // 難易度の画面
        case 1: M_Choose(&m, SUSHI_SHOP_ITEM_VIEW); break;   // 前回の成績
        case 2: M_Tap(&m, SUSHI_KEY_B); break;               // モード選択
        case 3:                                              // 営業の画面（営業を始められない）
            m.failNextLoad = FALSE;
            M_Choose(&m, SUSHI_SHOP_ITEM_OPEN);
            m.failNextLoad = TRUE;
            M_Tap(&m, SUSHI_KEY_A);
            break;
        case 4:                                              // 閉店のあとの成績画面
            m.failNextLoad = FALSE;
            M_Choose(&m, SUSHI_SHOP_ITEM_OPEN);
            M_Tap(&m, SUSHI_KEY_A);
            m.failNextLoad = TRUE;
            M_Play(&m, 0, 0);
            break;
        case 5:                                              // 途中の店じまいのあとの経営画面
            m.failNextLoad = FALSE;
            M_Choose(&m, SUSHI_SHOP_ITEM_OPEN);
            M_Tap(&m, SUSHI_KEY_A);
            m.failNextLoad = TRUE;
            M_Play(&m, 0, 2000);
            break;
        }
        CHECK(m.screen == SUSHI_SCREEN_EXIT && !m.failNextLoad);
        if (target == 4)
        {
            // 正常に閉店した営業は、成績画面が出なくても1回だけ反映済み
            CHECK(sShop.daysCompleted == copy.daysCompleted + 1 && sShop.funds == copy.funds + m.result.totalSales && sShop.openTicket == 0);
        }
        else
        {
            CHECK(sShop.funds == copy.funds && sShop.daysCompleted == copy.daysCompleted && sShop.totalSales == copy.totalSales);
            CHECK(memcmp(&sShop.lastDay, &copy.lastDay, sizeof(copy.lastDay)) == 0 && sShop.openTicket == 0);
        }
        // 入り直せば続きから
        M_Enter(&m);
        M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
        M_ShopDay(&m, SUSHI_DIFFICULTY_EASY, 0);
        CHECK(sShop.daysCompleted == copy.daysCompleted + (target == 4 ? 2 : 1));
    }
    // 前回の成績が無いのに見ようとしても（選べないはずだが）、フィールドへ戻るだけ
    Reset();
    SushiRecord_Prepare(&sRecord);
    sRecord.helpSeen = TRUE;
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    M_Go(&m, SUSHI_FLOW_SHOP_VIEW);
    CHECK(m.screen == SUSHI_SCREEN_EXIT && !sShop.lastDay.valid);
}

// 資金と日数の上限: 回り込まず、売上と資金に入った額を分けて残す
static void Test_Limits(void)
{
    static struct Machine m;
    u32 sales;

    printf("Test_Limits\n");
    Reset();
    SushiRecord_Prepare(&sRecord);
    sRecord.helpSeen = TRUE;
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    sShop.funds = SUSHI_SHOP_FUNDS_MAX - 100;
    sShop.daysCompleted = SUSHI_SHOP_DAYS_MAX - 1;
    sShop.totalSales = SUSHI_SHOP_TOTAL_SALES_MAX - 50;
    M_ShopDay(&m, SUSHI_DIFFICULTY_NORMAL, 0);
    sales = m.result.totalSales;
    CHECK(sales > 100);
    CHECK(sShop.funds == SUSHI_SHOP_FUNDS_MAX && m.shopInfo.fundsAdded == 100 && m.shopInfo.fundsAfter == SUSHI_SHOP_FUNDS_MAX);
    CHECK(sShop.lastDay.totalSales == sales && sShop.lastDay.fundsAdded == 100);
    CHECK(sShop.totalSales == SUSHI_SHOP_TOTAL_SALES_MAX && sShop.daysCompleted == SUSHI_SHOP_DAYS_MAX);
    CHECK(m.shopInfo.day == SUSHI_SHOP_DAYS_MAX && SushiShop_CurrentDay(&sShop) == SUSHI_SHOP_DAYS_MAX);
    // 上限に着いたあとも営業でき、何も回り込まない
    M_ShopDay(&m, SUSHI_DIFFICULTY_EASY, 0);
    CHECK(sShop.funds == SUSHI_SHOP_FUNDS_MAX && m.shopInfo.fundsAdded == 0 && sShop.lastDay.totalSales == m.result.totalSales);
    CHECK(sShop.daysCompleted == SUSHI_SHOP_DAYS_MAX && m.shopInfo.day == SUSHI_SHOP_DAYS_MAX && sShop.totalSales == SUSHI_SHOP_TOTAL_SALES_MAX);
    // 前回の成績でも、売上と資金に入った額は別
    M_Choose(&m, SUSHI_SHOP_ITEM_VIEW);
    CHECK(m.result.totalSales == sShop.lastDay.totalSales && m.shopInfo.fundsAdded == 0 && m.shopInfo.fundsAfter == SUSHI_SHOP_FUNDS_MAX);
    // 経営画面の表示に使う値が、桁の範囲に収まる（資金6桁、日数4桁）
    CHECK(SushiShop_Funds(&sShop) <= 999999 && SushiShop_CurrentDay(&sShop) <= 9999 && sShop.daysCompleted <= 9999 && sShop.lastDay.totalSales <= 999999);
}

// 入店と退出、経営画面と営業の行き来を何度もくり返しても、状態がずれない
static void Test_Repeat(void)
{
    static struct Machine m;
    u32 i, days = 0, funds = 0;

    printf("Test_Repeat\n");
    Reset();
    SushiRecord_Prepare(&sRecord);
    sRecord.helpSeen = TRUE;
    m.entropy = 77;
    for (i = 0; i < 40; i++)
    {
        M_Enter(&m);
        CHECK(m.screen == SUSHI_SCREEN_MODE);
        M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
        if (i % 4 == 0)
        {
            M_ShopDay(&m, i % 8 ? SUSHI_DIFFICULTY_EASY : SUSHI_DIFFICULTY_NORMAL, 0);
            days++;
            funds += m.result.totalSales;
        }
        M_Choose(&m, SUSHI_SHOP_ITEM_LEAVE);
        CHECK(m.screen == SUSHI_SCREEN_EXIT && sShop.daysCompleted == days && sShop.funds == funds && sShop.openTicket == 0);
    }
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    for (i = 0; i < 32; i++)
    {
        // 経営画面 → 難易度 → 営業（途中の店じまい、または閉店）→ 経営画面
        M_Choose(&m, SUSHI_SHOP_ITEM_OPEN);
        M_Tap(&m, SUSHI_KEY_A);
        CHECK(m.screen == SUSHI_SCREEN_GAME && m.shopTicket != 0 && sShop.openTicket == m.shopTicket);
        if (i % 3 == 0)
        {
            M_Play(&m, 0, 0);
            days++;
            funds += m.result.totalSales;
            M_Tap(&m, SUSHI_KEY_A);
        }
        else
        {
            M_Play(&m, 0, 4000 + i * 10);
        }
        CHECK(m.screen == SUSHI_SCREEN_SHOP && sShop.daysCompleted == days && sShop.funds == funds && sShop.openTicket == 0);
    }
}

// ---- Phase 6C: 材料を買う画面と、解放の持ち越し ----
#define INITIAL_MASK (SUSHI_KIND_BIT(SUSHI_KIND_MAGURO) | SUSHI_KIND_BIT(SUSHI_KIND_TAMAGO))

// 材料を買う画面で、row の行を選んで A。confirm が TRUE なら「はい」で決める。結果の action を返す
static enum SushiMarketAction M_MarketPick(struct Machine *m, u32 row, bool32 yes)
{
    u32 guard = 0;
    enum SushiMarketAction action;

    M_Wait(m, SUSHI_RESULT_LOCK_FRAMES + 5);
    while (m->marketMenu.cursor != row && guard++ < 10)
    {
        M_Frame(m, SUSHI_KEY_DOWN);
        M_Frame(m, 0);
    }
    action = SushiMarketMenu_Step(&m->marketMenu, SUSHI_KEY_A, &sShop);
    // M_Frame と同じ扱い（DENIED を数える）
    if (action == SUSHI_MARKET_ACTION_DENIED)
        m->denied++;
    M_Frame(m, 0);
    if (action != SUSHI_MARKET_ACTION_CONFIRM)
        return action;
    M_Wait(m, SUSHI_RESULT_QUIET_FRAMES + 2);
    if (!yes)
    {
        M_Frame(m, SUSHI_KEY_RIGHT);
        M_Frame(m, 0);
    }
    M_Frame(m, SUSHI_KEY_A);
    M_Frame(m, 0);
    return yes ? SUSHI_MARKET_ACTION_BUY : SUSHI_MARKET_ACTION_CANCEL;
}

static void M_Leave(struct Machine *m)
{
    M_Tap(m, SUSHI_KEY_B);
}

static void Test_MarketCycle(void)
{
    static struct Machine m;
    static struct SushiShop copy;
    u32 i, funds, days, sales;

    printf("Test_MarketCycle\n");
    Reset();
    SushiRecord_Prepare(&sRecord);
    sRecord.helpSeen = TRUE;
    m.entropy = 6060;
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    // 新しい店（資金0円）: 材料を買う画面に入れるが、何も買えない
    CHECK(sShop.funds == 0 && SushiShop_RecipeMask(&sShop) == INITIAL_MASK);
    M_Choose(&m, SUSHI_SHOP_ITEM_MARKET);
    CHECK(m.screen == SUSHI_SCREEN_MARKET && m.loads[SUSHI_SCREEN_MARKET] == 1 && m.marketMenu.cursor == 1);
    copy = sShop;
    for (i = 0; i < SUSHI_MARKET_ROWS; i++)
        CHECK(M_MarketPick(&m, i, TRUE) == SUSHI_MARKET_ACTION_DENIED);
    CHECK(memcmp(&sShop, &copy, sizeof(copy)) == 0 && m.bought == 0 && m.denied == SUSHI_MARKET_ROWS);
    M_Leave(&m);
    CHECK(m.screen == SUSHI_SCREEN_SHOP && m.listMenu.cursor == SUSHI_SHOP_ITEM_MARKET);
    // 初期の2種類で営業: 注文はまぐろとたまごだけ
    M_ShopDay(&m, SUSHI_DIFFICULTY_EASY, 0);
    CHECK(m.game.params.orderKinds == INITIAL_MASK);
    // 稼げるまで営業する
    days = 1;
    while (sShop.funds < 2000 && days < 20)
    {
        M_ShopDay(&m, SUSHI_DIFFICULTY_NORMAL, 0);
        days++;
    }
    CHECK(sShop.funds >= 2000);
    // サーモンを買う（「いいえ」では買わない）
    funds = sShop.funds;
    sales = sShop.totalSales;
    M_Choose(&m, SUSHI_SHOP_ITEM_MARKET);
    CHECK(M_MarketPick(&m, 1, FALSE) == SUSHI_MARKET_ACTION_CANCEL && sShop.funds == funds && m.bought == 0);
    CHECK(M_MarketPick(&m, 1, TRUE) == SUSHI_MARKET_ACTION_BUY && m.bought == 1 && m.buyFailed == 0);
    CHECK(sShop.funds == funds - 2000 && SushiShop_IsRecipeUnlocked(&sShop, SUSHI_KIND_SALMON));
    CHECK(sShop.totalSales == sales && sShop.daysCompleted == days);   // 買っても累計売上と日数は変わらない
    // 買い直しはできない
    CHECK(M_MarketPick(&m, 1, TRUE) == SUSHI_MARKET_ACTION_DENIED && sShop.funds == funds - 2000 && m.bought == 1);
    M_Leave(&m);
    // 次の営業から、サーモンが注文される
    M_ShopDay(&m, SUSHI_DIFFICULTY_NORMAL, 0);
    CHECK(m.game.params.orderKinds == (INITIAL_MASK | SUSHI_KIND_BIT(SUSHI_KIND_SALMON)));

    // 店を出て入り直しても、解放は残る
    M_Choose(&m, SUSHI_SHOP_ITEM_LEAVE);
    CHECK(m.screen == SUSHI_SCREEN_EXIT);
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    CHECK(SushiShop_IsRecipeUnlocked(&sShop, SUSHI_KIND_SALMON));
    // 途中の店じまいでも残る
    M_Choose(&m, SUSHI_SHOP_ITEM_OPEN);
    M_Tap(&m, SUSHI_KEY_A);
    CHECK(m.screen == SUSHI_SCREEN_GAME && (m.game.params.orderKinds & SUSHI_KIND_BIT(SUSHI_KIND_SALMON)));
    M_Play(&m, 0, 4000);
    CHECK(m.screen == SUSHI_SCREEN_SHOP && SushiShop_IsRecipeUnlocked(&sShop, SUSHI_KIND_SALMON));
    // スコアアタックはいつも5種類。経営の解放には触れない
    copy = sShop;
    M_Tap(&m, SUSHI_KEY_B);
    CHECK(m.screen == SUSHI_SCREEN_MODE);
    M_Choose(&m, SUSHI_MODE_ITEM_SCORE);
    M_Tap(&m, SUSHI_KEY_A);
    CHECK(m.screen == SUSHI_SCREEN_GAME && m.game.params.orderKinds == SUSHI_KIND_MASK_ALL);
    M_Play(&m, 0, 0);
    CHECK(memcmp(&sShop, &copy, sizeof(copy)) == 0);
    M_Tap(&m, SUSHI_KEY_A);   // 成績画面から（スコアアタックの最初の項目）
    // 難易度を変えても残る
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    M_ShopDay(&m, SUSHI_DIFFICULTY_EASY, 0);
    CHECK(m.game.params.orderKinds == (INITIAL_MASK | SUSHI_KIND_BIT(SUSHI_KIND_SALMON)) && m.game.difficulty == SUSHI_DIFFICULTY_EASY);
    M_ShopDay(&m, SUSHI_DIFFICULTY_NORMAL, 0);
    CHECK(m.game.params.orderKinds == (INITIAL_MASK | SUSHI_KIND_BIT(SUSHI_KIND_SALMON)) && m.game.difficulty == SUSHI_DIFFICULTY_NORMAL);

    // 全部を買う
    sShop.funds = 7500;
    M_Choose(&m, SUSHI_SHOP_ITEM_MARKET);
    CHECK(M_MarketPick(&m, 4, TRUE) == SUSHI_MARKET_ACTION_BUY);
    CHECK(M_MarketPick(&m, 2, TRUE) == SUSHI_MARKET_ACTION_BUY);
    CHECK(sShop.funds == 0 && SushiShop_RecipeMask(&sShop) == SUSHI_KIND_MASK_ALL && m.buyFailed == 0);
    for (i = 0; i < SUSHI_MARKET_ROWS; i++)
        CHECK(M_MarketPick(&m, i, TRUE) == SUSHI_MARKET_ACTION_DENIED);
    M_Leave(&m);
    M_ShopDay(&m, SUSHI_DIFFICULTY_NORMAL, 0);
    // 全部を解放: 5種類、店 Lv.4 で来店の間隔 85%、調理台 Lv.1 で調理時間 200%（Phase 6D）
    CHECK(m.game.params.orderKinds == SUSHI_KIND_MASK_ALL && m.game.params.cookPercent == 200);
    CHECK(m.game.params.arrivalMinFrames == (SUSHI_ARRIVAL_MIN_FRAMES * 85 + 50) / 100 && m.game.params.arrivalMaxFrames == (SUSHI_ARRIVAL_MAX_FRAMES * 85 + 50) / 100);
    CHECK(m.game.params.patienceFrames == SUSHI_PATIENCE_FRAMES && m.game.params.businessFrames == SUSHI_BUSINESS_FRAMES);

    // 電源を入れ直す（リセット）と初めの状態
    Reset();
    SushiRecord_Prepare(&sRecord);
    sRecord.helpSeen = TRUE;
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    CHECK(sShop.funds == 0 && SushiShop_RecipeMask(&sShop) == INITIAL_MASK);
    M_ShopDay(&m, SUSHI_DIFFICULTY_EASY, 0);
    CHECK(m.game.params.orderKinds == INITIAL_MASK);
}

// 営業の日の間は解放が変わらない（その日の営業の値は始めたときに写したもの）。壊れた店では営業を始めない
static void Test_MarketSnapshot(void)
{
    static struct Machine m;
    static struct SushiShop copy;
    u32 i;

    printf("Test_MarketSnapshot\n");
    Reset();
    SushiRecord_Prepare(&sRecord);
    sRecord.helpSeen = TRUE;
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    M_Choose(&m, SUSHI_SHOP_ITEM_OPEN);
    M_Tap(&m, SUSHI_KEY_A);
    CHECK(m.screen == SUSHI_SCREEN_GAME && m.game.params.orderKinds == INITIAL_MASK);
    // 営業の途中で店のデータが変わっても（起きないはずだが）、その日の注文は変わらない
    sShop.recipeUnlocked[SUSHI_KIND_MENEGI] = TRUE;
    for (i = 0; i < 3000; i++)
        SushiLogic_Step(&m.game, 0);
    CHECK(m.game.params.orderKinds == INITIAL_MASK);
    M_Play(&m, 2, 0);
    M_Tap(&m, SUSHI_KEY_A);
    CHECK(m.screen == SUSHI_SCREEN_SHOP);
    sShop.recipeUnlocked[SUSHI_KIND_MENEGI] = FALSE;
    // 版の違う（壊れた）店: 営業を始めず、フィールドへ戻る。全部の鮨で始めることはしない
    sShop.version++;
    copy = sShop;
    M_Choose(&m, SUSHI_SHOP_ITEM_OPEN);
    M_Tap(&m, SUSHI_KEY_A);
    CHECK(m.screen == SUSHI_SCREEN_EXIT && memcmp(&sShop, &copy, sizeof(copy)) == 0 && sShop.openTicket == 0);
    // 入り直すと、最後に保存ブロックへ書いた店に戻る（Phase 6F。6A〜6E は RAM だけだったので新しい店になった）。
    // 保存ブロックは、その日の反映のとき（試験でめねぎを足していたとき）に書いたもの
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    CHECK(SushiShopSave_Unpack(sBlock, &copy) == SUSHI_SHOP_SAVE_OK);
    CHECK(SushiShop_IsReady(&sShop) && memcmp(&sShop, &copy, sizeof(copy)) == 0 && sShop.funds == 0 && sShop.daysCompleted == 1);
    CHECK(SushiShop_RecipeMask(&sShop) == (INITIAL_MASK | SUSHI_KIND_BIT(SUSHI_KIND_MENEGI)));
}

// 材料を買う画面の出入りをくり返す。用意に失敗してもデータは変わらない
static void Test_MarketRepeat(void)
{
    static struct Machine m;
    static struct SushiShop copy;
    u32 i, guard;

    printf("Test_MarketRepeat\n");
    Reset();
    SushiRecord_Prepare(&sRecord);
    sRecord.helpSeen = TRUE;
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    sShop.funds = 2000;
    copy = sShop;
    for (i = 0; i < 40; i++)
    {
        M_Choose(&m, SUSHI_SHOP_ITEM_MARKET);
        CHECK(m.screen == SUSHI_SCREEN_MARKET && m.marketMenu.cursor == (i == 0 ? 1 : i % SUSHI_MARKET_ROWS));
        // カーソルを動かして出る。次に入ったときはその行から
        M_Wait(&m, SUSHI_RESULT_LOCK_FRAMES + 5);
        for (guard = 0; m.marketMenu.cursor != (i + 1) % SUSHI_MARKET_ROWS && guard < 10; guard++)
        {
            M_Frame(&m, SUSHI_KEY_DOWN);
            M_Frame(&m, 0);
        }
        M_Leave(&m);
        CHECK(m.screen == SUSHI_SCREEN_SHOP);
    }
    CHECK(memcmp(&sShop, &copy, sizeof(copy)) == 0 && m.loads[SUSHI_SCREEN_MARKET] == 40);
    // 用意に失敗: フィールドへ戻り、店は変わらない。入り直せば続きから
    M_Wait(&m, SUSHI_RESULT_LOCK_FRAMES + 5);
    m.failNextLoad = TRUE;
    M_Choose(&m, SUSHI_SHOP_ITEM_MARKET);
    CHECK(m.screen == SUSHI_SCREEN_EXIT && memcmp(&sShop, &copy, sizeof(copy)) == 0);
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    M_Choose(&m, SUSHI_SHOP_ITEM_MARKET);
    CHECK(M_MarketPick(&m, 1, TRUE) == SUSHI_MARKET_ACTION_BUY && sShop.funds == 0 && m.buyFailed == 0);
    // 買ってすぐ経営画面へ戻り、また入る: 1回分しか払っていない
    M_Leave(&m);
    M_Choose(&m, SUSHI_SHOP_ITEM_MARKET);
    for (i = 0; i < 200; i++)
        M_Frame(&m, (i & 1) ? 0 : SUSHI_KEY_A);
    CHECK(sShop.funds == 0 && m.bought == 1 && m.screen == SUSHI_SCREEN_MARKET);
}

// ---- Phase 6D: 設備を強化する画面と、強化の持ち越し ----
static void Test_EquipCycle(void)
{
    static struct Machine m;
    static struct SushiShop copy;
    struct SushiDifficultyParams expect;
    u32 i;

    printf("Test_EquipCycle\n");
    Reset();
    SushiRecord_Prepare(&sRecord);
    sRecord.helpSeen = TRUE;
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    // 新しい店: どちらも Lv.1。資金0円ではどの行も確認を開かず、何も変わらない
    M_Choose(&m, SUSHI_SHOP_ITEM_EQUIP);
    CHECK(m.screen == SUSHI_SCREEN_EQUIP && m.marketMenu.list == SUSHI_MARKET_LIST_EQUIPMENT && m.marketMenu.cursor == 0);
    copy = sShop;
    for (i = 0; i < SUSHI_EQUIP_COUNT; i++)
        CHECK(M_MarketPick(&m, i, TRUE) == SUSHI_MARKET_ACTION_DENIED);
    CHECK(memcmp(&sShop, &copy, sizeof(copy)) == 0 && m.upgraded == 0);
    M_Leave(&m);
    CHECK(m.screen == SUSHI_SCREEN_SHOP && m.listMenu.cursor == SUSHI_SHOP_ITEM_EQUIP);
    // 初期の店の営業: 調理台 Lv.1 で調理時間 60 フレーム
    M_ShopDay(&m, SUSHI_DIFFICULTY_NORMAL, 0);
    CHECK(m.game.params.cookPercent == 200 && SushiLogic_CookFrames(&m.game, SUSHI_KIND_MAGURO) == 60);
    CHECK(m.game.params.patienceFrames == SUSHI_PATIENCE_FRAMES);
    // 調理台を Lv.2 に（いいえ・B では変わらない）
    sShop.funds = 7500;
    sShop.totalSales = 777;
    M_Choose(&m, SUSHI_SHOP_ITEM_EQUIP);
    CHECK(M_MarketPick(&m, SUSHI_EQUIP_COUNTER, FALSE) == SUSHI_MARKET_ACTION_CANCEL && sShop.funds == 7500 && sShop.equipLevel[0] == 0);
    CHECK(M_MarketPick(&m, SUSHI_EQUIP_COUNTER, TRUE) == SUSHI_MARKET_ACTION_BUY);
    CHECK(sShop.funds == 0 && sShop.equipLevel[0] == 1 && sShop.totalSales == 777 && m.upgraded == 1 && m.buyFailed == 0);
    // 連打しても二度は上がらない
    for (i = 0; i < 120; i++)
        M_Frame(&m, (i & 1) ? 0 : SUSHI_KEY_A);
    CHECK(sShop.funds == 0 && sShop.equipLevel[0] == 1 && m.upgraded == 1);
    M_Leave(&m);
    M_ShopDay(&m, SUSHI_DIFFICULTY_EASY, 0);
    CHECK(m.game.params.cookPercent == 150 && SushiLogic_CookFrames(&m.game, SUSHI_KIND_MAGURO) == 45);
    // 客席を Lv.3 まで、調理台を Lv.3 に
    sShop.funds = 6000 + 12000 + 15000;
    M_Choose(&m, SUSHI_SHOP_ITEM_EQUIP);
    CHECK(M_MarketPick(&m, SUSHI_EQUIP_SEATING, TRUE) == SUSHI_MARKET_ACTION_BUY);
    CHECK(M_MarketPick(&m, SUSHI_EQUIP_SEATING, TRUE) == SUSHI_MARKET_ACTION_BUY);
    CHECK(M_MarketPick(&m, SUSHI_EQUIP_SEATING, TRUE) == SUSHI_MARKET_ACTION_DENIED);   // 最大
    CHECK(M_MarketPick(&m, SUSHI_EQUIP_COUNTER, TRUE) == SUSHI_MARKET_ACTION_BUY);
    CHECK(M_MarketPick(&m, SUSHI_EQUIP_COUNTER, TRUE) == SUSHI_MARKET_ACTION_DENIED);
    CHECK(sShop.funds == 0 && sShop.equipLevel[0] == 2 && sShop.equipLevel[1] == 2 && m.upgraded == 4);
    M_Leave(&m);
    M_ShopDay(&m, SUSHI_DIFFICULTY_NORMAL, 0);
    // 調理台 Lv.3（100%）・客席 Lv.3（120%）・店 Lv.1: 表の値と違うのは注文の種類と待ち時間だけ
    expect = gSushiDifficulties[SUSHI_DIFFICULTY_NORMAL];
    expect.orderKinds = INITIAL_MASK;
    expect.patienceFrames = 1440;
    CHECK(memcmp(&m.game.params, &expect, sizeof(expect)) == 0);
    // 材料を買うと店の段階が上がり、来店の間隔が縮む
    sShop.funds = 2000;
    M_Choose(&m, SUSHI_SHOP_ITEM_MARKET);
    CHECK(M_MarketPick(&m, 1, TRUE) == SUSHI_MARKET_ACTION_BUY);
    M_Leave(&m);
    CHECK(SushiShop_Stage(&sShop) == 2);
    M_ShopDay(&m, SUSHI_DIFFICULTY_NORMAL, 0);
    CHECK(m.game.params.arrivalMinFrames == 171 && m.game.params.arrivalMaxFrames == 285);
    // スコアアタックへ切り替え: 表の値のまま（調理 30 フレーム、待ち 1200）、経営のデータは変わらない
    copy = sShop;
    M_Tap(&m, SUSHI_KEY_B);
    CHECK(m.screen == SUSHI_SCREEN_MODE);
    M_Choose(&m, SUSHI_MODE_ITEM_SCORE);
    M_Wait(&m, SUSHI_RESULT_LOCK_FRAMES);
    M_Tap(&m, SUSHI_KEY_A);
    CHECK(m.screen == SUSHI_SCREEN_GAME);
    CHECK(memcmp(&m.game.params, Sushi_DifficultyParams(m.session.difficulty), sizeof(m.game.params)) == 0);
    CHECK(SushiLogic_CookFrames(&m.game, SUSHI_KIND_MAGURO) == 30);
    M_Play(&m, 0, 0);
    CHECK(memcmp(&sShop, &copy, sizeof(copy)) == 0);
    // 店を出て入り直しても残る
    M_Tap(&m, SUSHI_KEY_DOWN);
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    CHECK(sShop.equipLevel[0] == 2 && sShop.equipLevel[1] == 2 && SushiShop_Stage(&sShop) == 2);
    // リセットで初めの状態
    Reset();
    SushiRecord_Prepare(&sRecord);
    sRecord.helpSeen = TRUE;
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    CHECK(sShop.equipLevel[0] == 0 && sShop.equipLevel[1] == 0 && SushiShop_Stage(&sShop) == 1 && sShop.funds == 0);
}

// 設備の画面の出入りをくり返す。用意に失敗してもデータは変わらない
static void Test_EquipRepeat(void)
{
    static struct Machine m;
    static struct SushiShop copy;
    u32 i;

    printf("Test_EquipRepeat\n");
    Reset();
    SushiRecord_Prepare(&sRecord);
    sRecord.helpSeen = TRUE;
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    sShop.funds = 3000;
    copy = sShop;
    for (i = 0; i < 40; i++)
    {
        M_Choose(&m, SUSHI_SHOP_ITEM_EQUIP);
        CHECK(m.screen == SUSHI_SCREEN_EQUIP && m.marketMenu.cursor == i % SUSHI_EQUIP_COUNT);
        M_Wait(&m, SUSHI_RESULT_LOCK_FRAMES + 5);
        M_Frame(&m, SUSHI_KEY_DOWN);
        M_Frame(&m, 0);
        M_Leave(&m);
        CHECK(m.screen == SUSHI_SCREEN_SHOP);
        // 材料の画面のカーソルとは別に覚える
        CHECK(m.marketCursor == 1);
    }
    CHECK(memcmp(&sShop, &copy, sizeof(copy)) == 0 && m.loads[SUSHI_SCREEN_EQUIP] == 40);
    M_Wait(&m, SUSHI_RESULT_LOCK_FRAMES + 5);
    m.failNextLoad = TRUE;
    M_Choose(&m, SUSHI_SHOP_ITEM_EQUIP);
    CHECK(m.screen == SUSHI_SCREEN_EXIT && memcmp(&sShop, &copy, sizeof(copy)) == 0);
}

// ---- Phase 6E の正式採用: 採用した組み合わせの店で、材料の順・値段・設備・営業の値・スコアアタック ----
// このファイルは 6D の組み合わせで作る（run.sh）ので、店に入ったあとで 6E の組み合わせに切り替えて確かめる
static void Test_AdoptedShop(void)
{
    static struct Machine m;
    static struct SushiShop copy;
    u32 i;

    printf("Test_AdoptedShop\n");
    Reset();
    SushiRecord_Prepare(&sRecord);
    sRecord.helpSeen = TRUE;
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    SushiShop_SetBalance(&sShop, &gSushiShopBalancePresets[SUSHI_SHOP_BALANCE_6E]);
    // 資金が足りていても、いか（6,000円）より先にサーモン・めねぎは買えない
    sShop.funds = 6000 + 12000 + 18000;
    M_Choose(&m, SUSHI_SHOP_ITEM_MARKET);
    copy = sShop;
    CHECK(M_MarketPick(&m, 1, TRUE) == SUSHI_MARKET_ACTION_DENIED && M_MarketPick(&m, 4, TRUE) == SUSHI_MARKET_ACTION_DENIED);
    CHECK(memcmp(&sShop, &copy, sizeof(copy)) == 0 && m.bought == 0);
    CHECK(M_MarketPick(&m, 2, TRUE) == SUSHI_MARKET_ACTION_BUY && sShop.funds == 12000 + 18000);
    CHECK(M_MarketPick(&m, 4, TRUE) == SUSHI_MARKET_ACTION_DENIED && sShop.funds == 12000 + 18000);
    CHECK(M_MarketPick(&m, 1, TRUE) == SUSHI_MARKET_ACTION_BUY && sShop.funds == 18000);
    CHECK(M_MarketPick(&m, 4, TRUE) == SUSHI_MARKET_ACTION_BUY && sShop.funds == 0);
    CHECK(SushiShop_RecipeMask(&sShop) == SUSHI_KIND_MASK_ALL && m.bought == 3 && m.buyFailed == 0);
    M_Leave(&m);
    // 設備は 7,500円・6,000円から
    sShop.funds = 7499;
    M_Choose(&m, SUSHI_SHOP_ITEM_EQUIP);
    CHECK(M_MarketPick(&m, SUSHI_EQUIP_COUNTER, TRUE) == SUSHI_MARKET_ACTION_DENIED && sShop.equipLevel[0] == 0);
    sShop.funds = 7500 + 6000;
    CHECK(M_MarketPick(&m, SUSHI_EQUIP_COUNTER, TRUE) == SUSHI_MARKET_ACTION_BUY && sShop.funds == 6000);
    CHECK(M_MarketPick(&m, SUSHI_EQUIP_SEATING, TRUE) == SUSHI_MARKET_ACTION_BUY && sShop.funds == 0);
    M_Leave(&m);
    // 5種類で店 Lv.4: 来店の間隔は B の 90%、売値は 6E の表
    M_ShopDay(&m, SUSHI_DIFFICULTY_NORMAL, 0);
    CHECK(m.game.params.orderKinds == SUSHI_KIND_MASK_ALL && m.game.params.priceTable == SUSHI_PRICES_6E);
    CHECK(m.game.params.arrivalMinFrames == (SUSHI_ARRIVAL_MIN_FRAMES * 90 + 50) / 100 && m.game.params.arrivalMaxFrames == (SUSHI_ARRIVAL_MAX_FRAMES * 90 + 50) / 100);
    CHECK(m.game.params.cookPercent == 150 && m.game.params.patienceFrames == 1320);
    // スコアアタックは難易度の表のまま（Phase 5 の売値・調理時間・来店の間隔）。経営のデータは変わらない
    copy = sShop;
    M_Tap(&m, SUSHI_KEY_B);
    CHECK(m.screen == SUSHI_SCREEN_MODE);
    M_Choose(&m, SUSHI_MODE_ITEM_SCORE);
    M_Wait(&m, SUSHI_RESULT_LOCK_FRAMES);
    M_Tap(&m, SUSHI_KEY_A);
    CHECK(m.screen == SUSHI_SCREEN_GAME);
    CHECK(memcmp(&m.game.params, Sushi_DifficultyParams(m.session.difficulty), sizeof(m.game.params)) == 0);
    CHECK(m.game.params.priceTable == SUSHI_PRICES_STANDARD && SushiLogic_CookFrames(&m.game, SUSHI_KIND_MAGURO) == 30);
    M_Play(&m, 0, 0);
    CHECK(memcmp(&sShop, &copy, sizeof(copy)) == 0);
    for (i = 0; i < SUSHI_KIND_COUNT; i++)
        CHECK(Sushi_SalePrice(SUSHI_PRICES_STANDARD, i) == gSushiRecipes[i].price);
}

// Phase 6F: 保存ブロック（SaveBlock3 の RAM）とのつなぎ。営業の反映と購入のたびに書き、スコアアタックでは書かない。
// 読めないデータでは経営モードを選べず、ブロックは1バイトも変わらない
static bool32 BlockIsShop(void)
{
    static struct SushiShop back;
    struct SushiShop a = sShop;

    if (SushiShopSave_Unpack(sBlock, &back) != SUSHI_SHOP_SAVE_OK)
        return FALSE;
    a.lastTicket = a.openTicket = 0;
    return memcmp(&a, &back, sizeof(a)) == 0 && memcmp(sBlock, sSynced, sizeof(sBlock)) == 0;
}

static void Test_SaveFlow(void)
{
    static struct Machine m;
    static struct SushiShop copy;
    u8 before[SUSHI_SHOP_SAVE_SIZE], flash[SUSHI_SHOP_SAVE_SIZE];
    u32 kind;

    printf("Test_SaveFlow\n");
    Reset();
    SushiRecord_Prepare(&sRecord);
    sRecord.helpSeen = TRUE;
    m.entropy = 7000;
    // 店のデータが無いセーブ: 経営モードを選ぶと新しい店を始め、ブロックに書く
    M_Enter(&m);
    CHECK(m.screen == SUSHI_SCREEN_MODE && SushiListMenu_IsEnabled(&m.listMenu, SUSHI_MODE_ITEM_SHOP));
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    CHECK(m.screen == SUSHI_SCREEN_SHOP && SushiShop_IsReady(&sShop) && sShop.balance.unlockOrder == SUSHI_UNLOCK_ORDER_FREE);
    CHECK(SushiShopSave_Check(sBlock) == SUSHI_SHOP_SAVE_OK && BlockIsShop());
    // 営業を反映したら書く
    M_ShopDay(&m, SUSHI_DIFFICULTY_NORMAL, 0);
    CHECK(sShop.daysCompleted == 1 && sShop.funds > 0 && BlockIsShop());
    // 途中の店じまい: 店もブロックも変わらない
    memcpy(before, sBlock, sizeof(before));
    M_Choose(&m, SUSHI_SHOP_ITEM_OPEN);
    M_Tap(&m, SUSHI_KEY_A);
    M_Play(&m, 0, 3000);
    CHECK(memcmp(before, sBlock, sizeof(before)) == 0 && sShop.daysCompleted == 1);
    // 購入したら書く。買えなかったときは書かない
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    CHECK(m.screen == SUSHI_SCREEN_SHOP && sShop.daysCompleted == 1);
    sShop.funds = 2000;                  // 試験のために資金を変える（まだ書いていない）
    memcpy(before, sBlock, sizeof(before));
    M_Choose(&m, SUSHI_SHOP_ITEM_MARKET);
    CHECK(M_MarketPick(&m, 4, TRUE) == SUSHI_MARKET_ACTION_DENIED && memcmp(before, sBlock, sizeof(before)) == 0);
    CHECK(M_MarketPick(&m, 1, TRUE) == SUSHI_MARKET_ACTION_BUY && sShop.funds == 0 && BlockIsShop());
    M_Leave(&m);
    sShop.funds = 999999;
    M_Choose(&m, SUSHI_SHOP_ITEM_EQUIP);
    CHECK(M_MarketPick(&m, SUSHI_EQUIP_SEATING, TRUE) == SUSHI_MARKET_ACTION_BUY && BlockIsShop() && SushiShop_EquipmentLevel(&sShop, SUSHI_EQUIP_SEATING) == 1);
    M_Leave(&m);
    // レポートを書いて、電源を入れ直す（RAM は0、SaveBlock3 はレポートのときの値）
    memcpy(flash, sBlock, sizeof(flash));
    copy = sShop;
    Reset();
    SushiRecord_Prepare(&sRecord);
    sRecord.helpSeen = TRUE;
    memcpy(sBlock, flash, sizeof(flash));
    M_Enter(&m);
    M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
    copy.lastTicket = copy.openTicket = 0;
    CHECK(m.screen == SUSHI_SCREEN_SHOP && memcmp(&sShop, &copy, sizeof(copy)) == 0);
    CHECK(SushiListMenu_IsEnabled(&m.listMenu, SUSHI_SHOP_ITEM_VIEW));   // 前回の成績も戻る
    // スコアアタックでは書かない
    memcpy(before, sBlock, sizeof(before));
    M_Tap(&m, SUSHI_KEY_B);
    CHECK(m.screen == SUSHI_SCREEN_MODE);
    M_Choose(&m, SUSHI_MODE_ITEM_SCORE);
    M_Wait(&m, SUSHI_RESULT_LOCK_FRAMES);
    M_Tap(&m, SUSHI_KEY_A);
    M_Play(&m, 0, 0);
    CHECK(m.screen == SUSHI_SCREEN_RESULT && m.result.mode == SUSHI_MODE_SCORE_ATTACK && memcmp(before, sBlock, sizeof(before)) == 0);
    // 読めないデータ（知らない版、壊れている、ほかのデータ）: 経営モードは選べず、ブロックは変わらない
    for (kind = 0; kind < 3; kind++)
    {
        memcpy(sBlock, flash, sizeof(flash));
        if (kind == 0)
            sBlock[4] = 2;
        else if (kind == 1)
            sBlock[10] ^= 4;
        else
            sBlock[1] = 0;
        memcpy(before, sBlock, sizeof(before));
        memset(&sShop, 0, sizeof(sShop));
        memset(sSynced, 0, sizeof(sSynced));
        M_Enter(&m);
        CHECK(m.screen == SUSHI_SCREEN_MODE && !SushiListMenu_IsEnabled(&m.listMenu, SUSHI_MODE_ITEM_SHOP));
        M_Choose(&m, SUSHI_MODE_ITEM_SHOP);
        CHECK(m.screen == SUSHI_SCREEN_MODE && m.denied == 1 && !SushiShop_IsReady(&sShop) && memcmp(before, sBlock, sizeof(before)) == 0);
        // スコアアタックはふつうに遊べる
        M_Choose(&m, SUSHI_MODE_ITEM_SCORE);
        CHECK(m.screen == SUSHI_SCREEN_DIFFICULTY);
        M_Tap(&m, SUSHI_KEY_A);
        M_Play(&m, 0, 0);
        CHECK(m.screen == SUSHI_SCREEN_RESULT && memcmp(before, sBlock, sizeof(before)) == 0);
    }
}

int main(void)
{
    Test_FlowTable();
    Test_ListMenu();
    Test_ResultKinds();
    Test_FirstEntry();
    Test_ShopCycle();
    Test_Modes();
    Test_LoadFailure();
    Test_Limits();
    Test_Repeat();
    Test_MarketCycle();
    Test_MarketSnapshot();
    Test_MarketRepeat();
    Test_EquipCycle();
    Test_AdoptedShop();
    Test_EquipRepeat();
    Test_SaveFlow();
    printf("%u checks, %u failures\n", sChecks, sFailures);
    return sFailures != 0;
}
