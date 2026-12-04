#include "global.h"
#include "test/battle.h"
#include "constants/items.h"

SINGLE_BATTLE_TEST("Battle info: screen duration retains the Light Clay extension")
{
    enum Move screen;
    PARAMETRIZE { screen = MOVE_REFLECT; }
    PARAMETRIZE { screen = MOVE_LIGHT_SCREEN; }
    PARAMETRIZE { screen = MOVE_AURORA_VEIL; }
    GIVEN {
        PLAYER(SPECIES_MR_MIME) { Item(ITEM_LIGHT_CLAY); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_SNOWSCAPE); MOVE(opponent, MOVE_SPLASH); }
        TURN { MOVE(player, screen); MOVE(opponent, MOVE_SPLASH); }
    } THEN {
        const struct SideTimer *timer = &gSideTimers[B_SIDE_PLAYER];
        if (screen == MOVE_REFLECT)
        {
            EXPECT_EQ(timer->reflectTimer, 7);
            EXPECT_EQ(timer->reflectTimerTotal, 8);
        }
        else if (screen == MOVE_LIGHT_SCREEN)
        {
            EXPECT_EQ(timer->lightscreenTimer, 7);
            EXPECT_EQ(timer->lightscreenTimerTotal, 8);
        }
        else
        {
            EXPECT_EQ(timer->auroraVeilTimer, 7);
            EXPECT_EQ(timer->auroraVeilTimerTotal, 8);
        }
    }
}

SINGLE_BATTLE_TEST("Battle info: weather and terrain retain extended durations")
{
    bool32 terrain;
    PARAMETRIZE { terrain = FALSE; }
    PARAMETRIZE { terrain = TRUE; }
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Item(terrain ? ITEM_TERRAIN_EXTENDER : ITEM_DAMP_ROCK); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, terrain ? MOVE_GRASSY_TERRAIN : MOVE_RAIN_DANCE); MOVE(opponent, MOVE_SPLASH); }
    } THEN {
        if (terrain)
        {
            EXPECT_EQ(gFieldTimers.terrainTimer, 7);
            EXPECT_EQ(gFieldTimers.terrainTimerTotal, 8);
        }
        else
        {
            EXPECT_EQ(gBattleStruct->weatherDuration, 7);
            EXPECT_EQ(gBattleStruct->weatherDurationTotal, 8);
        }
    }
}
