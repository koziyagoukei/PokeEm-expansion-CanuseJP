#include "sushi/sushi_market.h"

const u8 gSushiMarketKinds[SUSHI_MARKET_ROWS] =
{
    SUSHI_KIND_MAGURO, SUSHI_KIND_SALMON, SUSHI_KIND_IKA, SUSHI_KIND_TAMAGO, SUSHI_KIND_MENEGI,
};

void SushiMarketMenu_Init(struct SushiMarketMenu *menu, u32 cursor)
{
    SushiMarketMenu_InitList(menu, SUSHI_MARKET_LIST_RECIPES, cursor);
}

void SushiMarketMenu_InitList(struct SushiMarketMenu *menu, u32 list, u32 cursor)
{
    menu->list = list == SUSHI_MARKET_LIST_EQUIPMENT ? SUSHI_MARKET_LIST_EQUIPMENT : SUSHI_MARKET_LIST_RECIPES;
    menu->rows = menu->list == SUSHI_MARKET_LIST_EQUIPMENT ? SUSHI_EQUIP_COUNT : SUSHI_MARKET_ROWS;
    menu->lock = SUSHI_DIFFICULTY_LOCK_FRAMES;
    menu->cursor = cursor < menu->rows ? cursor : 0;
    menu->confirm = FALSE;
    menu->confirmCursor = SUSHI_MARKET_YES;
    menu->decided = FALSE;
    menu->prevHeld = 0xFFFF; // 前の画面から押しっぱなしのキーは無視
}

u32 SushiMarketMenu_Kind(const struct SushiMarketMenu *menu)
{
    if (menu->list != SUSHI_MARKET_LIST_RECIPES)
        return SUSHI_KIND_NONE;
    return menu->cursor < SUSHI_MARKET_ROWS ? gSushiMarketKinds[menu->cursor] : SUSHI_KIND_NONE;
}

u32 SushiMarketMenu_Equipment(const struct SushiMarketMenu *menu)
{
    if (menu->list != SUSHI_MARKET_LIST_EQUIPMENT)
        return SUSHI_EQUIP_COUNT;
    return menu->cursor < SUSHI_EQUIP_COUNT ? menu->cursor : SUSHI_EQUIP_COUNT;
}

enum SushiShopBuy SushiMarketMenu_Check(const struct SushiMarketMenu *menu, const struct SushiShop *shop)
{
    if (menu->list == SUSHI_MARKET_LIST_EQUIPMENT)
        return SushiShop_CheckUpgrade(shop, SushiMarketMenu_Equipment(menu));
    return SushiShop_CheckBuy(shop, SushiMarketMenu_Kind(menu));
}

static void CloseConfirm(struct SushiMarketMenu *menu)
{
    menu->confirm = FALSE;
    menu->lock = SUSHI_RESULT_QUIET_FRAMES;
}

enum SushiMarketAction SushiMarketMenu_Step(struct SushiMarketMenu *menu, u16 held, const struct SushiShop *shop)
{
    u16 newKeys = held & ~menu->prevHeld;

    menu->prevHeld = held;
    if (menu->decided)
        return SUSHI_MARKET_ACTION_NONE;
    if (menu->lock > 0)
    {
        // 連打が止まるまで A・B を受け付けない
        menu->lock--;
        if ((newKeys & (SUSHI_KEY_A | SUSHI_KEY_B)) && menu->lock < SUSHI_RESULT_QUIET_FRAMES)
            menu->lock = SUSHI_RESULT_QUIET_FRAMES;
        newKeys &= ~(SUSHI_KEY_A | SUSHI_KEY_B);
    }

    if (menu->confirm)
    {
        if (newKeys & SUSHI_KEY_A)
        {
            bool32 yes = menu->confirmCursor == SUSHI_MARKET_YES;

            CloseConfirm(menu);
            return yes ? SUSHI_MARKET_ACTION_BUY : SUSHI_MARKET_ACTION_CANCEL;
        }
        if (newKeys & SUSHI_KEY_B)
        {
            CloseConfirm(menu);
            return SUSHI_MARKET_ACTION_CANCEL;
        }
        if (newKeys & SUSHI_KEY_DPAD)
        {
            menu->confirmCursor ^= 1;
            return SUSHI_MARKET_ACTION_CONFIRM_CURSOR;
        }
        return SUSHI_MARKET_ACTION_NONE;
    }

    if (newKeys & SUSHI_KEY_A)
    {
        if (SushiMarketMenu_Check(menu, shop) != SUSHI_SHOP_BUY_OK)
            return SUSHI_MARKET_ACTION_DENIED;
        menu->confirm = TRUE;
        menu->confirmCursor = SUSHI_MARKET_YES;
        menu->lock = SUSHI_RESULT_QUIET_FRAMES;   // 一覧の A の連打を、そのまま「はい」にしない
        return SUSHI_MARKET_ACTION_CONFIRM;
    }
    if (newKeys & SUSHI_KEY_B)
    {
        menu->decided = TRUE;
        return SUSHI_MARKET_ACTION_LEAVE;
    }
    if (newKeys & (SUSHI_KEY_UP | SUSHI_KEY_DOWN))
    {
        // 同時に押したら下を優先する
        menu->cursor = (menu->cursor + ((newKeys & SUSHI_KEY_DOWN) ? 1 : menu->rows - 1)) % menu->rows;
        return SUSHI_MARKET_ACTION_CURSOR;
    }
    return SUSHI_MARKET_ACTION_NONE;
}
