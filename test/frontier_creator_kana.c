#include "global.h"
#include "test/test.h"

u16 Test_FrontierCreatorKanaOrder(void);

TEST("Frontier creator: precomputed kana order covers every selectable species")
{
    EXPECT_EQ(Test_FrontierCreatorKanaOrder(), SPECIES_NONE);
}
