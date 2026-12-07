#include "global.h"
#include "test/test.h"
#include "battle.h"
#include "battle_info.h"
#include "battle_message.h"
#include "data.h"
#include "link.h"
#include "recorded_battle.h"
#include "string_util.h"

TEST("Battle info: trainer names use the active Frontier opponents instead of story trainer IDs")
{
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_BATTLE_TOWER | BATTLE_TYPE_DOUBLE | BATTLE_TYPE_TWO_OPPONENTS;
    TRAINER_BATTLE_PARAM.opponentA = 0;
    TRAINER_BATTLE_PARAM.opponentB = 1;
    gBattlerPositions[B_BATTLER_1] = B_POSITION_OPPONENT_LEFT;
    gBattlerPositions[B_BATTLER_3] = B_POSITION_OPPONENT_RIGHT;

    u8 scratch[TEXT_BUFF_ARRAY_COUNT];
    EXPECT_EQ(StringCompare(GetBattleTrainerDisplayName(scratch, B_BATTLER_1), COMPOUND_STRING("{JPN}トキヒト")), 0);
    EXPECT_EQ(StringCompare(GetBattleTrainerDisplayName(scratch, B_BATTLER_3), COMPOUND_STRING("{JPN}ヒロミチ")), 0);

    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    TRAINER_BATTLE_PARAM.opponentA = 1;
    EXPECT_EQ(StringCompare(GetBattleTrainerDisplayName(scratch, B_BATTLER_1), GetTrainerNameFromId(1)), 0);
}

TEST("Battle info: recorded link names follow the recorded player and each battler's position")
{
    gBattleTypeFlags = BATTLE_TYPE_RECORDED | BATTLE_TYPE_RECORDED_LINK | BATTLE_TYPE_DOUBLE;
    gRecordedBattleMultiplayerId = 1;
    gBattlerPositions[B_BATTLER_0] = B_POSITION_OPPONENT_LEFT;
    gBattlerPositions[B_BATTLER_1] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[B_BATTLER_2] = B_POSITION_OPPONENT_RIGHT;
    gBattlerPositions[B_BATTLER_3] = B_POSITION_PLAYER_RIGHT;

    u8 scratch[TEXT_BUFF_ARRAY_COUNT];
    EXPECT_EQ(GetBattleTrainerDisplayName(scratch, B_BATTLER_0), gLinkPlayers[0].name);
    EXPECT_EQ(GetBattleTrainerDisplayName(scratch, B_BATTLER_1), gLinkPlayers[1].name);
    EXPECT_EQ(GetBattleTrainerDisplayName(scratch, B_BATTLER_2), gLinkPlayers[0].name);
    EXPECT_EQ(GetBattleTrainerDisplayName(scratch, B_BATTLER_3), gLinkPlayers[1].name);

    gBattleTypeFlags |= BATTLE_TYPE_MULTI;
    gLinkPlayers[0].id = B_BATTLER_2;
    gLinkPlayers[1].id = B_BATTLER_0;
    gLinkPlayers[2].id = B_BATTLER_3;
    gLinkPlayers[3].id = B_BATTLER_1;
    EXPECT_EQ(GetBattleTrainerDisplayName(scratch, B_BATTLER_0), gLinkPlayers[1].name);
    EXPECT_EQ(GetBattleTrainerDisplayName(scratch, B_BATTLER_1), gLinkPlayers[3].name);
    EXPECT_EQ(GetBattleTrainerDisplayName(scratch, B_BATTLER_2), gLinkPlayers[0].name);
    EXPECT_EQ(GetBattleTrainerDisplayName(scratch, B_BATTLER_3), gLinkPlayers[2].name);
}

TEST("Battle info: enemy duration extension is revealed when the normal timer expires")
{
    for (u32 remaining = 8; remaining > 0; remaining--)
    {
        u32 displayedRemaining = remaining;
        u32 displayedTotal = 5;
        Test_BattleInfoConcealDuration(8, &displayedRemaining, &displayedTotal);
        EXPECT_EQ(displayedTotal, remaining > 3 ? 5 : 8);
        EXPECT_EQ(displayedRemaining, remaining > 3 ? remaining - 3 : remaining);
    }
}

TEST("Battle info: normal duration remains unchanged when no extension is recorded")
{
    u32 originalTotal;
    PARAMETRIZE { originalTotal = 0; }
    PARAMETRIZE { originalTotal = 5; }
    u32 remaining = 3;
    u32 total = 5;
    Test_BattleInfoConcealDuration(originalTotal, &remaining, &total);
    EXPECT_EQ(remaining, 3);
    EXPECT_EQ(total, 5);
}
