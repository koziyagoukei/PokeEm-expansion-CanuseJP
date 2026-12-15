#include "sushi/sushi_result.h"

// 評価の条件（暫定値）。売上は使わない。
static const struct SushiRankRule sRankRules[] =
{
    { SUSHI_RANK_S, 90, 0, 0 },
    { SUSHI_RANK_A, 80, SUSHI_RANK_NO_LIMIT, SUSHI_RANK_NO_LIMIT },
    { SUSHI_RANK_B, 65, SUSHI_RANK_NO_LIMIT, SUSHI_RANK_NO_LIMIT },
    { SUSHI_RANK_C, 40, SUSHI_RANK_NO_LIMIT, SUSHI_RANK_NO_LIMIT },
    { SUSHI_RANK_D, 0,  SUSHI_RANK_NO_LIMIT, SUSHI_RANK_NO_LIMIT },
};

enum SushiRank SushiReport_Rank(u32 completed, u32 visitors, u32 mistakes, u32 timeouts)
{
    u32 i;

    if (visitors == 0)
        return SUSHI_RANK_NONE;
    for (i = 0; i < ARRAY_COUNT(sRankRules); i++)
    {
        const struct SushiRankRule *rule = &sRankRules[i];

        // 表示用に切り捨てた達成率ではなく、人数のまま比べる。
        if (completed * 100 >= visitors * rule->minAchievement
         && (rule->maxMistakes == SUSHI_RANK_NO_LIMIT || mistakes <= rule->maxMistakes)
         && (rule->maxTimeouts == SUSHI_RANK_NO_LIMIT || timeouts <= rule->maxTimeouts))
            return rule->rank;
    }
    return SUSHI_RANK_D;
}

void SushiReport_Make(struct SushiReport *result, const struct SushiGame *game)
{
    const struct SushiStats *stats = &game->stats;

    result->stats = *stats;
    result->totalSales = SushiLogic_TotalSales(stats);
    result->finished = game->phase == SUSHI_PHASE_CLOSED || game->exitReason == SUSHI_EXIT_FINISHED;
    result->difficulty = game->difficulty;
    result->achievement = stats->visitors != 0 ? stats->completed * 100 / stats->visitors : 0;
    result->rank = result->finished ? SushiReport_Rank(stats->completed, stats->visitors, stats->mistakes, stats->timeouts)
                                    : SUSHI_RANK_NONE;
    result->newRecord = FALSE;
    result->mode = SUSHI_MODE_SCORE_ATTACK;
}

static const u8 sMenuCounts[SUSHI_RESULT_KIND_COUNT] =
{
    [SUSHI_RESULT_KIND_SCORE] = SUSHI_MENU_COUNT,
    [SUSHI_RESULT_KIND_SHOP]  = SUSHI_SHOP_MENU_COUNT,
    [SUSHI_RESULT_KIND_VIEW]  = 1,
};

static const u8 sMenuActions[SUSHI_RESULT_KIND_COUNT][SUSHI_MENU_COUNT] =
{
    [SUSHI_RESULT_KIND_SCORE] = { SUSHI_MENU_ACTION_RETRY, SUSHI_MENU_ACTION_DIFFICULTY, SUSHI_MENU_ACTION_LEAVE },
    [SUSHI_RESULT_KIND_SHOP]  = { [SUSHI_SHOP_MENU_BACK] = SUSHI_MENU_ACTION_SHOP, [SUSHI_SHOP_MENU_LEAVE] = SUSHI_MENU_ACTION_LEAVE },
    [SUSHI_RESULT_KIND_VIEW]  = { SUSHI_MENU_ACTION_SHOP },
};

void SushiResultMenu_Init(struct SushiResultMenu *menu)
{
    SushiResultMenu_InitKind(menu, SUSHI_RESULT_KIND_SCORE);
}

void SushiResultMenu_InitKind(struct SushiResultMenu *menu, u32 kind)
{
    menu->lock = SUSHI_RESULT_LOCK_FRAMES;
    menu->cursor = 0;   // スコアアタックは「もういちど」、経営は「おみせに もどる」
    menu->page = SUSHI_PAGE_SUMMARY;
    menu->decided = FALSE;
    menu->prevHeld = 0xFFFF; // 前の画面から押しっぱなしのキーは無視
    menu->kind = kind < SUSHI_RESULT_KIND_COUNT ? kind : SUSHI_RESULT_KIND_SCORE;
}

u32 SushiResultMenu_Count(const struct SushiResultMenu *menu)
{
    return sMenuCounts[menu->kind < SUSHI_RESULT_KIND_COUNT ? menu->kind : SUSHI_RESULT_KIND_SCORE];
}

enum SushiMenuAction SushiResultMenu_Step(struct SushiResultMenu *menu, u16 held)
{
    u16 newKeys = held & ~menu->prevHeld;
    u32 count = SushiResultMenu_Count(menu);
    // 前回の成績を見ているときだけ、B でも戻れる（営業のあとの成績画面では、B は何もしない）
    u16 decideKeys = menu->kind == SUSHI_RESULT_KIND_VIEW ? (SUSHI_KEY_A | SUSHI_KEY_B) : SUSHI_KEY_A;

    menu->prevHeld = held;
    if (menu->decided)
        return SUSHI_MENU_ACTION_NONE;
    if (menu->lock > 0)
    {
        // 営業中からの A 連打で選んでしまわないよう、連打が止まるまで待つ。
        menu->lock--;
        if ((newKeys & decideKeys) && menu->lock < SUSHI_RESULT_QUIET_FRAMES)
            menu->lock = SUSHI_RESULT_QUIET_FRAMES;
    }
    else if (newKeys & decideKeys)
    {
        menu->decided = TRUE;
        return sMenuActions[menu->kind][menu->cursor < count ? menu->cursor : 0];
    }
    if ((newKeys & (SUSHI_KEY_UP | SUSHI_KEY_DOWN)) && count > 1)
    {
        // 同時に押したら下を優先する。
        menu->cursor = (menu->cursor + ((newKeys & SUSHI_KEY_DOWN) ? 1 : count - 1)) % count;
        return SUSHI_MENU_ACTION_CURSOR;
    }
    if (newKeys & (SUSHI_KEY_LEFT | SUSHI_KEY_RIGHT | SUSHI_KEY_L | SUSHI_KEY_R))
    {
        menu->page ^= 1;
        return SUSHI_MENU_ACTION_PAGE;
    }
    return SUSHI_MENU_ACTION_NONE;
}

void SushiDifficultyMenu_Init(struct SushiDifficultyMenu *menu, u32 difficulty)
{
    menu->lock = SUSHI_DIFFICULTY_LOCK_FRAMES;
    menu->cursor = Sushi_ValidDifficulty(difficulty);
    menu->decided = FALSE;
    menu->prevHeld = 0xFFFF; // 前の画面から押しっぱなしのキーは無視
}

enum SushiDifficultyAction SushiDifficultyMenu_Step(struct SushiDifficultyMenu *menu, u16 held)
{
    u16 newKeys = held & ~menu->prevHeld;

    menu->prevHeld = held;
    if (menu->decided)
        return SUSHI_DIFFICULTY_ACTION_NONE;
    if (menu->lock > 0)
    {
        // 話しかけたときや成績画面からの A 連打で決めてしまわないよう、連打が止まるまで待つ。B も同じ。
        menu->lock--;
        if ((newKeys & (SUSHI_KEY_A | SUSHI_KEY_B)) && menu->lock < SUSHI_RESULT_QUIET_FRAMES)
            menu->lock = SUSHI_RESULT_QUIET_FRAMES;
    }
    else if (newKeys & SUSHI_KEY_A)
    {
        menu->decided = TRUE;
        return SUSHI_DIFFICULTY_ACTION_DECIDE;
    }
    else if (newKeys & SUSHI_KEY_B)
    {
        menu->decided = TRUE;
        return SUSHI_DIFFICULTY_ACTION_LEAVE;
    }
    else if (newKeys & SUSHI_KEY_SELECT)
    {
        menu->decided = TRUE;
        return SUSHI_DIFFICULTY_ACTION_HELP;
    }
    if (newKeys & (SUSHI_KEY_UP | SUSHI_KEY_DOWN))
    {
        menu->cursor = (menu->cursor + ((newKeys & SUSHI_KEY_DOWN) ? 1 : SUSHI_DIFFICULTY_COUNT - 1)) % SUSHI_DIFFICULTY_COUNT;
        return SUSHI_DIFFICULTY_ACTION_CURSOR;
    }
    return SUSHI_DIFFICULTY_ACTION_NONE;
}

void SushiHelpMenu_Init(struct SushiHelpMenu *menu)
{
    menu->lock = SUSHI_HELP_LOCK_FRAMES;
    menu->page = 0;
    menu->closed = FALSE;
    menu->prevHeld = 0xFFFF; // 前の画面から押しっぱなしのキーは無視
}

enum SushiHelpAction SushiHelpMenu_Step(struct SushiHelpMenu *menu, u16 held)
{
    u16 newKeys = held & ~menu->prevHeld;

    menu->prevHeld = held;
    if (menu->closed)
        return SUSHI_HELP_ACTION_NONE;
    if (menu->lock > 0)
    {
        // 入店や SELECT の連打で、読まずに進めてしまわないよう、連打が止まるまで待つ。
        menu->lock--;
        if ((newKeys & (SUSHI_KEY_A | SUSHI_KEY_B | SUSHI_KEY_START)) && menu->lock < SUSHI_RESULT_QUIET_FRAMES)
            menu->lock = SUSHI_RESULT_QUIET_FRAMES;
        return SUSHI_HELP_ACTION_NONE;
    }
    if (newKeys & (SUSHI_KEY_B | SUSHI_KEY_START))
    {
        menu->closed = TRUE;
        return SUSHI_HELP_ACTION_CLOSE;
    }
    if (newKeys & SUSHI_KEY_A)
    {
        if (menu->page + 1 >= SUSHI_HELP_PAGE_COUNT)
        {
            menu->closed = TRUE;
            return SUSHI_HELP_ACTION_CLOSE;
        }
        menu->page++;
        return SUSHI_HELP_ACTION_PAGE;
    }
    // 左右は端で止まる（回り込まない）。同時に押したら何もしない。
    if ((newKeys & SUSHI_KEY_RIGHT) && !(newKeys & SUSHI_KEY_LEFT) && menu->page + 1 < SUSHI_HELP_PAGE_COUNT)
    {
        menu->page++;
        return SUSHI_HELP_ACTION_PAGE;
    }
    if ((newKeys & SUSHI_KEY_LEFT) && !(newKeys & SUSHI_KEY_RIGHT) && menu->page > 0)
    {
        menu->page--;
        return SUSHI_HELP_ACTION_PAGE;
    }
    return SUSHI_HELP_ACTION_NONE;
}
