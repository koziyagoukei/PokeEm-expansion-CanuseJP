#include "sushi/sushi_logic.h"

// 鮨屋ミニゲームのロジック（Phase 1）。
// ・営業時間のカウントダウン、一時停止、終了
// ・食材列 / 提供皿 / 客席 のフォーカスとカーソル
// ・十字キーのリピート、A/B/L/R/START/SELECT の単発入力
// 調理・提供・採点は Phase 2 以降でここに足す。描画や音の関数は呼ばない。

enum { DIR_RIGHT, DIR_LEFT, DIR_UP, DIR_DOWN, DIR_COUNT };

static const u16 sDirKeys[DIR_COUNT] = { SUSHI_KEY_RIGHT, SUSHI_KEY_LEFT, SUSHI_KEY_UP, SUSHI_KEY_DOWN };

static void ClearGame(struct SushiGame *game)
{
    u8 *p = (u8 *)game;
    u32 i;

    for (i = 0; i < sizeof(*game); i++)
        p[i] = 0;
}

u32 SushiLogic_Random(struct SushiGame *game)
{
    // xorshift32。エンジンの乱数を汚さず、固定シードで再現できる。
    u32 x = game->rngState;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    game->rngState = x;
    return x;
}

static void SetSampleState(struct SushiGame *game)
{
    // Phase 1 の表示確認用サンプル。調理・来店処理は未実装。
    static const u8 sOrders[SUSHI_SEATS][SUSHI_MAX_ORDER] =
    {
        { SUSHI_KIND_MAGURO, SUSHI_KIND_MAGURO, SUSHI_KIND_NONE },
        { SUSHI_KIND_SALMON, SUSHI_KIND_IKA,    SUSHI_KIND_TAMAGO },
        { SUSHI_KIND_MENEGI, SUSHI_KIND_NONE,   SUSHI_KIND_NONE },
    };
    static const u8 sOrderCounts[SUSHI_SEATS] = { 2, 3, 1 };
    u32 i, j;

    for (i = 0; i < SUSHI_SEATS; i++)
    {
        struct SushiCustomer *c = &game->seat[i];

        c->active = TRUE;
        c->look = i;
        c->orderCount = sOrderCounts[i];
        for (j = 0; j < SUSHI_MAX_ORDER; j++)
            c->order[j] = sOrders[i][j];
        c->patienceMax = SUSHI_SECONDS_TO_FRAMES(30);
        c->patience = c->patienceMax * (3 - i) / 3;
    }
    game->stats.visitors = SUSHI_SEATS;

    game->plate[0] = SUSHI_KIND_MAGURO;
    game->plate[1] = SUSHI_KIND_IKA;
    game->plate[2] = SUSHI_KIND_NONE;

    game->cook[0].state = SUSHI_COOK_SHARI;
    game->cook[1].state = SUSHI_COOK_COOKING;
    game->cook[1].kind = SUSHI_KIND_TAMAGO;
    game->cook[1].timerMax = gSushiRecipes[SUSHI_KIND_TAMAGO].cookFrames;
    game->cook[1].timer = game->cook[1].timerMax / 2;
}

void SushiLogic_Init(struct SushiGame *game, u32 seed)
{
    ClearGame(game);
    game->phase = SUSHI_PHASE_PLAYING;
    game->focus = SUSHI_FOCUS_INGREDIENT;
    game->framesLeft = SUSHI_BUSINESS_FRAMES;
    game->rngState = (seed != 0) ? seed : 0x5A5A1234;
    // 開始時点で押されているキーは「押した瞬間」とみなさない。
    game->prevHeld = 0xFFFF;
    if (SUSHI_PHASE1_SAMPLE_STATE)
        SetSampleState(game);
}

u32 SushiLogic_SecondsLeft(const struct SushiGame *game)
{
    return SUSHI_FRAMES_TO_SECONDS_CEIL(game->framesLeft);
}

bool32 SushiLogic_CustomerWants(const struct SushiCustomer *customer, u8 kind)
{
    u32 i;

    if (!customer->active || kind == SUSHI_KIND_NONE)
        return FALSE;
    for (i = 0; i < customer->orderCount; i++)
    {
        if (customer->order[i] == kind && !(customer->servedMask & (1 << i)))
            return TRUE;
    }
    return FALSE;
}

// 十字キー：押した瞬間に1回、その後 DELAY 経過で INTERVAL ごとに1回。
static u16 ComputeDirPresses(struct SushiGame *game, u16 held)
{
    u16 result = 0;
    u32 i;

    for (i = 0; i < DIR_COUNT; i++)
    {
        u16 key = sDirKeys[i];
        u16 *frames = &game->repeat.heldFrames[i];

        if (!(held & key))
        {
            *frames = 0;
            continue;
        }
        if (*frames == 0)
        {
            if (!(game->prevHeld & key))
                result |= key;
            else
                continue; // 画面に入る前から押しっぱなしのキーは無視
        }
        else if (*frames >= SUSHI_REPEAT_DELAY
              && (*frames - SUSHI_REPEAT_DELAY) % SUSHI_REPEAT_INTERVAL == 0)
        {
            result |= key;
        }
        if (*frames < 0xFFFF)
            (*frames)++;
    }
    return result;
}

static u8 Wrap(s32 value, u32 count)
{
    if (value < 0)
        return count - 1;
    if (value >= (s32)count)
        return 0;
    return value;
}

static void SetFocus(struct SushiGame *game, u8 focus)
{
    if (game->focus != focus)
    {
        game->focus = focus;
        game->events |= SUSHI_EV_FOCUS_CHANGED;
    }
}

static void MoveCursor(struct SushiGame *game, u8 *cursor, s32 delta, u32 count)
{
    u8 next = Wrap((s32)*cursor + delta, count);

    if (next != *cursor)
    {
        *cursor = next;
        game->events |= SUSHI_EV_CURSOR_MOVED;
    }
}

static u8 FindSeatFor(const struct SushiGame *game, u8 kind, u8 fallback)
{
    u32 i;

    for (i = 0; i < SUSHI_SEATS; i++)
    {
        if (SushiLogic_CustomerWants(&game->seat[i], kind))
            return i;
    }
    return fallback;
}

static void HandleIngredientFocus(struct SushiGame *game, u16 newKeys, u16 dirKeys)
{
    if (dirKeys & SUSHI_KEY_RIGHT)
        MoveCursor(game, &game->ingredientCursor, 1, SUSHI_ING_COUNT);
    else if (dirKeys & SUSHI_KEY_LEFT)
        MoveCursor(game, &game->ingredientCursor, -1, SUSHI_ING_COUNT);
    else if ((dirKeys & SUSHI_KEY_UP) || (newKeys & (SUSHI_KEY_L | SUSHI_KEY_R)))
        SetFocus(game, SUSHI_FOCUS_PLATE);
    else if (newKeys & SUSHI_KEY_A)
    {
        // Phase 1 は入力の確認のみ。調理枠への配置は Phase 2。
        if (game->ingredientCursor == SUSHI_ING_SHARI)
            game->events |= SUSHI_EV_PICK_SHARI;
        else
            game->events |= SUSHI_EV_PICK_NETA;
        game->eventArg = game->ingredientCursor;
    }
    else if (newKeys & SUSHI_KEY_B)
    {
        game->events |= SUSHI_EV_CANCEL;
    }
}

static void HandlePlateFocus(struct SushiGame *game, u16 newKeys, u16 dirKeys)
{
    if (dirKeys & SUSHI_KEY_RIGHT)
        MoveCursor(game, &game->plateCursor, 1, SUSHI_PLATES);
    else if (dirKeys & SUSHI_KEY_LEFT)
        MoveCursor(game, &game->plateCursor, -1, SUSHI_PLATES);
    else if ((dirKeys & SUSHI_KEY_DOWN) || (newKeys & (SUSHI_KEY_L | SUSHI_KEY_R)))
        SetFocus(game, SUSHI_FOCUS_INGREDIENT);
    else if (newKeys & SUSHI_KEY_A)
    {
        u8 kind = game->plate[game->plateCursor];

        if (kind == SUSHI_KIND_NONE)
        {
            game->events |= SUSHI_EV_INVALID;
        }
        else
        {
            game->seatCursor = FindSeatFor(game, kind, game->seatCursor);
            game->events |= SUSHI_EV_PLATE_PICKED;
            SetFocus(game, SUSHI_FOCUS_SEAT);
        }
    }
    else if (newKeys & SUSHI_KEY_B)
    {
        game->events |= SUSHI_EV_CANCEL;
        SetFocus(game, SUSHI_FOCUS_INGREDIENT);
    }
}

static void HandleSeatFocus(struct SushiGame *game, u16 newKeys, u16 dirKeys)
{
    if (dirKeys & SUSHI_KEY_RIGHT)
        MoveCursor(game, &game->seatCursor, 1, SUSHI_SEATS);
    else if (dirKeys & SUSHI_KEY_LEFT)
        MoveCursor(game, &game->seatCursor, -1, SUSHI_SEATS);
    else if (newKeys & SUSHI_KEY_A)
    {
        // Phase 1 は提供先の選択までを確認する。正誤判定・加算は Phase 3。
        game->events |= SUSHI_EV_SERVE_TRY;
        game->eventArg = game->plateCursor;
        game->eventArg2 = game->seatCursor;
        SetFocus(game, SUSHI_FOCUS_PLATE);
    }
    else if (newKeys & (SUSHI_KEY_B | SUSHI_KEY_DOWN))
    {
        game->events |= SUSHI_EV_CANCEL;
        SetFocus(game, SUSHI_FOCUS_PLATE);
    }
}

static void TickTimers(struct SushiGame *game)
{
    u32 before = SushiLogic_SecondsLeft(game);

    game->frameCount++;
    if (game->framesLeft > 0)
        game->framesLeft--;
    if (SushiLogic_SecondsLeft(game) != before)
        game->events |= SUSHI_EV_SECOND_TICK;
    // 調理時間・客の待ち時間は Phase 2/3 でここに足す（一時停止中は呼ばれない）。
}

void SushiLogic_Step(struct SushiGame *game, u16 held)
{
    u16 newKeys = held & ~game->prevHeld;
    u16 dirKeys;

    game->events = 0;
    game->eventArg = 0;
    game->eventArg2 = 0;
    dirKeys = ComputeDirPresses(game, held);

    switch (game->phase)
    {
    case SUSHI_PHASE_PLAYING:
        if (newKeys & SUSHI_KEY_START)
        {
            game->phase = SUSHI_PHASE_PAUSED;
            game->events |= SUSHI_EV_PAUSED;
            break;
        }
        switch (game->focus)
        {
        case SUSHI_FOCUS_INGREDIENT:
            HandleIngredientFocus(game, newKeys, dirKeys);
            break;
        case SUSHI_FOCUS_PLATE:
            HandlePlateFocus(game, newKeys, dirKeys);
            break;
        case SUSHI_FOCUS_SEAT:
            HandleSeatFocus(game, newKeys, dirKeys);
            break;
        }
        TickTimers(game);
        if (game->framesLeft == 0)
        {
            game->phase = SUSHI_PHASE_CLOSED;
            game->events |= SUSHI_EV_TIME_UP;
        }
        break;
    case SUSHI_PHASE_PAUSED:
        // 一時停止中はタイマーを一切進めない。
        if (newKeys & SUSHI_KEY_START)
        {
            game->phase = SUSHI_PHASE_PLAYING;
            game->events |= SUSHI_EV_RESUMED;
        }
        else if (newKeys & SUSHI_KEY_SELECT)
        {
            game->phase = SUSHI_PHASE_EXIT;
            game->exitReason = SUSHI_EXIT_QUIT;
            game->events |= SUSHI_EV_EXIT;
        }
        break;
    case SUSHI_PHASE_CLOSED:
        if (newKeys & SUSHI_KEY_A)
        {
            game->phase = SUSHI_PHASE_EXIT;
            game->exitReason = SUSHI_EXIT_FINISHED;
            game->events |= SUSHI_EV_EXIT;
        }
        break;
    case SUSHI_PHASE_EXIT:
        break;
    }

    game->prevHeld = held;
}
