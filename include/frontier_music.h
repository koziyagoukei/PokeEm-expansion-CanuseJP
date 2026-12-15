#ifndef GUARD_FRONTIER_MUSIC_H
#define GUARD_FRONTIER_MUSIC_H

#include "constants/frontier_music.h"

void FrontierMusic_EnsureSaveData(void);
u16 FrontierMusic_GetSong(u32 index);
u8 FrontierMusic_GetCategory(u16 song);
bool8 FrontierMusic_IsUnlocked(u16 song);
bool8 FrontierMusic_IsAvailable(u16 song);
void FrontierMusic_Earn(bool32 finalBattle);
u16 FrontierMusic_Unlock(u16 song);
u16 FrontierMusic_SetMode(u8 mode, u16 song);
// Resolve the preference once per session, without applying special battle rules.
u16 FrontierMusic_ChooseSavedBGM(u16 defaultSong);
u16 FrontierMusic_ChooseBattleBGM(u16 defaultSong);
// Temporary audition only; never unlocks a song or changes the battle preference.
bool8 FrontierMusic_Preview(u16 song);
void FrontierMusic_StopPreview(void);
void FrontierMusic_OpenCatalog(void);
void FrontierMusic_ApplySelection(void);
void FrontierMusic_UnlockSelection(void);
void FrontierMusic_BufferSelection(void);

#endif
