#include "sushi/sushi_logic.h"

// 鮨屋ミニゲームのロジック（Phase 4）。
// ・営業時間のカウントダウン、一時停止、終了
// ・食材列 / 調理枠 / 提供皿 / 客席 のフォーカスとカーソル
// ・十字キーのリピート、A/B/L/R/START/SELECT の単発入力、B の長押し
// ・調理（シャリ → ネタ → 調理時間 → 完成 → 提供皿）、取り消し、廃棄
// ・来店、注文、提供の判定、会計、待ち時間切れ、退店
// ・コンボと、2種類のボーナス（成績の評価は sushi_result.c）
// 描画や音の関数は呼ばない。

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

// min 以上 max 以下
static u32 RandomRange(struct SushiGame *game, u32 min, u32 max)
{
    return min + (SushiLogic_Random(game) >> 8) % (max - min + 1);
}

void SushiLogic_Init(struct SushiGame *game, u32 seed)
{
    SushiLogic_InitDifficulty(game, seed, SUSHI_DIFFICULTY_NORMAL);
}

void SushiLogic_InitDifficulty(struct SushiGame *game, u32 seed, u32 difficulty)
{
    SushiLogic_InitWithParams(game, seed, difficulty, Sushi_DifficultyParams(difficulty));
}

void SushiLogic_InitWithParams(struct SushiGame *game, u32 seed, u32 difficulty, const struct SushiDifficultyParams *params)
{
    ClearGame(game);
    game->difficulty = Sushi_ValidDifficulty(difficulty);
    game->params = *params;
    game->phase = SUSHI_PHASE_PLAYING;
    game->focus = SUSHI_FOCUS_INGREDIENT;
    game->framesLeft = game->params.businessFrames;
    game->rngState = (seed != 0) ? seed : 0x5A5A1234;
    // 開始時点で押されているキーは「押した瞬間」とみなさない。
    game->prevHeld = 0xFFFF;
    game->arrivalTimer = game->params.firstArrivalFrames;
    game->nextVisitId = 1;
}

u32 SushiLogic_SecondsLeft(const struct SushiGame *game)
{
    return SUSHI_FRAMES_TO_SECONDS_CEIL(game->framesLeft);
}

// まだ出していない注文のうち、kind の最初の1つ。無ければ -1。
static s32 FindOpenOrder(const struct SushiCustomer *customer, u8 kind)
{
    u32 i;

    if (customer->state != SUSHI_SEAT_WAITING || kind == SUSHI_KIND_NONE)
        return -1;
    for (i = 0; i < customer->orderCount; i++)
    {
        if (customer->order[i] == kind && !(customer->servedMask & (1 << i)))
            return i;
    }
    return -1;
}

bool32 SushiLogic_CustomerWants(const struct SushiCustomer *customer, u8 kind)
{
    return FindOpenOrder(customer, kind) >= 0;
}

bool32 SushiLogic_KindAvailable(const struct SushiGame *game, u32 kind)
{
    return kind > SUSHI_KIND_NONE && kind < SUSHI_KIND_COUNT && (Sushi_OrderKinds(game->params.orderKinds) & SUSHI_KIND_BIT(kind));
}

u32 SushiLogic_CookFrames(const struct SushiGame *game, u32 kind)
{
    u32 percent = game->params.cookPercent, frames;

    if (kind >= SUSHI_KIND_COUNT)
        kind = SUSHI_KIND_NONE;
    if (percent == 0)
        percent = SUSHI_COOK_PERCENT_BASE;
    else if (percent < SUSHI_COOK_PERCENT_MIN)
        percent = SUSHI_COOK_PERCENT_MIN;
    else if (percent > SUSHI_COOK_PERCENT_MAX)
        percent = SUSHI_COOK_PERCENT_MAX;
    frames = Sushi_ScalePercent(gSushiRecipes[kind].cookFrames, percent);
    if (frames < SUSHI_COOK_FRAMES_MIN)
        frames = SUSHI_COOK_FRAMES_MIN;
    if (frames > SUSHI_COOK_FRAMES_MAX)
        frames = SUSHI_COOK_FRAMES_MAX;
    return frames;
}

bool32 SushiLogic_IngredientAvailable(const struct SushiGame *game, u32 ingredient)
{
    if (ingredient == SUSHI_ING_SHARI)
        return TRUE;
    return ingredient < SUSHI_ING_COUNT && SushiLogic_KindAvailable(game, Sushi_KindFromNeta(ingredient));
}

u32 SushiLogic_KindPrice(const struct SushiGame *game, u32 kind)
{
    return Sushi_SalePrice(game->params.priceTable, kind);
}

u32 SushiLogic_OrderPrice(const struct SushiGame *game, const struct SushiCustomer *customer)
{
    u32 i, price = 0;

    for (i = 0; i < customer->orderCount; i++)
        price += SushiLogic_KindPrice(game, customer->order[i]);
    return price;
}

bool32 SushiLogic_LastOrderPassed(const struct SushiGame *game)
{
    return game->params.lastOrderFrames != 0 && game->framesLeft <= game->params.lastOrderFrames;
}

u32 SushiLogic_TotalSales(const struct SushiStats *stats)
{
    return stats->sales + stats->comboBonus + stats->speedBonus;
}

// 会計のときの残り時間で決まる。ちょうど 75% は付く。コンボの分には掛けない。
static u32 SpeedBonus(const struct SushiGame *game, const struct SushiCustomer *customer)
{
    if ((u32)customer->patience * 100 < (u32)customer->patienceMax * SUSHI_SPEED_BONUS_KEEP_PERCENT)
        return 0;
    return SushiLogic_OrderPrice(game, customer) * SUSHI_SPEED_BONUS_PERCENT / 100;
}

bool32 SushiLogic_CanClose(const struct SushiGame *game)
{
    return game->phase == SUSHI_PHASE_CLOSED && game->closedFrames >= SUSHI_CLOSE_LOCK_FRAMES;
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

// 食材の列の左右。その日に使えない食材は飛ばす（シャリはいつも使えるので、必ず止まる所がある）。
// 位置は変えないので、全部使えるときは Phase 5 と同じ動き。
static void MoveIngredientCursor(struct SushiGame *game, s32 delta)
{
    u8 next = game->ingredientCursor;
    u32 i;

    for (i = 0; i < SUSHI_ING_COUNT; i++)
    {
        next = Wrap((s32)next + delta, SUSHI_ING_COUNT);
        if (SushiLogic_IngredientAvailable(game, next))
            break;
    }
    if (next != game->ingredientCursor)
    {
        game->ingredientCursor = next;
        game->events |= SUSHI_EV_CURSOR_MOVED;
    }
}

// 鮨を持ったときに最初に指す客。その鮨を待っている客のうち、残り時間が最も短い客（同じなら左）。
// 誰も待っていなければ、前に選んだ席か、いちばん左の提供待ちの客。提供待ちの客がいなければ -1。
static s32 FindSeatFor(const struct SushiGame *game, u8 kind)
{
    s32 wanting = -1, waiting = -1;
    u32 i;

    for (i = 0; i < SUSHI_SEATS; i++)
    {
        const struct SushiCustomer *c = &game->seat[i];

        if (c->state != SUSHI_SEAT_WAITING)
            continue;
        if (waiting < 0 || i == game->seatCursor)
            waiting = i;
        if (SushiLogic_CustomerWants(c, kind) && (wanting < 0 || c->patience < game->seat[wanting].patience))
            wanting = i;
    }
    return wanting >= 0 ? wanting : waiting;
}

static void SelectSeat(struct SushiGame *game, u32 seatId)
{
    game->seatCursor = seatId;
    game->targetVisitId = game->seat[seatId].visitId;
}

// 提供待ちの客だけを順に選ぶ（端で折り返す）。空席・来店中・退店中の席は飛ばす。
static void MoveSeatCursor(struct SushiGame *game, s32 delta)
{
    u8 seatId = game->seatCursor;
    u32 i;

    for (i = 1; i < SUSHI_SEATS; i++)
    {
        seatId = Wrap((s32)seatId + delta, SUSHI_SEATS);
        if (game->seat[seatId].state == SUSHI_SEAT_WAITING)
        {
            SelectSeat(game, seatId);
            game->events |= SUSHI_EV_CURSOR_MOVED;
            return;
        }
    }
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
    else if (result == SUSHI_NG_NO_CUSTOMER)
        game->events |= SUSHI_EV_NO_CUSTOMER;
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
    game->eventSlots |= 1 << id;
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
    if (!SushiLogic_KindAvailable(game, kind))
        return Reject(game, SUSHI_NG_LOCKED);   // 画面で選べなくしてあるが、ロジックでも断る
    id = FindOldestSlot(game, SUSHI_COOK_SHARI);
    if (id < 0)
        return Reject(game, SUSHI_NG_NO_SHARI);
    slot = &game->cook[id];
    slot->state = SUSHI_COOK_COOKING;
    slot->kind = kind;
    slot->timerMax = SushiLogic_CookFrames(game, kind);
    slot->timer = slot->timerMax;
    game->kitchen.cookStarted++;
    game->events |= SUSHI_EV_PICK_NETA;
    game->eventArg = ingredient;
    game->eventSlots |= 1 << id;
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
        game->stats.discarded++;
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
        game->stats.discarded++;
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

// ---------------- 接客 ----------------
enum SushiResult SushiLogic_Serve(struct SushiGame *game, u32 plateId, u32 seatId, u32 visitId)
{
    enum SushiResult result = CheckPlate(game, plateId);
    struct SushiCustomer *c;
    s32 orderId;

    if (result != SUSHI_OK)
        return result;
    if (seatId >= SUSHI_SEATS)
        return Reject(game, SUSHI_NG_BAD_TARGET);
    c = &game->seat[seatId];
    if (c->state != SUSHI_SEAT_WAITING || c->visitId != visitId)
        return Reject(game, SUSHI_NG_NO_CUSTOMER);

    game->eventArg = plateId;
    game->eventArg2 = seatId;
    orderId = FindOpenOrder(c, game->plate[plateId]);
    if (orderId < 0)
    {
        game->stats.mistakes++;
        game->stats.combo = 0;
        game->events |= SUSHI_EV_SERVE_WRONG;
        return SUSHI_NG_WRONG_ORDER;
    }

    game->eventKind = game->plate[plateId];
    game->plate[plateId] = SUSHI_KIND_NONE;
    game->kitchen.served++;
    game->stats.sushiServed++;
    if (++game->stats.combo > game->stats.maxCombo)
        game->stats.maxCombo = game->stats.combo;
    // 端数は1貫ごとに切り捨てる。会計までは客が持ち、売上には入らない。
    c->pendingBonus += SushiLogic_KindPrice(game, game->eventKind) * Sushi_ComboBonusPercent(game->stats.combo) / 100;
    c->servedMask |= 1 << orderId;
    game->events |= SUSHI_EV_SERVED;
    if (c->servedMask == (1 << c->orderCount) - 1)
    {
        // 会計はここだけ。状態が変わるので、同じ客から二度は受け取れない。
        c->state = SUSHI_SEAT_COMPLETED;
        c->timer = SUSHI_COMPLETE_FRAMES;
        c->paid = TRUE;
        game->stats.completed++;
        c->speedBonus = SpeedBonus(game, c);
        game->stats.sales += SushiLogic_OrderPrice(game, c);
        game->stats.comboBonus += c->pendingBonus;
        game->stats.speedBonus += c->speedBonus;
        c->pendingBonus = 0;
        game->events |= SUSHI_EV_ORDER_COMPLETE;
    }
    return SUSHI_OK;
}

static void ClearSeat(struct SushiCustomer *c)
{
    static const struct SushiCustomer sEmptySeat = { 0 };

    *c = sEmptySeat;
}

static void SeatCustomer(struct SushiGame *game, struct SushiCustomer *c)
{
    ClearSeat(c);
    c->state = SUSHI_SEAT_ARRIVING;
    c->timer = SUSHI_ARRIVE_FRAMES;
    c->look = RandomRange(game, 0, SUSHI_LOOK_COUNT - 1);
    c->visitId = game->nextVisitId++;
    if (game->nextVisitId == 0)
        game->nextVisitId = 1;
    game->stats.visitors++;
    game->events |= SUSHI_EV_ARRIVED;
}

u32 Sushi_KindCount(u32 mask)
{
    u32 kind, count = 0;

    for (kind = SUSHI_KIND_NONE + 1; kind < SUSHI_KIND_COUNT; kind++)
    {
        if (mask & SUSHI_KIND_BIT(kind))
            count++;
    }
    return count;
}

u32 Sushi_OrderKinds(u32 mask)
{
    mask &= SUSHI_KIND_MASK_ALL;
    return mask != 0 ? mask : SUSHI_KIND_MASK_FALLBACK;
}

u32 Sushi_NthKind(u32 mask, u32 index)
{
    u32 kind;

    for (kind = SUSHI_KIND_NONE + 1; kind < SUSHI_KIND_COUNT; kind++)
    {
        if ((mask & SUSHI_KIND_BIT(kind)) && index-- == 0)
            return kind;
    }
    return SUSHI_KIND_NONE;
}

// 注文は、その日に使える鮨の中から1貫ずつ一様に選ぶ（同じ鮨が重なってもよい）。
// 乱数は1貫に1回。5種類すべてなら「1〜5 から選ぶ」と同じ値・同じ乱数の使い方になる（Phase 5 と一致）。
static void TakeOrder(struct SushiGame *game, struct SushiCustomer *c)
{
    u32 i, mask = Sushi_OrderKinds(game->params.orderKinds), kinds = Sushi_KindCount(mask);

    c->state = SUSHI_SEAT_WAITING;
    c->orderCount = RandomRange(game, game->params.orderMin, game->params.orderMax);
    for (i = 0; i < c->orderCount; i++)
        c->order[i] = Sushi_NthKind(mask, RandomRange(game, 0, kinds - 1));
    c->patience = c->patienceMax = game->params.patienceFrames;
    game->stats.sushiOrdered += c->orderCount;
    game->events |= SUSHI_EV_ORDERED;
}

static void TickSeat(struct SushiGame *game, struct SushiCustomer *c)
{
    if (c->state == SUSHI_SEAT_EMPTY)
        return;
    if (c->state == SUSHI_SEAT_WAITING)
    {
        if (c->patience > 0)
            c->patience--;
        if (c->patience == 0)
        {
            c->state = SUSHI_SEAT_TIMED_OUT;
            c->timer = SUSHI_TIMEOUT_FRAMES;
            c->pendingBonus = 0;
            game->stats.timeouts++;
            game->stats.combo = 0;
            game->events |= SUSHI_EV_TIMED_OUT;
        }
        return;
    }
    if (c->timer > 0)
        c->timer--;
    if (c->timer > 0)
        return;
    switch (c->state)
    {
    case SUSHI_SEAT_ARRIVING:
        TakeOrder(game, c);
        break;
    case SUSHI_SEAT_COMPLETED:
    case SUSHI_SEAT_TIMED_OUT:
        c->state = SUSHI_SEAT_LEAVING;
        c->timer = SUSHI_LEAVE_FRAMES;
        break;
    case SUSHI_SEAT_LEAVING:
        ClearSeat(c);
        break;
    }
}

static void TickCustomers(struct SushiGame *game)
{
    s32 freeSeat = -1;
    u32 i;

    // 来店できるのは、このフレームの初めに空いていた席だけ（退店と来店が同じフレームに重ならない）。
    for (i = 0; i < SUSHI_SEATS && freeSeat < 0; i++)
    {
        if (game->seat[i].state == SUSHI_SEAT_EMPTY)
            freeSeat = i;
    }
    for (i = 0; i < SUSHI_SEATS; i++)
        TickSeat(game, &game->seat[i]);

    // 満席なら来店を取りやめず、席が空くまで待たせる。次の間隔は実際に来店した時点から数える。
    if (game->arrivalTimer > 0)
        game->arrivalTimer--;
    // ラストオーダーを過ぎたら入れない（来店の間隔の乱数も引かない。ラストオーダーまでは現行と同じ並びになる）。
    if (game->arrivalTimer == 0 && freeSeat >= 0 && !SushiLogic_LastOrderPassed(game))
    {
        SeatCustomer(game, &game->seat[freeSeat]);
        game->arrivalTimer = RandomRange(game, game->params.arrivalMinFrames, game->params.arrivalMaxFrames);
    }

    // 選んでいた客が帰ったら、別の客へは移さずに提供皿へ戻す（続けて押した A で誤って出さないため）。
    if (game->focus == SUSHI_FOCUS_SEAT)
    {
        const struct SushiCustomer *c = &game->seat[game->seatCursor];

        if (c->state != SUSHI_SEAT_WAITING || c->visitId != game->targetVisitId)
        {
            game->events |= SUSHI_EV_TARGET_LOST;
            SetFocus(game, SUSHI_FOCUS_PLATE);
        }
    }
}

static u32 CountUnfinished(const struct SushiGame *game)
{
    u32 i, count = 0;

    for (i = 0; i < SUSHI_SEATS; i++)
    {
        if (game->seat[i].state == SUSHI_SEAT_ARRIVING || game->seat[i].state == SUSHI_SEAT_WAITING)
            count++;
    }
    return count;
}

static u32 CountLeftover(const struct SushiGame *game)
{
    u32 i, count = 0;

    for (i = 0; i < SUSHI_PLATES; i++)
        count += game->plate[i] != SUSHI_KIND_NONE;
    for (i = 0; i < SUSHI_COOK_SLOTS; i++)
        count += game->cook[i].state == SUSHI_COOK_DONE;
    return count;
}

// ---------------- 調理の進行 ----------------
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
        MoveIngredientCursor(game, 1);
    else if (dirKeys & SUSHI_KEY_LEFT)
        MoveIngredientCursor(game, -1);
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
        s32 seatId = FindSeatFor(game, kind);

        if (kind == SUSHI_KIND_NONE)
        {
            Reject(game, SUSHI_NG_EMPTY);
        }
        else if (seatId < 0)
        {
            Reject(game, SUSHI_NG_NO_CUSTOMER);
        }
        else
        {
            SelectSeat(game, seatId);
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
    // A は、いま画面で指している客に効く。同じフレームに十字が重なっても、別の客へは出さない。
    if (newKeys & SUSHI_KEY_A)
    {
        game->events |= SUSHI_EV_SERVE_TRY;
        SushiLogic_Serve(game, game->plateCursor, game->seatCursor, game->targetVisitId);
        SetFocus(game, SUSHI_FOCUS_PLATE);
    }
    else if (dirKeys & SUSHI_KEY_RIGHT)
        MoveSeatCursor(game, 1);
    else if (dirKeys & SUSHI_KEY_LEFT)
        MoveSeatCursor(game, -1);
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
    game->eventKind = SUSHI_KIND_NONE;
    game->eventSlots = 0;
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
        // 1フレームの順序: 調理を進める → 搬出 → 入力（提供・会計） → 搬出（空いた皿へ）
        //                → 客（待ち時間・退店 → 来店） → 営業時間 → 閉店。
        // ・待ち時間の最後のフレームに押した提供は間に合う。閉店と同じフレームの提供・時間切れも数える。
        // ・調理開始のフレームは数えないので、ちょうど cookFrames フレーム後に完成する。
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
        TickCustomers(game);
        TickTimers(game);
        if (game->framesLeft == 0)
        {
            game->phase = SUSHI_PHASE_CLOSED;
            game->stats.unfinished = CountUnfinished(game);
            game->stats.leftover = CountLeftover(game);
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
        else if (newKeys & SUSHI_KEY_RIGHT)
            game->events |= SUSHI_EV_OPTION_NEXT;
        else if (newKeys & SUSHI_KEY_LEFT)
            game->events |= SUSHI_EV_OPTION_PREV;
        break;
    case SUSHI_PHASE_CLOSED:
        // 営業中の A の連打・長押しで閉じないよう、しばらく受け付けない。その後も押し直しだけが有効。
        if (!SushiLogic_CanClose(game))
        {
            if (++game->closedFrames >= SUSHI_CLOSE_LOCK_FRAMES)
                game->events |= SUSHI_EV_CLOSE_READY;
        }
        else if (newKeys & SUSHI_KEY_A)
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
