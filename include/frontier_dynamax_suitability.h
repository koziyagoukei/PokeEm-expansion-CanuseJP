#ifndef GUARD_FRONTIER_DYNAMAX_SUITABILITY_H
#define GUARD_FRONTIER_DYNAMAX_SUITABILITY_H

enum FrontierDynamaxSuitabilityMode
{
    FRONTIER_DYNAMAX_SUITABILITY_OFF,
    FRONTIER_DYNAMAX_SUITABILITY_DIAGNOSTIC,
    FRONTIER_DYNAMAX_SUITABILITY_COMPARE,
};

enum FrontierDynamaxAxis
{
    FRONTIER_DYNAMAX_AXIS_ATTACK,
    FRONTIER_DYNAMAX_AXIS_BULK,
    FRONTIER_DYNAMAX_AXIS_EFFECTS,
    FRONTIER_DYNAMAX_AXIS_ADVANTAGE,
    FRONTIER_DYNAMAX_AXIS_COUNT,
};

#define FRONTIER_DYNAMAX_AXIS_BITS 3
#define FRONTIER_DYNAMAX_PROFILE_UNKNOWN 0
#define FRONTIER_DYNAMAX_PROFILE_REVIEW (1u << 12)
#define FRONTIER_DYNAMAX_PROFILE_MANUAL (1u << 13)
#define FRONTIER_DYNAMAX_SET_UNKNOWN 0xFFFF
#define FRONTIER_DYNAMAX_SCORE_UNKNOWN (-1)

struct FrontierDynamaxCandidate
{
    u16 setId;
    u16 profile;
    s8 score;
    bool8 eligible;
};

u16 GetFrontierDynamaxProfile(u32 setId);
u16 GetFrontierAIDynamaxSetId(enum BattlerId battler, u32 partySlot);
void FrontierAI_BuildDynamaxLineup(enum BattlerId battler, struct FrontierDynamaxCandidate *lineup);
enum FrontierDynamaxSuitabilityMode FrontierAI_GetDynamaxSuitabilityMode(void);
void FrontierAI_ConsiderDynamaxSuitability(enum BattlerId battler, enum BattlerId foe, u32 moveSlot);
bool32 FrontierAI_GetRevealedDynamaxThreat(enum BattlerId user, enum BattlerId foe, u32 *damage);

#endif
