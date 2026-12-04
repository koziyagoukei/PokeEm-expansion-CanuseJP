#include "global.h"
#include "test/test.h"
#include "battle_info.h"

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
