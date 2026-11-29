#include "global.h"
#include "battle.h"
#include "battle_pike.h"
#include "event_data.h"
#include "random.h"
#include "test/test.h"
#include "constants/battle_pike.h"

TEST("Pike: The status room rolls normal sleep durations")
{
    bool32 sawSleep = FALSE;
    struct Pokemon *party = gParties[B_TRAINER_PLAYER];
    for (u32 slot = 0; slot < FRONTIER_PARTY_SIZE; slot++)
        CreateMonWithIVs(&party[slot], SPECIES_WOBBUFFET, 50, 0, OTID_STRUCT_PRESET(1234), 31);

    gSaveBlock2Ptr->frontier.curChallengeBattleNum = 11;
    gSaveBlock2Ptr->frontier.pikeHintedRoomType = PIKE_ROOM_STATUS;
    gSaveBlock2Ptr->frontier.pikeHintedRoomIndex = PIKE_ROOM_CENTER;
    gSpecialVar_0x8007 = PIKE_ROOM_CENTER;

    for (u32 seed = 0; seed < 64; seed++)
    {
        u32 noStatus = 0;
        for (u32 slot = 0; slot < FRONTIER_PARTY_SIZE; slot++)
            SetMonData(&party[slot], MON_DATA_STATUS, &noStatus);

        SeedRng(seed);
        gSpecialVar_0x8004 = BATTLE_PIKE_FUNC_SET_ROOM_TYPE;
        CallBattlePikeFunction();
        gSpecialVar_0x8004 = BATTLE_PIKE_FUNC_GET_ROOM_STATUS;
        CallBattlePikeFunction();
        if (gSpecialVar_Result != PIKE_STATUS_SLEEP)
            continue;

        sawSleep = TRUE;
        for (u32 slot = 0; slot < FRONTIER_PARTY_SIZE; slot++)
        {
            // The counter reaches zero on the turn the Pokémon wakes up.
            u32 status = GetMonData(&party[slot], MON_DATA_STATUS);
            EXPECT_GE(status, STATUS1_SLEEP_TURN(2));
            EXPECT_LE(status, STATUS1_SLEEP_TURN(4));
        }
    }
    EXPECT(sawSleep);
}
