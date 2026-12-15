#ifndef GUARD_SUSHI_MENU_THEME_H
#define GUARD_SUSHI_MENU_THEME_H

// 共通ののれん、品書きと回転レーン。成績・遊び方は配色とのれんのみ使う。
enum
{
    SUSHI_PAL_HINT = 9,
    SUSHI_PAL_MASCOT,
    SUSHI_PAL_BELT,
    SUSHI_PAL_SELECTED,
    SUSHI_PAL_LIST,
    SUSHI_PAL_TITLE,
    SUSHI_PAL_PANEL,
};

#define SUSHI_BELT_BG 1
#define SUSHI_BELT_BG_TEMPLATE \
    { .bg = SUSHI_BELT_BG, .charBaseIndex = 1, .mapBaseIndex = 30, .priority = 2 }
#define SUSHI_BELT_WINDOW \
    { .bg = SUSHI_BELT_BG, .tilemapTop = 18, .width = 32, .height = 2, .paletteNum = SUSHI_PAL_BELT, .baseBlock = 1 }

void SushiMenu_LoadColors(void);
void SushiMenu_DrawTitle(u32 windowId);
void SushiMenu_DrawHint(u32 windowId);
void SushiMenu_DrawMascot(u32 windowId);
void SushiMenu_DrawBelt(u32 windowId);
void SushiMenu_ScrollBelt(void);
void SushiMenu_PrintNumber(u32 windowId, u32 right, u32 y, const u8 *color, u32 value, u32 digits);
void SushiMenu_DrawListRow(u32 windowId, u32 row);
void SushiMenu_SelectRow(u32 windowId, u32 row);
void SushiMenu_Present(u32 windowCount, u32 listId, u32 row);

#endif // GUARD_SUSHI_MENU_THEME_H
