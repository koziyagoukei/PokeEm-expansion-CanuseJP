#include "sushi/sushi_logic.h"

// 鮨屋ミニゲームのロジック（Phase 2）。
// ・営業時間のカウントダウン、一時停止、終了
// ・食材列 / 調理枠 / 提供皿 / 客席 のフォーカスとカーソル
// ・十字キーのリピート、A/B/L/R/START/SELECT の単発入力、B の長押し
// ・調理（シャリ → ネタ → 調理時間 → 完成 → 提供皿）、取り消し、廃棄
// 来店・注文・採点は Phase 3 以降でここに足す。描画や音の関数は呼ばない。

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

static void SetSampleCustomers(struct SushiGame *game)
{
    // 客席選択の操作を試すための固定の見本。来店処理は未実装で、状態は変化しない。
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
    if (SUSHI_SAMPLE_CUSTOMERS)
        SetSampleCustomers(game);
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

// ---------------- 調理 ----------------
static s32 FindEmptySlot(const struct SushiGame *game)
{
    u32 i;

    for (i = 0; i < SUSHI_COOK_SLOTS; i++)
    {
        if (game->cook[i].state == SUSHI_COOK_EMPTY)
            return i;
    }
    return -1;
}

// 指定の状態の枠のうち、seq が最も小さい（先にその状態になった）もの。
static s32 FindOldestSlot(const struct SushiGame *game, u8 state)
{
    s32 found = -1;
    u32 i;

    for (i = 0; i < SUSHI_COOK_SLOTS; i++)
    {
        if (game->cook[i].state == state && (found < 0 || game->cook[i].seq < game->cook[found].seq))
            found = i;
    }
    return found;
}

static s32 FindEmptyPlate(const struct SushiGame *game)
{
    u32 i;

    for (i = 0; i < SUSHI_PLATES; i++)
    {
        if (game->plate[i] == SUSHI_KIND_NONE)
            return i;
    }
    return -1;
}

bool32 SushiLogic_PlatesFull(const struct SushiGame *game)
{
    return FindEmptyPlate(game) < 0;
}

static void ResetSlot(struct SushiCookSlot *slot)
{
    slot->state = SUSHI_COOK_EMPTY;
    slot->kind = SUSHI_KIND_NONE;
    slot->timer = 0;
    slot->timerMax = 0;
    slot->seq = 0;
}

static enum SushiResult Reject(struct SushiGame *game, enum SushiResult result)
{
    game->events |= SUSHI_EV_INVALID;
    if (result == SUSHI_NG_NO_SLOT)
        game->events |= SUSHI_EV_NO_SLOT;
    else if (result == SUSHI_NG_NO_SHARI)
        game->events |= SUSHI_EV_NO_SHARI;
    return result;
}

enum SushiResult SushiLogic_PlaceShari(struct SushiGame *game)
{
    s32 id;

    if (game->phase != SUSHI_PHASE_PLAYING)
        return SUSHI_NG_NOT_PLAYING;
    id = FindEmptySlot(game);
    if (id < 0)
        return Reject(game, SUSHI_NG_NO_SLOT);
    game->cook[id].state = SUSHI_COOK_SHARI;
    game->cook[id].seq = ++game->cookSeq;
    game->kitchen.shariPlaced++;
    game->events |= SUSHI_EV_PICK_SHARI;
    game->eventArg = SUSHI_ING_SHARI;
    return SUSHI_OK;
}

enum SushiResult SushiLogic_AddNeta(struct SushiGame *game, u32 ingredient)
{
    struct SushiCookSlot *slot;
    enum SushiKind kind;
    s32 id;

    if (game->phase != SUSHI_PHASE_PLAYING)
        return SUSHI_NG_NOT_PLAYING;
    kind = (ingredient < SUSHI_ING_COUNT) ? Sushi_KindFromNeta(ingredient) : SUSHI_KIND_NONE;
    if (kind == SUSHI_KIND_NONE)
        return Reject(game, SUSHI_NG_BAD_TARGET);
    id = FindOldestSlot(game, SUSHI_COOK_SHARI);
    if (id < 0)
        return Reject(game, SUSHI_NG_NO_SHARI);
    slot = &game->cook[id];
    slot->state = SUSHI_COOK_COOKING;
    slot->kind = kind;
    slot->timerMax = gSushiRecipes[kind].cookFrames;
    if (slot->timerMax == 0)
        slot->timerMax = 1;
    slot->timer = slot->timerMax;
    game->kitchen.cookStarted++;
    game->events |= SUSHI_EV_PICK_NETA;
    game->eventArg = ingredient;
    return SUSHI_OK;
}

enum SushiResult SushiLogic_ClearCookSlot(struct SushiGame *game, u32 slotId)
{
    if (game->phase != SUSHI_PHASE_PLAYING)
        return SUSHI_NG_NOT_PLAYING;
    if (slotId >= SUSHI_COOK_SLOTS)
        return Reject(game, SUSHI_NG_BAD_TARGET);
    switch (game->cook[slotId].state)
    {
    default:
        return Reject(game, SUSHI_NG_EMPTY);
    case SUSHI_COOK_SHARI:
        game->kitchen.canceledShari++;
        game->events |= SUSHI_EV_COOK_CANCELED;
        break;
    case SUSHI_COOK_COOKING:
        game->kitchen.canceledCook++;
        game->events |= SUSHI_EV_COOK_CANCELED;
        break;
    case SUSHI_COOK_DONE:
        game->kitchen.discardedSlot++;
        game->events |= SUSHI_EV_DISCARDED;
        break;
    }
    ResetSlot(&game->cook[slotId]);
    return SUSHI_OK;
}

static enum SushiResult CheckPlate(struct SushiGame *game, u32 plateId)
{
    if (game->phase != SUSHI_PHASE_PLAYING)
        return SUSHI_NG_NOT_PLAYING;
    if (plateId >= SUSHI_PLATES)
        return Reject(game, SUSHI_NG_BAD_TARGET);
    if (game->plate[plateId] == SUSHI_KIND_NONE)
        return Reject(game, SUSHI_NG_EMPTY);
    return SUSHI_OK;
}

enum SushiResult SushiLogic_DiscardPlate(struct SushiGame *game, u32 plateId)
{
    enum SushiResult result = CheckPlate(game, plateId);

    if (result == SUSHI_OK)
    {
        game->plate[plateId] = SUSHI_KIND_NONE;
        game->kitchen.discardedPlate++;
        game->events |= SUSHI_EV_DISCARDED;
    }
    return result;
}

// 試験用。注文・売上・コンボには触れず、皿の鮨を1つ消すだけ。
enum SushiResult SushiLogic_DebugConsumePlate(struct SushiGame *game, u32 plateId)
{
    enum SushiResult result = CheckPlate(game, plateId);

    if (result == SUSHI_OK)
    {
        game->plate[plateId] = SUSHI_KIND_NONE;
        game->kitchen.debugConsumed++;
        game->events |= SUSHI_EV_DEBUG_CONSUMED;
    }
    return result;
}

static void TickCooking(struct SushiGame *game)
{
    u32 i;

    for (i = 0; i < SUSHI_COOK_SLOTS; i++)
    {
        struct SushiCookSlot *slot = &game->cook[i];

        if (slot->state != SUSHI_COOK_COOKING)
            continue;
        if (slot->timer > 0)
            slot->timer--;
        if (slot->timer == 0)
        {
            // 同じフレームに完成したときは左の枠が先になる。
            slot->state = SUSHI_COOK_DONE;
            slot->seq = ++game->cookSeq;
            game->kitchen.cookFinished++;
            game->events |= SUSHI_EV_COOK_DONE;
            game->eventDoneSlots |= 1 << i;
        }
    }
}

// 完成品を、先に完成したものから順に、左の空いた提供皿へ移す。皿が無ければ枠に残す。
static void MoveDoneToPlates(struct SushiGame *game)
{
    while (TRUE)
    {
        s32 slotId = FindOldestSlot(game, SUSHI_COOK_DONE);
        s32 plateId = FindEmptyPlate(game);

        if (slotId < 0 || plateId < 0)
            return;
        game->plate[plateId] = game->cook[slotId].kind;
        ResetSlot(&game->cook[slotId]);
        game->kitchen.plated++;
        game->events |= SUSHI_EV_PLATED;
        game->eventPlates |= 1 << plateId;
    }
}

// ---------------- フォーカスごとの入力 ----------------
static void HandleIngredientFocus(struct SushiGame *game, u16 newKeys, u16 dirKeys)
{
    // A は、いま画面でカーソルが指している食材に効く。同じフレームに十字が重なっても
    // （長押しリピート中など）A を取りこぼさないよう、先に処理してからカーソルを動かす。
    if (newKeys & SUSHI_KEY_A)
    {
        if (game->ingredientCursor == SUSHI_ING_SHARI)
            SushiLogic_PlaceShari(game);
        else
            SushiLogic_AddNeta(game, game->ingredientCursor);
    }

    if (dirKeys & SUSHI_KEY_RIGHT)
        MoveCursor(game, &game->ingredientCursor, 1, SUSHI_ING_COUNT);
    else if (dirKeys & SUSHI_KEY_LEFT)
        MoveCursor(game, &game->ingredientCursor, -1, SUSHI_ING_COUNT);
    else if ((dirKeys & SUSHI_KEY_UP) || (newKeys & (SUSHI_KEY_L | SUSHI_KEY_R)))
        SetFocus(game, SUSHI_FOCUS_PLATE);
    else if ((newKeys & (SUSHI_KEY_A | SUSHI_KEY_B)) == SUSHI_KEY_B)
        game->events |= SUSHI_EV_CANCEL; // 食材列では戻る先が無い。調理枠には影響させない。
}

// 調理枠と提供皿は画面で横一列に並んでいるので、左右で続けて選べる（端で折り返す）。
static void MoveOnBench(struct SushiGame *game, s32 delta)
{
    s32 pos = (game->focus == SUSHI_FOCUS_COOK) ? game->cookCursor : SUSHI_COOK_SLOTS + game->plateCursor;

    pos = Wrap(pos + delta, SUSHI_COOK_SLOTS + SUSHI_PLATES);
    if (pos < SUSHI_COOK_SLOTS)
    {
        game->cookCursor = pos;
        SetFocus(game, SUSHI_FOCUS_COOK);
    }
    else
    {
        game->plateCursor = pos - SUSHI_COOK_SLOTS;
        SetFocus(game, SUSHI_FOCUS_PLATE);
    }
    game->events |= SUSHI_EV_CURSOR_MOVED;
}

static void StopHold(struct SushiGame *game)
{
    game->holdFrames = 0;
    game->holdHasItem = FALSE;
}

// 調理枠・提供皿での B。短く押して離すと食材列へ戻り、押し続けると選択中の品だけを捨てる。
// 1回の長押しで捨てるのは1つまで。途中で対象が動いた・他のキーを押した場合は判定をやめる。
static bool32 UpdateHold(struct SushiGame *game, u16 held, u16 newKeys, bool32 hasItem)
{
    if (game->holdFrames == 0)
    {
        if (newKeys & SUSHI_KEY_B)
        {
            game->holdFrames = 1;
            game->holdHasItem = hasItem;
        }
        return FALSE;
    }
    if (!(held & SUSHI_KEY_B))
    {
        StopHold(game);
        game->events |= SUSHI_EV_CANCEL;
        SetFocus(game, SUSHI_FOCUS_INGREDIENT);
        return FALSE;
    }
    if (!game->holdHasItem)
        return FALSE; // 空の枠・皿。あとから品が入っても捨てない
    if (!hasItem)
    {
        StopHold(game); // 押している間に提供皿へ移った
        return FALSE;
    }
    if (++game->holdFrames <= SUSHI_DISCARD_HOLD_FRAMES)
        return FALSE;
    StopHold(game);
    return TRUE;
}

static void HandleCookFocus(struct SushiGame *game, u16 held, u16 newKeys, u16 dirKeys)
{
    if (dirKeys & SUSHI_KEY_RIGHT)
        MoveOnBench(game, 1);
    else if (dirKeys & SUSHI_KEY_LEFT)
        MoveOnBench(game, -1);
    else if ((dirKeys & SUSHI_KEY_DOWN) || (newKeys & (SUSHI_KEY_L | SUSHI_KEY_R)))
        SetFocus(game, SUSHI_FOCUS_INGREDIENT);
    else if (newKeys & SUSHI_KEY_A)
        game->events |= SUSHI_EV_INVALID; // 調理枠の品は選べない。完成品は自動で皿へ移る
    else if (UpdateHold(game, held, newKeys, game->cook[game->cookCursor].state != SUSHI_COOK_EMPTY))
        SushiLogic_ClearCookSlot(game, game->cookCursor);
}

static void HandlePlateFocus(struct SushiGame *game, u16 held, u16 newKeys, u16 dirKeys)
{
    if (dirKeys & SUSHI_KEY_RIGHT)
        MoveOnBench(game, 1);
    else if (dirKeys & SUSHI_KEY_LEFT)
        MoveOnBench(game, -1);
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
    else if (SUSHI_DEBUG_CONSUME && (newKeys & SUSHI_KEY_SELECT))
        SushiLogic_DebugConsumePlate(game, game->plateCursor);
    else if (UpdateHold(game, held, newKeys, game->plate[game->plateCursor] != SUSHI_KIND_NONE))
        SushiLogic_DiscardPlate(game, game->plateCursor);
}

static void HandleSeatFocus(struct SushiGame *game, u16 newKeys, u16 dirKeys)
{
    if (dirKeys & SUSHI_KEY_RIGHT)
        MoveCursor(game, &game->seatCursor, 1, SUSHI_SEATS);
    else if (dirKeys & SUSHI_KEY_LEFT)
        MoveCursor(game, &game->seatCursor, -1, SUSHI_SEATS);
    else if (newKeys & SUSHI_KEY_A)
    {
        // 提供先の選択までを確認する。正誤判定・消費・加算は Phase 3。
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
    // 客の待ち時間は Phase 3 でここに足す（一時停止中は呼ばれない）。
}

void SushiLogic_Step(struct SushiGame *game, u16 held)
{
    u16 newKeys = held & ~game->prevHeld;
    u16 dirKeys;

    game->events = 0;
    game->eventArg = 0;
    game->eventArg2 = 0;
    game->eventDoneSlots = 0;
    game->eventPlates = 0;
    dirKeys = ComputeDirPresses(game, held);

    switch (game->phase)
    {
    case SUSHI_PHASE_PLAYING:
        if (newKeys & SUSHI_KEY_START)
        {
            game->phase = SUSHI_PHASE_PAUSED;
            game->events |= SUSHI_EV_PAUSED;
            StopHold(game);
            break;
        }
        // 1フレームの順序: 調理を進める → 搬出 → 入力 → 搬出（空いた皿へ） → 営業時間。
        // 調理開始のフレームは数えないので、ちょうど cookFrames フレーム後に完成する。
        TickCooking(game);
        MoveDoneToPlates(game);
        if ((newKeys & ~SUSHI_KEY_B) || dirKeys)
            StopHold(game); // 長押し中に他のキーを押したら、捨てる判定をやめる
        switch (game->focus)
        {
        case SUSHI_FOCUS_INGREDIENT:
            HandleIngredientFocus(game, newKeys, dirKeys);
            break;
        case SUSHI_FOCUS_PLATE:
            HandlePlateFocus(game, held, newKeys, dirKeys);
            break;
        case SUSHI_FOCUS_SEAT:
            HandleSeatFocus(game, newKeys, dirKeys);
            break;
        case SUSHI_FOCUS_COOK:
            HandleCookFocus(game, held, newKeys, dirKeys);
            break;
        }
        MoveDoneToPlates(game);
        TickTimers(game);
        if (game->framesLeft == 0)
        {
            game->phase = SUSHI_PHASE_CLOSED;
            game->events |= SUSHI_EV_TIME_UP;
            StopHold(game);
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
