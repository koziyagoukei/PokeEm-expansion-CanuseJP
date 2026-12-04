#include "global.h"
#include "bg.h"
#include "money.h"
#include "test/test.h"
#include "text.h"
#include "window.h"

TEST("The money box redraws a shorter balance without leaving old digits")
{
    static const struct WindowTemplate windows[] =
    {
        {0, 1, 1, 10, 2, 15, 0x1E},
        {0, 1, 5, 10, 2, 15, 0x32},
        DUMMY_WIN_TEMPLATE,
    };
    ResetBgsAndClearDma3BusyFlags(0);
    InitWindows(windows);

    FillWindowPixelBuffer(0, PIXEL_FILL(1));
    FillWindowPixelBuffer(1, PIXEL_FILL(1));
    PrintMoneyAmountInMoneyBox(0, MAX_MONEY, TEXT_SKIP_DRAW);
    PrintMoneyAmountInMoneyBox(0, 900, TEXT_SKIP_DRAW);
    PrintMoneyAmountInMoneyBox(1, 900, TEXT_SKIP_DRAW);

    const u8 *redrawn = (const u8 *)GetWindowAttribute(0, WINDOW_TILE_DATA);
    const u8 *fresh = (const u8 *)GetWindowAttribute(1, WINDOW_TILE_DATA);
    EXPECT_EQ(memcmp(redrawn, fresh, 10 * 2 * 32), 0);

    FreeAllWindowBuffers();
}
