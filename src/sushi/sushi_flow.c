#include "sushi/sushi_flow.h"

void SushiFlow_Init(struct SushiFlow *flow, bool32 showHelp)
{
    flow->screen = showHelp ? SUSHI_SCREEN_HELP : SUSHI_SCREEN_MODE;
    flow->helpReturn = SUSHI_SCREEN_MODE;
    flow->viewOnly = FALSE;
    flow->shopOnly = FALSE;
}

void SushiFlow_InitShop(struct SushiFlow *flow, struct SushiSession *session, bool32 showHelp)
{
    SushiFlow_Init(flow, showHelp);
    session->mode = SUSHI_MODE_SHOP;
    flow->shopOnly = TRUE;
    flow->helpReturn = SUSHI_SCREEN_SHOP;
    if (!showHelp)
        flow->screen = SUSHI_SCREEN_SHOP;
}

static u32 Next(struct SushiFlow *flow, struct SushiSession *session, u32 event)
{
    bool32 shop = session->mode == SUSHI_MODE_SHOP;

    if (event == SUSHI_FLOW_LOAD_FAILED)
        return SUSHI_SCREEN_EXIT;
    switch (flow->screen)
    {
    case SUSHI_SCREEN_HELP:
        if (event == SUSHI_FLOW_HELP_CLOSE)
            return flow->helpReturn;
        break;
    case SUSHI_SCREEN_MODE:
        if (event == SUSHI_FLOW_MODE_SHOP)
        {
            session->mode = SUSHI_MODE_SHOP;
            return SUSHI_SCREEN_SHOP;
        }
        if (event == SUSHI_FLOW_MODE_SCORE)
        {
            session->mode = SUSHI_MODE_SCORE_ATTACK;
            return SUSHI_SCREEN_DIFFICULTY;
        }
        if (event == SUSHI_FLOW_MODE_LEAVE)
            return SUSHI_SCREEN_EXIT;
        break;
    case SUSHI_SCREEN_SHOP:
        if (event == SUSHI_FLOW_SHOP_OPEN)
            return SUSHI_SCREEN_DIFFICULTY;
        if (event == SUSHI_FLOW_SHOP_VIEW)
        {
            flow->viewOnly = TRUE;
            return SUSHI_SCREEN_RESULT;
        }
        if (event == SUSHI_FLOW_SHOP_LEAVE)
            return SUSHI_SCREEN_EXIT;
        if (event == SUSHI_FLOW_SHOP_BACK)
            return flow->shopOnly ? SUSHI_SCREEN_EXIT : SUSHI_SCREEN_MODE;
        if (event == SUSHI_FLOW_SHOP_MARKET)
            return SUSHI_SCREEN_MARKET;
        if (event == SUSHI_FLOW_SHOP_EQUIP)
            return SUSHI_SCREEN_EQUIP;
        break;
    case SUSHI_SCREEN_MARKET:
        if (event == SUSHI_FLOW_MARKET_BACK)
            return SUSHI_SCREEN_SHOP;
        break;
    case SUSHI_SCREEN_EQUIP:
        if (event == SUSHI_FLOW_EQUIP_BACK)
            return SUSHI_SCREEN_SHOP;
        break;
    case SUSHI_SCREEN_DIFFICULTY:
        if (event == SUSHI_FLOW_DIFFICULTY_DECIDE)
            return SUSHI_SCREEN_GAME;
        if (event == SUSHI_FLOW_DIFFICULTY_BACK)
            return shop ? SUSHI_SCREEN_SHOP : SUSHI_SCREEN_MODE;
        if (event == SUSHI_FLOW_DIFFICULTY_HELP)
        {
            flow->helpReturn = SUSHI_SCREEN_DIFFICULTY;
            return SUSHI_SCREEN_HELP;
        }
        break;
    case SUSHI_SCREEN_GAME:
        if (event == SUSHI_FLOW_GAME_FINISHED)
        {
            flow->viewOnly = FALSE;
            return SUSHI_SCREEN_RESULT;
        }
        if (event == SUSHI_FLOW_GAME_ABORTED)
            return shop ? SUSHI_SCREEN_SHOP : SUSHI_SCREEN_EXIT;
        break;
    case SUSHI_SCREEN_RESULT:
        if (flow->viewOnly)
        {
            if (event == SUSHI_FLOW_RESULT_SHOP)
            {
                flow->viewOnly = FALSE;
                return SUSHI_SCREEN_SHOP;
            }
            break;
        }
        if (event == SUSHI_FLOW_RESULT_LEAVE)
            return SUSHI_SCREEN_EXIT;
        if (shop && event == SUSHI_FLOW_RESULT_SHOP)
            return SUSHI_SCREEN_SHOP;
        if (!shop && event == SUSHI_FLOW_RESULT_RETRY)
            return SUSHI_SCREEN_GAME;
        if (!shop && event == SUSHI_FLOW_RESULT_DIFFICULTY)
            return SUSHI_SCREEN_DIFFICULTY;
        break;
    }
    return flow->screen;
}

u32 SushiFlow_Next(struct SushiFlow *flow, struct SushiSession *session, u32 event)
{
    flow->screen = Next(flow, session, event);
    return flow->screen;
}

void SushiListMenu_Init(struct SushiListMenu *menu, u32 count, u32 cursor, u32 disabled)
{
    menu->lock = SUSHI_DIFFICULTY_LOCK_FRAMES;
    menu->count = count != 0 && count <= SUSHI_LIST_MAX_ITEMS ? count : 1;
    menu->cursor = cursor < menu->count ? cursor : 0;
    menu->disabled = disabled & ((1 << menu->count) - 1);
    menu->decided = FALSE;
    menu->prevHeld = 0xFFFF; // 前の画面から押しっぱなしのキーは無視
}

bool32 SushiListMenu_IsEnabled(const struct SushiListMenu *menu, u32 item)
{
    return item < menu->count && !(menu->disabled & (1 << item));
}

enum SushiListAction SushiListMenu_Step(struct SushiListMenu *menu, u16 held)
{
    u16 newKeys = held & ~menu->prevHeld;

    menu->prevHeld = held;
    if (menu->decided)
        return SUSHI_LIST_ACTION_NONE;
    if (menu->lock > 0)
    {
        // 話しかけたときや前の画面からの A・B 連打で決めてしまわないよう、連打が止まるまで待つ。
        menu->lock--;
        if ((newKeys & (SUSHI_KEY_A | SUSHI_KEY_B)) && menu->lock < SUSHI_RESULT_QUIET_FRAMES)
            menu->lock = SUSHI_RESULT_QUIET_FRAMES;
    }
    else if (newKeys & SUSHI_KEY_A)
    {
        if (!SushiListMenu_IsEnabled(menu, menu->cursor))
            return SUSHI_LIST_ACTION_DENIED;
        menu->decided = TRUE;
        return SUSHI_LIST_ACTION_DECIDE;
    }
    else if (newKeys & SUSHI_KEY_B)
    {
        menu->decided = TRUE;
        return SUSHI_LIST_ACTION_CANCEL;
    }
    if (newKeys & (SUSHI_KEY_UP | SUSHI_KEY_DOWN))
    {
        // 同時に押したら下を優先する。
        menu->cursor = (menu->cursor + ((newKeys & SUSHI_KEY_DOWN) ? 1 : menu->count - 1)) % menu->count;
        return SUSHI_LIST_ACTION_CURSOR;
    }
    return SUSHI_LIST_ACTION_NONE;
}

u32 SushiFlow_ModeEvent(enum SushiListAction action, u32 cursor)
{
    if (action == SUSHI_LIST_ACTION_CANCEL)
        return SUSHI_FLOW_MODE_LEAVE;
    if (action != SUSHI_LIST_ACTION_DECIDE)
        return SUSHI_FLOW_NONE;
    if (cursor == SUSHI_MODE_ITEM_SHOP)
        return SUSHI_FLOW_MODE_SHOP;
    if (cursor == SUSHI_MODE_ITEM_SCORE)
        return SUSHI_FLOW_MODE_SCORE;
    return SUSHI_FLOW_MODE_LEAVE;
}

u32 SushiFlow_ShopEvent(enum SushiListAction action, u32 cursor)
{
    if (action == SUSHI_LIST_ACTION_CANCEL)
        return SUSHI_FLOW_SHOP_BACK;
    if (action != SUSHI_LIST_ACTION_DECIDE)
        return SUSHI_FLOW_NONE;
    if (cursor == SUSHI_SHOP_ITEM_OPEN)
        return SUSHI_FLOW_SHOP_OPEN;
    if (cursor == SUSHI_SHOP_ITEM_MARKET)
        return SUSHI_FLOW_SHOP_MARKET;
    if (cursor == SUSHI_SHOP_ITEM_EQUIP)
        return SUSHI_FLOW_SHOP_EQUIP;
    if (cursor == SUSHI_SHOP_ITEM_VIEW)
        return SUSHI_FLOW_SHOP_VIEW;
    return SUSHI_FLOW_SHOP_LEAVE;
}

u32 SushiFlow_DifficultyEvent(enum SushiDifficultyAction action)
{
    if (action == SUSHI_DIFFICULTY_ACTION_DECIDE)
        return SUSHI_FLOW_DIFFICULTY_DECIDE;
    if (action == SUSHI_DIFFICULTY_ACTION_LEAVE)
        return SUSHI_FLOW_DIFFICULTY_BACK;
    if (action == SUSHI_DIFFICULTY_ACTION_HELP)
        return SUSHI_FLOW_DIFFICULTY_HELP;
    return SUSHI_FLOW_NONE;
}

u32 SushiFlow_ResultEvent(enum SushiMenuAction action)
{
    if (action == SUSHI_MENU_ACTION_RETRY)
        return SUSHI_FLOW_RESULT_RETRY;
    if (action == SUSHI_MENU_ACTION_DIFFICULTY)
        return SUSHI_FLOW_RESULT_DIFFICULTY;
    if (action == SUSHI_MENU_ACTION_SHOP)
        return SUSHI_FLOW_RESULT_SHOP;
    if (action == SUSHI_MENU_ACTION_LEAVE)
        return SUSHI_FLOW_RESULT_LEAVE;
    return SUSHI_FLOW_NONE;
}
