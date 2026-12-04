#ifndef GUARD_FRONTIER_UTIL_H
#define GUARD_FRONTIER_UTIL_H

#include "constants/species.h"

struct Pokemon;

#define FRONTIER_MON_FILTER_NONE                     0
#define FRONTIER_MON_FILTER_SPECIAL_STONE            1
#define FRONTIER_MON_FILTER_BANNED_SPECIES           2
#define FRONTIER_MON_FILTER_SPECIAL_STONE_NOT_BANNED 3
#define FRONTIER_MON_FILTER_TYPE_BASE               32
#define FRONTIER_MON_FILTER_TYPE(type) (FRONTIER_MON_FILTER_TYPE_BASE + (type))

void CallFrontierUtilFunc(void);
bool8 InBattleFacilityChallenge(void);
u8 GetFrontierBrainStatus(void);
u8 GetFrontierBrainStatusForStreak(u8 facility, u32 streak);
void CopyFrontierTrainerText(u8 whichText, u16 trainerId);
bool32 CopyFrontierTrainerOwnText(u8 whichText, u16 trainerId);
void ResetWinStreaks(void);
u32 GetCurrentFacilityWinStreak(void);
u16 GetFrontierWinStreak(u32 facility, u32 mode, u32 lvlMode);
bool32 SetFrontierWinStreak(u32 facility, u32 mode, u32 lvlMode, u16 value);
void ResetFrontierTrainerIds(void);
u8 GetPlayerSymbolCountForFacility(u8 facility);
void ShowRankingHallRecordsWindow(void);
void ScrollRankingHallRecordsWindow(void);
void ClearRankingHallRecords(void);
void SaveGameFrontier(void);
enum TrainerPicID GetFrontierBrainTrainerPicIndex(void);
enum TrainerClassID GetFrontierBrainTrainerClass(void);
void CopyFrontierBrainTrainerName(u8 *dst);
bool8 IsFrontierBrainFemale(void);
void SetFrontierBrainObjEventGfx_2(void);
void CreateFrontierBrainPokemon(u8 monCount);
enum Species GetFrontierBrainMonSpecies(u8 monId);
void SetFrontierBrainObjEventGfx(u8 facility);
u16 GetFrontierBrainMonMove(u8 monId, enum MoveSlot moveSlotId);
u8 GetFrontierBrainMonNature(u8 monId);
u8 GetFrontierBrainMonEvs(u8 monId, u8 evStatId);
bool8 IsFrontierSpeciesBannedByCurrentRules(enum Species species);
bool8 IsFrontierSpeciesSubjectToBannedLimit(enum Species species);
s32 GetFronterBrainSymbol(void);
void ClearEnemyPartyAfterChallenge(void);
bool8 IsFrontierTrainerFemale(u16 trainerId);
u8 GetFrontierTrainerFixedIvs(u16 trainerId);
u16 GetRandomScaledFrontierTrainerId(u8 challengeNum, u8 battleNum);
void SetBattleFacilityTrainerGfxId(u16 trainerId, u8 tempVarId);
u16 GetBattleFacilityTrainerGfxId(u16 trainerId);
u8 GetFrontierTrainerFrontSpriteId(u16 trainerId);
enum TrainerClassID GetFrontierOpponentClass(u16 trainerId);
u8 GetFrontierTrainerFacilityClass(u16 trainerId);
void GetFrontierTrainerName(u8 *dst, u16 trainerId);
u16 GetRandomFrontierMonFromSet(u16 trainerId);
bool8 IsFrontierMonPoolEntryEnabled(u16 monId);
u16 GetFrontierMonPoolSize(void);
void SetFrontierPoolSideHasBannedSpecies(bool8 hasBannedSpecies);
u16 GetRandomFrontierMonFromFullPool(const u16 *selectedMonIds, u8 selectedCount, const u16 *excludedMonIds, u8 excludedMonIdCount, const enum Species *excludedSpecies, u8 excludedSpeciesCount);
u16 GetRandomFrontierMonFromFullPoolWithFilter(const u16 *selectedMonIds, u8 selectedCount, const u16 *excludedMonIds, u8 excludedMonIdCount, const enum Species *excludedSpecies, u8 excludedSpeciesCount, u8 filter);
u16 GetRandomFactoryOpponentMon(const u16 *selectedMonIds, u8 selectedCount, const u16 *excludedMonIds, u8 excludedMonIdCount, const enum Species *excludedSpecies, u8 excludedSpeciesCount, u8 filter);
void SaveFrontierPlayerPartyMon(u16 partyIndex, const struct Pokemon *mon);
void FrontierSpeechToString(const u16 *words);
u8 SetFacilityPtrsGetLevel(void);
u8 GetFrontierEnemyMonLevel(enum FrontierLevelMode lvlMode);
s32 GetHighestLevelInPlayerParty(void);
u16 FacilityClassToGraphicsId(u8 facilityClass);
void ShowBattleFrontierCaughtBannedSpecies(void);

struct FrontierBrain
{
    u16 trainerId;
    u8 objEventGfx;
    u8 isFemale;
    const u8 *lostTexts[2];
    const u8 *wonTexts[2];
    u16 battledBit[2];
    u8 streakAppearances[4];
    u16 goldSymbolFlag;
    u16 silverSymbolFlag;
};

extern const struct FrontierBrain gFrontierBrainInfo[];

#endif // GUARD_FRONTIER_UTIL_H
