#ifndef GUARD_BATTLE_FRONTIER_H
#define GUARD_BATTLE_FRONTIER_H

#include "data.h"

struct BattleFrontierTrainer
{
    u8 facilityClass;
    u8 filler1[3];
    u8 trainerName[PLAYER_NAME_LENGTH + 1];
    u16 speechBefore[EASY_CHAT_BATTLE_WORDS_COUNT];
    u16 speechWin[EASY_CHAT_BATTLE_WORDS_COUNT];
    u16 speechLose[EASY_CHAT_BATTLE_WORDS_COUNT];
    const u16 *monSet;
};

// Temporary storage for monIds of the opponent team
// during team generation in battle factory and similar facilities.
extern u16 gFrontierTempParty[MAX_FRONTIER_PARTY_SIZE];

extern const struct BattleFrontierTrainer *gFacilityTrainers;
extern const struct TrainerMon *gFacilityTrainerMons;
extern const struct BattleFrontierTrainer gBattleFrontierTrainers[];
extern const struct TrainerMon gBattleFrontierMons[];

void DoFacilityTrainerBattle(struct ScriptContext *ctx);
void FillFrontierTrainerParty(u8 monsCount);
void FillFrontierTrainersParties(u8 monsCount);
void CreateFacilityMon(const struct TrainerMon *fmon, u16 level, u8 fixedIV, u32 otID, u32 flags, struct Pokemon *dst);
void MarkFrontierOpponentPartyGimmicks(void);
void AllowTrainerBattleGimmicks(void);
void MarkFacilityMonGimmicksForOpponent(const struct TrainerMon *fmon, struct Pokemon *dst);
u16 GetFrontierAIRoleTags(enum BattlerId battler, u32 partySlot);

#if TESTING
u16 Test_GetFrontierRoleTagsForSet(u32 setId);
u8 Test_GetFrontierOpponentIVPenalty(u32 facility, u32 streak);
void Test_ApplyFrontierOpponentIVPenalty(void);
void Test_RestoreFactoryOpponentIVs(void);
void Test_ApplyFrontierOpponentHandicaps(void);
void Test_RestoreFactoryOpponentStats(void);
#endif
void PickRandomFacilityMons(struct FacilityMonGenerator *generator, u16 trainerId, u16 *dest);
void CreateGeneratedFacilityMon(struct Pokemon *dst, struct FacilityMonGenerator *generator, u16 monIndex);

#endif // GUARD_BATTLE_FRONTIER_H
